# Spec 006 plan: REBOOT command

## Shape

One new characteristic, one small pure header, callback/loop glue
in the sketch, and a bridge operation on the EdgeLab side. No
change to the actuator, the OTA engine, the bond store, or any
existing characteristic.

- `firmware/milker_uno_r4/milker_reboot.h` (new, pure,
  host-tested): the gating policy
  `rebootCommandPermitted(bondCount, linkEncrypted)` and the
  reset sequencer (arm -> wait for idle or the 3 s grace ->
  reset), over caller-supplied time in the signed-elapsed
  convention. All decidable behaviour lives here so the host
  suite can prove it without a radio.
- `firmware/milker_uno_r4/milker_bond.h`: CHAR_REBOOT joins the
  CharId matrix as NOT statically encryption-required (its gate
  is dynamic; see spec.md design decision 2). The statically
  gated set is unchanged.
- `firmware/milker_uno_r4/milker_uno_r4.ino`: REBOOT
  characteristic (720b, write, no BLEEncryption), a callback
  that only records the request, a loop() service that drops
  the request during an OTA session, applies the pure gate
  with `bondStore.count()` and `BLE.paired()`, safes the
  machine via forceSafeState, and resets via
  NVIC_SystemReset() when the sequencer fires; bench serial
  `reboot` twin.
- Docs: docs/BLE-INTEGRATION.md (REBOOT section + gating),
  firmware/README.md (characteristic list), SECURITY.md
  (posture note), CHANGELOG.md (build 8 entry), TODO.md (at
  flash).

## Build and flash

- Build 8 = build 7's content + this spec, signed with
  tools/release.py on tower-compute exactly as build 7 was
  (pinned toolchain and flash driver, production key, catalog
  verify, RAM-symbol proof). Build 7's signed image is
  superseded and will never be pushed.
- Flash follows specs/005-ble-authentication/BUILD-RECORD.md's
  flash plan with build 8 substituted, plus spec 006's
  TC-REBOOT-09 legs inside the TC-AUTH-08 run. The EdgeLab
  client branch (spec 005 legs + the reboot operation) merges
  and deploys before the push, so typed pairing behaviour is
  live before the device enforces anything.

## Client coordination (EdgeLab repo, branch build/milker-ble-auth-2026-12-22)

- bridge: a Milker reboot operation writing 720b through the
  same backend path as the other command writes; the existing
  insufficient-encryption -> `pairing_required` mapping covers
  its failure mode; the fake backend can simulate the refusal;
  tests in the bridge suite.
- app: only if the bridge contract changes; expected unchanged
  (the reboot operation is a bridge-level command like the
  existing device commands). The client record states which.
