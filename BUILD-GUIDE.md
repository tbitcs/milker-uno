# MILKER-UNO Build Guide

How to convert the stock Amazon milking machine into the MILKER-UNO:
an Arduino UNO R4 WiFi + Arduino Motor Shield stack that replaces the
stock control electronics and takes pump and valve commands over
Bluetooth LE from EdgeLab. This guide assumes a competent builder with
the same unit (or a close variant) on the bench, a multimeter, and
basic soldering/screw-terminal skills. The firmware and protocol
reference is [firmware/README.md](firmware/README.md); the wiring
pictorial is [docs/topview-diagram.png](docs/topview-diagram.png).
For kit planning paths, unverified cost estimates, and the
qualification gates no build here has passed, see
[docs/kit-and-qualification.md](docs/kit-and-qualification.md); this
guide remains the record of the one reference conversion.

---

## 1. The stock unit, as bought

Sold on Amazon as the **"Automatic Deluxe Stroker Sucking Male Milking
Machine, Penis Pump (Essential)"** — a manual, knob-controlled unit.
Inside the box, stock:

| Part | What it is and does |
| ---- | ------------------- |
| **SPF-1203 adapter** | AC 100–240V in, **DC 12V at 3A (36W)** out. The whole machine's power budget. Plugs into a round DC inlet socket on the box. |
| **Diaphragm pump** | HQ-12V-23L-Z brushed 12V pump with an orange diaphragm head. Makes vacuum continuously while it runs; it is never cycled for the pulse pattern. |
| **ZX-017 "Mini PWM Controller"** | NE555-based PWM module with a panel knob. Its output pair lands directly on the pump motor. The knob sets pump duty = suction strength. |
| **YF-15 cycle timer** | Panel module (STC 8H1K28 MCU) with two 3-digit displays and two knobs: run time and stop time. This is the pulse-pattern control. |
| **PWM trigger module** | A generic MOSFET trigger board (the taped board). The YF-15's factory-soldered signal cable lands on its PWM input; its output switches the solenoid coils. Nobody touches that solder joint — the whole module comes out. |
| **Two solenoid valves** | Under the white manifold block: **red = suction** and **yellow = blow/pressure** (proven 2026-12-11, twice). No passive vent is proven; the conversion drives them mutually exclusively from Channel B (see §4), never in parallel. |
| **12V fan** | FEN121SUN on the reference unit. Stock, it is wired straight across the DC inlet — it runs whenever the adapter is plugged in, switched or not. |
| **Red rocker switch** | Stock, it sits in the ZX-017's negative leg: it gates only the pump chain. A separate side-panel switch also feeds the ZX-017. |
| **Pneumatics** | Silicone hose from the pump head to the manifold; brass barb out of the manifold to the sleeve. |

Control chains, as built stock: suction strength is ZX-017 → pump.
Pulse pattern is YF-15 → signal cable → trigger module → solenoid
coils. The two chains are independent.

## 2. Bill of materials for the conversion

Everything the conversion adds. The pump, valves, fan, manifold,
hoses, rocker, and adapter are the stock parts, reused.

| Part | Notes |
| ---- | ----- |
| **Arduino UNO R4 WiFi** | The controller. BLE only in this design (its ESP32-S3 radio cannot run WiFi and BLE at once, and none is needed). |
| **Official Arduino Motor Shield Rev3** (L298P) | Stacks on the UNO. Its two H-bridge channels are the only power stages in the build — there are no discrete driver stages and no loose components beyond modules and wire. |
| **Songle SRD-05VDC relay module** | The common 5V relay module board (SRD-05VDC-SL-C relay, opto/input header VCC/GND/IN, and a **HIGH/LOW trigger-level jumper** — that jumper is required, check the listing photo). Gates the fan. |
| **The stock SPF-1203 adapter** | 12V 3A, reused as-is. No new power supply. |
| **Manual dump/relief valve — required safety item, not optional** | A hand-operated valve that vents the sleeve line to open air with no power at all. Two common forms: a push-button dump valve (press, or press-and-latch, to vent) or a miniature quarter-turn ball valve. It tees into the hose between the manifold barb and the sleeve (see §4). **Measure before buying:** the donor hose and barb sizes are not pinned in this guide — measure the manifold's brass barb outside diameter and the sleeve hose inside diameter with calipers and buy the valve ports and tee to match exactly. Specs that matter: rated for vacuum service (it must seal and not collapse under full vacuum) and for positive pressure of at least 200 kPa, several times what this class of 12V diaphragm pump can produce; seals compatible with silicone hose; mounted where a hand can reach it while the machine is worn (see §4). **Not fitted in the reference build yet** — until it is, §7's warning stands: a power loss during trapped vacuum has no manual release, and the relief is required before worn use. |
| **Hose tee and clamps for the relief** | One hose tee for the relief branch, barbs matching the measured hose size above, plus small hose clamps for every joint you open. Same size rule: measure the hose, then buy. |
| **Wire and terminals** | Hookup wire for the 12V bus and fan leads; the shield's screw terminals take the pump and coil leads directly; Dupont jumpers (or soldered leads) from the UNO headers to the relay module; ferrules or tinned ends for the screw terminals. |
| **Optional, later: XGZP vacuum sensor** | XGZP6847-class I2C pressure sensor, −100…0 kPa gauge variant, address 0x6D, plus a hose tee between pump and valve block. Firmware support exists behind a build flag. **Not fitted in the reference build** — do not buy it for a first build. |

Nothing else. If your parts list grows beyond this, you are building
one of the superseded designs (see
[docs/schematic-and-wiring.md](docs/schematic-and-wiring.md), which is
kept as history).

## 3. Teardown and consolidation

What comes out, and what that costs.

**Remove from the machine:**

- The **ZX-017** pump controller and its knob.
- The **YF-15** lid timer.
- The **trigger module** (leave the YF-15's soldered signal joint
  alone; the module and cable come out together).

**Also absent from the final build** (these belonged to an earlier,
more complex conversion design and were eliminated by the
consolidation — if you find them in older notes, they do not go in):
the 4PDT stock/Arduino mode switch, both discrete two-transistor
driver stages, and the diode-and-cap filtered UNO feed. The final
build is the UNO + shield stack, the relay module, and wire.

**Keep:** pump, both solenoid valves and the manifold, fan, red
rocker, side-panel switch is no longer needed once the ZX-017 is out
(its feed disappears with the board — leave the switch in the panel
unwired or remove it, it has no role), DC inlet, hoses and barb,
adapter.

**Accepted trade-offs of the consolidated design — read before you
build:**

- **Voltage drop.** The shield's L298P drops roughly 2V across its
  output stage at working current, so the pump sees about **10V at
  load** from the 12V bus. Peak vacuum is somewhat lower than the
  stock ZX-017 delivered. Accepted, not a fault.
- **Current ceiling.** The L298P is rated **2A per channel**. The
  pump's stall current was never measured on the reference unit
  (the owner's ruling: assume the nameplate class). The shield's
  thermal shutdown is the backstop; if the pump stalls or the shield
  overheats in service, the ceiling is the first suspect. Measure
  your pump if your unit differs (see §8).
- **No stock fallback.** With the stock controllers removed, the
  Arduino *is* the control system. A dead UNO is a dead machine
  until you swap in another R4 (the owner keeps spares; a second
  flashed board is the entire spare-parts strategy).

## 4. Wiring

The pictorial is [docs/topview-diagram.png](docs/topview-diagram.png);
this section is the same wiring in words. Power off and unplugged
for all of it.

### Power trunk and bus

1. The **red rocker moves into the +12V trunk** and becomes the true
   master switch (stock it sat in one board's ground leg):
   DC inlet + → rocker → **+12V switched bus**. Rocker off = nothing
   in the box has power: fan silent, Arduino dead.
2. The switched bus feeds the shield's **Vin screw terminal**.
   That is the only bus connection the power stages need.
3. The **UNO is powered through the stack** — leave the shield's
   Vin-connect jumper in place. There is no separate UNO feed in the
   standard build (the fallback for pump-start resets — cut the
   Vin-connect jumper and restore a filtered UNO feed — is in
   firmware/README.md's bench notes).
4. **All negatives run unbroken to the DC inlet GND**: shield/motor
   returns come back through the stack and the Vin terminal's ground;
   the fan negative lands on the same ground. Never switch a ground
   leg.

### Pump — shield Channel A

- The two pump motor leads land on the shield's **Channel A output
  screw terminals**. Which lead goes on which screw decides
  direction; if you get it backwards the fix is in §8.
- Firmware side (fixed by the shield's routing, listed so you can
  meter them): PWM on **D3**, direction on **D12** held HIGH,
  brake on **D9** held LOW (released).

### Solenoid valves — shield Channel B

- **Red coil (suction): one lead on B+, the other on GND.** D13 HIGH
  selects it. **Yellow coil (blow/pressure): one lead on B-, the other
  on GND.** D13 LOW selects it. D11 is the Channel B enable, D8 brake
  LOW, and firmware switches enable-first so the coils can never
  overlap. Never wire the pairs in parallel; that model was wrong.
- Coils-off is **hold**, not a release. The screw-plugged right
  manifold barb is likely the common-gallery end, unproven, left alone.
- Coil returns to GND bypass the shield current sense; A0/A1 are
  product-unimplemented.

### Fan — relay module on D7

- Module **VCC → UNO 5V**, **GND → UNO GND**, **IN → D7**.
- Set the module's trigger jumper to **HIGH**-level trigger.
- The fan's +12V lead runs through the relay's **NC contact**:
  **COM** takes the +12V switched bus, **NC** feeds the fan. The
  fan's negative goes straight to ground.
- Consequence, by design: relay released = fan **ON**. The fan runs
  at power-up, while the Arduino boots, and if the Arduino dies.
  The firmware drives D7 HIGH only to hold the fan off when the
  machine is fully idle. If your fan behaves the opposite way at
  bring-up, the jumper or the COM/NC choice is wrong — §6 has the
  two-command check that proves it.

### Manual relief valve — required safety fitting

The electrical build above is complete without this part; the
machine is not safe to wear without it. Coils-off is hold and there
is no passive vent: today the only release for trapped vacuum is the
firmware's powered 2 s blow. If power dies (adapter unplugged,
rocker knocked off, UNO dead) while vacuum is trapped, nothing in
the electronics can let it go. The manual relief is the release
that works with the machine completely dead.

**Where it goes.** In the hose run between the manifold's brass
barb and the sleeve, as close to the sleeve end as the hose routing
allows. Cut the hose, land the tee in the run (hose on two arms,
clamps on both), and land the relief valve on the tee's branch arm.
The valve's outlet vents to open air — no hose on it, and nothing
capping it. Mount or route the valve so the hand wearing the machine
can reach and work it without looking: on the sleeve line near the
sleeve, or panel-mounted on the enclosure within arm's reach. A
relief buried inside the box is not a relief.

**Assembly order.** Power off, adapter unplugged, machine not worn.

1. Measure the barb and hose (§2) and confirm the tee and valve
   match before cutting anything.
2. Cut the sleeve hose at the chosen point; fit the tee; clamp both
   run joints.
3. Fit the relief valve on the branch arm; clamp it. Work the valve
   by hand: it must open and close with a definite feel, and spring
   or sit shut on its own.
4. Check the rest of the hose run is undisturbed and every clamp is
   snug.

**Leak check.** Valve closed. Run the §6 step 4/5 bench checks:
pump at low duty, suction selected, fingertip at the sleeve end of
the line. The vacuum must hold exactly as it did before the tee
went in — fingertip held, no hiss at the tee, valve, or clamps.
Then hold (`v 0`) for a minute: a vacuum that fades on its own is a
leak at a joint you touched; re-seat and re-clamp before going on.

**Function test — the whole point of the part.** Bench only, not
worn. Trap vacuum at low pump (step 5's `p 30`, `v 1`, fingertip
held). Now switch the rocker **off** — controller dead, no firmware,
no blow. Open the relief by hand: the vacuum must release
immediately and completely. If it does not, the valve is on the
wrong side of a check path, undersized, or blocked; fix the
plumbing, not the test. Repeat once with the adapter unplugged.
Only a relief that passes dead is fitted; everything else is a
valve decoration.

## 5. Firmware: build and flash

Board: Arduino UNO R4 WiFi. Core: `arduino:renesas_uno`. FQBN:
`arduino:renesas_uno:unor4wifi`. Only library dependency: **ArduinoBLE**
(the optional sensor build also uses the core's bundled Wire).

```sh
arduino-cli core install arduino:renesas_uno
arduino-cli lib install ArduinoBLE

cd firmware
arduino-cli compile --fqbn arduino:renesas_uno:unor4wifi milker_uno_r4
arduino-cli upload  --fqbn arduino:renesas_uno:unor4wifi -p <port> milker_uno_r4
```

(Arduino IDE works too: open `firmware/milker_uno_r4/milker_uno_r4.ino`,
select Tools → Board → Arduino UNO R4 WiFi, pick the port, Upload.)

**Hard-won lesson — compile immediately before every upload.**
`arduino-cli upload` silently reuses the cached build. If you edited
the sketch and upload without compiling first, the board gets the
*previous* build while everything on disk looks current — on the
reference build this re-flashed the first-ever build over newer
source and cost a bench session. The two commands above are a pair;
never run the second alone after an edit.

Two more bench practicalities:

- **Close any serial terminal before flashing.** A Serial Monitor or
  `screen` session holds the port open and the upload fails. The
  pattern on the reference bench: exit the terminal, flash, reopen.
- **Identify the board by its USB serial, not the device node.** The
  `/dev/ttyACM*` number moves across replugs, and a bench with more
  than one R4 on it will eventually flash the wrong board if you go
  by node name.

**Firmware identity, signed update, and USB recovery (spec 002).**
Builds from 1.1.0 report an INFO identity over BLE and answer bench
`i`. A signed update stages an image over BLE into the bridge SPIFFS,
then the firmware self-programs it (upper-flash staging, re-hash, RAM
copy-down, direct reset; images at most 122,880 bytes) and resets into
it with no host or manual reset, proven on the reference unit
2026-12-15 (build 4 back on BLE 18.6 s after APPLY). No custom
bootloader, no A/B slot, no rollback. **Default builds refuse updates**
(no public key, gate closed). Enabling OTA means generating your own
ECDSA P-256 keypair, keeping the private half outside any repo,
supplying the code-flash driver yourself (docs/OTA-FLASH-DRIVER.md), and
building through tools/release.py; the first OTA-capable build goes on
over USB like any other. If an apply is ever
interrupted (power loss included), recovery is USB: the bridge's
1200-baud bootloader entry, then a normal compile-and-upload pair as
above; identify the board by USB serial first. Keep power connected
through any apply.

## 6. Bench bring-up

Do this in order, with the machine on the bench and the sleeve line
open to your fingertip at the barb. Do not skip ahead: each step's
expected result is the evidence the next step stands on.

**Step 0 — before power.** Wiring per §4, rocker off, adapter
unplugged. No passive vent is proven: coils-off is hold, boot does not
blow, and power-loss trapped vacuum is released only by the manual
relief in §4 — fit it and pass its leak check and dead-machine
function test there as part of this bring-up. Selection and timed
release are proven on the reference unit; step 5 is where you prove
them on yours.

**Step 1 — power-on checks (no commands sent).** Plug in, rocker on:
fan spins immediately, pump silent, no solenoid click, no boot blow.

**Step 2 — BLE check.** Flash per §5 if you have not. With any BLE
scanner app, confirm the device advertises as **MILKER-UNO**, read
CAPS, and confirm the default build's bytes:
`02 64 EE 02 20 4E 08` (protocol v2, max duty 100, dead-man 750 ms,
max suction 20000 ms, active release). A last byte of `0C` means a
vacuum-sensor build. The full protocol is
[firmware/README.md](firmware/README.md); third-party client
integration is [docs/BLE-INTEGRATION.md](docs/BLE-INTEGRATION.md).

**Step 3 — serial bench mode.** Connect USB, open a serial terminal
at **115200 baud, newline line ending** (Serial Monitor or
`screen /dev/ttyACM0 115200` — your node will differ). Send the line
**`test`**. The firmware confirms bench mode and lists the commands.
Bench mode prints nothing on its own; status appears only when you
send `s`, one line per request:

```
STATUS pump=0% mode=off coil=off fan=on flags=0x00 uptime=12s
```

Commands: `p N` pump duty · `v 0` off/hold · `v 1` suction ·
`v 2` blow · `v 3` auto · `f 0`/`f 1` fan override · `s` status ·
`x` release if trapped, else stop, and exit bench mode.
Every interlock stays active in bench mode, and the dead-man window
widens to 30 s (any bench command refreshes it).

**Step 4 — pump.** `p 30`: the pump runs at low duty (a rough,
growly sound at low PWM duty is normal for this motor/driver pair).
Check direction at the barb: it must **suck**, not blow. If it blows,
stop, and swap the two Channel A leads (§8) — then re-check.
`p 100`: full commanded duty (the clamp is 100%, owner ruling),
slightly softer than stock from the L298 drop. Watch for UNO resets
or BLE drops at pump start; if they appear, that is the fallback case
in firmware/README.md's bench notes. `s` must read **100%**.

**Step 5 — suction, hold, and the active release.** `p 30`, then
`v 1`: red coil, fingertip at the barb should hold and STATUS flags
show 0x10 (possibly trapped). `v 0` is hold: expect no claimed
release. `v 2` is yellow blow. Then repeat suction and send `x` (or
STOP from a client): firmware must run a 2 s blow at 100% pump, then
all off. **Time that physical release and record it** — proven on the
reference unit 2026-12-15, unproven on yours until this runs.
Hold `v 1` for 20 s: release, then a 2 s suction lockout (0x04).

**Step 6 — fan relay direction.** `f 0` must stop the fan and
`f 1` must start it. If they behave reversed, the relay module's
trigger jumper is not on HIGH (or COM/NC are swapped) — fix §4's
wiring, not the firmware. `x` clears the override.

**Step 7 — dead-man.** Enter bench mode again, `p 30`, then send
nothing. Within **30 s** it must release actively if trapped, else
stop. The BLE dead-man (750 ms) is EdgeLab's side of the same
contract and is exercised from the app.

A clean bring-up ends with every `s` line at **flags=0x00** at rest.

## 7. Safety model

No passive vent is proven, so the model is active: trapped vacuum is
tracked from suction until at least 2 s continuous blow, and STOP,
dead-man, disconnect, bench exit, and limit trips run a nonblocking
2 s yellow blow at 100% pump if trapped, else all off. Commands during
a release are ignored; STOP never cancels it. Priority: emergency
release > lockouts/limits > host commands. Boot/reset is outputs off
with no boot blow (enables low first, directions written after
pinMode, D12 HIGH). One gap the firmware cannot close: **until the
manual relief (§4) is fitted, a power loss during trapped vacuum has
no manual release** — the machine holds its vacuum with no way to
dump it by hand. The relief is required before worn use, not an
upgrade to get around to. The fan defaults on through the NC
relay.

| Limit | Behavior |
| ----- | -------- |
| Pump 100%, slew 50/100 ms | Clamp; release/all-off bypass slew |
| Suction 20 s | Release + 2 s suction lockout |
| Blow 10 s | Coil and mode off |
| Pump 180 s | Release first if trapped, then 15 s lockout |
| Dead-man 750 ms / 30 s bench | Trapped counts as activity |
| Running-open (sensor) | Latch, release if trapped |
| Fan | Activity/release + 90 s |

Hardware layers: the rocker kills the +12V trunk; L298P thermal
shutdown backs up the 2A ceiling. Nothing here is proven on your unit
until §6 step 5 runs on it. See [SAFETY.md](SAFETY.md).

## 8. Adapting to a variant unit

The conversion is not tied to this exact Amazon listing. What the
electronics and firmware actually assume is: a 12V brushed pump, one
or two 12V solenoid air valves, a 12V fan, and a 12V supply. Variants
sort out as follows.

**Variant valves.** This firmware assumes the proven reference
arrangement: red suction on B+/GND, yellow blow on B-/GND, mutually
exclusive, no passive vent. A single-coil or differently plumbed unit
is a different pneumatic design, not a wiring variant: prove suction,
blow, hold, and release on the bench and change the firmware model
deliberately before use. Never parallel coils to make an unknown unit
fit.

**A different pump.** Two numbers decide fit: voltage (the design is
12V throughout) and **stall current against the 2A channel ceiling**.
Measure stall current or trust a nameplate that states it; a pump
whose stall exceeds ~2A will thermal-cycle the shield. Your options,
in order: lower `MAX_PUMP_DUTY` in milker_actuator.h (stall current falls
with duty on a brushed motor, and CAPS follows the constant
automatically), or accept that this shield is the wrong driver for
that pump — a bigger H-bridge is a different build, not a variant of
this one. Note the pump also gives up ~2V to the L298 drop on any
variant.

**Pump blows instead of sucks.** Swap the two Channel A motor leads
on the shield's screw terminals. That is the whole fix — do not
touch the firmware. (Flipping the `PIN_PUMP_DIR` constant in the
sketch works too, but then your firmware differs from stock for a
wiring fact; the leads are the right layer.)

**Different shield or driver board.** The pin assignments are the
shield's, not free choices: pump D3/D12/D9, valve D11/D13/D8, fan
relay D7. On different hardware, change the `PIN_*` constants at the
top of the sketch and re-verify the boot-state table in
[firmware/README.md](firmware/README.md) against your board — in
particular that your driver's inputs idle safe while the UNO boots.

**Limits.** They live in `milker_actuator.h` and CAPS follows the
constants, but protocol v2 is pinned with EdgeLab: changing a limit is
a protocol change, not a local tune. Do not raise suction, blow, or
pump-run limits casually.

## 9. Building from scratch (no donor unit)

Everything above converts the Amazon unit. You can also build the
same machine from individually sourced parts: the electronics,
wiring, and firmware are **identical**, and both paths end at the
same bench bring-up in §6. What changes is only where the pneumatics
come from.

**Say it plainly first:** the Amazon kit is the cheapest donor for
the pneumatics. Pump, two matched valves on a manifold, sleeve, and
hoses arrive as one tested set for less than the equivalent parts
sourced separately, and the manifold alone justifies the donor for
most builders. Build from scratch when you want a different sleeve
or cylinder, a different pump class, or a machine the kit's
enclosure cannot hold.

### Functional parts list (scratch)

| Function | What to source | The spec that matters |
| -------- | -------------- | --------------------- |
| Vacuum pump | 12V brushed diaphragm vacuum pump, same class as the HQ-12V-23L-Z | 12V; **stall current under the 2A Channel A ceiling** (§8); diaphragm head (oil-free, tolerant of the duty cycle) |
| Suction valve | 12V solenoid air valve | Red coil in the reference build, B+/GND; prove it makes suction |
| Blow valve | 12V solenoid air valve | Yellow coil, B-/GND; active blow is the release. Add a manual dump/relief for power loss |
| Fan | 12V fan sized to your enclosure | 12V, 2-wire; it is switched on/off, never PWM-chopped |
| Sleeve / cylinder | Your choice | See below — this is the scratch builder's real decision |
| Hose hardware | Silicone vacuum hose, brass barb fittings to suit, hose tee if you plan the vacuum sensor later | Barbs and hose IDs must match across pump, valves, manifold, and sleeve |
| Manifold | A small manifold block or an equivalent tee arrangement | Joins four things: pump line, suction valve, blow valve, sleeve barb. The donor unit's white block does this in one molding; from scratch, a drilled block or a tee tree does the same job uglier |
| Enclosure | Any vented enclosure that fits the UNO + shield stack, pump, and valves | Ventilation for the fan to move air through; the fan is not decorative |
| Power supply | 12V DC adapter, **3A** (wall adapter of the SPF-1203 class), with a DC inlet socket to match its plug | 12V / 3A is the whole machine's budget: pump + one coil at a time + fan + UNO inside 36W |
| Master switch | Red rocker switch (or any panel switch), rated ≥3A at 12V DC | Goes in the +12V trunk per §4 |

Plus the identical electronics from §2: UNO R4 WiFi, official Motor
Shield Rev3, Songle SRD-05VDC relay module, wire and terminals.

### Where the scratch builder makes their own choices

- **Sleeve fit and cylinder.** The donor kit's sleeve and any
  cylinder it mounts in are a matched, personal-fit choice; nothing
  in the electronics cares. Source what fits the user, and make sure
  its hose barb matches your hose ID.
- **The manifold and valves.** There is no off-the-shelf equivalent
  of the donor block, and the reference pneumatics are only partly
  mapped (screw-plugged right barb likely the common-gallery end,
  unproven). A scratch build must prove suction, blow, hold, timed
  release, and a manual dump/relief on its own parts; do not copy the
  wiring and assume the pneumatics followed.

### Convergence

Electronics wire per §4 (pump Channel A; red B+/GND, yellow B-/GND;
fan through the relay NC), flash per §5, and run §6 in order. Step 5
is the acceptance test, not a formality.
