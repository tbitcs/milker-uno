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
- [x] T009 (2026-12-15, real unit; no spare existed) HARDWARE: binary-exact +FS readback, SPIFFS space, bridge
      version (sacrificial board; no product board until proven)
- [x] T010 (2026-12-15 tower BlueZ MTU 242; small-MTU long writes NOT proven) HARDWARE: AT/BLE-HCI interleaving, MTU/long writes from EdgeLab
- [x] T011 (2026-12-15: flashes correctly, bridge reset leaves MCU in bootloader, host 1200-baud+bossac -R required; power-loss-during-apply NOT tested) HARDWARE: update(path) reply/timing/reset, power-loss and
      bad-image USB recovery, flash ceiling, runtime RAM
- [ ] T012 OWNER: production P-256 keypair outside the repo; public key
      into a reviewed build; first OTA-capable install over USB
- [ ] T013 Open the gate only with T009-T012 on record; first EdgeLab
      end-to-end update with INFO before/after
- [x] T014 (2026-12-15) Self-programmed apply + self-reset; signed build 4 OTA, INFO build 4 18.6 s after APPLY, no host/manual reset
