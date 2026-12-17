# MILKER-UNO — BLE Integration Guide

For a third-party integrator building a client (host app) that drives
the MILKER-UNO. Everything here is cross-checked against the firmware
source (`firmware/milker_uno_r4/milker_uno_r4.ino` and `milker_actuator.h`, spec 003), which is the
authority where any document and the code disagree. The firmware's
own reference is [../firmware/README.md](../firmware/README.md);
EdgeLab is the reference client.

The device is a **dumb actuator with interlocks**. Your client owns
all session logic; the device applies commanded pump duty and valve
state, enforces the limits in §5 no matter what you send, and streams
status. Commands are state, not events: re-sending the same values is
always safe, and is in fact required (§6).

## 1. Device identity and discovery

| Item | Value |
| ---- | ----- |
| Advertised local name | `MILKER-UNO` |
| Advertised service | `9e731000-4b1e-4f6a-b3c2-1a5d8e0f7201` |
| Radio | BLE only (the firmware never starts WiFi) |

Match advertisements by **name or by the service UUID** — the UUID
match keeps the device findable even if a future build renames it.
There is no pairing secret and no authentication: **any BLE client in
radio range can command the device.** The firmware interlocks (§5)
still apply, but they are limits, not access control. Power the device
off when not in use; see [../SAFETY.md](../SAFETY.md) and
[../SECURITY.md](../SECURITY.md).

## 2. GATT service

One custom service, `9e731000-4b1e-4f6a-b3c2-1a5d8e0f7201`. All
multi-byte integers are **little-endian**.

| Role | UUID | Properties (as declared in firmware) | Payload |
| ---- | ---- | ------------------------------------ | ------- |
| CAPS | `9e731000-4b1e-4f6a-b3c2-1a5d8e0f7202` | Read | 7 bytes |
| PUMP | `9e731000-4b1e-4f6a-b3c2-1a5d8e0f7203` | Write | 1 byte |
| VALVE | `9e731000-4b1e-4f6a-b3c2-1a5d8e0f7204` | Write | 1 byte |
| PATTERN | `9e731000-4b1e-4f6a-b3c2-1a5d8e0f7205` | Write | 4 bytes |
| STOP | `9e731000-4b1e-4f6a-b3c2-1a5d8e0f7206` | Write | 1 byte (value ignored) |
| STATUS | `9e731000-4b1e-4f6a-b3c2-1a5d8e0f7207` | Notify | 14 bytes |
| INFO | `9e731000-4b1e-4f6a-b3c2-1a5d8e0f7208` | Read | 32 bytes (§10) |
| UPDATE | `9e731000-4b1e-4f6a-b3c2-1a5d8e0f7209` | Write | max 72 bytes (§10) |
| UPDATE_STATUS | `9e731000-4b1e-4f6a-b3c2-1a5d8e0f720a` | Read | 24 bytes (§10) |

A note on write flavor: the four command characteristics declare
both the GATT **write** and **write-without-response** properties,
and the firmware acts on the write event either way. Use write
requests if your stack offers the choice and you want delivery
confirmation; write-without-response (EdgeLab's control-write class)
is equally supported.

## 3. CAPS — the limits handshake (read, 7 bytes)

Read CAPS after connecting and before driving anything. Protocol v2:

| Byte | Field | Default |
| ---- | ----- | ------- |
| 0 | Protocol version | 2 |
| 1 | Max pump duty % | 100 |
| 2–3 | Dead-man ms, uint16 LE | 750 |
| 4–5 | Max continuous suction ms, uint16 LE | 20000 |
| 6 | Flags: 0x04 vacuum sensor fitted, 0x08 active suction/blow release capable | 0x08 |

Default bytes `02 64 EE 02 20 4E 08`; a sensor build ends `0C`.
0x01/0x02 are retired and always 0. Parse CAPS every connect.

## 4. Commands

Hardware, proven 2026-12-11 twice by manual selection: red coil =
suction, yellow = blow/pressure, mutually exclusive. **No passive
vent is proven. Coils-off is hold, not a release.**

### PUMP — 1 byte
Duty 0–100, clamped to 100, slewed 50 points per 100 ms.

### VALVE — 1 byte
0 = off/hold (both coils off, no release), 1 = suction, 2 = blow,
3 = auto suction-blow. Unknown bytes become 0, never suction.

### PATTERN — 4 bytes
Period u16 LE, suction ms u16 LE.
`period=clamp(period,400,30000)`;
`suction=clamp(suction, max(100,period-10000), min(20000,period-100))`.
Auto starts on suction, alternates suction/blow, never off. Defaults
4000/2000. Writing a *changed* PATTERN in auto restarts the phase on
suction; an identical PATTERN (compared after clamping) and an
identical VALVE auto write are idempotent: they feed the dead-man and
never restart the phase (spec 004). Entering auto from another mode
still starts on suction.

### STOP — any byte
If vacuum may be trapped, a nonblocking 2 s yellow blow with the pump
overridden to 100%, then all off; otherwise all off immediately.
Host commands during a release are ignored, STOP never cancels it,
and the release is exempt from pump/blow limits. STOP acknowledges a
latched running-open fault. Manual blow and the timed product release
were proven on the reference unit 2026-12-15.

## 5. Interlocks

Priority: emergency release > lockouts/limits > host commands.
Vacuum-possibly-trapped is set when suction is energized and cleared
only after at least 2 s continuous blow.

| Interlock | Behavior |
| --------- | -------- |
| Suction 20 s continuous | Release, then 2 s suction lockout (0x04) |
| Blow 10 s continuous | Coil and mode off |
| Pump 180 s continuous | Release first if trapped, then 15 s lockout (0x02) |
| Running-open (sensor) | Latch 0x01, release if trapped, STOP acknowledges |
| Fan | Activity/release plus 90 s tail; not BLE-controllable |

Lockout flags set at the trip; a post-release lockout's duration
starts when the release ends. Boot/reset is outputs off with no boot
blow; power-loss trapped vacuum and manual dump/relief are residual
hardware items.

## 6. The dead-man contract

Write PUMP, VALVE, PATTERN, or STOP inside the CAPS window (750 ms)
while anything is active **or vacuum may be trapped** — trapped hold
counts. EdgeLab refreshes every 250 ms by re-writing PUMP duty only.
Expiry and BLE disconnect run the active release if trapped, else all off. Commands during a
release are ignored and do not feed the dead-man; wait for STATUS.

## 7. STATUS — telemetry (notify, 14 bytes)

On change and at least every 500 ms while connected.

| Byte | Field |
| ---- | ----- |
| 0 | Actual pump % |
| 1 | Commanded mode 0–3 (0 during emergency release) |
| 2 | Fan 0/1 |
| 3 | 0x01 running-open, 0x02 pump lockout, 0x04 suction lockout, 0x08 release active, 0x10 vacuum possibly trapped |
| 4–7 | Uptime s, uint32 LE |
| 8–9 | Vacuum kPa × 10, uint16 LE (0 without a sensor) |
| 10 | Actual coil: 0 off, 1 suction, 2 blow |
| 11–13 | Reserved 0 |

## 8. Connect sequence

1. Match name `MILKER-UNO` or the service UUID.
2. Connect, discover the service; refuse an incomplete service or bad CAPS.
3. Read and parse CAPS (expect protocol 2 for this guide).
4. Subscribe to STATUS.
5. Drive and refresh inside the dead-man window while active or trapped.
6. To end, write STOP and wait out any release in STATUS, then disconnect.

## 9. Minimal client checklist

- [ ] CAPS parsed before the first command; protocol checked
- [ ] Coils-off treated as hold, never as a release
- [ ] Refresh running while active **or possibly trapped** (0x10)
- [ ] Release (0x08) surfaced; no commands expected to land during it
- [ ] Lockouts 0x02/0x04 and running-open 0x01 surfaced, not swallowed
- [ ] Actual coil read from STATUS byte 10, mode from byte 1
- [ ] Vacuum shown only when CAPS 0x04 is set
- [ ] STOP on error paths; confirm outcomes from STATUS

## 10. Firmware identity and signed update (INFO / UPDATE / UPDATE_STATUS)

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
the presence of these characteristics as a working updater until the
a signing key is configured and the gate enabled in a reviewed build.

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
Warn the operator to keep power connected through apply. Product
release timing and the spec 002 hardware proofs remain open; no
physical release timing is claimed.
