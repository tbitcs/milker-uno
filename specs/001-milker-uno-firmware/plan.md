# Plan: MILKER-UNO Firmware v1

**Spec**: specs/001-milker-uno-firmware/spec.md

## Architecture

- Single Arduino sketch (`firmware/milker_uno_r4/milker_uno_r4.ino`),
  ArduinoBLE library, board Arduino UNO R4 WiFi (core
  `arduino:renesas_uno`, FQBN `arduino:renesas_uno:unor4wifi`). The
  radio runs BLE only; WiFi is never started (the R4's ESP32-S3
  cannot run both, and EdgeLab terminates BLE through its own
  routes).
- Hardware: UNO + official Motor Shield Rev3 (L298P) stack. Channel
  A drives the pump (PWM D3, DIR D12 const HIGH, BRAKE D9 const
  LOW). Channel B drives both solenoid coil pairs in parallel
  (D11 on/off, DIR D13 const HIGH, BRAKE D8 const LOW). A Songle
  SRD-05VDC relay module on D7 gates the fan through its NC contact
  (relay released = fan on). 12V bus on the shield Vin terminal; UNO
  powered through the stack.
- Single internal command path: the BLE write handlers and the
  serial bench commands both land in the same `applyPumpCommand` /
  `applyValveCommand` / `applyStopCommand` functions, which record
  intent and feed the dead-man timestamp. All ramping and interlock
  enforcement happens in `loop()`, never in the handlers, so the two
  hosts can never diverge.
- `loop()` is fully non-blocking: dead-man check, pump target gating
  (lockout, running-open latch), slew ramp, valve mode + apply/vent
  interlocks, fan logic with cooldown tail, optional sensor poll,
  STATUS packing (notify on change, ≥ every 500 ms while connected).
- CAPS is built in `setup()` from the limit constants themselves
  (PROTOCOL_VERSION, MAX_PUMP_DUTY, DEADMAN_MS, MAX_VALVE_APPLY_MS,
  sensor flag), so the handshake cannot drift from enforcement.

## Decisions

- **Dumb actuator**: no session logic, no arousal model, no
  autonomous behavior in firmware beyond the host-configured valve
  auto-cycle (PATTERN). All intelligence is EdgeLab's.
- **Channel B driven digitally, never PWM**: a solenoid needs no
  duty control, and bench isolation showed analogWrite on D11 in
  the full firmware produced no output while a plain digital write
  in a bare sketch clicked the coils. (The full-firmware fault is
  still open — spec R-1 — the digital drive is necessary hygiene,
  not the proven cure.)
- **Fan default-on by hardware**: the NC relay contact makes
  cooling the power-off/booting/dead-Arduino state; firmware only
  ever holds the fan *off* at full idle. Chosen over a firmware-
  controlled default after the owner rejected a fan that runs
  whenever the adapter is plugged in (stock behavior) — the rocker
  in the +12V trunk plus the NC relay gives silence when off and
  cooling that no firmware state can lose.
- **No current measurement**: A0/A1 shield sense outputs are never
  read (owner ruling). The 2A-per-channel ceiling is backed by the
  L298P's thermal shutdown, and stall current is assumed, not
  measured. The probes may read A1 as a diagnostic; the product
  never does.
- **Bench mode is a first-class host**: same command path, wider
  (30 s) dead-man, echo with backspace editing, no autonomous
  printing (status only on `s`) — the no-periodic-printing form is
  the owner's explicit direction after two noisier designs.
- **Reserved protocol bytes are kept, not reclaimed**: STATUS bytes
  10–13 and CAPS flag bits 0–1 (retired EMG / aux-pressure channels)
  stay reserved-zero so the v1 layouts never shift under a client.

## Verification approach

- Compile gate: the sketch must compile clean with arduino-cli for
  the FQBN above (the repo copy is compile-verified at every push).
- Bench evidence: BUILD-GUIDE §6 is the acceptance sequence; each
  interlock has a named step (clamp §6.4, forced vent §6.5, fan
  direction §6.6, dead-man §6.7).
- Claims discipline: every verifiable property is an AEE claim in
  aee-claims.json with a falsification test and an honest evidence
  status; claims with no bench evidence yet say so.
