# Spec 006 tasks: REBOOT command

- [x] T001 Design recorded in spec.md (dedicated 720b
      characteristic; dynamic gate in the command path, ruled
      by the owner 2026-12-22 13:11 EST; OTA-path safe-state
      then reset; UPDATE-opcode and STOP-overload placements
      rejected with reasons).
- [x] T002 milker_reboot.h: gating policy + reset sequencer
      (pure); CHAR_REBOOT in the milker_bond.h matrix as not
      statically gated.
- [x] T003 tests/host/test_milker_reboot.cpp: TC-REBOOT-01..05
      host legs; run.sh wiring.
- [x] T004 Sketch: REBOOT characteristic + request-only
      callback, loop() service (OTA-inhibit drop, pure gate,
      forceSafeState, sequencer-driven NVIC_SystemReset),
      bench `reboot`.
- [x] T005 tests/host/test_consistency.py: TC-REBOOT-06 static
      checks; full host suite green.
- [x] T006 Docs: BLE-INTEGRATION, firmware README, SECURITY,
      CHANGELOG (build 8 entry).
- [x] T007 Compiles on the pinned toolchain: default and
      OTA-gate configurations.
- [x] T008 Signed build 8 on tower-compute (owner key, pinned
      driver), catalog verify, size/RAM/build-number readback.
      Build 7 superseded, never pushed (recorded).
- [x] T009 EdgeLab client branch: bridge reboot operation +
      typed-error coverage + fake + tests. Not deployed until
      the flash pass.
- [x] T010 Flash build 8 OTA and run TC-AUTH-08 +
      TC-REBOOT-09 on air (owner-approved bench operation
      2026-12-22); records in both repos; spec 005 T012 closed
      by the same evidence.
      CLOSED 2026-12-23 (specs/005-ble-authentication/
      FLASH11-OTA-2026-12-23.md): the flash vehicle became
      build 11 (build 8 faulted on connection; builds 9/10
      were bench-gate stages). The owner approved the build
      11 OTA on 2026-12-23 04:14 EST; TC-REBOOT-09's on-air
      legs passed on the flashed device (empty-table REBOOT
      reset in phase A; bonded REBOOT with post-reset
      re-encryption and no window in phase D; stranger
      refusal legs proven on these bytes at the bench gate).
      NOTE 2026-12-22 (BUILD9-GATE-2026-12-22.md): the build 8
      OTA was superseded by the build 9 bench gate. On build 9,
      TC-REBOOT-09's empty-table leg PASS (unpaired REBOOT,
      device returned as build 9); the bonded legs and the
      build 9 OTA are blocked by the pairing defect recorded
      there. T010 stays open.
      NOTE 2026-12-22 (specs/005-ble-authentication/
      BUILD10-GATE-2026-12-22.md): the pairing defects are
      fixed (vendored patches 0001/0002) and build 11 passed
      the full bench gate on USB: TC-REBOOT-09 empty-table leg
      PASS (twice, including after a bench pair clear), bonded
      REBOOT + no-window reconnect PASS (phase D, twice),
      stranger REBOOT refusal PASS (no reset, link alive);
      phase G as scripted is not a valid test with BlueZ
      (the central encrypts bonded links on connect, traced),
      the stranger legs are the operative refusal proof.
      T010 stays open: the OTA flash itself remains the
      owner's separate decision.
