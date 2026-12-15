# Stroker Arduino — TODO / deferred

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

## Update gates (spec 002, all open)

- **Bridge storage proof**: binary-exact `+FS` WRITE/APPEND readback,
  SPIFFS free space, bridge version — on a sacrificial board first.
- **AT/BLE interleaving + MTU**, `update(path)` behavior, power-loss
  and bad-image USB recovery, real flash ceiling (245760 budgeted).
- **Owner production P-256 keypair** outside the repo; only the public
  key enters a build. Until then `MILKER_OTA_BRIDGE_FS_VERIFIED` stays
  0 and default builds refuse every update.

## Open bench items

- **Product release timing (spec 003) — PROVEN 2026-12-15**: owner
  confirmed physical v2 fan on/off, suction, hold, blow, auto and final
  timed release; real EdgeLab BLE UI passed suction/blow/off/auto, STOP
  release and disconnect release, final flags 0x00. EdgeLab v1.5.7 deployed.
  Bluefy phone smoke test still owed.
- **Manual dump/relief**: boot/reset is outputs off with no boot blow,
  and firmware cannot release vacuum with no power. Power-loss trapped
  vacuum needs a fitted or proven manual dump/relief path.
- **Screw-plugged right manifold barb**: likely the common-gallery end,
  unproven, left alone.
- **Channel B product confirmation**: timestamp-inversion root cause
  fixed 2026-12-11 and carried into the v2 state machine; product pin
  measurement (D11/D12/D13, enable-first switching) still owed.
