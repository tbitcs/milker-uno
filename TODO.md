# Stroker Arduino — TODO / deferred

## Leave unimplemented

- **A0/A1 shield current-sense readout** (owner ruling 2026-12-09,
  reaffirming 2026-12-08: no current measurement). A0 is the shield's
  Channel A sense output, A1 is Channel B's. They appear ONLY in the
  throwaway diagnostic probe sketches (sense_probe, manual_probe) used
  during the Channel B bisection. The product firmware never reads
  them. Not a feature; do not build it into the product.
- **EMG add-on on A2** (owner, 2026-12-08: board not connected, wants
  everything else working first). Firmware keeps A2 unused, STATUS
  bytes 10-11 reserved-zero, CAPS bit 0 retired.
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

- **Vent safe-state model**: whether the vent valve rests open or is
  energized-to-open is unsettled (owner never touched the hoses, the
  machine worked stock, and the barb never blows freely in any state).
  Settle with the powered pull-and-release test; if energized-to-open,
  rewrite the firmware safe state to drive the vent on stop/dead-man.
- **Channel B drive in the full firmware**: coils click under bare
  digital-drive sketches but not under the full firmware (BLE up).
  Bisection in progress via the manual probe (1/0/a serial commands,
  A1 sense readout). Prime remaining suspect: the BLE stack's presence.
