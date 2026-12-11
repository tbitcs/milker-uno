# MILKER-UNO Firmware

Firmware for the Arduino UNO R4 WiFi that drives the stroker interface
through the official **Arduino Motor Shield** (L298P) stacked on the UNO:
shield Channel A runs the pump motor, shield Channel B switches the two
solenoid valve coils (wired in parallel), and a Songle relay module
gates the fan. The board
is a **dumb actuator with interlocks**. All session and edging
intelligence lives in EdgeLab (the host app); this firmware applies
commands, enforces the soft limits below no matter what the host sends,
and streams status. Its only built-in pattern is the host-configured
valve auto-cycle.

The radio runs **BLE only**. WiFi is never started (the UNO R4's ESP32-S3
radio cannot run WiFi and BLE at the same time, and EdgeLab already
terminates all BLE links through its native bridge).

Source: `milker_uno_r4/milker_uno_r4.ino` (single sketch, ArduinoBLE).

## Hardware

The consolidated build is the UNO + Motor Shield stack and minimal
wiring. The shield's two H-bridge channels are the only power stages.

- **Channel A → pump motor.** PWM on D3, direction on D12, brake on D9.
- **Channel B → solenoid valve coils (two, in parallel).** The machine
  has two solenoid valves — a vacuum valve and a vent valve — whose
  lead pairs (one red pair, one yellow pair) are wired in parallel
  onto Channel B, exactly as the stock trigger module drove them.
  PWM on D11 (driven on/off), direction on D13, brake on D8. Combined
  coil draw is roughly 0.8 A, within the channel's 2 A rating, and the
  shield's onboard diodes handle the coils' flyback. The vent valve
  is **normally open**: with both coils de-energized the sleeve vents,
  which is what the safe state relies on.
- **Fan → D7** through the owner's Songle SRD-05VDC relay module
  (wiring below).
- **Power:** the 12V bus lands on the shield's **Vin screw terminal**;
  the UNO is powered through the stack via the shield's Vin-connect
  jumper. There is no separate UNO feed in the standard build (see the
  reset bench note below for the fallback).

### Fan relay wiring (Songle SRD-05VDC module)

- Module **VCC → UNO 5V**, module **GND → UNO GND**, module **IN →
  D7**. Set the module's trigger jumper to **HIGH-level trigger**.
- The fan's +12V lead runs through the relay's **NC** contact:
  **COM** takes the +12V bus, **NC** feeds the fan, so relay
  de-energized = fan ON. The fan's negative lead goes straight to the
  GND bus.
- Firmware drives D7 as a plain digital output: **LOW = relay
  released = fan ON** (the default and the safe state — a dead or
  booting Arduino leaves the fan running), **HIGH = relay energized =
  fan OFF** (hold-off, only when the machine is fully idle).

**Removed from the machine** (superseded by this design): the stock
ZX-017 pump controller and its knob, the YF-15 lid timer, the trigger
module, the 4PDT stock/Arduino mode switch, both discrete
two-transistor driver stages, and the diode+cap filtered UNO feed.
There is no stock fallback anymore: the Arduino *is* the control
system.

## Pin map

All shield pins are fixed by the shield's routing.

| Pin | Function | Behavior |
| --- | -------- | -------- |
| D3  | Pump PWM (out, shield Ch A) | `analogWrite` duty maps directly to pump duty 0–100%. Firmware zeroes D3 first thing in `setup()`. |
| D12 | Pump direction (out, shield Ch A) | Set HIGH once at init, never touched again. Direction is a bench-verified constant — see the bench notes. |
| D9  | Pump brake (out, shield Ch A) | Set LOW once at init (brake released), never touched again. |
| D11 | Valve PWM (out, shield Ch B) | Driven as an on/off output: 255 = both solenoid coils energized (vacuum valve open, vent valve closed) = applies vacuum; 0 = coils released and the normally-open vent valve vents. Both coils are wired in parallel on this channel. 0 (vented) is the safe state and the boot default. |
| D13 | Valve direction (out, shield Ch B) | Set HIGH once at init, never touched again. |
| D8  | Valve brake (out, shield Ch B) | Set LOW once at init (brake released), never touched again. |
| D7  | Fan relay (out) | Drives the Songle relay module's IN (HIGH-level trigger). The fan's +12V lead runs through the relay's NC contact, so D7 LOW = relay released = fan **on** (default and safe state — a dead or booting Arduino leaves the fan running); D7 HIGH = relay energized = fan held **off**. Fan runs whenever pump duty > 0 or the valve is applying, plus a 90 s cooldown tail after the last activity, then is held off. |
| A0  | Shield Ch A current sense | **Not used.** The owner declined pump current measurement; the firmware never configures or reads this pin. |
| A1  | Shield Ch B current sense | **Not used**, and must not be used as an input — the shield actively drives it. |
| A2  | Unused | EMG is a planned future add-on on this pin; the board is not connected in this build. The firmware never configures or reads this pin. |
| A3  | Unused | The CJMCU-36 / MPXV7002DP aux pressure board was removed from the design. The firmware never configures or reads this pin. |
| A4 / A5 | I2C SDA / SCL | Optional vacuum sensor only (see below). |
| —   | USB | Bench programming / serial debug (115200 baud). |

## Boot state

The safe-init block is the first code in `setup()`, before Serial or
BLE init. Every output latch is written **before** its `pinMode`, so
no pin ever drives a stale level. Before `setup()` runs at all (reset,
bootloader) the pins float as inputs; during that window the loads are
held at idle by the hardware defaults — the motor shield's channel
inputs idle low, and the fan relay is released — and the states the
firmware establishes are the same states, so there is no glitch at the
hand-off.

| Pin | Function | State at boot | Why it is safe |
| --- | -------- | ------------- | -------------- |
| D3 | Pump PWM | LOW (analogWrite 0) | Pump off — no drive to Channel A |
| D11 | Valve PWM | LOW (analogWrite 0) | Both solenoid coils de-energized; the normally-open vent valve vents the sleeve |
| D12 | Pump direction | HIGH | Direction is a constant; with the PWM at 0 the bridge output is off regardless of direction |
| D13 | Valve direction | HIGH | Same: direction is inert while the channel PWM is 0 |
| D9 | Pump brake | LOW (released) | With the PWM at 0 there is no drive either way; released is the running configuration, set once and never touched again |
| D8 | Valve brake | LOW (released) | Same as D9 |
| D7 | Fan relay IN | LOW | Relay released → the fan runs through the NC contact. Cooling is the safe default: a dead or booting Arduino leaves the fan on |
| A2 | Unused | Never configured | EMG is a planned future add-on on this pin; nothing is connected |
| A0 | Shield Ch A current sense | Never configured | Shield-driven sense output; the firmware ignores it |
| A1 | Shield Ch B current sense | Never configured | Shield-driven sense output; the firmware ignores it and never uses it as an input |
| A3 | Unused | Never configured | The aux pressure board was removed from the design |

## BLE GATT protocol

Device name: **MILKER-UNO**

One custom service; all multi-byte integers are little-endian.

| Role | UUID | Properties |
| ---- | ---- | ---------- |
| Service | `9e731000-4b1e-4f6a-b3c2-1a5d8e0f7201` | — |
| CAPS | `9e731000-4b1e-4f6a-b3c2-1a5d8e0f7202` | Read |
| PUMP | `9e731000-4b1e-4f6a-b3c2-1a5d8e0f7203` | Write (with or without response) |
| VALVE | `9e731000-4b1e-4f6a-b3c2-1a5d8e0f7204` | Write (with or without response) |
| PATTERN | `9e731000-4b1e-4f6a-b3c2-1a5d8e0f7205` | Write (with or without response) |
| STOP | `9e731000-4b1e-4f6a-b3c2-1a5d8e0f7206` | Write (with or without response) |
| STATUS | `9e731000-4b1e-4f6a-b3c2-1a5d8e0f7207` | Notify |
| INFO | `9e731000-4b1e-4f6a-b3c2-1a5d8e0f7208` | Read |
| UPDATE | `9e731000-4b1e-4f6a-b3c2-1a5d8e0f7209` | Write (with or without response) |
| UPDATE_STATUS | `9e731000-4b1e-4f6a-b3c2-1a5d8e0f720a` | Read |

### CAPS — read, 7 bytes (limits handshake)

EdgeLab reads this on connect to learn the firmware's enforced limits
and which sensor channels this build carries.

| Byte | Field |
| ---- | ----- |
| 0 | Protocol version (1) |
| 1 | Max pump duty, percent (85) |
| 2–3 | Dead-man timeout, ms (uint16 LE, 750) |
| 4–5 | Max continuous valve apply, ms (uint16 LE, 20000) |
| 6 | Channel flags (bitfield, below) |

Channel flags (byte 6):

| Bit | Mask | Meaning |
| --- | ---- | ------- |
| 0 | 0x01 | Retired (was EMG present; the channel was removed for now — always 0) |
| 1 | 0x02 | Retired (was aux pressure present; the board was removed — always 0) |
| 2 | 0x04 | I2C vacuum sensor enabled (1 only in `VACUUM_SENSOR` builds) |

### PUMP — write, 1 byte

Commanded pump duty, 0–100 percent. Values above the max-duty limit
(85) are **clamped, not rejected**. Writing PUMP also feeds the dead-man
timer. The applied duty slews toward the command at the slew limit; the
actual duty is reported in STATUS byte 0.

### VALVE — write, 1 byte

| Value | Meaning |
| ----- | ------- |
| 0 | Vent (safe state) |
| 1 | Apply vacuum |
| 2 | Auto-cycle using the PATTERN characteristic |
| other | Treated as 0 (vent) |

### PATTERN — write, 4 bytes

| Byte | Field |
| ---- | ----- |
| 0–1 | Cycle period, ms (uint16 LE; minimum enforced 100) |
| 2–3 | Apply-time per cycle, ms (uint16 LE) |

Apply-time is clamped to the period and to the max valve apply limit
(20000 ms). Defaults at boot: period 4000 ms, apply 2000 ms. Writing
PATTERN while in auto-cycle mode restarts the cycle phase. Writing
PATTERN also feeds the dead-man timer.

### STOP — write, any byte (value ignored)

Immediate: pump duty to 0 (no slew), valve to vent, auto-cycle cleared.
Also acknowledges and clears a latched running-open fault.

### STATUS — notify, 14 bytes

Notified on any change, and at least every 500 ms while connected.

| Byte | Field |
| ---- | ----- |
| 0 | Pump duty actually applied, percent (post-clamp, post-slew) |
| 1 | Valve state: 0 = vent, 1 = apply, 2 = auto-cycle |
| 2 | Fan state: 0 = off, 1 = on |
| 3 | Fault / flag bits (bitfield, below) |
| 4–7 | Uptime, seconds (uint32 LE, since boot) |
| 8–9 | Vacuum, kPa × 10 (uint16 LE; 0 when no sensor is fitted/enabled) |
| 10–11 | Reserved, always 0 (formerly EMG envelope; field kept for layout stability) |
| 12–13 | Reserved, always 0 (formerly aux pressure; field kept for layout stability) |

Fault / flag bits (byte 3):

| Bit | Mask | Meaning |
| --- | ---- | ------- |
| 0 | 0x01 | Running-open fault latched (sensor builds only): pump stopped and valve vented; write STOP to clear |
| 1 | 0x02 | Pump in post-overrun lockout (15 s) |
| 2 | 0x04 | Valve in forced-vent window after a max-length apply |
| 3 | 0x08 | Retired (was aux pressure saturated; the board was removed — never set) |

### Host obligations

- **Dead-man:** while connected, EdgeLab must write PUMP, VALVE,
  PATTERN, or STOP at least every **750 ms**. If no write arrives in
  750 ms, the firmware sets pump 0 and vents the valve on its own. A
  repeated PUMP write at the current value is a valid heartbeat.
- On BLE disconnect the firmware safes itself immediately; no host
  action is needed or possible.
- Commands are state, not events: re-sending the same PUMP/VALVE values
  is always safe.

## Soft limits (firmware-enforced)

Constants at the top of the sketch; changing them requires a reflash and
a CAPS update is automatic (CAPS is built from the same constants).

| Limit | Value | Behavior |
| ----- | ----- | -------- |
| Max pump duty | 85% | Commands above 85 are clamped to 85 |
| Slew limit | 50 percentage points per 100 ms | Applied duty ramps in the main loop (0→85 in ~170 ms); STOP, dead-man, disconnect, and faults bypass the ramp and cut to 0 instantly |
| Max continuous pump run | 180 s at any duty > 0 | Forced stop, command cleared, then 15 s lockout during which the pump target is held at 0 (fault bit 1 set) |
| Max continuous valve apply | 20 s | Forced vent for at least 2 s before apply is allowed again (fault bit 2 set during the window); applies in auto-cycle mode too |
| Dead-man | 750 ms without a control write while connected | Pump 0, valve vented, auto-cycle cleared |
| BLE disconnect | immediate | Pump 0, valve vented, auto-cycle cleared |
| Fan cooldown | 90 s | Fan keeps running 90 s after the last pump/valve activity, then is held off |

Safe state, always: **pump off, valve vented.** Boot, reset, radio loss,
dead-man, STOP, and every fault land there.

## Future add-on

EMG (minby muscle-sensor board, SIG → A2) is a planned future add-on;
it is not connected in this build, and the firmware does not configure
or read A2.

## Optional vacuum sensor

Behind `#define VACUUM_SENSOR 0` in the sketch (disabled by default).
Set it to 1 and reflash to enable an XGZP6847-class I2C pressure sensor
at address **0x6D** on A4 (SDA) / A5 (SCL), teed into the pump-to-valve
hose.

- Pressure is exposed in STATUS bytes 8–9 (kPa × 10, suction magnitude).
- **Running-open protection:** if pump duty is ≥ 70% for more than 3 s
  while measured vacuum stays below 2 kPa, the firmware stops the pump,
  vents the valve, and latches fault bit 0. The latch clears on a STOP
  write.
- The counts-to-kPa scale constant (`SENSOR_KPA_PER_COUNT`) is set for
  the −100…0 kPa gauge variant and **must be verified against the fitted
  part at bench bring-up**; XGZP6847 variants ship in several ranges.

## Firmware identity and signed update (INFO / UPDATE / UPDATE_STATUS)

Added by spec 002 (`specs/002-firmware-identity-ota-update/spec.md`,
which is the full contract). The device reports its identity and can
stage a **signed** raw RA4M1 image over BLE into the ESP32-S3 bridge
SPIFFS for the existing official Arduino bridge/bootloader to flash.
There is no custom bootloader, no WiFi, no credentials, no A/B slot and
no rollback: flashing is in place, and **power loss during apply can
leave the board needing USB recovery** (1200-baud bootloader entry via
the bridge, then a normal USB upload; deeper ROM DFU/rfp-cli exists).

**Default builds refuse updates.** With no public key configured and
the bridge-filesystem hardware-proof gate closed, INFO capability bit
0x04 is clear and BEGIN fails with error 4 (unconfigured). Do not treat
the presence of these characteristics as a working updater until the
spec 002 hardware proofs are on record and the owner key is configured.

- **INFO** (read, 32 bytes): schema 1, capability bits (0x01 staged
  update implemented, 0x02 signature required, 0x04 configured/apply
  enabled, 0x08 USB recovery documented), semver, monotonic build,
  target `0x23411002` (591466498), 8-byte build ID, actuator protocol 1,
  max chunk payload 64, update protocol 1, reserved zeros.
- **UPDATE_STATUS** (read, 24 bytes, poll only): schema, state
  (0 idle, 1 receiving-manifest, 2 receiving-image, 3 verifying,
  4 ready, 5 applying, 6 failed; 7 reserved, never emitted), error
  (0 none, 1 malformed, 2 too-large, 3 active-output, 4 unconfigured,
  5 bad-signature, 6 downgrade-or-same, 7 bad-target, 8 bad-offset,
  9 storage, 10 hash, 11 size, 12 timeout, 13 disconnected,
  14 internal, 15 bad-state), flags (0x01 inhibited, 0x02 configured,
  0x04 verified), next image offset, total size, target build, manifest
  bytes received.
- **UPDATE** (write, max 72 bytes, payloads at most 64): BEGIN_MANIFEST
  (144-byte package CRC32), MANIFEST_DATA, COMMIT_MANIFEST, IMAGE_DATA,
  FINISH, APPLY (matching build), ABORT, CLEAR. The package is an
  80-byte manifest plus a 64-byte raw ECDSA P-256 signature over its
  SHA-256; the signature is verified before any image data, builds must
  strictly increase, offsets are sequential, and FINISH checks size and
  the signed image SHA-256.

Safety: BEGIN is refused while any output is active or bench mode is on.
An accepted session safes the machine and inhibits pump/valve/pattern/
bench outputs with the fan on until abort, failure, timeout (120 s
manifest / 600 s image), or disconnect; STOP stays allowed and does not
clear the inhibit. APPLY is one-way and terminal for the boot: expect
the link to drop, reconnect, and prove the result by re-reading INFO.
Warn the operator to keep power connected through apply. "Safe" here is
the software safe state; the Channel B and vent-model items in TODO.md
remain open and no physical venting is claimed.

## Build and flash notes

- Releases: `tools/release.py` (repo root) builds with pinned core
  1.5.1 / ArduinoBLE 2.1.1, injects identity, generates the signed
  manifest and EdgeLab catalog from an external key, and verifies
  catalogs. Host tests live in `tests/host/`. Bench `i` prints the
  firmware identity read-only.
- Board: Arduino UNO R4 WiFi, core `arduino:renesas_uno`, FQBN
  `arduino:renesas_uno:unor4wifi`.
- Library: **ArduinoBLE** (install via Library Manager or
  `arduino-cli lib install ArduinoBLE`). No other dependencies in the
  default build; the sensor build uses the core's bundled Wire library.
- Arduino IDE: open `milker_uno_r4/milker_uno_r4.ino`, select
  Tools → Board → Arduino UNO R4 WiFi, select the port, Upload.
- arduino-cli:

  ```sh
  arduino-cli compile --fqbn arduino:renesas_uno:unor4wifi milker_uno_r4
  arduino-cli upload  --fqbn arduino:renesas_uno:unor4wifi -p <port> milker_uno_r4
  ```

- Bench check before connecting the plant: flash, open a BLE scanner,
  confirm the device advertises as `MILKER-UNO`, read CAPS
  (`01 55 EE 02 20 4E 00` in the default build; last byte `04` in a
  vacuum-sensor build), write PUMP/VALVE, and watch STATUS. Verify D3
  idles at 0 (pump off), D11 idles at 0 (valve vented), D12/D13 sit
  HIGH, D9/D8 sit LOW (brakes released), and D7 sits LOW from boot
  (relay released, fan running) until the machine has been fully idle
  past the cooldown tail.
- PWM frequency on D3/D11 is the core default, which the L298P accepts
  as-is. If motor whine is objectionable it can be revisited at
  bring-up, but it is not a firmware safety item.

## Bench test (USB serial)

The machine can be exercised from the Arduino Serial Monitor with no
BLE host connected.

1. Flash the firmware and connect USB.
2. Open **Tools → Serial Monitor**, set the baud rate to **115200**
   and the line ending to **Newline**.
3. Send the line **`test`**. The firmware replies with a confirmation
   and the command list, and bench mode is active.

The serial console echoes typed characters (with backspace editing),
whether the terminal is the Serial Monitor or a raw terminal such as
`screen /dev/ttyACM5 115200`. Bench mode prints nothing on its own:
the status summary appears only when you send the `s` command, one
line per request:

```
STATUS pump=0% valve=vent fan=on faults=0x00 uptime=12s
```

Commands (one per line):

| Command | Effect |
| ------- | ------ |
| `p N` | Set pump duty 0–100 (the 85% clamp and slew ramp still apply) |
| `v 0` | Vent the valve |
| `v 1` | Apply vacuum |
| `f 0` / `f 1` | Fan override off / on (holds until bench exit) |
| `s` | Print the status line now |
| `x` | Stop everything and exit bench mode (back to BLE-only control) |

Rules that still hold in bench mode:

- **Every interlock stays active:** 85% duty clamp, slew ramp, 180 s
  max pump run + 15 s lockout, 20 s max valve apply + forced vent.
- **Dead-man:** the window extends to **30 s** while bench mode is
  active, and any bench command refreshes it. On expiry the machine
  goes to the safe state (pump 0, valve vented); bench mode itself
  stays active until `x`.
- If BLE and bench mode are somehow active at once, **bench mode wins
  for the dead-man source** (the 30 s window governs). Bench commands
  and BLE writes share the same internal command path.

**Power-on checks** (before sending anything):

- The **fan spins** as soon as the box is powered — the relay is
  released at boot and the fan runs through its NC contact.
- The **pump is silent** — D3 idles at 0.
- **No solenoid click** — both coils are de-energized at boot.
- The **sleeve barb breathes freely** — the vent valve is normally
  open (see the vent check below).

### Motor shield bench notes

- **Vent check (power off):** with the machine unpowered, the sleeve
  barb must breathe freely — the vent valve is normally open, so the
  sleeve vents with both coils de-energized. If it holds vacuum
  instead, stop and report: the safe-state design (pump off, valve
  vented) depends on the vent path being open at rest.
- **Pump direction:** DIR A (D12) is set HIGH as a constant. If the
  pump blows instead of sucks at first run, either flip the DIR
  constant in the sketch or swap the two motor leads on the shield's
  Channel A screw terminals — the leads are the easier fix and keep
  the firmware untouched.
- **Voltage drop:** the L298P drops roughly 2 V across its output
  stage at working current, so the pump sees about **10 V at load**
  from the 12 V bus. Expect somewhat lower peak vacuum than the stock
  ZX-017 controller delivered. This is a known, accepted trade of the
  consolidated design, not a fault.
- **Current ceiling:** the L298P is rated 2 A per channel. The pump's
  stall current was never measured (owner's ruling: assume the
  nameplate class). The shield's thermal shutdown is the backstop; if
  the pump stalls or the shield overheats in service, that ceiling is
  the first suspect.
- **UNO resets at pump start:** the UNO is powered through the shield
  stack, so pump-motor dips and noise ride its supply. If the UNO
  resets or drops BLE when the pump starts, cut the shield's
  **Vin-connect jumper** and restore the separate filtered UNO feed
  from the earlier design: 12V bus → 1N5819 diode → UNO VIN, with
  470 µF + 100 nF across VIN/GND at the UNO. The shield keeps its own
  Vin screw-terminal feed either way.
