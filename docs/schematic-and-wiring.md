# Stroker Arduino Interface — Schematic and Wiring Diagram

> **Spec 003 correction (2026-12-11):** history below. Proven now: red suction B+/GND (D13 HIGH), yellow blow B-/GND (D13 LOW), mutually exclusive; no passive vent proven, parallel drive wrong, coils-off is hold. See specs/003-active-suction-blow/.

> **Reading note (added when this repo was assembled).** This document
> is the **gate-drive era** design: the ZX-017 gate takeover, the
> SW-MODE 4PDT stock/Arduino switch, and the discrete 2N7000 driver
> stages. That design was **superseded the same day (2026-12-08)** by
> the consolidated build that is actually in the machine: an Arduino
> UNO R4 WiFi + official Arduino Motor Shield, no discrete driver
> stages, no mode switch, no stock fallback. For the current design
> read `../BUILD-GUIDE.md` and `../firmware/README.md`.
>
> What in here is still accurate: the stock-hardware record — the
> top-level box layout (§1), the identities of the stock modules
> (ZX-017, YF-15, trigger module), and the stock wiring marked
> [STOCK]. Everything else (§2–§8: the gate takeover, driver stages,
> filtered UNO feed, fan MOSFET, and the wire list) is **design
> history**, kept because it records how the conversion was reasoned
> out and because the fallback filtered UNO feed described in the
> current docs comes from this era. Do not build from §2–§8.

Complete design, 2026-12-08. Supersedes the provisional diagrams in
wiring-and-measurements.md. One multi-pole switch (SW-MODE, 4PDT) flips the
whole machine between STOCK and ARDUINO. Every wire is numbered in the wire
list at the end; wire tags in the diagrams match it.

Legend: [STOCK] = wire exists as built, do not move. [NEW] = new wire.
[MOD] = stock wire moved. All voltages 12V DC unless marked.

---

## 1. Top-level view (plan view of the box, lid at top)

```
 LID (opens upward)
 +------------------------------------------------------------------+
 |   [YF-15 TIMER PANEL]        displays + 2 knobs face outward     |
 |    input +/- (bottom pr)     output +/- (top pr)                 |
 +------------------------------------------------------------------+
 MAIN BOX
 +------------------------------------------------------------------+
 |                                                                  |
 |  DC INLET        [ZX-017]            [PUMP]         [FAN]        |
 |  (round socket)   Mini PWM            HQ-12V         12V         |
 |       |           Controller          motor +        brushless   |
 |  SPF-1203         Power/Output        orange         (was wired  |
 |  12V 3A           terminals           pump head      across the  |
 |                                        |  |          plug; MOVED)|
 |                                        |  silicone               |
 |                                        |  hoses                  |
 |  [RED ROCKER]                          v                         |
 |  = SW-MASTER                    [VALVE BLOCK]---- brass barb ----|--> OUT
 |  (in +12V trunk)                 white manifold   to sleeve      |
 |                                  [SOLENOID COIL] under block     |
 |                                                                  |
 |  [TRIGGER MODULE]      [UNO R4 WiFi]      [SW-MODE 4PDT]         |
 |  PWM MOSFET board      (outside box or    STOCK / ARDUINO        |
 |  GND/PWM in,           lid-mounted)                              |
 |  LOAD/+ out                                                      |
 |                                                                  |
 |  small parts at the UNO: 2x 2N7000 driver stages, fan NMOS,      |
 |  1N5819 + 470uF + 100nF feed filter, pull-ups / pull-downs       |
 +------------------------------------------------------------------+
```

## 2. System schematic (electrical, top level)

```
 SPF-1203 adapter 12V/3A
        |
   [DC INLET]  +12RAW --------+------------------------------------+
        |                      |                                    |
   GND-RAW --------------------+----------------+                   |
                               |                |                   |
                    (opt) 3A fuse in +12RAW     |                   |
                               |                |                   |
                        [SW-MASTER = red rocker, MOVED to + trunk]  |
                               |                                    |
                        +12V SWITCHED BUS ======+=====+=====+=====+===+=====+
                               |                |     |     |     |   |     |
                          W3   |           W5   |  W7 |  W9 | W11|   |W13   | W15
                               |                |     |     |     |   |     |
                    [side-panel switch]   [YF-15] [TRIG] [FAN+] [SW-MODE] [1N5819]
                     (pump kill, STOCK)    input+  mod +   |    pole 3     |
                               |                |     |     |   throws      v
                               |                |     |     |     |     filtered
                               |                |     |     |     |     +12VA
                               |                |     |     |     |     (470uF
                               |                |     |     |     |      +100nF
                               |                |     |     |     |      to GND)
                               |                |     |     |     |        |
                               |                |     |     |     |     UNO VIN
                               v                v     v     v     v
                          ZX-017 feed      (see sections 3-6 for each branch)

 GND BUS (all negatives, unswitched, back to DC INLET GND):
   ZX-017 Power- | YF-15 input - | TRIG GND | fan MOSFET source |
   UNO GND | driver sources | sensor GND | valve/pump returns
```

## 3. Pump channel (ZX-017 gate takeover)

```
                        ZX-017 (stock board, pot untouched)
   feed (from side-panel switch / SW-MODE pole 3, see wire list)
        +----------------> Power+
        |                  Power- ----------------------> GND BUS
        |                  Output+ ---------------------> pump motor + (red)   [STOCK]
        |                  Output- ---------------------> pump motor - (blue)  [STOCK]
        |                  (opt) 100nF ceramic directly across motor spades    [NEW]
        |
        |   two signal touches on the board, both reversible:
        |   (a) NE555 pin 4 (RESET) leg --- W20 ---> SW-MODE pole 1 common
        |   (b) MOSFET gate pad     --- W22 ---> SW-MODE pole 2 common
        |
 SW-MODE pole 1:  ARDUINO throw ---> GND BUS        (holds 555 in reset)
                  STOCK throw   ---> (no connection; pin 4 returns to its
                                      on-board tie to VCC, oscillator live)
 SW-MODE pole 2:  ARDUINO throw ---> node DRV-P (pump driver output)
                  STOCK throw   ---> (no connection)

 Pump driver stage (at the UNO):
   UNO D9 (PWM) ---100R---+--- gate 2N7000 #1 ; 10K gate-to-GND pull-down
                          source ---> GND BUS
                          drain ----> node DRV-P
   1K pull-up: DRV-P ---> ZX-017 Power+ rail (board's own +12V)
   (driver inverts: firmware duty = 100 - commanded duty)
   Gate node therefore swings 0 to +12V, the drive the board was built for.
```

## 4. Valve channel (YF-15 / Arduino source select)

```
 YF-15 TIMER (stock)
   input + <--- bus (W5) ; input - <--- GND BUS (W6)              [as built]
   output pair: AS-BUILT FEED, DO NOT MOVE (see note in wire list, W28)
   signal cable (black, factory-soldered at the timer) --- W24 ---> SW-MODE pole 4 STOCK throw

 UNO D7 ---100R---+--- gate 2N7000 #2 ; 10K pull-down ; source ---> GND BUS
                  drain ---> node DRV-V
   10K pull-up: DRV-V ---> trigger module + rail
 SW-MODE pole 4:  common --------> trigger module PWM pin (W26)
                  ARDUINO throw --> DRV-V
                  STOCK throw   --> YF-15 signal cable (W24)

 TRIGGER MODULE (stock)
   + terminal  <--- bus (W9)
   GND pin     <--- GND BUS (W10)
   PWM pin     <--- SW-MODE pole 4 common (W26)
   LOAD / out  ----------------> solenoid coil lead 1   [STOCK]
   return      ----------------> solenoid coil lead 2   [STOCK]
 SOLENOID COIL under the valve block; valve switches outlet vacuum/vent.
```

## 5. Fan channel (default ON, Arduino can hold off)

```
 bus --- W11 ---> fan +
 fan -  --- W12 ---> drain, AO3400-class NMOS (Q3)
 Q3 source -------> GND BUS
 Q3 gate: 10K pull-UP to bus (fan ON whenever not actively driven)
          UNO D8 ---100R---> Q3 gate (UNO pulls LOW = fan OFF at idle;
          releases = fan ON during activity + 90s cooldown tail)
```

## 6. Arduino power and sensor

```
 bus --- W15 ---> 1N5819 anode ; cathode = node +12VA
 +12VA: 470uF electrolytic + 100nF ceramic to GND BUS
 +12VA --- W16 ---> UNO VIN
 UNO GND --- W17 ---> GND BUS
 UNO 5V / 3.3V rails power only: digipot-free design, no external loads
   except the optional sensor.

 OPTIONAL vacuum sensor (I2C, XGZP6847 class), tee in the pump-to-valve hose:
   UNO 3.3V ---> sensor VCC ; UNO GND ---> sensor GND
   UNO A4 (SDA) ---> sensor SDA ; UNO A5 (SCL) ---> sensor SCL
```

## 7. SW-MODE (4PDT toggle, one switch, whole machine)

```
 Pole 1: ZX-017 pin 4 (RESET)   ARDUINO: to GND      STOCK: open
 Pole 2: ZX-017 MOSFET gate     ARDUINO: to DRV-P    STOCK: open
 Pole 3: timed-feed bypass (see W27/W28 note):
         common = load-side feed of the board the YF-15 output pair feeds
         ARDUINO: to bus (clean, untimed power)      STOCK: to YF-15 output wire
 Pole 4: trigger module PWM in  ARDUINO: to DRV-V    STOCK: to YF-15 signal cable
 STOCK position = the machine exactly as factory-built, knobs and timer live.
 ARDUINO position = 555 silenced, gate driven by UNO, valve driven by UNO,
                    timer bypassed and out of both power paths.
```

---

## 8. Wire list (every wire; check off as landed)

Power trunk and bus
- W1  [STOCK] DC inlet + -> fuse holder in (optional fuse) — or straight on
- W2  [MOD]   fuse out / DC inlet + -> SW-MASTER (red rocker) terminal 1
- W3  [MOD]   SW-MASTER terminal 2 -> switched bus splice (the taped splice, remade as a proper bus joint)
- W4  [STOCK] DC inlet - -> GND bus joint (all negatives land here)
- W5  [STOCK] bus -> YF-15 input +
- W6  [STOCK] GND bus -> YF-15 input -
- W7  [MOD]   bus -> side-panel switch in (pump kill, was: direct feed)
- W8  [MOD]   side-panel switch out -> SW-MODE pole 3 STOCK-side path (see W27)
- W9  [STOCK] bus -> trigger module + terminal
- W10 [STOCK] GND bus -> trigger module GND pin
- W11 [MOD]   bus -> fan + (MOVED off the DC inlet: this is the noise fix)
- W12 [NEW]   fan - -> Q3 drain
- W13 [NEW]   Q3 source -> GND bus
- W14 [NEW]   Q3 gate pull-up 10K -> bus ; UNO D8 -100R-> Q3 gate
- W15 [NEW]   bus -> 1N5819 anode
- W16 [NEW]   +12VA node (after diode + caps) -> UNO VIN
- W17 [NEW]   UNO GND -> GND bus

Pump channel
- W18 [STOCK] ZX-017 Output+ -> pump motor + (red spade)
- W19 [STOCK] ZX-017 Output- -> pump motor - (blue spade)
- W20 [NEW]   ZX-017 NE555 pin 4 leg -> SW-MODE pole 1 common (fine wire, sleeved)
- W21 [NEW]   SW-MODE pole 1 ARDUINO throw -> GND bus
- W22 [NEW]   ZX-017 MOSFET gate pad -> SW-MODE pole 2 common (fine wire)
- W23 [NEW]   SW-MODE pole 2 ARDUINO throw -> node DRV-P
- W24p [NEW]  UNO D9 -100R-> 2N7000 #1 gate ; 10K gate -> GND ; source -> GND bus ; drain -> DRV-P ; 1K pull-up DRV-P -> ZX-017 Power+ terminal
- W25 [MOD]   ZX-017 Power- -> GND bus (rocker removed from this leg at 12:18 rewiring)
- W26p [MOD]  ZX-017 Power+ -> SW-MODE pole 3 common (its feed arrives through the mode switch)

Valve channel
- W24 [STOCK] YF-15 signal cable (black) -> SW-MODE pole 4 STOCK throw
- W25v [NEW]  UNO D7 -100R-> 2N7000 #2 gate ; 10K pull-down ; source -> GND bus ; drain -> node DRV-V ; 10K pull-up DRV-V -> trigger module + terminal
- W26 [NEW]   SW-MODE pole 4 ARDUINO throw -> DRV-V ; pole 4 common -> trigger module PWM pin
- W27 [STOCK] trigger module LOAD -> solenoid coil lead 1
- W28 [STOCK] trigger module return -> solenoid coil lead 2

Timed-feed note (poles 3, wires W8/W26p)
- W29 [STOCK, DO NOT MOVE BLIND] The YF-15 output pair feeds one board as
  built (from the photos it heads toward the ZX-017 / trigger area; its
  exact landing was never traced). At build time, look once and label it:
  whichever board it feeds, that board's feed wire is lifted and landed on
  SW-MODE pole 3 common, the YF-15 output wire lands on pole 3 STOCK throw,
  and bus lands on pole 3 ARDUINO throw. Everything else in this document
  is independent of which board it is.

Optional
- W30 [NEW, opt] 100nF ceramic across pump motor spades (at the motor)
- W31 [NEW, opt] sensor: UNO 3.3V/GND/A4/A5 -> sensor VCC/GND/SDA/SCL ; hose tee pump -> valve block

Firmware notes that belong with this wiring
- Pump driver and valve driver both invert; firmware accounts for it.
- Boot/reset/radio-loss: D9 and D7 idle low through their pull-downs =
  pump gate held down (via driver inversion: verify at bench bring-up that
  idle = pump off, valve vented; this is the one polarity check at build).
- SW-MODE in STOCK: UNO outputs must be tri-stated (they are disconnected
  by the switch anyway; no firmware action needed).
