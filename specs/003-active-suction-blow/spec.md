# Feature Specification: MILKER-UNO Active Suction/Blow, Protocol v2

**Created**: 2026-12-11 · **Status**: Implemented locally, host-tested and
compile-verified. Product release timing is NOT hardware-proven; no board
was touched for this feature. Amends specs 001/002 where they conflict.

## Proven hardware and withdrawn model

Owner bench, 2026-12-11, twice: red coil = suction (one lead shield B+,
other GND; D13 HIGH selects it); yellow coil = blow/pressure (B-/GND;
D13 LOW); D11 Channel B enable, D8 brake LOW, mutually exclusive. No
passive vent is proven; parallel drive was wrong. Coils-off is HOLD.
MILKER-VENT-001 is therefore reframed, not confirmed: there is no proven
passive vent, active blow is proven for manual selection, and the timed
product release below still owes its physical proof. Pump: Channel A D3
PWM, D12 HIGH, D9 LOW, clamp 100% (owner ruling, replacing 85%). The
Renesas core's pinMode resets a prior latch (D12/D13 written HIGH before
pinMode read LOW), so enables go low/safe first and directions are written
explicitly after pinMode. A0/A1 stay product-unimplemented (coil returns
bypass shield sense anyway); EMG A2 deferred; XGZP behind VACUUM_SENSOR.
The screw-plugged right manifold barb is likely the common-gallery end,
unproven, left alone. The Channel B timestamp inversion fix (066e4e7) is
carried forward as signed elapsed checks and explicit timer state.

## Pinned protocol v2 (shared with EdgeLab, exact)

- CAPS 7B: [0]=2, [1]=100, [2..3]=750 dead-man ms LE, [4..5]=20000 max
  continuous suction ms LE, [6] 0x04 vacuum sensor fitted, 0x08 active
  suction/blow release capable.
- VALVE 1B: 0=off/hold (both coils off, no release), 1=suction, 2=blow,
  3=auto suction-blow. Unknown bytes -> 0, never suction.
- STATUS 14B: [0] actual pump %, [1] commanded mode 0-3 (0 during
  emergency release), [2] fan, [3] 0x01 running-open, 0x02 pump lockout,
  0x04 suction lockout, 0x08 release active, 0x10 vacuum possibly
  trapped; [4..7] uptime s LE, [8..9] vacuum kPa x10 LE, [10] actual
  coil 0 off/1 suction/2 blow, [11..13] reserved 0.
- PATTERN 4B: period u16 LE, suctionMs u16 LE.
  period=clamp(period,400,30000);
  suction=clamp(suction, max(100,period-10000), min(20000,period-100)).
  Auto starts suction and alternates suction/blow, never off.
- INFO actuator protocol = 2. INFO 32B / UPDATE / UPDATE_STATUS are
  otherwise unchanged, including the signed manifest protocol field and
  release catalog at 1; only BEGIN refusal conditions also change.

## Requirements

- **FR-001 Trapped tracking**: vacuumPossiblyTrapped is set when suction
  is energized and cleared only after >=2000 ms continuous blow.
- **FR-002 Emergency release**: nonblocking yellow blow + pump override
  100% for 2000 ms, then all off. Triggered by STOP, dead-man expiry, BLE
  disconnect, and bench exit if trapped; immediate off if not. Host
  commands during release are ignored; STOP does not cancel it; it is
  exempt from pump/blow limits. Dead-man activity includes trapped.
- **FR-003 Limits**: 20 s continuous suction -> release + 2 s suction
  lockout; blow max 10 s continuous; pump 180 s -> release first if
  trapped, then 15 s lockout; vacuum-sensor running-open -> release if
  trapped. Priority: emergency release > lockouts/limits > host commands.
  Lockout flags are set from the trip; a post-release lockout's duration
  starts when the release ends. A pattern phase ending at its exact clamp
  is a normal transition, not a limit trip.
- **FR-004 OTA**: BEGIN refused when active, releasing, or trapped (bench
  mode included). Gates stay closed: no production key, bridge filesystem
  unverified.
- **FR-005 Boot/reset**: outputs off, no boot blow. Power-loss trapped
  vacuum and manual dump/relief are residual hardware items.
- **FR-006 Bench**: status only on `s`, no periodic printing; `test`,
  `p N`, `v 0..3` matching VALVE, `f 0/1`, `i`, `x`; echo/backspace kept;
  30 s dead-man; interlocks active; read-only `s`/`i` answer during a
  release, commands do not.
- **FR-007 Timing**: signed elapsed throughout, explicit bool/state for
  every timer, no 0 sentinel. Session/edging logic stays in EdgeLab.

## Acceptance criteria mapped to proofs or gaps

| Criterion | Proof / gap |
| --- | --- |
| CAPS/STATUS bytes, clamps, modes, unknown byte | test_milker_actuator.cpp |
| Trapped set/clear, release triggers, ignored commands | test_milker_actuator.cpp |
| 20 s/10 s/180 s limits, lockouts, running-open, OTA activity | test_milker_actuator.cpp |
| Inversion, millis 0, wrap, pin-init order, coil switching | actuator + test_valve_timestamp.py |
| INFO 2, manifest 1, OTA state machine unchanged | test_milker_ota.cpp, test_release.py |
| Default / sensor / gate-open compiles | Lane 2/3, compile-only for the gate |
| Physical release timing and trapped behavior | **GAP: hardware proof owed** |
| Manual dump/relief, power-loss behavior | **GAP: hardware item owed** |
| OTA bridge/apply/recovery | **GAP: spec 002 proofs owed, gates closed** |
| EdgeLab end-to-end on the device | **GAP: hardware e2e not run** |

## Gaps register

1. Our experiment: bench the product build with a fingertip/gauge at the
   barb - suction, hold, STOP, and time the 2 s blow release; repeat for
   dead-man and disconnect. Settles release timing and trapped behavior.
2. What we need: a manual dump/relief path fitted or proven for power
   loss; firmware cannot release vacuum with no power and does not blow
   on boot.
3. Owner decision/proof: spec 002 OTA hardware proofs and production key
   before any update gate opens; XGZP fit and scale verification.
