# MILKER-UNO Build Guide

How to convert the stock Amazon milking machine into the MILKER-UNO:
an Arduino UNO R4 WiFi + Arduino Motor Shield stack that replaces the
stock control electronics and takes pump and valve commands over
Bluetooth LE from EdgeLab. This guide assumes a competent builder with
the same unit (or a close variant) on the bench, a multimeter, and
basic soldering/screw-terminal skills. The firmware and protocol
reference is [firmware/README.md](firmware/README.md); the wiring
pictorial is [docs/topview-diagram.png](docs/topview-diagram.png).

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
| **Two solenoid valves** | Under the white manifold block: a **vacuum valve** (red lead pair) and a **vent valve** (yellow lead pair). Stock, both pairs are driven in parallel from the single trigger-module output. The pump makes vacuum; the valves switch the sleeve line between vacuum and vent, which is what a pulse actually is on this machine. |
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

- **Both coil pairs land in parallel on the Channel B output screw
  terminals** — the red pair (vacuum valve) and the yellow pair
  (vent valve), one lead of each coil on each screw, exactly as the
  stock trigger module drove them. Solenoid coils are
  polarity-agnostic; the only wiring error that matters is both
  leads of one coil ending up on the same screw.
- Combined draw of both coils is roughly **0.8A**, within the
  channel's 2A rating. The shield's onboard diodes handle the coils'
  flyback.
- Firmware side: PWM on **D11** (driven on/off, not modulated),
  direction on **D13** held HIGH, brake on **D8** held LOW.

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
`i`. Signed updates through EdgeLab stage an image over BLE into the
bridge SPIFFS and let the existing official Arduino bridge/bootloader
flash it in place — no custom bootloader, no rollback. Default builds
refuse updates (no public key; hardware-proof gate closed) until the
spec 002 proofs and owner key setup are done, and the first
OTA-capable build goes on over USB like any other. If an apply is ever
interrupted (power loss included), recovery is USB: the bridge's
1200-baud bootloader entry, then a normal compile-and-upload pair as
above; identify the board by USB serial first. Keep power connected
through any apply.

## 6. Bench bring-up

Do this in order, with the machine on the bench and the sleeve line
open to your fingertip at the barb. Do not skip ahead: each step's
expected result is the evidence the next step stands on.

**Step 0 — before power.** Wiring per §4, rocker off, adapter
unplugged. One honest flag before you start: the design's safe state
rests on the vent valve being open at rest (coils off = sleeve
vented), and on the reference unit the power-off blow test below did
**not** confirm it — the barb did not breathe freely in any state,
with the stock hoses untouched and the machine previously working
stock. Treat that test as information, not a gate; the powered
pull-and-release test in step 5 is the one that settles the vent
model. See the repo status in [README.md](README.md).

**Step 1 — power-on checks (no commands sent).** Plug in, rocker on:

- The **fan spins immediately** — the relay is released at boot and
  the fan runs through its NC contact. Silent fan at power-up means
  the relay wiring is wrong; stop and fix §4 before continuing.
- The **pump is silent** — D3 idles at 0.
- **No solenoid click** — both coils are de-energized at boot.
- Power off again and blow into the sleeve barb: per the design it
  should breathe freely. Record what yours does either way (see
  step 0's flag).

**Step 2 — BLE check.** Flash per §5 if you have not. With any BLE
scanner app, confirm the device advertises as **MILKER-UNO**, read
CAPS, and confirm the default build's bytes:
`01 55 EE 02 20 4E 00` (protocol v1, max duty 85, dead-man 750 ms,
max valve apply 20000 ms, no sensor). A last byte of `04` means a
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
STATUS pump=0% valve=vent fan=on faults=0x00 uptime=12s
```

Commands: `p N` pump duty · `v 0` vent · `v 1` apply · `f 0`/`f 1`
fan override · `s` status · `x` stop everything and exit bench mode.
Every interlock stays active in bench mode, and the dead-man window
widens to 30 s (any bench command refreshes it).

**Step 4 — pump.** `p 30`: the pump runs at low duty (a rough,
growly sound at low PWM duty is normal for this motor/driver pair).
Check direction at the barb: it must **suck**, not blow. If it blows,
stop, and swap the two Channel A leads (§8) — then re-check.
`p 85`: near-normal full sound, slightly softer than stock from the
L298 drop. Watch for UNO resets or BLE drops at pump start; if they
appear, that is the fallback case in firmware/README.md's bench
notes (cut the Vin-connect jumper, restore the filtered UNO feed). `p 0`, then `p 100` and send `s`:
the status must read **85%** — the clamp working.

**Step 5 — valves and the vent model.** `v 1`: both coils click,
the valve applies. Put a fingertip over the barb with the pump
running (`p 30` first): it should hold. Now the decisive test —
**powered pull-and-release**: with vacuum held, send `v 0`.

- Fingertip **releases** on `v 0` → the vent rests open; the
  design's safe-state model is correct as built.
- Fingertip **stays held** after `v 0` and releases only while the
  valve is driven with the pump off → your vent valve is
  energized-to-open. The firmware safe state must then be rewritten
  so STOP, dead-man, and disconnect actively drive the vent open
  for a few seconds instead of just cutting coil power. (Total power
  loss traps vacuum either way, as it did stock; breaking the sleeve
  seal by hand is the backstop.)

Then hold `v 1` and wait: at **20 s** the firmware must force a vent
for at least 2 s, and `s` during that window shows **faults=0x04**.

**Step 6 — fan relay direction.** `f 0` must stop the fan and
`f 1` must start it. If they behave reversed, the relay module's
trigger jumper is not on HIGH (or COM/NC are swapped) — fix §4's
wiring, not the firmware. `x` clears the override.

**Step 7 — dead-man.** Enter bench mode again, `p 30`, then send
nothing. Within **30 s** the machine must safe itself: pump stops,
valve vents. The BLE dead-man (750 ms) is EdgeLab's side of the same
contract and is exercised from the app.

A clean bring-up ends with every `s` line at **faults=0x00** at rest.

## 7. Safety model

One sentence: **the safe state is pump off, valve vented, and every
failure path lands there.** Boot, reset, radio loss, BLE disconnect,
dead-man expiry, STOP, and every fault all end in that state, and the
boot code writes every output latch to its safe level before enabling
the pin, so there is no glitch at power-up. The fan is the mirror
image: it defaults **on** (relay released, NC contact) so a dead or
booting Arduino can never leave the machine uncooled.

Firmware-enforced limits (constants at the top of the sketch; CAPS
is built from the same constants, so a host always reads the values
actually in force):

| Limit | Value | Behavior |
| ----- | ----- | -------- |
| Max pump duty | 85% | Commands above 85 are clamped, never rejected |
| Slew limit | 50 points per 100 ms | Applied duty ramps; STOP / dead-man / disconnect / faults bypass the ramp and cut instantly |
| Max continuous pump run | 180 s | Forced stop, then a 15 s lockout (STATUS fault bit 0x02) |
| Max continuous valve apply | 20 s | Forced vent for at least 2 s (fault bit 0x04 during the window) |
| Dead-man | 750 ms (BLE) / 30 s (bench) | No control write inside the window → pump 0, valve vented, auto-cycle cleared |
| BLE disconnect | immediate | Same safe state, no host action needed or possible |
| Fan cooldown | 90 s | Fan runs during activity and 90 s after, then is held off |

Hardware layers outside the firmware: the red rocker in the +12V
trunk kills everything in the box; the L298P's thermal shutdown
backs up the 2A-per-channel ceiling. With the optional vacuum sensor
fitted, one more layer exists: pump at ≥70% for over 3 s with vacuum
under 2 kPa (line open or disconnected) stops the pump, vents, and
latches fault bit 0x01 until a STOP acknowledges it.

The one assumption in this model still awaiting its bench proof is
the vent valve's rest state — §6 step 5 settles it, and until it is
run on a given unit, treat "valve vented" as "coils de-energized"
and know the difference matters exactly in the power-loss case.

## 8. Adapting to a variant unit

The conversion is not tied to this exact Amazon listing. What the
electronics and firmware actually assume is: a 12V brushed pump, one
or two 12V solenoid air valves, a 12V fan, and a 12V supply. Variants
sort out as follows.

**Single-coil machines.** Some units carry one 3-way valve on a
single coil pair instead of two coils. Land the single pair on
Channel B alone; the firmware is unchanged (VALVE still means vent /
apply / auto-cycle). Draw is roughly half (~0.4A). The §6 step 5
pull-and-release test matters even more here: a single 3-way valve's
rest state *is* the safe-state question.

**Coils driven separately in stock.** If your unit's stock
electronics drive the two coils from two outputs, you can still
parallel them on Channel B provided the combined draw stays under
the 2A ceiling. Measure each coil: power off, meter across the coil
leads, current at 12V is 12 ÷ resistance. Sum the two; the reference
unit's pair totals about 0.8A.

**A different pump.** Two numbers decide fit: voltage (the design is
12V throughout) and **stall current against the 2A channel ceiling**.
Measure stall current or trust a nameplate that states it; a pump
whose stall exceeds ~2A will thermal-cycle the shield. Your options,
in order: lower `MAX_PUMP_DUTY` in the sketch (stall current falls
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

**Limits you may legitimately tune.** All in the constants block at
the top of the sketch: `MAX_PUMP_DUTY` (85), `SLEW_PP_PER_100MS`
(50), `MAX_PUMP_RUN_MS` (180 s), `PUMP_LOCKOUT_MS` (15 s),
`MAX_VALVE_APPLY_MS` (20 s), `MIN_VALVE_VENT_MS` (2 s),
`DEADMAN_MS` (750), `FAN_COOLDOWN_MS` (90 s). Change the constant,
recompile, reflash — CAPS is generated from the same constants, so
hosts pick up the new limits on the next connect with no protocol
change. Do not raise the valve apply or pump run limits casually:
they are the thermal and tissue-safety envelope of the machine, not
performance settings.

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
| Vacuum valve | 12V solenoid air valve, 2-way, normally closed | 12V coil; sits between pump and sleeve line; opens when energized |
| Vent valve | 12V solenoid air valve, 2-way, **normally open** | 12V coil; sits between sleeve line and atmosphere; open when de-energized — this rest state is the design's safe state (§6 step 5 verifies it on your actual valve) |
| Fan | 12V fan sized to your enclosure | 12V, 2-wire; it is switched on/off, never PWM-chopped |
| Sleeve / cylinder | Your choice | See below — this is the scratch builder's real decision |
| Hose hardware | Silicone vacuum hose, brass barb fittings to suit, hose tee if you plan the vacuum sensor later | Barbs and hose IDs must match across pump, valves, manifold, and sleeve |
| Manifold | A small manifold block or an equivalent tee arrangement | Joins four things: pump line, vacuum valve, vent valve, sleeve barb. The donor unit's white block does this in one molding; from scratch, a drilled block or a tee tree does the same job uglier |
| Enclosure | Any vented enclosure that fits the UNO + shield stack, pump, and valves | Ventilation for the fan to move air through; the fan is not decorative |
| Power supply | 12V DC adapter, **3A** (wall adapter of the SPF-1203 class), with a DC inlet socket to match its plug | 12V / 3A is the whole machine's budget: pump + both coils + fan + UNO inside 36W |
| Master switch | Red rocker switch (or any panel switch), rated ≥3A at 12V DC | Goes in the +12V trunk per §4 |

Plus the identical electronics from §2: UNO R4 WiFi, official Motor
Shield Rev3, Songle SRD-05VDC relay module, wire and terminals.

### Where the scratch builder makes their own choices

- **Sleeve fit and cylinder.** The donor kit's sleeve and any
  cylinder it mounts in are a matched, personal-fit choice; nothing
  in the electronics cares. Source what fits the user, and make sure
  its hose barb matches your hose ID.
- **The manifold.** There is no off-the-shelf equivalent of the
  donor's molded block. A tee tree (pump → tee → sleeve, vacuum
  valve on one branch, vent valve venting the sleeve line on
  another) is functionally identical; keep hose runs short and every
  joint barb-clamped, because every leak is vacuum you paid current
  for.
- **Valve selection.** The two-valve arrangement (one NC vacuum
  valve, one NO vent valve, coils in parallel on Channel B) mirrors
  the donor. A single 3-way solenoid valve is the alternative
  (§8); pick it knowingly, since its rest state defines your
  safe state.

### Convergence

From the switched bus onward there is only one build: wire per §4
(pump on Channel A, coil pair(s) in parallel on Channel B, fan
through the relay's NC contact), flash per §5, and run the §6
bring-up in order — including step 5, which on a scratch build is
not a formality: you chose the vent valve, so you prove its rest
state.
