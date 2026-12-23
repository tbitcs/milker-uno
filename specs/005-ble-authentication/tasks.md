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
- [x] T012 OWNER (later, separate decision): flash build 7 and run
      TC-AUTH-08 on-air proof. NOT part of this build.
      CLOSED 2026-12-23 (FLASH11-OTA-2026-12-23.md, this
      folder): the owner approved the OTA flash of the
      successor build 11 on 2026-12-23 04:14 EST; the flash
      and the TC-AUTH-08 on-air legs (phases A/C/D) passed on
      the flashed device, pairing completed inside the
      first-boot window with the bond stored on-device
      (bonds=1). Only the true-power-cycle leg remains owed
      opportunistically (not host-achievable; recorded in the
      flash record, does not block closure).
      NOTE 2026-12-22 (build 9 gate, specs/006-reboot-command/
      BUILD9-GATE-2026-12-22.md): build 7 superseded by build 9.
      TC-AUTH-08 unpaired legs PASS on build 9; the pairing leg
      FAILED on the pinned ArduinoBLE SMP responder confirm
      defect (BlueZ: Pairing Failed 0x04), so the paired legs
      are blocked. T012 stays open pending the pairing fix and
      the owner's OTA decision.
      NOTE 2026-12-22 (build 10, this folder's
      BUILD10-GATE-2026-12-22.md): the pairing defect is
      diagnosed and fixed (T013-T015); build 10's bench gate
      re-run is recorded there. T012 stays open either way: it
      names the OTA flash, which remains the owner's separate
      decision.
- [x] T013 Diagnose the SMP confirm defect to a convicted step:
      btmon captures + library source; the f4 formula is
      spec-correct, the defect is HCIClass::_cmdResponse aliasing
      _recvBuffer across the sendCommand poll drain (leEncrypt
      reads the next inbound packet as its ciphertext). Stock
      model reproduces both captured wrong confirms byte-exact;
      spec model produces the correct confirm for both.
- [x] T014 Vendor ArduinoBLE 2.1.1 at firmware/libraries/
      ArduinoBLE with patch 0001 (command-complete return
      parameters snapshotted into a dedicated buffer) as an
      explicit diff against pristine; release.py builds against
      the vendored copy and enforces the pin (version + Git blob
      OIDs of the patched files) on every build.
- [x] T015 Host proof TC-AUTH-09 (tests/host/test_smp_f4.py):
      captured exchanges through the spec, stock-clobber, and
      patched models; vendored-source and blob-pin checks; full
      host suite green.
- [x] T016 Build 10 (build 9 content + patch 0001), signed and
      catalogued in the tower staging catalog with ELF/map
      retained; bench gate per BUILD10-GATE-2026-12-22.md:
      pairing COMPLETES on the signed bytes (the confirm defect
      is fixed on-air, twice, numeric comparison with MGMT user
      confirmation traced), all unpaired/regression legs pass,
      but the persistence leg FAILED: the device stored no bond
      (bonds=0), convicting the second defect fixed in T017.
      No OTA; the board ends back on build 6.
- [x] T017 Patch 0002 (LTK stored at pairing completion, not
      only on the peer's Identity Address distribution) and
      build 11 (build 10 content + patches 0001/0002), signed
      and catalogued with ELF/map retained; full bench gate
      re-run on the signed build 11 bytes: pairing, bond
      persisted on the device (bonds=1), every bonded leg
      (TC-AUTH-08 C/D, bridge bonded, TC-REBOOT-09 bonded
      refusal legs via the stranger variant; phase G as
      scripted is not a valid test with BlueZ, see the record),
      regressions. Record: BUILD10-GATE-2026-12-22.md. No OTA;
      the board ends back on build 6, verified.
