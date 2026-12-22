# MILKER-UNO roadmap / deferred

Honest order: manual dump/relief first, then pressure sensing, then
comfort. Nothing below is implemented until it says proven.

- **BLE authentication**: IMPLEMENTED in source as spec 005
  (LE Secure Connections bonding, encrypted command/update writes,
  pairing window, STOP left open by design), built and host-proven
  as build 7 on 2026-12-22. NOT flashed: the device still runs
  build 6 (unauthenticated) until the owner approves the flash and
  the on-air proof (TC-AUTH-08) runs. See
  specs/005-ble-authentication/.
- **Buttplug/Intiface protocol adoption**: assessed 2026-12-22
  (docs/intiface-buttplug-assessment-2026-12-22.md). No existing
  protocol matches the device; not planned. If Intiface presence is
  ever wanted, the documented order is the `raw` user-config hosting
  route first (no firmware change), a native Rust protocol second,
  vendor impersonation never.

## Leave unimplemented

- **A0/A1 shield current-sense readout** (owner ruling 2026-12-09,
  reaffirming 2026-12-08: no current measurement). A0 is the shield's
  Channel A sense output, A1 is Channel B's. They appear ONLY in the
  throwaway diagnostic probe sketches (sense_probe, manual_probe) used
  during the Channel B bisection. The product firmware never reads
  them. Not a feature; do not build it into the product.
- **EMG add-on on A2** (owner, 2026-12-08: board not connected, wants
  everything else working first). Firmware keeps A2 unused, STATUS byte 10 is now the actual coil (v2), bytes 11-13 reserved-zero, CAPS 0x01 retired.
- **XGZP vacuum sensor on A4/A5** — firmware support exists behind the
  VACUUM_SENSOR define, but the part is not owned yet. The
  counts-to-kPa constant must be verified against the fitted part at
  bring-up before telemetry is trusted.

## Update gates (spec 002)

- **Hardware proofs DONE 2026-12-15**: binary-exact +FS to 245760 B,
  bridge 0.5.2, AT/BLE interleaving, four signed BLE updates flashed
  correctly, USB recovery. See spec 002 proof record.
- **OTA self-reset DONE 2026-12-15**: firmware self-programs (upper-flash
  staging, re-hash, RAM copy-down, direct reset); signed build 4 BLE INFO
  18.6 s after APPLY, no USB/manual reset. OTA ceiling now 122880 B.
  Boards still on released build 3 need one USB seed (or host reset) first.
- **Original MIT code-flash driver**: not shipped. RA4M1 manual does not
  document the P/E sequencer and related manuals conflict on command
  values and timings; OTA uses a builder-supplied driver meanwhile
  (docs/OTA-FLASH-DRIVER.md). Revisit only with published sequencer
  facts or a sacrificial-board proof, plus a fresh bench OTA proof.
- **Still open**: power loss during copy-down (no spare), small-MTU long writes. Default gate stays 0 in source;
  configured builds inject gate + public key (tools/release.py).

## Open bench items

- **Product release timing (spec 003) — PROVEN 2026-12-15**: owner
  confirmed physical v2 fan on/off, suction, hold, blow, auto and final
  timed release; real EdgeLab BLE UI passed suction/blow/off/auto, STOP
  release and disconnect release, final flags 0x00. EdgeLab v1.5.7 deployed.
  Bluefy phone smoke test still owed.
- **Manual dump/relief**: boot/reset is outputs off with no boot blow,
  and firmware cannot release vacuum with no power. Power-loss trapped
  vacuum needs a fitted or proven manual dump/relief path. Status
  2026-12-18: now specified as a required safety item in BUILD-GUIDE
  §2 (parts list) and §4 (fitting, leak check, dead-machine function
  test), and SAFETY.md calls it required before worn use. Owner has
  deferred buying the parts; nothing is fitted or proven yet, so this
  item stays open at the top of the list until the valve is on the
  machine and has passed the §4 function test.
- **Screw-plugged right manifold barb**: likely the common-gallery end,
  unproven, left alone.
- **Channel B product confirmation**: timestamp-inversion root cause
  fixed 2026-12-11 and carried into the v2 state machine; product pin
  measurement (D11/D12/D13, enable-first switching) still owed.
- **STOP blow-clear dose**: blow grips and suction releases (owner,
  2026-12-15), so the implemented 2 s blow-clear effect on cylinder
  grip/pressure still needs bench measurement before any change.
- **Funscript feel calibration**: neutral suction share, pump floor,
  fill/empty behavior, and 50% versus 60% suction remain owner/bench
  calibration, not hanging build work.
- **Owner acceptance 2026-12-15**: "Everything seems to work." Build 4
  self-reset in 18.6 s; USB removable for normal use with 12 V/rocker on.
