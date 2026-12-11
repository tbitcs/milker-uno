# MILKER-UNO — BLE Integration Guide

For a third-party integrator building a client (host app) that drives
the MILKER-UNO. Everything here is cross-checked against the firmware
source (`firmware/milker_uno_r4/milker_uno_r4.ino`), which is the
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
There is no pairing secret; the safety model does not depend on one
(the interlocks are in the firmware, §5).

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

Read CAPS **after connecting and before driving anything**. It is
fixed for the life of the firmware build and is generated from the
same constants that enforce the limits, so the values you read are
the values in force.

| Byte | Field | Default build |
| ---- | ----- | ------------- |
| 0 | Protocol version | `1` |
| 1 | Max pump duty, percent | `85` |
| 2–3 | Dead-man timeout, ms (uint16 LE) | `750` |
| 4–5 | Max continuous valve apply, ms (uint16 LE) | `20000` |
| 6 | Channel flags (bitfield below) | `0x00` |

Byte 6 flags:

| Bit | Mask | Meaning |
| --- | ---- | ------- |
| 0 | 0x01 | Retired (was EMG present) — always 0 |
| 1 | 0x02 | Retired (was aux pressure present) — always 0 |
| 2 | 0x04 | I2C vacuum sensor enabled in this build |

Default build CAPS, for a sanity check: `01 55 EE 02 20 4E 00`
(a vacuum-sensor build ends in `04` instead of `00`).

Never hard-code the limits in your client. A reflash can change them
(they are compile-time constants), and CAPS is how you learn the new
values — parse it every connect.

## 4. Commands

### PUMP — write, 1 byte

Commanded pump duty, **0–100 percent**. Values above the CAPS max
duty are **clamped, not rejected** — writing 100 to a default build
commands 85. Writing PUMP refreshes the dead-man timer (§6). The
applied duty slews toward the command (§5); read the actual duty in
STATUS byte 0, not from what you sent.

### VALVE — write, 1 byte

| Value | Meaning |
| ----- | ------- |
| 0 | Vent (the safe state) |
| 1 | Apply vacuum |
| 2 | Auto-cycle using the PATTERN characteristic |
| any other | Treated as 0 (vent) |

Writing VALVE refreshes the dead-man timer.

### PATTERN — write, 4 bytes

| Byte | Field |
| ---- | ----- |
| 0–1 | Cycle period, ms (uint16 LE) |
| 2–3 | Apply-time per cycle, ms (uint16 LE) |

Firmware-side sanitation, applied silently: period is floored at
100 ms; apply-time is clamped to the period and to the CAPS max
valve apply. Defaults at boot: period 4000 ms, apply 2000 ms.
Writing PATTERN while in auto-cycle mode restarts the cycle phase.
Writing PATTERN refreshes the dead-man timer.

### STOP — write, 1 byte (value ignored)

Immediate, no slew: pump duty to 0, valve to vent, auto-cycle
cleared. STOP also acknowledges and clears a latched running-open
fault (STATUS bit 0x01, sensor builds only). Writing STOP refreshes
the dead-man timer. Send STOP on any client-side error path and
before disconnecting if you can; note the device safes itself on
disconnect anyway (§6).

## 5. Interlocks your client must respect

These are enforced in firmware. Your client cannot exceed them, but
a well-behaved client plans around them instead of discovering them:

| Interlock | Value (default build) | Client-visible behavior |
| --------- | --------------------- | ----------------------- |
| Duty ceiling | 85% (from CAPS byte 1) | Commands clamp; STATUS byte 0 never exceeds it |
| Slew limit | 50 percentage points per 100 ms | Applied duty ramps (0→85 in ~170 ms); STATUS byte 0 lags the command briefly. STOP / dead-man / disconnect / faults bypass the ramp |
| Max pump run | 180 s at any duty > 0 | Forced stop, command cleared, then a **15 s lockout** with the pump held at 0 and STATUS fault bit 0x02 set. Do not interpret the lockout as a link failure |
| Max valve apply | 20 s (from CAPS bytes 4–5) | Forced vent for **at least 2 s**; STATUS fault bit 0x04 set during the window; apply commands are ignored until it ends. Applies to continuous apply in auto-cycle too |
| Dead-man | 750 ms (from CAPS bytes 2–3) | §6 |
| Fan | automatic | Runs during pump/valve activity plus a 90 s cooldown tail, then is held off. Not client-controllable over BLE |

Sensor builds (`VACUUM_SENSOR`) add one more: pump at ≥70% for over
3 s with measured vacuum under 2 kPa latches the running-open fault
(bit 0x01) — pump stopped, valve vented, until a STOP write
acknowledges it.

## 6. The dead-man contract

This is the one obligation that will bite you if you skip it.

- While connected, the device must receive a write to **PUMP, VALVE,
  PATTERN, or STOP** at least once every **dead-man window** (CAPS
  bytes 2–3; 750 ms in the default build).
- If the window expires, the firmware safes itself on its own: pump
  0, valve vented, auto-cycle cleared. No notification is promised
  before it happens; you observe it in STATUS.
- A repeated write of the current value is a valid refresh. The
  intended pattern is: **while any commanded output is nonzero,
  re-write the commanded state on a fixed cadence comfortably inside
  the window.** EdgeLab, the reference client, re-writes every
  **250 ms** (one third of the window) and stops refreshing when the
  commanded output returns to zero, on STOP, and on disconnect.
- On BLE disconnect the device safes itself **immediately** — the
  dead-man does not need to expire. No client action is needed or
  possible after the link drops.

Design your refresh loop around the CAPS value you actually read,
not the 750 ms default.

## 7. STATUS — telemetry (notify, 14 bytes)

Subscribe after the CAPS handshake. The device notifies on any
change, and at least every **500 ms** while connected.

| Byte | Field |
| ---- | ----- |
| 0 | Pump duty actually applied, percent (post-clamp, post-slew) |
| 1 | Valve mode: 0 = vent, 1 = apply, 2 = auto-cycle (the commanded mode; in auto-cycle the physical output follows PATTERN) |
| 2 | Fan state: 0 = off, 1 = on |
| 3 | Fault / flag bits (below) |
| 4–7 | Uptime, seconds since boot (uint32 LE) |
| 8–9 | Vacuum, kPa × 10 (uint16 LE). **0 when no sensor is fitted/enabled** — check CAPS byte 6 bit 2 before treating 0 as a real reading |
| 10–11 | Reserved, always 0 (formerly EMG envelope; kept for layout stability) |
| 12–13 | Reserved, always 0 (formerly aux pressure; kept for layout stability) |

Byte 3 fault / flag bits:

| Bit | Mask | Meaning |
| --- | ---- | ------- |
| 0 | 0x01 | Running-open fault latched (sensor builds only). Write STOP to clear |
| 1 | 0x02 | Pump in post-overrun lockout (15 s) |
| 2 | 0x04 | Valve in forced-vent window after a max-length apply |
| 3 | 0x08 | Retired (was aux pressure saturated) — never set |

## 8. Connect sequence

1. Scan; match the advertisement by name `MILKER-UNO` or by the
   service UUID.
2. Connect and discover the service and all six characteristics.
   If the service is incomplete or CAPS is malformed, **refuse to
   drive the device** (the reference client treats an incomplete
   service or a bad CAPS read as a failed handshake, not a degraded
   one).
3. Read CAPS. Parse the limits; size your UI and refresh cadence
   from them.
4. Subscribe to STATUS notifications.
5. Drive: write PUMP / VALVE / PATTERN as your session logic
   dictates, refreshing commanded state inside the dead-man window
   for as long as any output is nonzero.
6. To end: write STOP, then disconnect. (Disconnect alone is safe —
   the device safes itself — but STOP first is the clean habit.)

## 9. Minimal client checklist

- [ ] Advertisement matched by name or service UUID
- [ ] CAPS read and parsed **before** the first command write
- [ ] Duty commands clamped client-side to the CAPS max (the device
      clamps too, but your UI should not promise 100% it cannot have)
- [ ] Refresh loop running inside the CAPS dead-man window whenever
      commanded output is nonzero
- [ ] STATUS subscribed; fault bits surfaced to the user, not
      swallowed (0x02 lockout and 0x04 forced vent are normal
      interlock events, not errors)
- [ ] Vacuum reading only displayed when CAPS byte 6 bit 2 is set
- [ ] STOP written on error paths and before a planned disconnect
- [ ] No assumption that a write was applied: confirm from STATUS

## 10. Firmware identity and signed update (INFO / UPDATE / UPDATE_STATUS)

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
