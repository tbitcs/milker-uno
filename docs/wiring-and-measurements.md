# Stroker Arduino Interface — Wiring Diagrams and Bench Measurement Sheet

> **Spec 003 correction (2026-12-11):** history below. Proven now: red suction B+/GND (D13 HIGH), yellow blow B-/GND (D13 LOW), mutually exclusive; no passive vent proven, parallel drive wrong, coils-off is hold. See specs/003-active-suction-blow/.

Board: Arduino UNO R4 WiFi (settled 2026-12-08). Architecture: the stock controllers
(the NE555 PWM board and the STC timer module) keep all power switching. The Arduino
replaces only the three knobs, at signal level, through digital potentiometers.
All edging logic lives in EdgeLab. Soft limits live in the Arduino firmware.

Diagrams marked PROVISIONAL depend on a measurement in Part 1. Nothing in Part 2
should be wired until the measurement it cites is recorded.

---

## Part 1 — Open questions: measurements for Tristen

Each measurement lists what to do, and what it decides. Power off unless stated.

### M1. NE555 board pot: value and wiring style
- Power OFF. The green pot is marked B100K. Confirm how it is used: measure
  resistance across the two outer legs (expect ~100K), then from one outer leg to
  the center leg (wiper) while turning the knob end to end (expect a sweep
  0 to ~100K). Note whether all three legs are soldered to the board or only two.
- Decides: digipot value (100K) and whether the Arduino channel wires as a
  3-terminal divider or a 2-terminal rheostat (Diagram B).

### M2. NE555 board pot node voltages (the important one)
- Power ON, unit running. DC volts, black probe on the board's input negative.
  Measure each of the three pot legs at knob minimum, middle, and maximum.
  9 readings. Note the highest voltage seen on any leg.
- Decides: the digipot part for this channel. If every leg stays at or under 5V,
  a standard 5V digipot works everywhere. If any leg goes above 5V (toward 12V),
  this channel gets the high-voltage digipot (AD5290 class). This is the one
  measurement that selects a part.

### M3. NE555 board output waveform
- Scope on the board's output terminals, pump connected, knob at min / mid / max.
  Record PWM frequency and duty at each position. A photo of the scope screen
  at mid setting is enough if numbers are tedious.
- Decides: the calibration table (EdgeLab intensity percent vs. stock duty) and
  confirms the board is duty-controlled, not frequency-controlled.

### M4. Timer module pots: values and wiper range
- Power OFF: end-to-end resistance of each front pot (left = stop time,
  right = run time). If a reading looks wrong (far from a standard value),
  it is measuring the board around the pot; note it and we will lift one leg later.
- Power ON: DC volts on each pot's wiper, knob at min and max. Expect 0 to 5V
  (the module runs its logic from a 78L05). Record the actual numbers.
- Decides: digipot values for the two timer channels (Diagram C) and confirms
  5V parts are safe there.

### M5. Timer module output behavior
- Meter (or scope) on the module's output terminal pair (top pair on the blue
  block, silk-screened output). Power ON. Record: voltage when ON (expect ~12V),
  voltage when OFF (expect ~0V), and the actual run and stop durations in seconds
  at both knobs mid-scale, and again at both knobs minimum.
- Decides: confirms the run/stop timer reading of the module, gives EdgeLab the
  stock timing ranges it will work inside, and sets the calibration endpoints
  for the two timer digipot channels.

### M6. Timer module input voltage
- Meter on the module's input pair (bottom pair on the blue block). Expect 12V.
- Decides: confirms one common 12V rail for everything (Diagram A).

### M7. Wire trace: who feeds the pump
- Power OFF, eyes only. Follow the two pump motor leads (red and blue at the
  motor end cap) back through the box. Which board's output terminals do they
  ultimately land on, the NE555 board, the timer module, or the taped board?
  Note any board they pass through on the way.
- Decides: whether the two stock controllers are in series in the pump feed
  (timer gates the PWM board, or the reverse) or feed separate loads. The
  control design is the same either way, but the soft-limit enforcement point
  depends on it.

### M8. The taped board on the pump
- Unwrap it. Photo both sides, any chip markings, and where each of its wires
  goes (green 2-pin terminal and blue 3-pin terminal).
- Decides: what it is. It is the only unidentified part left in the unit.

### M9. Manifold underside
- Photo of the underside of the white manifold block, and a yes/no: are there
  wires going into it from below?
- Decides: whether a valve channel exists. Does not block anything.

### M10. Post-rocker 12V point
- Power ON, rocker ON: find a convenient 12V point that dies when the rocker
  is switched OFF (rocker output terminal or the NE555 board input positive).
  Confirm it reads 0V with the rocker OFF.
- Decides: the Arduino power tap (Diagram A). The Arduino must die with the
  rocker, so the rocker stays a true master cut for the whole system.

---

## Part 2 — Wiring diagrams (PROVISIONAL until Part 1 is recorded)

### Diagram A — System and Arduino power

```
 12V adapter
     |
 [side connector]
     |
 [red rocker switch]  <- hardware master cut, unchanged, kills EVERYTHING below
     |
     +--------------------+---------------------+------------------+
     |                    |                     |                  |
 [NE555 PWM board]   [STC timer module]    [fan]            [UNO R4 WiFi]
  stock, unchanged    stock, unchanged     stock           VIN <- 12V post-rocker (M10)
     |                    |                                  GND <- common negative
     +---- pump feed (stock wiring, M7) ----+                  |
                                                          5V out -> digipot rails
 Common negative (12V -) is one shared ground for all boards and the Arduino.
 Tie grounds at ONE point at the 12V input negative. No other ground links.
```

UNO R4 accepts 6-24V on VIN, so it powers straight from the post-rocker 12V.
No buck converter needed. Its 5V pin powers the digipots.

### Diagram B — NE555 intensity channel (after M1, M2)

```
 NE555 board pot pads (pot removed, pads labeled as found):
     pad A (outer)  ----->  digipot terminal A
     pad W (wiper)  ----->  digipot terminal W
     pad B (outer)  ----->  digipot terminal B
 If M1 shows only two pads used (rheostat): connect digipot W and A to those
 two pads, leave digipot B unconnected.

 Digipot control:
     UNO D13 (SCK)  ----->  SCLK
     UNO D11 (MOSI) ----->  DIN / SDI
     UNO D10        ----->  CS / SYNC   (this channel's own chip select)
     UNO 5V, GND    ----->  digipot supply (5V part) 
     If M2 shows >5V on a pot leg: AD5290-class part, supply and level
     connections per its datasheet instead. Same three pot wires, same SPI.
```

### Diagram C — Timer module run/stop channels (after M4)

```
 One dual digipot (MCP4231 class, 5V, SPI) serves both front pots.
 Each pot is replaced the same way as Diagram B:
     run pot pads  A/W/B  ----->  digipot channel 0  A/W/B
     stop pot pads A/W/B  ----->  digipot channel 1  A/W/B
     UNO D13 (SCK)  ----->  SCK   (shared SPI clock)
     UNO D11 (MOSI) ----->  SDI   (shared SPI data)
     UNO D9         ----->  CS    (this chip's own chip select)
     UNO 5V, GND    ----->  supply
 The original pots stay in the lid, disconnected, or are removed and kept.
 Re-landing them restores stock control.
```

### Diagram D — SPI bus summary

```
 UNO D13 SCK  ----+------------+----------------+
 UNO D11 MOSI ----+-----+------+----------------+
                  |     |      |
              NE555   Timer   (spare CS D8: future channel,
              digipot digipot  e.g. manifold valve if M9 = yes)
              CS=D10  CS=D9
 All digipot grounds and the Arduino ground meet the common negative (Diagram A).
```

### Diagram E — Vacuum sensor (control addition, after the above works)

```
 Silicone hose, pump head -> manifold:
     cut in a tee fitting; sensor port on the tee leg.
 Sensor (I2C, XGZP6847 class):
     UNO A4 (SDA) -----> SDA
     UNO A5 (SCL) -----> SCL
     UNO 3.3V/GND -----> supply (per sensor part chosen)
 Nothing pneumatic changes: pump, manifold, and outlet path are stock.
```

### Firmware soft limits (context for the wiring, enforced in the Arduino)

- Intensity ceiling: digipot writes clamped in firmware (start 80%).
- Max continuous run and minimum off-time, enforced through the timer channels.
- Slew limit on intensity changes.
- Dead-man: no command for 750 ms -> intensity to zero, timer parked in stop.
- Boot state: all channels zero/stop until EdgeLab arms and commands.
- If the sensor (Diagram E) is fitted: commanded intensity high with vacuum
  near zero for a set interval = line open -> cut to zero and flag EdgeLab.


---

## Update 2026-12-08 11:23 — second photo set: M8 and M9 CLOSED, plan upgraded

### Confirmed from the new photos

- **M9 CLOSED: there is a solenoid valve.** The white block is a valve body and
  underneath it is a black solenoid coil in a metal frame, coil leads (red and
  yellow) exiting toward the driver module. The valve is the pulse mechanism:
  the pump makes vacuum continuously and the valve switches the outlet line,
  almost certainly alternating vacuum and vent (3-way function). Pulsing was
  never done by cycling the pump.
- **M8 CLOSED: the taped board is a generic PWM MOSFET trigger module.**
  Silkscreen reads GND and PWM on the input side, LOAD and + on the output
  side. It is the solenoid coil's power switch. A signal cable from the timer
  module lands on its PWM input; the coil leads land on its output terminals.
- **Control chains, as built:**
  - Suction strength: NE555 board (own MOSFET) -> pump motor. Knob = intensity.
  - Pulse pattern: STC timer module -> signal cable -> PWM MOSFET module ->
    solenoid valve. Knobs = run time / stop time of the valve pattern.
  - The two chains are independent. The pump does not cycle.

### What this changes in the Arduino plan

- The valve channel no longer needs the timer module's pots replaced. The
  Arduino can feed the MOSFET module's PWM input directly with a digital
  output, generating the valve pattern itself. That removes the earlier
  limitation that EdgeLab patterns were confined to the timer module's
  run/stop ranges. EdgeLab gets full pattern freedom on the valve, which is
  the fast, precise channel; the pump stays the slow level channel through
  the NE555 digipot.
- The timer module stays mounted as the fallback: its signal cable re-lands
  between the timer output and the Arduino output, never both at once.
  Fallback = move one cable, stock unit restored.
- EdgeLab channel model is now two real channels:
  intensity (pump, 0-100 via digipot) and valve (pattern waveform, Arduino
  digital out). Soft limits apply per channel: intensity ceiling and slew
  on the pump; minimum vent time per cycle and maximum continuous vacuum-hold
  on the valve, so the line cannot be held under vacuum indefinitely.

### Revised open measurements (supersedes Part 1 where it conflicts)

- M2 (NE555 pot node voltages) — still open, still selects the digipot part.
- M11 (NEW, replaces M5 as the key timer question): scope the signal on the
  MOSFET module's PWM input while the unit runs and the timer knobs turn.
  Record amplitude (5V or 12V logic), and how the pattern changes with each
  knob (which knob sets on-time, which sets off-time, and the ranges).
  Decides: whether an Arduino pin drives the module directly (5V) or needs
  a transistor level shift (12V), and gives the stock pattern ranges for
  calibration and fallback equivalence.
- M7 reduced to one continuity check: confirm the MOSFET module's LOAD
  terminals land on the solenoid coil leads, and that the NE555 board's
  outputs land on the pump motor. Two beeps, closes the wire trace.
- M12 (NEW, small): there are two metal panel connectors (a threaded round
  connector on one wall, a round socket on the NE555 knob face). Identify
  each: which one the adapter plugs into, and what the other is for
  (voltage present on it when powered?). One is power in; the other is
  unaccounted for.
- M1, M3, M4, M6, M10 — unchanged, still open, none block the valve work.
  M4 is now only needed if the timer pots are ever replaced for fallback
  automation; it drops in priority.


---

## Update 2026-12-08 11:54 — owner identifications, no-scope measurement plan

### Identified by the owner

- **M12 CLOSED.** The round socket is the DC power inlet. Adapter: SPF-1203,
  AC 100-240V in, **DC 12V at 3A out (36W)** for the whole unit. That is the
  system power budget: pump + valve + fan + Arduino all live inside 36W.
- **The threaded side-panel connector is a power switch that feeds the pot**
  (the NE555 board). So the pump chain has its own hardware power switch in
  series with its controller, separate from everything else. Consequences:
  - That switch stays. It is a physical pump kill the Arduino cannot override:
    switch off, the NE555 board has no power, the pump cannot run. Good
    property, kept by design.
  - The Arduino power tap (M10) must NOT come from after that switch, or the
    Arduino would die every time the pump switch is off. Arduino VIN taps the
    12V rail after the DC inlet / main rocker, before the pot-feed switch.
- One identification still open: what the red rocker gates (whole unit, or the
  timer/valve chain). Test, power on: flip the rocker off and note what dies,
  the timer display, the fan, the pump. One observation closes it.

### No scope available — M11 revised to meter-only methods

- **PWM signal amplitude:** set the timer knobs for the longest run state
  (signal held on), meter DC volts directly on the MOSFET module's PWM input
  pin against its GND pin. That reading IS the amplitude: ~5V means an Arduino
  pin drives it directly, ~12V means one transistor level shift.
- **PWM pattern:** if the meter has Hz / %duty ranges, read frequency and duty
  at a few knob settings. If it does not, meter DC average at several settings
  still gives amplitude x duty, enough for calibration endpoints.
- **Fallback, at build time:** the UNO itself is the instrument. A measuring
  sketch (interrupt on the PWM pin, log period and on-time over serial) reads
  the stock pattern exactly, no scope needed. Amplitude must be known first
  (item above) before connecting the pin.

### Component identification (owner can remove parts without cutting wires)

- **MOSFET module, tape fully off, photo of the top:** the MOSFET part number
  (DPAK can) and whether there is an optocoupler (PC817-class 4-pin chip).
  An opto on the input means the PWM input is isolated and wide-voltage, the
  easiest possible Arduino drive. The MOSFET number rates the module.
- **NE555 board:** MOSFET part number off the DPAK can (the NE555 itself is
  already identified). Rates the stock pump stage for the record.
- **Timer pots:** with the panel module out, the pot cans carry printed codes
  (e.g. B104 = 100K, B503 = 50K). Read both. Closes M4 exactly, no in-circuit
  resistance ambiguity. Only needed for fallback automation; low priority.
- **NE555 pot, once removed:** end-to-end resistance out of circuit closes M1
  exactly (expect ~100K), and M2 (node voltages) can be taken on the pads
  afterward only if still wanted; the pot code plus the board schematic class
  may make M2 unnecessary if the digipot chosen is the high-voltage part by
  default. Decision: spec the AD5290-class high-voltage digipot for the
  NE555 channel regardless, and M2 drops from critical to optional.
- **Solenoid coil resistance:** power off, meter across the coil leads.
  Current draw is 12V / R. Rates the valve load on the MOSFET module and
  sets the valve channel's expectations. Any printed label on the coil, note it.


---

## Update 2026-12-08 12:03 — third photo set: module identities, one correction

### Identified, by silkscreen and part markings

- **The pump-side PWM board is a ZX-017 "Mini PWM Controller"** (back silkscreen
  in hand, terminals labeled Power+, Output+, Output-, Power-). NE555-based
  commercial module, board-mounted panel pot. This is a known module class:
  wide input range, pot sets duty.
- **The timer module is a YF-15 cycle timer** (front panel in hand):
  upper display + knob = start/run time, lower display + knob = stop time,
  both shown numerically on the 3-digit displays. Calibration consequence:
  stock pattern ranges are read off the displays at knob positions. No timing
  measurement is needed for fallback equivalence.
- **Timer MCU confirmed: STC 8H1K28, 36I-LQFP32.**
- **Timer output MOSFET: CMD100N68K** (DPAK, by the output terminals).
- **Timer rails: 78L12 and 78L05** regulators by the input, SS14 diode as
  input protection, 10uF/50V input cap, 470uF/10V on the low rail. Edge
  solder jumpers marked 5V / 9V remain unexplained; not needed for the plan.
- **The black signal cable is factory-soldered** (hot-glued) to a 3-pin
  SOT-223 device in the timer's output section, next to the main MOSFET.
  That bodge is the factory signal takeoff to the PWM trigger module.
  The Arduino lands at the trigger module's PWM pin instead; nobody touches
  that solder joint.

### Correction to the earlier record

There are **two** PWM controller boards in the unit, not one:
1. the ZX-017 (black, panel pot, labeled terminals), and
2. the separate NE555 board (SOIC NE555, SS34, DPAK MOSFET, blue 4-pin
   terminal block, green B100K pot) photographed close-up in this set.

Earlier notes treated the NE555 board as the pump controller. That is now
unproven. One of the two drives the pump motor; the other's load is not yet
traced. This is the last open trace question, and it matters because the
digipot goes on whichever board drives the pump.

### The one remaining trace (owner has the unit apart now)

Two continuity checks, power off:
- ZX-017 Output+ / Output- pair: follow or beep to the load. Pump motor?
- NE555 board output pair (blue terminal block): follow or beep to the load.
  Pump motor, fan, or something else?
Plus one look: is the green component on the NE555 board a pot with a shaft
(it carried a panel knob), and does that board's output pair land on the
same load as the ZX-017 or a different one?


---

## Update 2026-12-08 12:11 — pump controller settled

- **Owner trace, confirmed: the ZX-017's Output+ / Output- pair lands on the
  pump motor.** The ZX-017 is the pump controller, its panel pot is the
  intensity knob, and the digipot goes on the ZX-017's pot. Diagram B now
  applies to the ZX-017, not to the green-pot board.
- Naming fix: the ZX-017 is itself NE555-based, so "the NE555 board" is
  ambiguous. From here: **ZX-017** = pump controller. **Green-pot board** =
  the other PWM board (SOIC NE555, SS34, DPAK MOSFET, blue 4-pin terminal
  block, big green B100K pot; in the case it sits low near the DC inlet and
  rocker; it is the board in the owner's close-up photo with the blue block
  at the bottom of the frame).
- Still open, one trace: where the green-pot board's output pair lands.
  Candidates by elimination: the fan, the trigger module's + feed, the timer
  module's input, or the taped 12V splice. Its knob is a user control, so it
  drives something the user feels; nothing else in the unit is unaccounted
  for except the fan and the valve chain's power feed.


---

## Update 2026-12-08 12:13 — owner correction: ONE pump board, reverse engineering complete

- **Owner correction: the ZX-017 and the "NE555 board" are the same board.**
  The ZX-017 silkscreen photo is its back side; the NE555 / SS34 / MOSFET /
  blue terminal block / green B100K pot photo is its component side. The
  "two PWM boards" entry in the 12:03 update is WRONG and is superseded by
  this one. The blue terminal block is the ZX-017's Power+ / Output+ /
  Output- / Power- terminals, and the green B100K pot is the ZX-017's pot.
- **Final board count is three:** ZX-017 (pump), YF-15 timer (pattern),
  PWM trigger module (valve coil switch). Plus pump, solenoid valve, fan.
- **Every load is now traced.** No open traces remain:
  - ZX-017 Output pair -> pump motor (owner trace, 12:11).
  - YF-15 -> signal cable -> trigger module PWM input; trigger module output
    -> solenoid coil; valve switches the outlet line.
  - Side-panel switch -> feeds the ZX-017 (pump chain power).
  - DC inlet (round socket) <- SPF-1203 adapter, 12V 3A.
- **The digipot goes on the ZX-017's green B100K pot**, as originally planned
  in Diagram B. M1 (pot legs / sweep, board is out) is a 2-minute check at
  swap time, not a blocker.
- **Design simplification:** the Arduino drives the trigger module's PWM
  input through one small level-shift transistor (2N7000 class) by default.
  That makes the design correct whether the stock signal is 5V or 12V, and
  the M11 amplitude reading drops from critical to a calibration-time check.
- **Only remaining unknowns, both minor:** (1) what the red rocker gates
  (decides only whether the Arduino VIN tap sits before or after it; the tap
  is on the inlet side of the pot-feed switch either way), and (2) the
  trigger module's PWM amplitude, now non-blocking per the level shifter.
  Optional: solenoid coil resistance.


---

## Update 2026-12-08 12:18 — rocker identified; power rewiring per owner

### As built (owner, 12:18)

- The red rocker sits in the ZX-017's negative leg: it gates ZX-017 Power-
  to the DC plug's GND. Rocker off = pump chain has no ground return.
- The fan is wired straight across the DC plug, on the plug side of every
  switch. **The fan runs whenever the adapter is plugged in, rocker on or
  off.** That is the noise the owner objects to: a live-sounding box while
  switched off.

### Owner's requirement

- Plugged in + rocker OFF = the box is dead and silent. No fan.
- Rocker ON = Arduino powered, fan running with power (his lean), unit ready.
- Arduino-gated fan (on only when needed) is acceptable to him as an
  alternative, but the simple switched-fan arrangement is the baseline.

### Rewiring (supersedes Diagram A's power section; 3 wire moves, no new parts)

The rocker becomes a true master switch in the +12V trunk instead of a
ground-leg switch for one board:

```
 DC plug +12V
     |
 [red rocker = MASTER]          <- moved: out of the ZX-017 ground leg,
     |                             into the +12V trunk
     +======== +12V switched bus ===========================+
     |              |              |             |          |
 [side-panel    [ZX-017        [YF-15 timer  [trigger    [UNO R4
  switch]        Power+]        input +]      module +]   VIN]
     |              |
     +--> ZX-017 feed (pump-chain hardware kill, unchanged role)
     
 [fan +] also lands on the switched bus (moved off the DC plug).
 ALL negatives (ZX-017 Power-, fan -, timer -, trigger -, Arduino GND)
 go straight to DC plug GND, unswitched.
```

Moves:
1. Rocker out of the ZX-017 Power- leg; ZX-017 Power- ties straight to
   DC plug GND.
2. Rocker into the +12V trunk between the DC plug and the distribution
   splice, so the splice becomes the switched bus.
3. Fan + moves from the DC plug to the switched bus. (If the timer's + feed
   currently comes straight off the plug rather than the splice, it moves
   to the bus too, so the display also dies with the rocker.)

Result: rocker OFF = nothing in the box has power, fan silent, display
dark, Arduino dead. Rocker ON = everything live, fan runs, Arduino boots
into its zero state. The side-panel switch keeps its job as a pump-only
hardware kill downstream of the master.

Notes:
- Positive-trunk switching also removes a bench trap: with ground-leg
  switching, a USB cable plugged into the Arduino for programming can
  back-feed the ground path. With the trunk arrangement, Arduino GND is
  solid and programming with the rocker off cannot power the loads.
- Optional later add, one small MOSFET on the fan's negative leg under an
  Arduino pin: fan then runs only while the pump is active plus a cooldown
  tail, and standby with the rocker on is silent too. Not in the baseline;
  the switched-bus fan satisfies the stated complaint by itself.
- This supersedes the earlier M10 tap instruction. There is no separate
  Arduino tap anymore: VIN lands on the switched bus like everything else.


---

## Update 2026-12-08 12:21 — RECOMPUTE with passives allowed (owner: capacitors and things can be added)

Architecture unchanged: stock modules keep all power switching, Arduino replaces
knobs and inputs, soft limits in firmware, EdgeLab holds session logic.
What passives change is part selection and four circuit details.

### 1. Digipot part changes: MCP41HV51-104 (better than the AD5290 default)

- High-voltage digipot family: pot terminals rated to 36V, digital side runs
  on its own 1.8-5.5V logic supply. The two domains are separate by design.
- Wiring: logic side (VDD, CS, SCK, SDI) from the Arduino at 5V; pot side
  (VL/VH rails) tied to the ZX-017's own rails, A/W/B onto the B100K pads.
- 256 taps, 100K, SPI. This removes the last dependence on M2 (pot node
  voltages): whatever the ZX-017's pot node does inside 0-36V, this part is
  inside its ratings. M2 is closed by part selection.
- Add 100nF ceramic across the digipot's pot-side rails at the board, and
  the firmware slew limit already smooths tap steps, so no other filtering
  on the wiper.

### 2. Arduino power gets its own filtered branch (new)

A brushed pump motor on a shared 12V rail is electrically noisy, and the
ZX-017 chops it. The Arduino no longer feeds straight off the bus:

```
 switched bus +12V --->| 1N5819 |---+---> UNO VIN
                                    |
                                 470uF electrolytic
                                 + 100nF ceramic
                                    |
                                   GND
```

The diode isolates the Arduino's local reservoir from motor dips; the caps
hold VIN up through them. This is the difference between a BLE link that
drops when the pump surges and one that does not. The digipot logic and the
sensor run off the Arduino's regulated 5V/3.3V, downstream of this filter.

### 3. Motor suppression cap (new, optional but recommended)

100nF ceramic soldered directly across the pump motor's two spade terminals.
Standard brushed-motor practice, kills the worst of the hash at its source,
helps everything above work less hard. Two solder joints at the motor, no
wiring change. (This is an addition to the plant, flagged as such; owner's
call, the build works without it, just noisier.)

### 4. Valve signal drive, finalized with its resistors

```
 UNO D7 --- 100R ---+--- gate 2N7000; source to GND;
                    |    drain --- trigger module PWM pin
                  10K pull-down to GND (valve OFF while Arduino boots
                    or is absent; a floating pin can never fire the valve)
 Drain pull-up: to the trigger module's own signal rail at its PWM pin
 (the module's existing pull-up serves if present; otherwise 10K to the
 module's + feed). Amplitude question is now fully moot: the transistor
 switches whatever rail the module uses, 5V or 12V.
```

### 5. Fan: Arduino-gated, default-ON by hardware (recomputed per owner's opening)

With a MOSFET and two resistors available, the fan gets the arrangement
that satisfies both of his positions at once:

```
 switched bus +12V --- fan + ;  fan - --- drain AO3400/IRLML-class NMOS
 source --- GND. Gate: 10K pull-UP to the bus (fan ON whenever the gate
 is not actively driven), Arduino pin through 100R pulls gate down to
 turn the fan OFF.
```

- Rocker on, Arduino absent, dead, or in stock-fallback mode: gate pulled
  up, fan runs. Cooling can never be lost to an Arduino failure.
- Arduino alive: it holds the fan off during idle (silent standby with the
  rocker on), and releases it (fan on) whenever the pump or valve is
  active, plus a 90 second cooldown tail after activity stops.
- Fan is switched on/off only, never PWM-chopped (a 2-wire fan chops badly).

### 6. Valve signal source selector (new, replaces re-landing a cable)

A 3-pin header with a jumper cap where the trigger module's PWM input is
fed: position A = Arduino (through the 2N7000), position B = YF-15 timer
signal cable. Stock fallback is moving a jumper, not a wire. The two
sources are never connected at once by construction.

### 7. One protection add, owner's call

No fuse exists anywhere in this unit. A 3A fuse (inline holder or polyfuse)
in the +12V trunk ahead of the rocker matches the adapter's 36W ceiling.
Recommended, not required by anything in the control design.

### Final parts list (supersedes all earlier provisional lists)

Already owned: UNO R4 WiFi, YF-15, ZX-017, trigger module, all plant.
New parts:
- 1x MCP41HV51-104 digital potentiometer (100K, 256 taps, SPI, HV)
- 1x 2N7000 (valve level shift) + 100R + 10K resistors
- 1x AO3400 or IRLML2502-class logic NMOS (fan) + 100R + 10K resistors
- 1x 1N5819 diode + 470uF/25V electrolytic + 100nF ceramics x3
  (Arduino feed filter, digipot rail, motor terminals)
- 1x 3-pin header + jumper (valve source select)
- Optional: vacuum sensor (I2C XGZP6847 class) + hose tee;
  3A inline fuse; the sensor closes the running-open detection, the fuse
  is standalone protection.
Nothing else. Total new-parts cost is a few dollars besides the digipot
and the optional sensor.


---

## Update 2026-12-08 12:25 — owner ruling: pump knob is not controlled. Design shrinks.

- **Owner: the ZX-017 knob is overall pump power, he always keeps it maxed,
  and he sees no need to control it.** The pump channel drops out of the
  Arduino design entirely.
- **Removed from the design:** the MCP41HV51 digipot, the whole DAC-vs-digipot
  question (moot), the SPI bus, Diagram B, and measurements M1/M2 in all
  forms. The ZX-017 and its pot stay exactly as they are, pot maxed.
- **What the Arduino now controls, complete list:**
  1. The valve, through the trigger module (2N7000 drive, pull-down, source
     select jumper vs the YF-15). This is the session channel: everything
     felt at the sleeve is valve timing. Effective intensity in EdgeLab is
     expressed as valve waveform (vacuum-apply vs vent time), calibrated
     once; with the optional vacuum sensor fitted it becomes closed-loop
     on measured vacuum, which is better control than the pump pot ever
     gave, since the pot only ever set motor duty, not delivered vacuum.
  2. The fan gate (default-ON hardware, Arduino holds off at idle,
     90s cooldown tail).
  3. Telemetry if the sensor is fitted.
- **Soft limits, restated for a one-channel design:**
  - Safe state is VENT. Dead-man (750ms without commands), boot, reset,
    and radio loss all park the valve vented: no suction can be applied
    no matter what the pump is doing.
  - Maximum continuous vacuum-hold and minimum vent per cycle, in firmware.
  - The pump itself is bounded by its hardware switches (side-panel switch
    and the master rocker), as stock. The Arduino has no element in the
    pump path and cannot stop the pump; with the valve vented a running
    pump applies nothing. Recorded as an accepted property of this design,
    per the owner's ruling, not an oversight.
- **Remote pump on/off is NOT in the design** (it would take one MOSFET or
  relay in the ZX-017's switch feed). Noted as a one-part add if the owner
  ever wants EdgeLab to start/stop the pump itself.
- **Final parts list, reduced:** UNO R4 WiFi (owned); 2N7000 + 100R + 10K
  (valve drive); AO3400-class NMOS + 100R + 10K (fan gate); 1N5819 + 470uF
  + 100nF (Arduino feed filter); 3-pin header + jumper (valve source
  select); optional 100nF motor cap, optional 3A trunk fuse, optional I2C
  vacuum sensor + tee. No digipot, no SPI parts.


---

## Update 2026-12-08 12:28 — pump control is BACK IN (owner reversal); ZX-017 circuit reconstructed from the photos; better integration found

Owner reversed the 12:25 ruling: control the pump after all, and reverse
engineer the ZX-017 circuit to find a better integration point instead of
measuring our way in. The reconstruction below is from the owner's photos
(component side close-up + back side), values read off the parts themselves.
No measurements were needed or used.

### ZX-017 circuit, as reconstructed

Parts inventory, all photo-verified:
- NE555, SOIC-8 (marked NE55).
- DPAK N-channel MOSFET, low-side (marking only partly legible, "42..." /
  "CG"; its rating is irrelevant, it stays).
- SS34 Schottky, SMA, across the output (freewheel for the motor).
- Green B100K pot, 3 terminals (3 solder pins on the back side).
- Glass signal diode (1N4148 class), steering diode in the timing network.
- SMD resistor marked 3010 = 301 ohm (1% code), in the timing path.
- 8-pin resistor network marked 472 = 4.7K elements (gate resistor /
  pull-downs / 555 support).
- Small ceramic caps: timing cap on pins 2/6, decoupling on pin 5
  (value not legible in photos; it does not matter, see below).

Topology (the standard circuit for this module class, and every visible
part is consistent with it):

```
 Power+ (+12V) ----+---------------------------------- Output+ (pass-through)
                    |
                    +--- 555 VCC (pin 8), RESET (pin 4, tied to VCC)
                    |
                    +--- timing network: 301R + steering diode + B100K pot
                    |    charge/discharge the timing cap on pins 2/6.
                    |    Pot position sets duty at near-constant frequency.
                    |    Pin 5 (control voltage) is capped to GND: NOT
                    |    pot-driven. (This settles the DAC question from the
                    |    circuit itself: there is no voltage-domain control
                    |    input on this board. The pot is resistance-domain.)
                    |
                    +--- 555 OUT (pin 3) --- gate R (4.7K network) ---+
                                                                    |
 Power- (GND) ------+--- 555 GND (pin 1)                            |
                    |                                               v
                    +--- MOSFET source          MOSFET gate/drain: drain
                    |                             to Output-, motor to
                    +--- SS34 anode               Output+/Output-,
                                                  SS34 across output
```

What the reconstruction proves, without a single measurement:
1. The pot is in the timing network (resistance domain). DAC into pin 5
   would not even work as a hack on this board: pin 5 is decoupled, and in
   a diode-steered astable the control voltage scales frequency, not duty.
2. The 555 is only an oscillator here. The actual pump controller, the
   part that touches power, is the MOSFET + SS34 output stage.
3. Pin 4 (RESET) is the board's own off switch for the oscillator: hold it
   low and pin 3 parks low and silent.

### The better integration: take over the gate, keep their power stage

Instead of imitating the pot, the Arduino replaces the oscillator and
drives the stock output stage directly:

```
 ARDUINO MODE (jumper selected):
 - One fine wire on the NE555's pin 4 leg (or its back-side via) holds
   RESET to GND. The 555 is silenced, its output parked low. The pot is
   not touched and does nothing in this mode.
 - UNO PWM pin -> 100R -> gate of a 2N7000; 10K pull-down (driver can
   never float). The 2N7000 pulls the MOSFET gate node DOWN; a 1K pull-up
   from the gate node to the board's own +12V rail pulls it UP. Gate
   swings the full 0-12V, exactly the drive the 555 gave it, so the stock
   MOSFET runs at its designed gate voltage (a direct 5V Arduino feed
   would half-open it and cook it; this stage exists to prevent that).
 - The silenced 555's pin 3 still hangs on the gate node through its
   4.7K gate resistor and sinks ~2.5mA when the gate is high. Harmless.
 - Firmware duty is inverted (driver inverts), a one-line detail.

 STOCK MODE (jumper selected): pin 4 wire disconnected, driver
 disconnected. The board is factory stock, knob and all. Same 3-pin
 source-select pattern as the valve channel: one jumper header per
 channel, sources never connected at once.
```

What this buys over the digipot design:
- Full pump control: duty 0-100% at an Arduino-chosen frequency, and
  duty 0 is a real STOP. The Arduino can now stop the pump, which closes
  the gap the 12:25 design had to accept. Dead-man now means pump
  stopped AND valve vented.
- No SPI, no digipot, no node-voltage questions, no pot removal. Two
  solder touches on the ZX-017 (pin 4 wire, gate node wire), both
  reversible, neither in the power path.
- The soft limits from the original brief now bind the pump directly:
  duty ceiling, slew limit, max continuous run, min off-time, all in
  firmware, all below EdgeLab.
- Frequency is ours to choose at build time (start at a motor-friendly
  few kHz; the stock frequency can be read later with the Arduino itself
  watching pin 3 in stock mode if a match is ever wanted).

Parts delta vs the 12:25 list: ADD one 2N7000 + 1K pull-up (pump driver;
the valve 2N7000 stays as designed), one more 3-pin header + jumper
(pump source select). Nothing else changes: fan gate, filtered Arduino
feed, valve channel, power rewiring all stand as recorded.
