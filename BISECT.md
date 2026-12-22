# Bisect variant a2: spec 005 SMP glue WITHOUT BLEEncryption flags

Build 7 content (branch build/ble-auth-build7-2026-12-22) with
the four BLEEncryption property additions reverted to main's
declarations. Bond store, security callbacks, setPairable and
servicePairing all present, exactly as build 7. Bench build
9013, bossac only. (Comments above the characteristics still
describe the build 7 intent; the declarations govern.)
