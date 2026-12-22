# Spec 005 build record: BLE authentication, firmware build 7

Date: 2026-12-22. Owner permission: build and bench proof only
(2026-12-22 12:14 EST). **Nothing was flashed.** The running
device still runs 1.1.0 build 6, unauthenticated. The flash is
a separate owner decision (T012).

## The image

- Version 1.1.0, **build 7**, buildId `""` (build-6 convention).
- Artifact: `milker-uno-1.1.0+7.bin`, **103,836 bytes** —
  inside the 122,880-byte OTA ceiling (19,044 bytes headroom).
- SHA-256:
  `96f9a014fddfcb1ba688ba0def0f595e5f493e21f11aa295fbbe12b6092fa0cb`
- Built on tower-compute from branch
  `build/ble-auth-build7-2026-12-22` (source commit `b38a6b7`)
  with the pinned toolchain (core 1.5.1, ArduinoBLE 2.1.1) and
  the pinned JAndrassy/ArduinoOTA flash driver at commit
  `b3e8d9cdf04c4922f2d847ab2e84367d2e88f49f` (git blob OIDs
  verified against release.py's pins before the build).
- Signed on the tower with the production key
  (`~/.config/milker-uno`, never moved or printed) via
  `tools/release.py`; `release.py verify` against the
  production public key: **catalog OK, signatures verified**,
  manifest recomputed from the artifact (build 7, size,
  SHA-256 all match).
- RAM proof (production link): copy-down at `0x20000000`,
  driver erase at `0x200002c8`, write at `0x20000358` — the
  build-6 addresses.
- Default-configuration compile: 101,360 bytes, clean.
- The catalog lives on the tower at
  `~/.syncyard/worktrees/stroker-arduino/build7-ble-auth-2026-12-22/catalog7/`
  until the flash decision; it is not published anywhere.

## What build 7 carries

- Spec 004 robustness set (merge `533fbf5`, verified present
  in main `405fc94` and covered by the host suite). Build 6
  predates spec 004; build 7 is the first flash that carries
  it.
- Spec 005 BLE authentication (this spec): LE Secure
  Connections bonding; `BLEEncryption` permission on PUMP
  (7203), VALVE (7204), PATTERN (7205), UPDATE (7209); STOP,
  CAPS, INFO, STATUS stay open; DisplayOnly association (the
  6-digit code prints on the bench serial, confirmation on
  the central); pairing window (180 s at boot only when the
  bond table is empty, otherwise bench serial `pair` only;
  closes on first bond or timeout); bond table of 4 persisted
  in EEPROM as a 190-byte CRC-checked image, fail-closed.
  Design, claims and residual risks: `spec.md` in this folder
  (MILKER-AUTH-001..005).

## Pairing consequence (what changes for the owner)

- After the flash, the first command write from an unpaired
  host is refused; the bridge surfaces the typed
  `pairing_required` error and never pairs on its own. The
  owner pairs once, explicitly (EdgeLab's pair action or one
  `bluetoothctl` pairing at the bench), inside the device's
  first-run boot window, confirming the numeric-comparison
  code. Bonds persist across power cycles.
- A new host later needs the board on USB and the bench
  serial `pair` command to open a window. Losing a bond is
  recoverable (`pair clear` + re-pair), never bricking.
- STOP, telemetry and identity work unpaired throughout.

## Bench proof (no flash, no device commands)

Host suite, green locally and on tower-compute:

- OTA harness: 104 checks, 0 failures.
- Actuator harness: 1,354,823 checks, 0 failures.
- Bond harness (new, TC-AUTH-01..04): 53 checks, 0 failures —
  persistence codec round-trip and fail-closed corruption,
  capacity/eviction, the enforcement matrix, and the
  simulated-peer pairing-window script (window closed by
  default, first-run window, bench-opened window, close on
  bond, bonded reconnect never gated).
- Release tests: OK. Consistency (incl. the spec 005 static
  checks, TC-AUTH-04/05): OK. Valve timestamp: 15 checks OK.

Static image proof: signature verification and manifest
readback above; build number 7 and size from the verified
catalog.

Client legs (EdgeLab branch `build/milker-ble-auth-2026-12-22`,
commit `99ad9c0f`, NOT deployed): bridge full suite 205 passed
incl. new `test_milker_auth.py`; app targeted vitest 25 passed;
`tsc --noEmit` clean. Record:
`docs/verification/milker-ble-auth-2026-12-22/RECORD.md` in
that repo.

Flash-day only (not claimed): TC-AUTH-08, the on-air proof
against the physical board.

## Flash plan (for the owner's separate decision)

Preconditions: a scheduled bench window the owner knows about
in advance; the board on USB at the bench; EdgeLab client
branch ready to deploy right after the flash.

1. Copy the verified catalog from the tower build worktree
   into the EdgeLab bridge's firmware catalog location (the
   bridge-fs adoption act) and deploy the EdgeLab client
   branch (bridge + app) so `pairing_required` handling is
   live before the device enforces anything.
2. Prove the BlueZ pairing-agent leg on the tower with a
   sacrificial BLE peripheral (or the board pre-flash): the
   bridge host must be able to complete numeric-comparison
   pairing. If BlueZ has no agent that can confirm, pair once
   from `bluetoothctl` at the bench instead and note it in
   the flash record.
3. Power-cycle the board; the bond table is empty, so the
   180 s first-run pairing window opens at boot.
4. Push build 7 over the existing signed OTA path
   (UPDATE/UPDATE_STATUS) from the bench host. Build 6 ->
   build 7 satisfies the strictly-increasing rule; the device
   verifies the signature itself before applying.
5. Reconnect. Confirm identity (INFO reports build 7) and
   that CAPS/STATUS/STOP work unpaired.
6. Within a fresh pairing window if step 3's has closed
   (bench serial `pair`), pair from EdgeLab (pair action) and
   confirm the 6-digit code against the bench serial display.
   Then TC-AUTH-08: unpaired write refused with
   `pairing_required`; paired PUMP/VALVE/PATTERN writes land;
   STOP lands unpaired; UPDATE refuses unpaired; power-cycle
   and confirm the bond persists (no re-pairing).
7. Record the flash and the TC-AUTH-08 results in this folder;
   update TODO.md E4 and the CHANGELOG build-7 entry from
   "not flashed" to the flash facts.

## Rollback position

Build numbers are strictly increasing and there is no in-band
downgrade: build 7 can never be replaced by build 6 or by a
re-issued build 7. If build 7 misbehaves after the flash,
rollback means one of:

- a new signed **build 8** carrying the pre-auth source (the
  spec 005 changes reverted) pushed over the same OTA path —
  the device accepts it because 8 > 7; or
- a USB reflash at the bench of any build, which bypasses the
  OTA monotonic rule entirely.

The auth change itself fails safe for rollback: STOP and
telemetry are never gated, and `pair clear` plus a bench
window always restores pairing access, so a bad bond state
cannot lock the owner out of the machine.
