# MILKER-UNO Firmware

Firmware for the Arduino UNO R4 WiFi that drives the stroker interface
through the official **Arduino Motor Shield** (L298P) stacked on the UNO:
shield Channel A runs the pump motor, shield Channel B selects one of the
two solenoid coils (red suction or yellow blow, never both), and a Songle relay module
gates the fan. The board
is a **dumb actuator with interlocks**. All session and edging
intelligence lives in EdgeLab (the host app); this firmware applies
commands, enforces the soft limits below no matter what the host sends,
and streams status. Its only built-in pattern is the host-configured
valve auto-cycle.

The radio runs **BLE only**. WiFi is never started (the UNO R4's ESP32-S3
radio cannot run WiFi and BLE at the same time, and EdgeLab already
terminates all BLE links through its native bridge).

Source: `milker_uno_r4/milker_uno_r4.ino` plus the pure, host-tested
`milker_actuator.h` (protocol v2 state machine) and `milker_ota.h`.
Spec: `specs/003-active-suction-blow/`.

## Hardware

The consolidated build is the UNO + Motor Shield stack and minimal
wiring. The shield's two H-bridge channels are the only power stages.

- **Channel A → pump motor.** PWM on D3, direction on D12, brake on D9.
- **Channel B → two solenoid coils, mutually exclusive.** Proven on
  the owner's bench 2026-12-11, twice: **red = suction**, one lead on
  B+ and the other on GND, D13 HIGH selects it; **yellow =
  blow/pressure**, B-/GND, D13 LOW. D11 is the enable, D8 brake LOW.
  No passive vent is proven and parallel drive was wrong: coils-off
  is **hold**, and releasing possibly trapped vacuum is an active
  2 s blow at 100% pump. Manual selection and the timed product
  release were hardware-proven on the reference unit 2026-12-15
  (physical run plus the real BLE client; see CHANGELOG.md). The screw-plugged
  right manifold barb is likely the common-gallery end, unproven,
  left alone.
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
| D11 | Channel B enable (out) | Digital. Low = no coil driven. Switching is enable-first: D11 low, D13 select, D11 high, so coils never overlap. |
| D13 | Coil select (out, shield Ch B) | HIGH = red/suction, LOW = yellow/blow, only changed with D11 low. |
| D8  | Valve brake (out, shield Ch B) | Set LOW once at init (brake released), never touched again. |
| D7  | Fan relay (out) | Drives the Songle relay module's IN (HIGH-level trigger). The fan's +12V lead runs through the relay's NC contact, so D7 LOW = relay released = fan **on** (default and safe state — a dead or booting Arduino leaves the fan running); D7 HIGH = relay energized = fan held **off**. Fan runs during pump/coil activity and any release, plus a 90 s cooldown tail, then is held off. |
| A0  | Shield Ch A current sense | **Product-unimplemented.** The firmware never configures or reads this pin. |
| A1  | Shield Ch B current sense | **Product-unimplemented** (coil returns go to GND and bypass shield sense anyway); never configured or read. |
| A2  | Unused | EMG is a planned future add-on on this pin; the board is not connected in this build. The firmware never configures or reads this pin. |
| A3  | Unused | The CJMCU-36 / MPXV7002DP aux pressure board was removed from the design. The firmware never configures or reads this pin. |
| A4 / A5 | I2C SDA / SCL | Optional vacuum sensor only (see below). |
| —   | USB | Bench programming / serial debug (115200 baud). |

## Boot state

The Renesas core's `pinMode` resets a prior output latch (bench
2026-12-11: D12/D13 written HIGH before `pinMode` read back LOW), so
setup() makes the enables outputs and drives them LOW first, then
brakes and fan, and writes the directions explicitly **after**
`pinMode` (D12 HIGH, D13 LOW with D11 low). Boot/reset is outputs off
with **no boot blow**. Power-loss trapped vacuum and a manual
dump/relief path remain residual hardware items: firmware cannot
release vacuum with no power and does not guess on power-up. Before
setup() the pins float, shield inputs idle low, and the fan relay is
released (fan ON). A0/A1/A2/A3 are never configured.

| Pin | Boot state |
| --- | ---------- |
| D3 | LOW, pump off |
| D11 | LOW, no coil driven (hold, not a claimed release) |
| D12 | HIGH, written after pinMode |
| D13 | LOW, written after pinMode, inert while D11 is low |
| D9 / D8 | LOW, brakes released |
| D7 | LOW, relay released, fan ON |

## BLE GATT protocol

Device name: **MILKER-UNO**

One custom service; all multi-byte integers are little-endian.

| Role | UUID | Properties |
| ---- | ---- | ---------- |
| Service | `9e731000-4b1e-4f6a-b3c2-1a5d8e0f7201` | — |
| CAPS | `9e731000-4b1e-4f6a-b3c2-1a5d8e0f7202` | Read |
| PUMP | `9e731000-4b1e-4f6a-b3c2-1a5d8e0f7203` | Write (with or without response), encrypted link required |
| VALVE | `9e731000-4b1e-4f6a-b3c2-1a5d8e0f7204` | Write (with or without response), encrypted link required |
| PATTERN | `9e731000-4b1e-4f6a-b3c2-1a5d8e0f7205` | Write (with or without response), encrypted link required |
| STOP | `9e731000-4b1e-4f6a-b3c2-1a5d8e0f7206` | Write (with or without response) |
| STATUS | `9e731000-4b1e-4f6a-b3c2-1a5d8e0f7207` | Notify |
| INFO | `9e731000-4b1e-4f6a-b3c2-1a5d8e0f7208` | Read |
| UPDATE | `9e731000-4b1e-4f6a-b3c2-1a5d8e0f7209` | Write (with or without response), encrypted link required |
| UPDATE_STATUS | `9e731000-4b1e-4f6a-b3c2-1a5d8e0f720a` | Read |
| REBOOT | `9e731000-4b1e-4f6a-b3c2-1a5d8e0f720b` | Write (with or without response), gated by bond state (spec 006) |

### Authentication (spec 005, build 7+)

PUMP, VALVE, PATTERN, and UPDATE require an **encrypted link**
(LE Secure Connections bonding). On an unencrypted link the ATT
layer answers those writes with insufficient-encryption and holds
them unexecuted; a central is expected to pair in response. Bonds
(up to 4) persist in the device's data flash across power cycles.
Pairing is accepted only inside a pairing window: at boot for
180 s while no bonds exist, otherwise only after the bench serial
`pair` command (physical presence). STOP is deliberately **not**
gated — it can only safe the machine and must never be harder to
send — and CAPS, INFO, STATUS, and UPDATE_STATUS stay readable on
any connected link. Full client contract:
[../docs/BLE-INTEGRATION.md](../docs/BLE-INTEGRATION.md) §1 and §8;
design and residual risks: specs/005-ble-authentication/spec.md.

### REBOOT (spec 006, build 8+)

A standalone reset on command (720b): the machine safes itself
first (active release if trapped, else all off) and resets once
idle, within 3 s. The gate follows the bond state: open on any
connected link while no bonds exist (the boot then reopens the
first-run pairing window — the remote recovery for a missed
window), encrypted link required once any bond exists, enforced
by a firmware policy check because the rule is state-dependent.
It is never a dead-man feed and mutates no persistent state.
Design: specs/006-reboot-command/spec.md.

### CAPS — read, 7 bytes (limits handshake)

| Byte | Field |
| ---- | ----- |
| 0 | Protocol version (2) |
| 1 | Max pump duty, percent (100) |
| 2–3 | Dead-man timeout, ms (uint16 LE, 750) |
| 4–5 | Max continuous suction, ms (uint16 LE, 20000) |
| 6 | Flags: 0x04 vacuum sensor fitted, 0x08 active suction/blow release capable (0x01/0x02 retired, always 0) |

Default bytes: `02 64 EE 02 20 4E 08` (sensor build ends `0C`).

### PUMP — write, 1 byte

Duty 0–100, clamped to 100, slewed 50 points per 100 ms. Feeds the
dead-man unless a release is in progress, when commands are ignored.

### VALVE — write, 1 byte

| Value | Meaning |
| ----- | ------- |
| 0 | Off/hold: both coils off, **no release** |
| 1 | Suction (red) |
| 2 | Blow (yellow) |
| 3 | Auto suction-blow using PATTERN |
| other | 0, never suction |

### PATTERN — write, 4 bytes

Period u16 LE, suction ms u16 LE. Deterministic clamps:
`period=clamp(period,400,30000)`;
`suction=clamp(suction, max(100,period-10000), min(20000,period-100))`.
Auto starts on suction and alternates suction/blow, never off.
Defaults 4000/2000. A changed PATTERN in auto restarts the phase;
identical PATTERN (post-clamp) and identical auto writes are
idempotent, feeding the dead-man without a phase restart (spec 004).

### STOP — write, any byte

If vacuum may be trapped: nonblocking 2 s yellow blow with the pump
overridden to 100%, then all off. Otherwise all off immediately.
Commands during a release are ignored and STOP never cancels it.
STOP acknowledges a latched running-open fault.

### STATUS — notify, 14 bytes

On change, and at least every 500 ms while connected.

| Byte | Field |
| ---- | ----- |
| 0 | Actual pump % |
| 1 | Commanded mode 0–3 (0 during emergency release) |
| 2 | Fan 0/1 |
| 3 | Flags: 0x01 running-open, 0x02 pump lockout, 0x04 suction lockout, 0x08 release active, 0x10 vacuum possibly trapped |
| 4–7 | Uptime s, uint32 LE |
| 8–9 | Vacuum kPa × 10, uint16 LE (0 without a sensor) |
| 10 | Actual coil: 0 off, 1 suction, 2 blow |
| 11–13 | Reserved 0 |

### Host obligations

Refresh a control write inside the 750 ms dead-man window while
anything is active **or vacuum may be trapped** — trapped hold counts
as activity, and expiry runs the active release. Disconnect does the
same immediately. During a release, expect commands to be ignored
until STATUS shows it finished.

## Soft limits (firmware-enforced)

Constants and logic are in `milker_actuator.h`; CAPS is encoded from
the same constants. Priority: **emergency release > lockouts/limits >
host commands**. Trapped tracking: set when suction is energized,
cleared only after at least 2 s continuous blow. A release is exempt
from pump/blow limits. Lockout flags set at the trip; a post-release
lockout's duration starts when the release ends.

| Limit | Behavior |
| ----- | -------- |
| Pump 100%, slew 50 points/100 ms | Commands clamp; release override and all-off bypass slew |
| Suction 20 s continuous | Active release, then 2 s suction lockout (0x04) |
| Blow 10 s continuous | Coil off, mode off |
| Pump 180 s continuous | Release first if trapped, then 15 s lockout (0x02) |
| Dead-man 750 ms / bench 30 s | Release if trapped, else all off |
| Disconnect / bench exit | Release if trapped, else all off |
| Running-open (sensor) | Latch 0x01, release if trapped, STOP acknowledges |
| Fan | Activity/release + 90 s tail |

Signed elapsed checks throughout and explicit timer state; no
timestamp is a 0 sentinel.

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
  while measured vacuum stays below 2 kPa, the firmware latches
  0x01 and releases actively if trapped (never evaluated during a
  release). STOP acknowledges the latch.
- The counts-to-kPa scale constant (`SENSOR_KPA_PER_COUNT`) is set for
  the −100…0 kPa gauge variant and **must be verified against the fitted
  part at bench bring-up**; XGZP6847 variants ship in several ranges.

## Firmware identity and signed update (INFO / UPDATE / UPDATE_STATUS)

Added by spec 002 (`specs/002-firmware-identity-ota-update/spec.md`,
which is the full contract). The device reports its identity and can
stage a **signed** raw RA4M1 image over BLE into the ESP32-S3 bridge
SPIFFS, then the firmware self-programs it (upper-flash staging at
0x22000, SHA-256 re-check there, RAM copy-down, direct reset; OTA images
at most 122880 bytes) and boots it with no host or manual reset (proven
2026-12-15, build 4 INFO 18.6 s after APPLY). The stock bridge apply is
not used: its reset leaves the MCU in the SAM-BA bootloader.
There is no custom bootloader, no WiFi, no credentials, no A/B slot and
no rollback, and **power loss during copy-down can
leave the board needing USB recovery** (1200-baud bootloader entry via
the bridge, then a normal USB upload; deeper ROM DFU/rfp-cli exists).

**Default builds refuse updates.** With no public key configured and
the bridge-filesystem hardware-proof gate closed, INFO capability bit
0x04 is clear and BEGIN fails with error 4 (unconfigured). Do not treat
the presence of these characteristics as a working updater until
you have configured your own signing key, supplied the code-flash
driver yourself (../docs/OTA-FLASH-DRIVER.md), and enabled the gate in
a reviewed build. The reference-unit proofs are on record in spec 002;
they do not configure your board.

- **INFO** (read, 32 bytes): schema 1, capability bits (0x01 staged
  update implemented, 0x02 signature required, 0x04 configured/apply
  enabled, 0x08 USB recovery documented), semver, monotonic build,
  target `0x23411002` (591466498), 8-byte build ID, actuator protocol 2,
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

Safety: BEGIN is refused when active, releasing, or trapped, or in
bench mode. The signed manifest protocol field and catalog stay 1;
only the INFO actuator field and BEGIN conditions changed in v2.
An accepted session safes the machine and inhibits pump/valve/pattern/
bench outputs with the fan on until abort, failure, timeout (120 s
manifest / 600 s image), or disconnect; STOP stays allowed and does not
clear the inhibit. APPLY is one-way and terminal for the boot: expect
the link to drop, reconnect, and prove the result by re-reading INFO.
Warn the operator to keep power connected through apply. Residual items remain open in
TODO.md. Release timing was proven on the reference unit
2026-12-15; that is not a claim about any other unit.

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
  (`02 64 EE 02 20 4E 08` in the default build; last byte `0C` in a
  vacuum-sensor build), write PUMP/VALVE, and watch STATUS. Verify D3
  idles at 0 (pump off), D11 idles LOW (no coil), D12 sits HIGH,
  D13 LOW, D9/D8 LOW (brakes released), and D7 LOW from boot
  (relay released, fan running) until the machine has been fully idle
  past the cooldown tail.
- PWM frequency on D3 is the core default, which the L298P accepts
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
`screen /dev/ttyACM0 115200` (your node will differ). Bench mode prints nothing on its own:
the status summary appears only when you send the `s` command, one
line per request:

```
STATUS pump=0% mode=off coil=off fan=on flags=0x00 uptime=12s
```

Commands (one per line), `v` matching the VALVE protocol exactly:

| Command | Effect |
| ------- | ------ |
| `p N` | Pump duty 0–100 (clamp and slew apply) |
| `v 0` | Off/hold (both coils off, no release) |
| `v 1` / `v 2` / `v 3` | Suction / blow / auto suction-blow |
| `f 0` / `f 1` | Fan override off / on (until bench exit) |
| `pair` | Open the 180 s pairing window (spec 005; a new host may bond) |
| `pair clear` | Wipe all bonds; the next boot reopens the first-run window |
| `s` / `i` | Status now / firmware identity (read-only; `i` includes the bond count) |
| `x` | Release if trapped, else stop; exit bench mode |

Every interlock stays active, the dead-man is 30 s in bench mode, and
bench mode governs the dead-man source if BLE is also up. During a
release only `s`/`i` answer; commands are ignored. Status is printed
only on `s`, never periodically.

**Power-on checks:** fan spins, pump silent, no solenoid click, and
no boot blow. Coils-off is hold: do not expect the barb to breathe
freely, and treat power-loss trapped vacuum as the open manual
dump/relief item it is.

### Motor shield bench notes

- **Release check (do this on your unit):** hold vacuum, then
  STOP/`x` and time the 2 s yellow blow at 100% pump physically.
  Proven on the reference unit 2026-12-15; your pneumatics are yours
  to prove, and the blow-clear dose versus grip is still unmeasured
  (TODO.md).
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
