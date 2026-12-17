# Tasks: MILKER-UNO Firmware v1

**Spec**: specs/001-milker-uno-firmware/spec.md · **Plan**: plan.md
Legend: [x] done · [ ] open · [OWNER] needs the maintainer's decision

## Phase 1 — Hardware consolidation (2026-12-08)

- [x] T001 Stock unit reverse-engineered: ZX-017 = pump controller,
      YF-15 = pattern timer, trigger module = coil switch, two
      solenoid valves (red = vacuum, yellow = vent) — docs/
      wiring-and-measurements.md
- [x] T002 Consolidated design settled: UNO R4 WiFi + Motor Shield
      Rev3 stack, stock controllers removed, relay-gated fan
- [x] T003 Wiring landed per BUILD-GUIDE §4: rocker in +12V trunk,
      bus to shield Vin, pump on Channel A, both coil pairs in
      parallel on Channel B, fan through relay NC contact on D7

## Phase 2 — Firmware v1

- [x] T004 BLE GATT service: CAPS / PUMP / VALVE / PATTERN / STOP /
      STATUS with the v1 layouts (firmware/README.md)
- [x] T005 Interlocks in loop(): 85% clamp, slew, 180 s run + 15 s
      lockout, 20 s apply + forced vent, 750 ms dead-man, immediate
      safe on disconnect
- [x] T006 Safe-init block: every latch written before its pinMode
- [x] T007 Bench serial mode on the shared command path (echo,
      status on `s` only, 30 s dead-man)
- [x] T008 Fan logic: activity + 90 s tail, bench override, NC
      default-on
- [x] T009 Optional VACUUM_SENSOR build: XGZP I2C telemetry +
      running-open latch (code complete; part not fitted)

## Phase 3 — Bench verification

- [x] T010 Pump channel proven on the bench (Channel A drives;
      low-duty roughness is normal PWM behavior)
- [x] T011 Bare-sketch Channel B proof: channel_b_probe clicks both
      coils every cycle — shield, wiring, coils good
- [ ] T012 **Channel B product-build bench confirmation** — root cause found and fixed 2026-12-11: loop captured now=11023 ms, setValveOutput recorded the apply start with a fresh millis()=11027, the unsigned elapsed subtraction wrapped to about 49 days, and the 20 s interlock forced vent immediately. It was not BLE, the shield, PWM, or wiring. Fix: setValveOutput takes the loop timestamp, loop call sites pass now, and the max-apply check is signed (tests/host/test_valve_timestamp.py). Diagnostic full firmware then held D11=1, A1=119, faults=0x00, then A1=0 off; this OTA build has not been hardware-tested. No bisection remains; owner tests manually.

- [ ] T013 **Powered pull-and-release test** — OPEN (spec R-2).
      Settles the vent safe-state model; firmware safe state is
      rewritten if the vent proves energized-to-open, and
      firmware/README.md's bench-check wording is corrected either
      way
- [ ] T014 Remaining bring-up checks on the product firmware:
      fan jumper direction (`f 0` / `f 1`), `p 85` full-duty run,
      20 s forced-vent observation, `p 100` clamp readback, all
      statuses faults=0x00 (BUILD-GUIDE §6)
- [ ] T015 EdgeLab end-to-end bench verification against the
      physical device (EdgeLab spec 010 task T8): connect both
      routes, CAPS handshake, drive, dead-man from the app

## Phase 4 — Deferred (owner rulings, see TODO.md)

- [ ] T016 [OWNER] XGZP vacuum sensor purchase/fit; verify
      SENSOR_KPA_PER_COUNT against the fitted part before trusting
      telemetry
- [ ] T017 [OWNER] EMG add-on on A2 — board not connected; firmware
      keeps A2 untouched and CAPS bit 0 retired until he revisits
- [x] T018 A0/A1 current-sense readout: ruled OUT by the owner
      (2026-12-08, reaffirmed 2026-12-09) — probes only, never a
      product feature

## Phase 5 — This repo

- [x] T019 Repo assembled: firmware + docs + BUILD-GUIDE +
      BLE-INTEGRATION + spec-kit/AEE baseline (spec 001)
- [ ] T020 [OWNER] Reflash the renamed (MILKER-UNO) product firmware
      at the next bench session — the board currently runs
      manual_probe for T012, by the owner's direction
