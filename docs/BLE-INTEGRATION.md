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

**Authentication (firmware 1.1.0 build 7+, spec 005).** The command
characteristics (PUMP, VALVE, PATTERN) and UPDATE require an
**encrypted link**: LE Secure Connections bonding. On an unencrypted
link those writes are answered with ATT insufficient-encryption and
held unexecuted; your stack is expected to initiate pairing when it
sees that error, and the held write completes once the link is
encrypted. Bonds (up to 4) persist on the device across power
cycles, so pairing is a one-time act per host. The device accepts a
*new* pairing only inside a pairing window: at boot for 180 s while
it holds no bonds, otherwise only after the operator opens a window
from the device's USB bench console (`pair`) — plan your first-run
UX around that, and never pair autonomously without the user's
explicit act. When the host offers numeric comparison, the device
displays the 6-digit code on its bench serial console and the
confirmation happens on your side; a host with no input/output gets
Just Works (encrypted, bonded, no MITM proof). STOP is deliberately
not gated: it is writable on any connected link, because it can
only safe the machine. CAPS, INFO, STATUS, and UPDATE_STATUS are
readable unpaired. Builds before build 7 have no authentication:
any BLE client in radio range can command them. See
[../SECURITY.md](../SECURITY.md) for the full posture and residual
risks.

## 2. GATT service

One custom service, `9e731000-4b1e-4f6a-b3c2-1a5d8e0f7201`. All
multi-byte integers are **little-endian**.

| Role | UUID | Properties (as declared in firmware) | Payload |
| ---- | ---- | ------------------------------------ | ------- |
| CAPS | `9e731000-4b1e-4f6a-b3c2-1a5d8e0f7202` | Read | 7 bytes |
| PUMP | `9e731000-4b1e-4f6a-b3c2-1a5d8e0f7203` | Write, encrypted link required | 1 byte |
| VALVE | `9e731000-4b1e-4f6a-b3c2-1a5d8e0f7204` | Write, encrypted link required | 1 byte |
| PATTERN | `9e731000-4b1e-4f6a-b3c2-1a5d8e0f7205` | Write, encrypted link required | 4 bytes |
| STOP | `9e731000-4b1e-4f6a-b3c2-1a5d8e0f7206` | Write | 1 byte (value ignored) |
| STATUS | `9e731000-4b1e-4f6a-b3c2-1a5d8e0f7207` | Notify | 14 bytes |
| INFO | `9e731000-4b1e-4f6a-b3c2-1a5d8e0f7208` | Read | 32 bytes (§10) |
| UPDATE | `9e731000-4b1e-4f6a-b3c2-1a5d8e0f7209` | Write, encrypted link required | max 72 bytes (§10) |
| UPDATE_STATUS | `9e731000-4b1e-4f6a-b3c2-1a5d8e0f720a` | Read | 24 bytes (§10) |
| REBOOT | `9e731000-4b1e-4f6a-b3c2-1a5d8e0f720b` | Write, gated by bond state (§4) | 1 byte (value ignored) |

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
still starts on suction. A PATTERN write shorter than 4 bytes is
ignored entirely: it changes nothing and does **not** feed the
dead-man. PATTERN is the only length-checked command — PUMP, VALVE,
and STOP are byte characteristics and always carry exactly 1 byte.

### STOP — any byte
If vacuum may be trapped, a nonblocking 2 s yellow blow with the pump
overridden to 100%, then all off; otherwise all off immediately.
Host commands during a release are ignored, STOP never cancels it,
and the release is exempt from pump/blow limits. STOP acknowledges a
latched running-open fault. Manual blow and the timed product release
were proven on the reference unit 2026-12-15.

### REBOOT — any byte (build 8+, spec 006)

A standalone reset on command, outside OTA. The device safes the
machine first (an active release if vacuum may be trapped, else all
off immediately, exactly the STOP paths above) and resets once the
machine is idle, within 3 s at the latest; the boot that follows is
an ordinary boot (outputs off, no boot blow). A REBOOT write is
never a dead-man feed and changes no persistent state.

The gate is dynamic, because it depends on the bond table: while
the device holds **no bonds**, REBOOT is open on any connected
link — that state is the enrollment state, and the boot after the
reset reopens the 180 s first-run pairing window, which is the
command's purpose (remote recovery of a missed first pairing
window). Once **any bond exists**, REBOOT requires the encrypted
link, like the actuation writes — except that the enforcement is a
firmware policy check, not the ATT permission, so a refused write
is answered normally and simply does nothing (no-NAK, below): the
device does not reset. A client that needs certainty watches
STATUS uptime drop or INFO re-read across the expected reset. A
REBOOT write during an update session is dropped; the update path
owns resets while it runs (and APPLY resets the device itself).

No command is ever NAK'd. There is no error characteristic and no
return value on PUMP, VALVE, PATTERN, or STOP: out-of-range values
are clamped or mapped (§4), commands that arrive at the wrong moment
(during a release, during a lockout, during an update session) are
dropped or deferred per §§5–6 and §10, and STATUS is the only
feedback. A client that needs to know whether a command landed reads
STATUS; it never assumes.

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

### Commands during a lockout or latch

A lockout is not a refusal: commands are still accepted and still
feed the dead-man, but the locked output is suppressed until the
lockout expires. Nothing queues up for later; when the lockout ends,
whatever is commanded *then* is what runs.

- **Pump lockout (0x02):** the actual pump is forced to 0 no matter
  what PUMP says. Valve commands are unaffected.
- **Suction lockout (0x04):** a suction request (VALVE 1, or the
  suction phase of auto) drives no coil. Blow is unaffected. STATUS
  byte 1 keeps reporting the commanded mode; byte 10 (actual coil)
  is the truth, and it reads 0.
- **Running-open latch (0x01, sensor builds only):** pump forced to
  0 and both coils off, and it stays that way until a STOP write
  acknowledges the latch. No other command clears it.

## 6. The dead-man contract

Write PUMP, VALVE, PATTERN, or STOP inside the CAPS window (750 ms)
while anything is active **or vacuum may be trapped** — trapped hold
counts. EdgeLab refreshes every 250 ms by re-writing PUMP duty only.
Expiry and BLE disconnect run the active release if trapped, else all off. Commands during a
release are ignored and do not feed the dead-man; wait for STATUS.
When a release finishes, the dead-man restarts from the end of the
release with a fresh full window — you do not inherit whatever was
left of the old one. The dead-man is armed from boot, but expiry
only ever acts on an active or trapped machine, so an idle device
sitting unrefreshed is normal, not a fault.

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
5. **Bond before driving (build 7+).** If this host has never
   bonded, the first command write returns insufficient-encryption:
   initiate pairing (only on the user's explicit act), complete the
   OS pairing flow, and confirm the link is encrypted before
   driving. A new bond is only accepted while the device is in a
   pairing window (§1). A bonded host skips this step: the link
   re-encrypts from the stored bond on reconnect.
6. Drive and refresh inside the dead-man window while active or trapped.
7. To end, write STOP and wait out any release in STATUS, then disconnect.
   STOP works whether or not the link is encrypted.

## 9. Minimal client checklist

- [ ] CAPS parsed before the first command; protocol checked
- [ ] Coils-off treated as hold, never as a release
- [ ] Refresh running while active **or possibly trapped** (0x10)
- [ ] Release (0x08) surfaced; no commands expected to land during it
- [ ] Lockouts 0x02/0x04 and running-open 0x01 surfaced, not swallowed
- [ ] Lockouts treated as suppression, not refusal: commands keep
      feeding the dead-man while the locked output stays off, and
      nothing is queued for when the lockout expires
- [ ] Actual coil read from STATUS byte 10, mode from byte 1
- [ ] Vacuum shown only when CAPS 0x04 is set
- [ ] STOP on error paths; confirm outcomes from STATUS
- [ ] Insufficient-encryption on a command write treated as
      "pairing required" (a distinct, user-actionable state), never
      as a generic link failure; pairing initiated only on the
      user's explicit act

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

UPDATE writes additionally require the encrypted link (spec 005,
§1) on top of everything below.

**Default builds refuse updates.** With no public key configured and
the bridge-filesystem hardware-proof gate closed, INFO capability bit
0x04 is clear and BEGIN fails with error 4 (unconfigured). Do not treat
the presence of these characteristics as a working updater until the
a signing key is configured and the gate enabled in a reviewed build.

- **INFO** (read, exactly 32 bytes):

  | Bytes | Field |
  | ----- | ----- |
  | 0 | Schema, 1 |
  | 1 | Capability bits: 0x01 staged update implemented, 0x02 signature required, 0x04 configured/apply enabled, 0x08 USB recovery documented |
  | 2–4 | Firmware version: major, minor, patch |
  | 5 | Reserved 0 |
  | 6–9 | Monotonic build, uint32 LE |
  | 10–13 | Target ID, uint32 LE: `0x23411002` (591466498) |
  | 14–21 | Build ID, 8 bytes (ASCII hex if supplied at build time, else all zero) |
  | 22–23 | Actuator protocol, uint16 LE: 2 |
  | 24–25 | Max chunk payload, uint16 LE: 64 |
  | 26–27 | Update protocol, uint16 LE: 1 |
  | 28–31 | Reserved 0 |

- **UPDATE_STATUS** (read, exactly 24 bytes, poll only — there is no
  notify; poll it after every UPDATE command):

  | Bytes | Field |
  | ----- | ----- |
  | 0 | Schema, 1 |
  | 1 | State: 0 idle, 1 receiving-manifest, 2 receiving-image, 3 verifying, 4 ready, 5 applying, 6 failed (7 is reserved and never emitted) |
  | 2 | Error: 0 none, 1 malformed, 2 too-large, 3 active-output, 4 unconfigured, 5 bad-signature, 6 downgrade-or-same, 7 bad-target, 8 bad-offset, 9 storage, 10 hash, 11 size, 12 timeout, 13 disconnected, 14 internal, 15 bad-state |
  | 3 | Flags: 0x01 outputs inhibited, 0x02 configured, 0x04 staged image verified |
  | 4–7 | Next expected image offset, uint32 LE |
  | 8–11 | Total image size, uint32 LE (0 until a manifest commits) |
  | 12–15 | Target build, uint32 LE (0 until a manifest commits) |
  | 16–19 | Manifest package bytes received, uint32 LE |
  | 20–23 | Reserved 0 |

- **UPDATE** (write, max 72 bytes). Byte 0 is the command; the rest
  is fixed per command:

  | Command | Byte 0 | Remaining bytes | Total |
  | ------- | ------ | --------------- | ----- |
  | BEGIN_MANIFEST | 0x01 | Package length uint16 LE (= 144) at 1–2, package CRC32 uint32 LE at 3–6 | 7 |
  | MANIFEST_DATA | 0x02 | Offset uint16 LE at 1–2, then 1–64 payload bytes | 4–67 |
  | COMMIT_MANIFEST | 0x03 | — | 1 |
  | IMAGE_DATA | 0x04 | Offset uint32 LE at 1–4, then 1–64 payload bytes | 6–69 |
  | FINISH | 0x05 | — | 1 |
  | APPLY | 0x06 | Target build uint32 LE at 1–4 (must match the committed manifest) | 5 |
  | ABORT | 0x07 | — | 1 |
  | CLEAR | 0x08 | — | 1 (only from idle or failed) |

  Payloads are 1–64 bytes, sender's choice: a client on a small
  negotiated MTU can use small chunks throughout, and nothing in the
  protocol requires a 72-byte write except a full-size data chunk.
  Offsets are strictly sequential; a chunk at any other offset is
  refused with error 8 and the session survives (below).

  The manifest package is exactly 144 bytes: an 80-byte manifest plus
  a 64-byte raw ECDSA P-256 signature (r||s) over the SHA-256 of the
  manifest. The manifest itself:

  | Bytes | Field |
  | ----- | ----- |
  | 0–3 | Magic `MFM1` |
  | 4 | Schema, 1 |
  | 5 | Flags, 0 (nonzero is refused) |
  | 6–7 | Manifest length, uint16 LE: 80 |
  | 8–11 | Target ID, uint32 LE: `0x23411002` (591466498) |
  | 12–14 | Firmware version: major, minor, patch |
  | 15 | Reserved 0 |
  | 16–19 | Build, uint32 LE (must be strictly greater than the running build) |
  | 20–23 | Image size, uint32 LE (1 to 122880) |
  | 24–27 | Manifest protocol, uint32 LE: 1 |
  | 28–59 | SHA-256 of the raw image, 32 bytes |
  | 60–63 | Minimum bridge version: must be 0 in v1 (nonzero is refused as malformed, never silently ignored) |
  | 64–67 | Created unix time, uint32 LE (informational, not validated) |
  | 68–75 | Build ID, 8 bytes |
  | 76–79 | Reserved 0 |

  At COMMIT_MANIFEST the checks run in this order: package CRC32
  (error 10), manifest structure (error 1), signature (error 5),
  then semantics — target (7), protocol field (1), size (11 for 0,
  2 over the ceiling), build strictly increasing (6). The signature
  is verified before any image data is accepted. FINISH checks the
  received size and the streaming SHA-256 against the signed hash.

  **Error behaviour.** Two classes. *Recoverable* errors set the
  error field and keep the session: a chunk at the wrong offset (8),
  a size error from an early COMMIT or FINISH or an overrunning
  chunk (11), a malformed write inside a session (1), and a command
  in the wrong state (15) — fix the step and continue. *Terminal*
  failures move the state to failed (6) and latch the diagnosis:
  BEGIN refused as unconfigured (4) or on an active machine (3),
  CRC/signature/hash failures (10/5/10), a manifest refused at
  COMMIT (1/7/2/11/6), storage failure (9), inactivity timeout (12:
  120 s while receiving the manifest, 600 s afterwards), and
  disconnect mid-session (13). In failed, only BEGIN, ABORT, and
  CLEAR are acted on — trailing chunks from a host that has not
  polled yet cannot overwrite the real error. ABORT returns to idle
  from any state except applying, where it is refused (15) and the
  apply runs to its reset. Any UPDATE write, even a malformed one,
  counts as activity against the inactivity timeouts.

Safety: BEGIN is refused when active, releasing, or trapped, or in
bench mode. The signed manifest protocol field and catalog stay 1;
only the INFO actuator field and BEGIN conditions changed in v2.
An accepted session safes the machine and inhibits pump/valve/pattern/
bench outputs with the fan on until abort, failure, timeout (120 s
manifest / 600 s image), or disconnect; STOP stays allowed and does not
clear the inhibit. On the wire that means PUMP, VALVE, and PATTERN
writes during a session still feed the dead-man but are otherwise
ignored — they neither drive outputs nor end the session. APPLY is one-way and terminal for the boot: expect
the link to drop, reconnect, and prove the result by re-reading INFO.
Warn the operator to keep power connected through apply. Product
release timing and the spec 002 hardware proofs remain open; no
physical release timing is claimed.
