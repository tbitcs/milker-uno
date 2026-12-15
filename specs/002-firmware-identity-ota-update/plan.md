# Plan: MILKER-UNO Firmware Identity and Signed BLE Update (spec 002)

## Shape

- `firmware/milker_uno_r4/milker_ota.h` — pure, host-testable: identity
  and protocol constants, SHA-256/CRC-32, INFO/UPDATE_STATUS encoding,
  manifest validation, and the update state machine. Effects only
  through three hooks (verify, store, apply).
- `firmware/milker_uno_r4/milker_identity.h` — compile-time identity
  and gates; optional generated `milker_build_config.h` on the include
  path (outside the repo) so release identity never dirties the tree.
- `firmware/milker_uno_r4/milker_uno_r4.ino` — three characteristics, a
  bounded command queue filled by the BLE callback, `serviceOta()` in
  `loop()` between BLE polls, the stock-core bridge adapter behind
  `MILKER_OTA_BRIDGE_FS_VERIFIED`, output inhibit in the single command
  path plus loop enforcement, bench `i`.
- `tools/release.py` — pinned build, manifest, external openssl
  signing, catalog, verify. No key generation, no repo-contained keys.
- `tests/host/` — C++ protocol tests and Python release tests.

## Why this shape

The bridge links are the unproven part, so they are isolated behind
hooks and a compile gate; everything decidable without hardware is
pure and tested on the host. The existing official bridge/bootloader
does the flashing; no custom bootloader. Default builds compile the
adapter out entirely and refuse BEGIN, so shipping identity first
cannot stage or flash anything by accident.

## Sequence

1. Pure protocol + host tests. 2. Sketch wiring, inhibit, adapter.
3. Compiles: default, sensor, gate-open compile check. 4. Release
tooling + tests + dry runs. 5. Docs. 6. Hardware proofs (spec §Hardware
proofs) and owner key setup — separate, owner-gated, not this build.
7. Only then: gate-open build over USB, first EdgeLab update.
