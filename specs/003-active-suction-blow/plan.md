# Plan: Active Suction/Blow

Pure state machine in `firmware/milker_uno_r4/milker_actuator.h`
(caller-supplied time, no Arduino, no I/O), mirroring the milker_ota.h
seam. The sketch owns pins (enable-first Channel B switching: D11 low,
D13 select, D11 high), BLE, serial bench, fan, optional sensor, and OTA,
and calls `actuator.tick()` once per non-blocking loop pass. One command
path for BLE and bench. Host logic tests first, then compiles; no hardware
in this feature. Lanes: 1 targeted host tests, 2 full host suite plus
compiles and consistency, 3 clean rebuilds of every variant plus static
checks. Hardware e2e owed and named, never implied.
