# E3 funscript calibration, measurable leg, 2026-12-23

EdgeLab task list item E3 (funscript feel calibration on the bench).
This record covers the MEASURABLE leg only: playback timing and
actuation fidelity of funscript-driven output against the bench
device, measured over the bench BLE client with STATUS readback as
the measurement surface. The feel judgment is the owner's and stays
open; this record contains numbers only and makes no subjective
claim.

Device: MILKER-UNO, Arduino UNO R4 WiFi, BLE C0:4E:30:11:D9:DD, on
tower-compute (USB + 12V), firmware 1.1.0 build 11. Bench only; the
device was not worn. No output beyond the brief low-output shape
below was commanded.

## Preconditions (measured immediately before the run, 07:31 EST)

- Bench BLE precheck PASS: INFO build 11 (fw 1.1.0, target
  0x23411002, CAPS 0264ee02204e08, unchanged from the build 11
  flash record), UPDATE_STATUS state 0 / error 0 (idle), six STATUS
  samples with the interlock surface (pump/mode/coil/flags) zero.
- Bench serial `i`: `MILKER-UNO fw=1.1.0 build=11 ...
  configured=yes bonds=1`.
- Production bridge: `edgelab-ble-bridge.service` active with no
  journal session activity in the prior 30 minutes; BlueZ Paired:
  yes / Bonded: yes / Connected: no. No session or lease held.
- Bench path only: the bleak bench client in the OTA proofs tools
  (`ota-proofs/tools/ble_common.py`), not a live app session and
  not the production bridge.

## Method

- Command mapping: EdgeLab's own funscript engine
  (`src/core/funscriptSync.ts`, `funscriptCommandAt`): position is
  the linear interpolation of the script actions; speed is
  |position slope per second| / 4 clamped to 0..1. The Milker PUMP
  byte is round(speed x 100), capped at 30 (the established brief
  low-output shape; PUMP=30 is the value every prior bench proof
  used). Playback sampled every 100 ms; a PUMP write was sent on
  value change plus a refresh at least every 250 ms (BLE dead-man
  is 750 ms; identical writes feed it, spec 004).
- Fixture funscript (pos 0..100, at in ms): (0,0) (2000,0)
  (4000,96) (6000,96) (7000,0) (9000,0) (13000,96) (15000,96)
  (16000,0) (20000,0). Steady-state commanded PUMP values implied
  by the fixture slopes: 12 (0.48/s ramp over 2 s), 24 (0.96/s
  ramp over 1 s), 6 (0.24/s ramp over 4 s), 0 on every hold.
- Measurement surface: STATUS notifications (69 received over the
  run), each logged with host monotonic receive time; every PUMP
  write logged with its script time and write duration. Playback
  ended with STOP at script 20,094 ms, followed by a 3 s
  verification window.

## Measured results (numbers only)

- Writes: 58 PUMP writes (change + refresh). Write-with-response
  duration: min 86.1 ms, median 88.4 ms, mean 89.6 ms, max 97.0 ms.
- STATUS notification cadence: median interval 487 ms, min 0 ms
  (change-driven duplicates), max 537 ms.
- Commanded value segments: 16 (including the zero segments).
  Every commanded segment value was observed in STATUS at least
  once: 16 of 16, no dropped segment at the readback surface.
- Latency, commanded segment start to first STATUS sample showing
  that segment's value: min 88 ms, median 94 ms, max 195 ms (the
  195 ms case is the initial zero segment measured from connect;
  the max over output-changing segments is 143 ms), mean 106 ms.
- Timing error of steady-state values against the fixture's
  nominal boundaries: the steady value's first write landed
  +189 ms to +343 ms after the nominal boundary (8 boundaries:
  +343, +294, +243, +218, +267, +264, +213, +189 ms). The offset
  is the host player loop's cadence (100 ms sample + ~89 ms write
  serialization) plus one transitional slope sample at each
  boundary, which the EdgeLab mapping itself produces: slope is
  computed between consecutive samples, so the sample straddling a
  boundary yields an intermediate speed. Transitional commanded
  values observed: 9, 6, 17, 4, 2 (each for one sample interval).
- Commanded nonzero PUMP values: {2, 4, 6, 9, 12, 17, 24}.
  Nonzero values observed in STATUS: {2, 4, 5, 6, 9, 12, 13, 17,
  20, 24}. Values 5, 13, 20 were observed in STATUS during
  transitions but were never commanded; they are device-side
  intermediate values during pump changes (three samples, all at
  segment transitions).
- Fidelity bounds: maximum PUMP observed 24 (cap 30, never
  exceeded); mode, coil and flags were zero in every one of the
  69 STATUS samples during playback.
- STOP: sent at script 20,094 ms; the post-STOP window (4 samples
  at +1 s and later) was all-zero on pump/mode/coil/flags.
- Post-run re-verification: INFO build 11, UPDATE_STATUS idle,
  STATUS all-zero across samples, bench serial `configured=yes
  bonds=1`, BlueZ Paired/Bonded yes, Connected: no.

Raw run log: tower `/tmp/e3_raw.json` and `/tmp/e3_play.log` for
this run (ephemeral bench scratch; the numbers above are the
record of it).

## Closure state

- E3 measurable leg: DONE by this record.
- E3 feel judgment: OPEN, owner's call, not addressed here.
