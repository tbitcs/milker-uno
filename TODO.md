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

- **Vent safe-state model**: two coils are proven, but vacuum valve plus normally-open vent was inference; the owner reported no apparent vent unless somehow in the pump. Physical venting is not claimed and the vent claim stays open. Settle with the powered pull-and-release test; if energized-to-open, rewrite the firmware safe state.

- **Channel B drive**: root cause found and fixed 2026-12-11: loop captured now=11023 ms, setValveOutput recorded the apply start with a fresh millis()=11027, the unsigned elapsed subtraction wrapped to about 49 days, and the 20 s interlock forced vent immediately. It was not BLE, the shield, PWM, or wiring. Fix: setValveOutput takes the loop timestamp, loop call sites pass now, and the max-apply check is signed (tests/host/test_valve_timestamp.py). Diagnostic full firmware then held D11=1, A1=119, faults=0x00, then A1=0 off; this OTA build has not been hardware-tested. Remaining: product/OTA-build bench confirmation (T012/T014), not bisection.
