# Spec 005: BLE authentication (bonded, encrypted command link)

Tier 2 standard project work (firmware security feature + client
coordination). Owner permission 2026-12-22: build and bench proof
only; the flash to the live device is a separate owner decision.
Task-list item E4. Until now the BLE link has been unauthenticated
(SECURITY.md): any client in radio range could write PUMP, VALVE,
PATTERN, or UPDATE to a powered device. The firmware interlocks and
the dead-man bound what a command can do, but they are limits, not
access control. This spec adds access control without touching the
safety contract.

## Design decision (recorded, not left open by the records)

The records named the requirement (TODO.md: "A design must not break
the dead-man or make STOP harder to send") but no method. The method
chosen here is **LE Secure Connections bonding**, implemented by the
pinned ArduinoBLE 2.1.1 host stack (core 1.5.1), with enforcement at
the ATT layer and a physical-presence pairing window:

1. **Encryption-gated characteristics.** PUMP (7203), VALVE (7204),
   PATTERN (7205), and UPDATE (7209) carry the `BLEEncryption`
   permission. In ArduinoBLE 2.1.1's ATT server (utility/ATT.cpp),
   a read or write of such a characteristic on an unencrypted link
   is answered `ATT_ECODE_INSUFF_ENC` and the request is *held*, not
   executed; it completes only if the link becomes encrypted, and is
   dropped with the link otherwise. Centrals (BlueZ, Windows, macOS)
   answer insufficient-encryption by initiating pairing. CAPS, INFO,
   STATUS (including its CCCD), UPDATE_STATUS, and STOP keep their
   current permissions; see requirement R-5 for why STOP is open.
2. **Secure Connections pairing.** The library's SMP always sets the
   SC and MITM bits in its AuthReq and implements the SC exchange
   (ECDH public key, DHKey check, f5/f6 LTK derivation;
   utility/L2CAPSignaling.cpp, utility/HCI.cpp, read at 2.1.1 during
   this design). Bonding is offered only when all four bond-storage
   callbacks are registered, which this firmware does (R-3).
3. **Association model.** The firmware registers a display callback
   that prints the 6-digit numeric-comparison code on the bench
   serial console, so the library advertises DisplayOnly. A central
   with a keyboard+display (the tower's BlueZ agent, a phone, a
   desktop OS dialog) therefore gets **numeric comparison**, with
   the confirmation on the central side; the device never blocks its
   loop waiting for a device-side confirm (no binary-confirm callback
   is registered). A central with no input/output falls back to
   **Just Works**: still Secure Connections encryption and a bond,
   but no MITM authentication. That fallback is a stated residual
   risk (Open risks), not a silent property.
4. **Bond storage.** LTK and IRK records persist in the RA4M1 data
   flash through the core 1.5.1 EEPROM library, as one integrity-
   checked image owned by the pure header `milker_bond.h`
   (host-tested). Capacity is 4 bonds. A record is created only by a
   completed pairing inside an open pairing window; when the table
   is full, completing a new bond inside a window evicts the oldest
   record. A corrupt image decodes to an empty table (fail closed:
   no stored keys, no encrypted reconnect, re-pairing required), it
   never decodes to a partial or guessed key.
5. **Pairing window (physical presence).** ArduinoBLE enables
   pairing by default (`_pairing_enabled` initialises to 1), so this
   firmware manages it explicitly: `BLE.setPairable(NO)` at setup,
   and pairable only while a window is open:
   - if the bond table is empty (first run, or after a corrupt-image
     reset), a window opens at boot for 180 s;
   - otherwise a window opens only on the bench serial command
     `pair` (bench mode, USB attached: physical presence at the
     device), for 180 s;
   - a window closes when a bond completes or when it times out.
   Known bonds reconnect and re-encrypt at any time; re-encryption
   is not pairing and is never window-gated.

## Pairing UX consequences (owner-visible at the flash decision)

- **EdgeLab / tower bridge (the normal path).** BlueZ holds the bond
  on the tower side. First connect after the flash: the first
  command write returns insufficient-encryption, the bridge surfaces
  a typed `pairing_required` error (it never pairs on its own;
  BLE-PAIR-001's explicit-only rule), and the owner pairs explicitly
  (the app's pair action, or `bluetoothctl` once). BlueZ needs a
  registered pairing agent to complete pairing; the desktop session
  provides one, and the flash plan includes proving this leg before
  any session depends on it. The device must be inside a pairing
  window for that first bond: power-cycle it (empty-table boot
  window does not apply once a bond exists, so the *first* pairing
  after the flash is the easy one; later re-pairing of a new host
  needs the bench `pair` command with USB attached).
- **Numeric comparison, when offered, is confirmed on the host
  screen.** The same 6-digit code prints on the bench serial if a
  terminal happens to be attached; nothing on the device waits for
  the owner to read it there.
- **Losing a bond is recoverable, never bricking.** If the tower
  forgets its side (OS reinstall, `bluetoothctl remove`), the device
  still holds its record; the bench `pair` window plus a fresh host
  pairing restores control. If the device's table is corrupt or
  full of stale hosts, the bench offers `pair clear` (bench mode)
  which wipes the table; the next boot then opens the first-run
  window. STOP, telemetry, and identity reads work on any connected
  link throughout, paired or not.
- **Power cycles do not need re-pairing.** Bonds persist in data
  flash across resets and power loss; the rocker-off/rocker-on
  session rhythm is unchanged for a bonded host.

## Requirements

- **R-1** PUMP, VALVE, PATTERN, and UPDATE writes take effect only
  on an encrypted link, enforced by the `BLEEncryption` ATT
  permission in the pinned stack, not by callback-side checks alone.
- **R-2** Pairing is LE Secure Connections with bonding; the
  firmware registers the display callback (DisplayOnly) and all four
  bond-storage callbacks before advertising starts.
- **R-3** Bonds persist across reset/power loss in a single
  integrity-checked EEPROM image (magic, version, CRC); decode
  failure yields an empty table. Capacity 4, oldest-first eviction,
  eviction only as part of completing a new bond inside a window.
- **R-4** Pairing is accepted only inside a pairing window
  (first-run boot window when the table is empty; bench `pair`
  otherwise). Outside a window the device refuses pairing
  (`setPairable(NO)`), while bonded reconnect/re-encryption always
  works.
- **R-5** STOP stays writable on any connected link, encrypted or
  not: STOP can only safe the machine, and the standing rule is
  that authentication must never make STOP harder to send. CAPS,
  INFO, STATUS notify, and UPDATE_STATUS stay readable on any
  connected link (identity and telemetry are not actuation). The
  dead-man, disconnect release, interlocks, bench console, and the
  OTA signature gates are byte-for-byte unchanged in behaviour;
  pairing and encryption state never feed the dead-man and never
  extend or shorten any timer.
- **R-6** The OTA update path additionally requires the encrypted
  link (R-1 covers UPDATE), on top of the existing ECDSA signature,
  monotonic build, and configured-gate rules, which are unchanged.
  Default source builds (OTA gate closed) get the same BLE
  authentication; it is product behaviour, not a release gate.
- **R-7** Actuator protocol stays v2: CAPS bytes, STATUS layout,
  INFO layout, UUIDs, and payload formats are unchanged. A client
  learns that authentication exists from the ATT behaviour and from
  the updated client documentation, not from a protocol bump.
- **R-8 (client, EdgeLab)** The tower bridge maps an
  insufficient-encryption/authentication GATT failure to the typed
  error `pairing_required` (never a generic os_error the app cannot
  act on), never initiates pairing autonomously, and the Milker
  lease classifies that error distinctly from link failure (the
  lease pauses and reports; it does not treat it as a dropped link
  or a dead-man event). The app surfaces `pairing_required` as a
  distinct link error so the owner can pair explicitly through the
  existing pair operation. Client changes ship coordinated with the
  flash, never before it deploys on its own.

## Test cases

- TC-AUTH-01 Bond store: put/find by address, IRK identity listing
  for RPA resolution, refresh-in-place, capacity-4 oldest eviction,
  remove, clear. tests/host/test_milker_bond.cpp
- TC-AUTH-02 Persistence image: encode/decode round trip is exact;
  bad magic, bad version, bad CRC, and truncated images all decode
  to an empty table; a record without an LTK is never listed as a
  usable bond. tests/host/test_milker_bond.cpp
- TC-AUTH-03 Pairing window policy (simulated peer script): window
  closed -> pairing refused at the policy level; empty table ->
  boot window open, closes on first completed bond and on timeout;
  non-empty table -> no boot window, bench-open only; a completed
  bond outside a window is impossible in the state machine (store
  callbacks only complete records the window admitted).
  tests/host/test_milker_bond.cpp
- TC-AUTH-04 Enforcement matrix: the pure policy names exactly
  PUMP/VALVE/PATTERN/UPDATE as encryption-required and STOP/CAPS/
  INFO/STATUS/UPDATE_STATUS as open; the sketch's characteristic
  declarations match the matrix (BLEEncryption on exactly those
  four, absent from STOP). tests/host/test_milker_bond.cpp +
  tests/host/test_consistency.py
- TC-AUTH-05 Sketch wiring (static): setPairable(NO) at setup,
  display + four storage callbacks registered, bench `pair` and
  `pair clear` present, EEPROM image load before advertising,
  window serviced in loop(). tests/host/test_consistency.py
- TC-AUTH-06 Full host suite `sh tests/host/run.sh` green; sketch
  compiles with the pinned toolchain in both the default
  configuration and the configured OTA-gate configuration.
- TC-AUTH-07 (client) Bridge: a BlueZ insufficient-encryption write
  failure surfaces as `pairing_required`; the fake backend can
  simulate it; the lease pauses on it without a dead-man event and
  resumes after an explicit pair. EdgeLab bridge tests.
- TC-AUTH-08 (flash-day, NOT claimed by this build) On-air proof on
  the real unit: pair from the bridge host inside the window,
  numeric comparison or Just Works as the host offers, command
  writes refused before bonding and accepted after, STOP accepted
  on an unpaired link, bonded reconnect after a device power cycle
  with no window, pairing refused outside a window.

## Amendment 2026-12-22 (build 10): SMP confirm corruption in the pinned stack — vendored patch

Build 9's bench gate (specs/006-reboot-command/
BUILD9-GATE-2026-12-22.md) failed at the pairing leg: BlueZ
rejected the device's LE Secure Connections Pairing Confirm on
every attempt (Pairing Failed, reason 0x04 "Confirm value
failed"). Root cause, proven byte-exact against two retained
btmon captures (BUILD10-GATE-2026-12-22.md in this folder):

- The stack's f4 computation itself is spec-correct. Modelled
  exactly (HCI.cpp input assembly, btct AES-CMAC over the
  controller LE Encrypt path, output reversal), it reproduces
  the Bluetooth f4 value (Linux `smp_f4` semantics) for both
  captured exchanges.
- The defect is in `HCIClass` command-response handling:
  `_cmdResponse` was a pointer into the shared receive buffer
  `_recvBuffer`. `sendCommand()` returns as soon as a `poll()`
  drain sees the command-complete opcode, but that same drain
  first processes any further inbound packets into `_recvBuffer`.
  `leEncrypt()` then copies its ciphertext out of the
  overwriting packet. The f4 CMAC runs six sequential LE Encrypt
  round trips over the UNO R4 WiFi modem transport (~190 ms),
  and the central's concurrent GATT discovery traffic lands in
  the buffer mid-computation. In capture btmon4 the final AES
  read was overwritten by an ATT Read By Group Type request
  (bytes `_recvBuffer[7..16)` = CID + PDU) and the transmitted
  confirm was that packet's bytes followed by the 7 surviving
  true bytes; in btmon3 a block-3 read was overwritten by an ATT
  Read By Type request and the final read's first byte by a
  Number-of-Completed-Packets event. The stock model with this
  overwrite reproduces both transmitted (wrong) confirms byte
  for byte; the uncorrupted computation matches the spec value
  for both. The same race exposed every `_cmdResponse` consumer
  (leRand, f5/f6 via the same AES path, LTK replies).

**R-9** The ArduinoBLE library is vendored into this repo at
`firmware/libraries/ArduinoBLE` (upstream 2.1.1, byte-identical
except the patch set in its `PATCHES/` folder), and
`tools/release.py` builds against the vendored copy only
(arduino-cli `--libraries`), refusing to build unless the
library version is the pinned one and the patched files match
their recorded Git blob OIDs. Patch 0001 is the minimal fix for
the defect above: the command-complete handler snapshots the
return parameters into a dedicated member buffer at event time
and points `_cmdResponse` at the snapshot. No other library
behaviour changes; the f4 formula, key handling, and coordinate
handling are untouched. A future library upgrade re-bases the
patch set (and re-runs TC-AUTH-09) rather than silently dropping
it.

Build 10's gate then convicted a second defect in the same
responder path (patch 0002): pairing completed (BlueZ bonded,
twice) but the device stored no bond (`bonds=0` on the bench
console), so no bond could survive a reset and R-2's
persistence promise failed. Upstream stores the LTK only in
the Identity Address distribution handler, but a central that
negotiates no initiator IdKey distribution never sends that
message: BlueZ with a public address offers initiator
distribution 0x0d (no IdKey), the stack's pairing response
forces 0x02 for both fields, and the negotiated initiator
distribution is therefore 0x00 (btmon-traced). In LE Secure
Connections the LTK is derived (f5), not distributed. Patch
0002 stores it at pairing completion (the encryption-change
handler's pairing branch) under the connection's peer address,
the same key the LTK-request handler looks up. The pairing
response's key-distribution fields are deliberately unchanged
(see PATCHES/README.md).

- TC-AUTH-09 (host) The two captured pairing exchanges, fed
  through (a) the spec f4 computation, (b) the stock model with
  the `_recvBuffer` overwrite, and (c) the patched model:
  (a) and (c) produce the spec-correct confirm for both
  captures, (b) reproduces the transmitted wrong confirm byte
  for byte for both. The vendored source carries the snapshot
  and the release.py blob pins match the vendored files.
  tests/host/test_smp_f4.py

## Claims

See aee-claims.json: MILKER-AUTH-001 (ATT enforcement),
MILKER-AUTH-002 (SC pairing + persistent bonds), MILKER-AUTH-003
(pairing window), MILKER-AUTH-004 (safety contract unchanged),
MILKER-AUTH-005 (client behaviour), MILKER-AUTH-006 (SMP crypto
integrity under concurrent link traffic; vendored stack patch).

## Open risks / not claimed

- **Just Works fallback.** A central with no display and no
  keyboard pairs with encryption but no MITM proof. The owner's
  real centrals (BlueZ desktop agent, phones, desktop OSes) can do
  numeric comparison; a headless central cannot. Stated, accepted
  by design, revisited only if a hostile-radio scenario becomes
  real.
- **Legacy pairing.** The library sets the SC bit in its own
  AuthReq; a central that does not offer SC can still negotiate
  legacy pairing, and the library does not expose a switch to
  refuse it. Both owner centrals support SC. Named here because
  "Secure Connections only" would be a stronger claim than the
  pinned stack supports.
- **BlueZ agent.** Bridge-initiated pairing needs a pairing agent
  registered with BlueZ on the tower (desktop session agent or an
  explicit `bluetoothctl` pairing). If no agent exists, first
  pairing is a bench act with `bluetoothctl`, not an app act. The
  flash plan carries this as a pre-session proof, not a surprise.
- **Bond address byte order.** The library passes identity
  addresses to the storage callbacks in its own internal order and
  asks for them back in the same order (HCI.cpp saveNewAddress /
  LTK-request paths, read at 2.1.1). The bond store treats
  addresses as opaque 6-byte keys, so internal consistency is all
  it needs; RPA resolution correctness on air is TC-AUTH-08.
- **EEPROM wear.** A bond write happens once per completed pairing,
  not per connection; data-flash wear is a non-issue at that rate.
- Nothing in this spec is flashed or hardware-proven. Host tests,
  static checks, and compiles are the only evidence claimed; the
  on-air legs are TC-AUTH-08, owned by the flash decision.
