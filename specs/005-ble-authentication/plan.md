# Spec 005 plan: BLE authentication

## Shape

The pinned ArduinoBLE 2.1.1 stack already implements ATT permission
enforcement and the LE Secure Connections SMP; this feature is
wiring, policy, and persistence, not new protocol code:

- `firmware/milker_uno_r4/milker_bond.h` (new, pure, host-tested):
  the bond table (capacity 4), the persistence image codec
  (magic/version/CRC, fail-closed decode), the pairing-window state
  machine, and the encryption-required characteristic matrix. All
  policy lives here so the host suite can prove it without a radio.
- `firmware/milker_uno_r4/milker_uno_r4.ino`: characteristic
  permissions, callback glue (display code to bench serial; the four
  storage callbacks onto the bond table + EEPROM image), window
  servicing in loop(), bench `pair` / `pair clear` commands, and an
  explicit `BLE.setPairable(NO)` at setup (the library default is
  pairable, which build 6 silently inherited).
- EEPROM persistence uses the core 1.5.1 EEPROM library (data
  flash). The image is rewritten whole on any bond change; bond
  changes happen only at pairing completion, so write volume is
  trivial.
- Docs: docs/BLE-INTEGRATION.md (connect sequence, authentication
  section), firmware/README.md (contract summary), SECURITY.md
  (posture), TODO.md (E4 status), CHANGELOG.md (build 7 entry).

## Client coordination (EdgeLab repo, branch build/milker-ble-auth-2026-12-22, not deployed)

- bridge `protocol.py`: typed error `pairing_required`.
- bridge `bleak_backend.py`: BlueZ insufficient-encryption /
  insufficient-authentication / not-paired GATT failures map to
  that typed error instead of `os_error`.
- bridge `fake_ble.py`: the fake can raise the same failure so the
  app and lease paths are testable without a radio.
- bridge `milker_lease.py`: a `pairing_required` failure during a
  lease refresh pauses the lease and reports the state; it is not
  a link drop and not a dead-man event. STOP writes are never
  gated by the lease's pairing state (STOP is open by design).
- app `bridgeGatt.ts` / `bridgeClient.ts`: the typed error surfaces
  as a distinct link error kind (`pairing-required`) so the device
  layer can present the existing explicit pair action truthfully.
- The Devices-view pairing affordance for the Milker card rides the
  existing BLE-PAIR-001 surface; no new UI is built by this spec.

## Build and proof

- Host suite: `sh tests/host/run.sh` (adds test_milker_bond.cpp).
- Compiles: pinned toolchain (core 1.5.1, ArduinoBLE 2.1.1) in the
  default configuration and in the configured OTA-gate
  configuration.
- Signed image: tools/release.py, version 1.1.0 build 7 (strictly
  increasing over the running build 6), production public key,
  bridge-FS gate on, builder-supplied pinned flash driver, signed
  on tower-compute with the owner key at ~/.config/milker-uno
  (key never enters the repo, a log, or this plan). Catalog written
  to a fresh catalog directory beside the worktree, NOT merged into
  EdgeLab (catalog adoption is a flash-day act).
- Static image verification: catalog verify with the production
  public key, image size against the 122,880-byte ceiling, RAM
  symbol proof from the release tool, build number read back from
  the packaged manifest.

## Flash plan (for the owner's later decision; not executed here)

See BUILD-RECORD.md in this directory for the full step list,
including the rollback position under strictly-increasing builds:
there is no in-band downgrade, so "rollback" means the signed
build 8 route (a new signed image carrying the pre-auth source) or
USB reflash; build 7 is never reused.
