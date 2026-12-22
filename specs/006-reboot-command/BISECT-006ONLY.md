# Bisect variant: spec 006 only (no spec 005) — build 9 bench bisect

Branch `build/bisect-006only-2026-12-22`, off main `405fc94`
(the build 6 baseline plus spec 004). Purpose: separate spec 006
from spec 005 on hardware after build 8 faulted on the first
central connection (see FLASH-ATTEMPT-2026-12-22.md, recovery
section). The companion bisect image is the build 7 content
(spec 005 only, branch `build/ble-auth-build7-2026-12-22`).

What this branch carries, and only this:

- `milker_reboot.h` and the REBOOT characteristic (720b), its
  write callback, the loop() reboot service, and the bench
  `reboot` twin — byte-identical in shape to build 8's spec 006
  delta.
- The gate inputs are stubs: there is no bond store on this
  branch, so the pure policy is fed bondCount 0 /
  linkEncrypted false, which it reads as permitted (the command
  is open while no bonds exist). The connection path — GATT
  table, callback, loop service — is what the bisect measures;
  the gate inputs do not touch it.
- `milker_bond.h` is present ONLY so the spec 006 host test
  (test_milker_reboot.cpp, which composes the two policies)
  compiles unchanged. The sketch does not include it; no bond
  code is in the firmware image.

Bench-only: flashed by USB bossac, never catalogued, never
OTA. Build number 9011 when built for the bisect.
