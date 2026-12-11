# Tasks: MILKER-UNO Firmware Identity and Signed BLE Update (spec 002)

- [x] T001 Pure protocol header (SHA-256, CRC-32, INFO/status, manifest,
      state machine, hooks seam)
- [x] T002 Identity/gates header; default unconfigured, gate closed
- [x] T003 Sketch: INFO/UPDATE/UPDATE_STATUS, bounded queue, loop
      service, output inhibit (BLE + bench + PATTERN), fan on, bench `i`
- [x] T004 Stock bridge adapter (+FS WRITE/APPEND, SoftwareATSE verify,
      update(path) only) behind MILKER_OTA_BRIDGE_FS_VERIFIED
- [x] T005 Host protocol tests; release tooling tests (ephemeral key
      outside repo)
- [x] T006 Compiles: default, vacuum-sensor, gate-open adapter check
- [x] T007 Release tooling: pinned build, manifest, external signing,
      catalog, verify, unsigned dry run
- [x] T008 Docs: BLE integration, firmware README, build guide recovery,
      TODO gates
- [ ] T009 HARDWARE: binary-exact +FS readback, SPIFFS space, bridge
      version (sacrificial board; no product board until proven)
- [ ] T010 HARDWARE: AT/BLE-HCI interleaving, MTU/long writes from EdgeLab
- [ ] T011 HARDWARE: update(path) reply/timing/reset, power-loss and
      bad-image USB recovery, flash ceiling, runtime RAM
- [ ] T012 OWNER: production P-256 keypair outside the repo; public key
      into a reviewed build; first OTA-capable install over USB
- [ ] T013 Open the gate only with T009-T012 on record; first EdgeLab
      end-to-end update with INFO before/after
