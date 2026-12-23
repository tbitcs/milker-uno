# E5 power-loss-during-OTA-copy-down proof, 2026-12-23: SKIPPED at a precondition

EdgeLab task list item E5. Spec 002's hardware proof list has
carried "power loss during apply" as untested since 2026-12-15
("Power loss during copy-down still untested", spec 002 amendment
2026-12-15). This run was commissioned 2026-12-23 as item 10b of
the EdgeLab remainder program, with the standing rule: if anything
is not perfectly clean at any precondition, skip the item and
report; do not improvise.

Outcome: SKIPPED before any OTA was started. One precondition
fails and cannot be met from the host. No build 12 was created,
the production catalog is unchanged, and the device was not
touched by any update traffic.

## Preconditions as measured (2026-12-23, 07:31-07:36 EST)

PASS:

- Production catalog verified: `release.py verify` against the
  production public key: "catalog OK: 3 release(s) (signatures
  verified)"; catalog builds [6, 8, 11], build 11 is current.
- Device INFO build 11; STATUS interlock surface zero across
  samples; UPDATE_STATUS state 0 / error 0 (idle).
- Production bridge idle: service active, no journal session
  activity in the prior 30 minutes, BlueZ Connected: no (no
  session, no lease).
- Bossac recovery route available: board on USB, USB serial
  C04E3011D9DC visible (`/dev/serial/by-id/usb-Arduino_UNO_WiFi_R4_
  CMSIS-DAP_C04E3011D9DC-if01`, bench port /dev/ttyACM6), bossac
  1.9.1-arduino5 present, and the proven `bossac_flash.sh`
  (1200-baud touch + bossac -R) from the build 11 gate worktree.
- Item 10a (E3 measurable leg) finished cleanly immediately
  before this check; the device was re-verified all-zero after
  it (see the E3 record of the same date).

FAIL (the skip reason):

- No host-controllable means of cutting the device's 12V power
  exists on this bench. The board is dual-powered (USB + 12V).
  `uhubctl` on tower-compute reports "No compatible devices
  detected" (re-run today; the same result and the same
  conclusion are recorded in FLASH11-OTA-2026-12-23.md, "Still
  owed": a genuine device power cycle is not achievable from the
  host, and the host controls at most the USB side). No relay,
  smart plug, or other switched 12V feed is fitted or recorded in
  any bench record; every 12V power cycle in the bench history
  (build 8 recovery, 2026-12-22) was done by the owner by hand.
  A USB-side cut would not power the device down at all while
  12V is connected, and a reset is not a power loss, so no
  substitute action is the E5 proof.

## The step plan that was to run (written before any start, per the commission)

Design basis (spec 002, amendment 2026-12-15): APPLY disconnects
BLE, copies the signed staged image from bridge SPIFFS to upper
application flash at 0x22000, re-hashes it against the signed
SHA-256 and checks its vector table, then RAM-resident code
erases/copies upper flash to the application region at 0x4000
and resets. The copy-down phase named by E5 is that post-APPLY
sequence. Its observable window is short: in the build 11 flash
the device disconnected 0.30 s after APPLY and was back on BLE
20.5 s after APPLY, with the whole copy-down inside that window.
The design's promise differs by interruption point: a power loss
during the SPIFFS-to-upper copy leaves the running build 11 image
at 0x4000 untouched, so the device is expected to return on build
11; a power loss during the erase/copy into 0x4000 can leave the
application region incomplete, in which case the design promise
is only that the stock bridge and Arduino bootloader are
untouched, so USB recovery via the bossac route remains. There
is no A/B rollback.

Plan, once a timed 12V cut is possible:

1. Build 12: version/build bump only over build 11's exact tree,
   signed on tower-compute with the production key in
   ~/.config/milker-uno, catalogued with ELF/map retained,
   signature verified; production catalog adoption with a dated
   backup first (build 11 cannot OTA onto itself; builds are
   strictly increasing).
2. Re-verify all preconditions above, then OTA build 12 with the
   bench client (`ble_update.py full`, production catalog).
3. At APPLY, cut 12V at a named point inside the copy-down
   window (first attempt: immediately on the APPLY disconnect,
   which is the earliest observable copy-down evidence), USB left
   connected for serial observation; wait 30 s; restore 12V.
4. Verify: device returns on a working firmware (build 11 if the
   cut landed in the SPIFFS-to-upper copy, per the design above;
   the returned build is itself the evidence of where the cut
   landed), INFO/CAPS read correctly, bond persists (bonds=1,
   bonded reconnect with no pairing), settings intact, STATUS
   all-zero, fault record read and reported.
5. If the device does not return per the design, restore build
   11 from the production catalog via the bossac route and record
   the failure exactly.

## What is needed to unblock

One of: (a) the owner present at the bench to cut and restore
12V on a timed signal during the APPLY window (the window is
about 20 s end to end and the cut point is the APPLY disconnect,
so this needs a rehearsed signal, not a message round trip), or
(b) a fitted, host-controllable switch on the 12V feed (relay or
smart plug) recorded in the bench setup. Until one exists, E5
stays open and unattempted; it is not failed, it was not run.

## Final device state (verified after the skip decision)

INFO build 11 (fw 1.1.0), UPDATE_STATUS idle, STATUS all-zero
across samples, bench serial `configured=yes bonds=1`, BlueZ
Paired/Bonded yes, Connected: no. Production catalog unchanged
at builds [6, 8, 11], signatures verified.
