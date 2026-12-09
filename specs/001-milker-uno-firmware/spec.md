# Feature Specification: MILKER-UNO Firmware v1

**Feature Branch**: `001-milker-uno-firmware`

**Created**: 2026-12-09 (baseline capture of the as-built firmware)

**Status**: Implemented, with two claims OPEN — this spec records the
firmware as it stands so every future change runs through the SDD
flow against it. The open claims are named in §Open Risks and in
aee-claims.json; nothing in this spec presents them as settled.

**Input**: Tristen Pierson (owner): convert the stock Amazon milking
machine ("Automatic Deluxe Stroker Sucking Male Milking Machine,
Penis Pump (Essential)") to a BLE-controlled actuator driven by
EdgeLab. Architecture ruling (owner, 2026-12-08): all session/edging
logic lives in EdgeLab; the Arduino is a dumb actuator + telemetry
endpoint that applies commands, enforces interlocks, streams
telemetry, and presents a capability/limits handshake on connect.
Hardware ruling (owner, 2026-12-08): consolidated build — Arduino
UNO R4 WiFi + official Arduino Motor Shield Rev3, stock control
electronics removed, zero loose driver stages.

## User Scenarios & Testing *(mandatory)*

### User Story 1 - Host app drives a session (Priority: P1)

EdgeLab connects to the device advertising as MILKER-UNO, reads the
CAPS handshake, subscribes to STATUS, and drives pump duty and valve
state for a session, refreshing commanded state inside the dead-man
window for as long as any output is nonzero.

**Independent Test**: Connect sequence per docs/BLE-INTEGRATION.md
§8; drive PUMP and VALVE; observe applied state in STATUS; stop
refreshing and observe the device safe itself inside the window.

### User Story 2 - Bench operator brings the machine up (Priority: P1)

With no BLE host, the operator exercises the machine from the USB
serial bench mode (`test`, then `p N` / `v 0` / `v 1` / `f 0` /
`f 1` / `s` / `x`) through the BUILD-GUIDE §6 sequence, in order.

**Independent Test**: BUILD-GUIDE §6 steps 1–7, each step's expected
result observed before the next begins.

### User Story 3 - Third-party integrator builds a client (Priority: P2)

An integrator with no access to EdgeLab builds a working client from
docs/BLE-INTEGRATION.md alone: discovery, CAPS handshake, command
semantics, dead-man contract, STATUS decoding.

**Independent Test**: A client written only from that document
connects, handshakes, drives both channels, and respects the
dead-man without reading the firmware source.

## Requirements *(mandatory)*

- **FR-001**: The firmware advertises as `MILKER-UNO` with one custom
  BLE GATT service (`9e731000-…-7201`) and six characteristics
  (CAPS read, PUMP/VALVE/PATTERN/STOP write, STATUS notify), exactly
  as specified in firmware/README.md and docs/BLE-INTEGRATION.md.
- **FR-002**: CAPS (7 bytes) is generated from the same constants
  that enforce the limits, is fixed for the life of a build, and is
  readable before any command is accepted as meaningful.
- **FR-003**: Pump duty commands clamp to MAX_PUMP_DUTY (85%) and
  slew at 50 percentage points per 100 ms; STOP, dead-man,
  disconnect, and faults bypass the slew and cut to 0 instantly.
- **FR-004**: Continuous pump run is capped at 180 s, followed by a
  15 s lockout (STATUS fault bit 0x02). Continuous valve apply is
  capped at 20 s, followed by a forced vent of at least 2 s (fault
  bit 0x04). Both apply in bench mode and in valve auto-cycle.
- **FR-005**: Dead-man: 750 ms without a control write while BLE
  connected (30 s in bench mode) safes the machine — pump 0, valve
  vented, auto-cycle cleared. BLE disconnect safes it immediately.
- **FR-006**: Safe at boot: a single safe-init block at the top of
  setup() writes every output latch to its safe level before its
  pinMode. Boot state: pump off, both valve coils de-energized, fan
  relay released (fan ON through its NC contact).
- **FR-007**: The fan runs during pump/valve activity plus a 90 s
  cooldown tail, and defaults ON whenever the Arduino is dead,
  booting, or absent (hardware property of the NC relay wiring).
- **FR-008**: Bench serial mode (115200 baud) shares the single
  internal command path with the BLE write handlers: identical
  clamps, identical dead-man feeding, every interlock active. Bench
  mode prints nothing autonomously; status is printed only on the
  `s` command.
- **FR-009**: STATUS (14 bytes) notifies on change and at least every
  500 ms while connected: applied pump duty, commanded valve mode,
  fan state, fault bits, uptime, vacuum (0 when no sensor fitted),
  and reserved-zero bytes 10–13.
- **FR-010**: The optional I2C vacuum sensor (XGZP6847 class, 0x6D)
  compiles in only behind `VACUUM_SENSOR`; when enabled it adds
  running-open protection (≥70% duty for >3 s with vacuum <2 kPa →
  stop, vent, latched fault bit 0x01, cleared by STOP) and sets CAPS
  flag bit 2. The counts-to-kPa constant must be verified against
  the fitted part at bring-up.
- **FR-011**: Pins A0/A1 (shield current sense) are never configured
  or read by the product firmware (owner ruling: no current
  measurement). A2 (planned EMG add-on) and A3 are likewise untouched
  in v1.

## Open Risks

- **R-1 (Channel B drive under the full firmware)**: The solenoid
  coils click under the bare probe sketches but do not drive under
  the full firmware with BLE up. Shield, wiring, and coils are
  proven by the probes; the fault is in the full-firmware
  environment, prime suspect the BLE stack's presence. Bisection via
  firmware/probes/manual_probe is in progress. Claim
  MILKER-CHB-001 stays OPEN until the full firmware drives the coils
  on the bench. (One mitigation is already in the code: Channel B is
  driven with a plain digital write, never the PWM timer — recorded
  in setValveOutput — and it did not by itself cure the fault.)
- **R-2 (Vent safe-state model)**: The safe state assumes the vent
  valve rests open (coils de-energized = sleeve vented). On the
  reference unit the sleeve barb does not blow freely in any valve
  state with stock hoses untouched, so the assumption is unverified.
  The powered pull-and-release test (BUILD-GUIDE §6 step 5) settles
  it; if the vent is energized-to-open, forceSafeState() and the
  STOP/dead-man/disconnect paths must be rewritten to drive the vent
  open actively. Claim MILKER-VENT-001 stays OPEN until that test
  is run and recorded.
