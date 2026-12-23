# Spec 005 tasks: BLE authentication

- [x] T001 Read the pinned stack: ArduinoBLE 2.1.1 ATT permission
      enforcement, SMP (SC exchange, AuthReq bits, IO capability
      from callbacks), bond-storage callback signatures and call
      order (identity address -> storeIRK -> storeLTK; LTK request
      -> getIRKs resolution -> getLTK).
- [x] T002 Design recorded in spec.md (LE Secure Connections
      bonding, DisplayOnly via bench-serial code display, pairing
      window, STOP open by design, Just Works and legacy fallbacks
      named as residual risks).
- [x] T003 milker_bond.h: bond table, persistence image codec,
      pairing-window state machine, enforcement matrix (pure).
- [x] T004 tests/host/test_milker_bond.cpp: TC-AUTH-01..04 host
      legs incl. the simulated-peer window script; run.sh wiring.
- [x] T005 Sketch: BLEEncryption on PUMP/VALVE/PATTERN/UPDATE,
      setPairable(NO) at setup, display + storage callbacks,
      EEPROM load/persist, window service in loop(), bench `pair`
      and `pair clear`, identity line notes configured auth state.
- [x] T006 tests/host/test_consistency.py: TC-AUTH-04/05 static
      checks; full host suite green.
- [x] T007 Docs: BLE-INTEGRATION, firmware README, SECURITY, TODO,
      CHANGELOG.
- [x] T008 Compiles on the pinned toolchain: default and
      OTA-gate configurations.
- [x] T009 Signed build 7 on tower-compute (owner key, pinned
      driver), catalog verify, size/RAM/build-number readback.
- [x] T010 EdgeLab client branch: bridge typed error + backend
      mapping + fake + lease classification + bridge tests; app
      typed link error + unit tests. Not deployed.
- [x] T011 BUILD-RECORD.md (results + flash plan + rollback
      position); spec claims updated to the evidence.
- [ ] T012 OWNER (later, separate decision): flash build 7 and run
      TC-AUTH-08 on-air proof. NOT part of this build.
      NOTE 2026-12-22 (build 9 gate, specs/006-reboot-command/
      BUILD9-GATE-2026-12-22.md): build 7 superseded by build 9.
      TC-AUTH-08 unpaired legs PASS on build 9; the pairing leg
      FAILED on the pinned ArduinoBLE SMP responder confirm
      defect (BlueZ: Pairing Failed 0x04), so the paired legs
      are blocked. T012 stays open pending the pairing fix and
      the owner's OTA decision.
