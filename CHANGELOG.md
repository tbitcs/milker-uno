# Changelog

Dates are when things were proven, not when they were hoped for.

## 1.1.0, build 8 (built 2026-12-22; flash record in specs/006-reboot-command/)

- REBOOT command (spec 006): a standalone reset on command
  (characteristic 720b), outside OTA. The machine safes itself
  first (active release if trapped, else all off) and resets once
  idle, within 3 s. Gating follows the bond state (owner ruling
  2026-12-22): open on any connected link while no bonds exist,
  so the boot after it reopens the first-run pairing window (the
  remote recovery for a missed window); an encrypted link is
  required once any bond exists. Never a dead-man feed, mutates
  no persistent state, dropped during an update session. Bench
  serial twin: `reboot`.
- Carries build 7's content unchanged otherwise (spec 005 BLE
  authentication + spec 004 robustness set). Protocol stays v2;
  CAPS/STATUS/INFO bytes unchanged.
- Build 7 was built and signed but never flashed; build 8
  supersedes it and is the image the owner-approved OTA flash
  carries.

## 1.1.0, build 7 (built 2026-12-22, NOT flashed; superseded by build 8)

- BLE authentication (spec 005): PUMP/VALVE/PATTERN/UPDATE require
  an encrypted link (LE Secure Connections bonding, up to 4 bonds
  persisted in data flash); new bonds only inside a pairing window
  (first-run boot window or the bench `pair` command); STOP and the
  read-only characteristics stay open on any connected link.
  Protocol stays v2; CAPS/STATUS/INFO bytes unchanged.
- Includes the spec 004 external-review robustness set (idempotent
  AUTO/PATTERN writes, unconditional dead-man, OTA queue-overflow
  gating, bounded serial console, release-tooling hardening), which
  shipped in source on 2026-12-17 and had not been flashed either.
- Host-proven only: full host suite, pinned-toolchain compiles,
  signed catalog verification. The device still runs build 6; the
  flash and the on-air proof (TC-AUTH-08) are a separate owner
  decision. See specs/005-ble-authentication/BUILD-RECORD.md.

## 1.1.0, build 4 (2026-12-15)

- Protocol v2 active suction/blow: red coil suction (B+/GND, D13 HIGH),
  yellow blow (B-/GND, D13 LOW), mutually exclusive, no passive vent
  claimed, coils-off is hold, trapped-vacuum tracking, timed active
  release, 750 ms dead-man, 20 s suction / 10 s blow / 180 s pump limits.
- Hardware-proven on the reference unit: physical fan, suction, hold,
  blow, auto and final release; real BLE client connect, suction/blow/
  off/auto, STOP release, disconnect release, ending flags 0x00.
  Maintainer acceptance the same day.
- Firmware identity (INFO) and signed BLE OTA: ECDSA P-256 manifest,
  RA4M1 self-programming, 122,880 byte ceiling, self-reset proven
  (build 4 back on BLE 18.6 s after APPLY, no USB, no manual reset).
  Default source builds still refuse updates; USB recovery remains.
- Host tests: OTA, actuator state machine, release tooling, docs and
  protocol consistency, valve timestamp regression.

Earlier builds 1 to 3 were bring-up and OTA-proof steps on the
reference unit, not releases for other builders. Build 3 boards need
one USB seed before self-reset OTA. Open and deferred items are in
[TODO.md](TODO.md); nothing there is silently done.

## Unreleased

- Buttplug/Intiface assessment (docs/intiface-buttplug-assessment-2026-12-22.md):
  no existing protocol matches this device; no adoption, no firmware
  change. The same pass completed the API documentation in
  docs/BLE-INTEGRATION.md against the firmware source: lockout and
  running-open command semantics, the no-NAK rule, the PATTERN
  short-write rule, the post-release dead-man restart, and full byte
  maps for INFO, UPDATE_STATUS, every UPDATE command, and the signed
  manifest, with the update error behaviour split into recoverable
  and terminal classes. Documentation only.
- Manual dump/relief valve documented as a required safety item:
  parts-list entry with buying specs in BUILD-GUIDE §2, a fitting
  section with leak check and dead-machine function test in §4, and
  matching wording in SAFETY.md. Documentation only — the parts are
  not bought and nothing is fitted or proven yet (TODO.md).
- Removed the restrictive vendored Renesas code-flash driver from the
  tree; this tree is MIT throughout. OTA is now a builder-supplied
  optional dependency (pinned source, gitignored, RAM placement proven
  at link time by tools/release.py), because the shipped Arduino core
  has code-flash programming compiled out and the RA4M1 manual does not
  document the sequencer safely enough for an original driver. No
  firmware behavior change; no new hardware proof claimed. See
  docs/OTA-FLASH-DRIVER.md.
- Open-source polish: safety, security, contribution, third-party
  notices, documentation index, CI workflow, stale-claim corrections
  in current documents. No firmware behavior change.
