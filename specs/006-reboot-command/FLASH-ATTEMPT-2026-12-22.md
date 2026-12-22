# Build 8 OTA flash attempt, 2026-12-22: image applied on-device, device dark on BLE afterwards

Status: **flash pass STOPPED at the post-apply verification step.**
Everything up to and including the on-device apply completed with
evidence; the device has not advertised since. TC-AUTH-08 and the
TC-REBOOT-09 on-air legs were not run. Spec 005 T012 and spec 006
T010 stay OPEN. Recovery needs physical access to the board (see
the end).

## What was built and verified before the push

- Build 8 image: `milker-uno-1.1.0+8.bin`, 104,308 bytes (ceiling
  122,880), sha256
  `9c034cec19075afe5eabb9853fcd162aee9d0a9d1b4e1893799d1f2e3b758db2`.
  Signed on tower-compute; `release.py verify` against the
  production public key: signatures verified. RAM proof addresses
  identical to builds 6/7 (copy-down 0x20000000, erase
  0x200002c8, write 0x20000358). Host suite green locally and on
  the tower (OTA 104, actuator 1,354,823, bond 53, reboot 40,
  release OK, consistency OK, valve 15; all zero failures).
- Build 7 (spec 005 only) was never pushed and is superseded by
  build 8, as ordered.
- EdgeLab client legs merged to EdgeLab main `d70d1643` (Lane 2
  GREEN: unit 5,814/5,814, boot and smoke clean) and deployed:
  bridge by file copy with dated backups (the two lease files are
  a proven union with the production MILKER-LEASE-002 state:
  bridge suite 210/210 plus the lease branch's own tests 8/8),
  bridge restarted healthy; app deployed as v1.5.29 (dist
  byte-identical to v1.5.28 because the one app change, a typed
  pairing helper, is tree-shaken out until a consumer lands;
  served bytes verified on loopback and tailnet, ST origin
  drop-in intact). Firmware catalog adopted: production catalog
  carries builds 6 and 8, signatures verified, build 6 entry kept,
  dated backup `catalog.json.prev-build6-2026-12-22`.

## The push (bench route, owner-approved OTA)

Preconditions re-verified immediately before (13:38 EST): bridge
idle and healthy, no BLE connection held, device INFO still build
6, UPDATE_STATUS idle (state 0, error 0), six STATUS samples
all-zero, CAPS `0264ee02204e08` unchanged.

Transfer via the proven bench client against the build 8 catalog:
BEGIN, manifest (144 B), COMMIT to state 2 in 0.54 s, image
104,308/104,308 bytes in 1,630 chunks at 261 B/s in 400.4 s,
FINISH to state 4 (READY) with error 0, which is the on-device
full-image hash and signature verification passing. APPLY sent
13:45:54 EST; the device disconnected 0.30 s after APPLY, the
established install behaviour.

## Where it stopped

The bench client's post-apply rescan could not reconnect (connect
timeout). Independent checks, all negative:

- 30 s name scan (bleak): device not found.
- 40 s bluetoothctl scan: adapter healthy, other devices visible,
  no advertisement from C0:4E:30:11:D9:DD.
- 90 s bleak scan: 7 devices seen, none of them the Milker.

The device has been off the air for 8+ minutes since APPLY. The
build 6 flash precedent was back on BLE in about 19.3 s. The
device is not worn, no output was ever commanded in this pass,
and its last verified state before the push was all-zero; a board
that is not running its firmware has all outputs off (the pump
and valve are firmware-driven; the fan relay rests ON by hardware
default, as it does in every powered idle state).

## What is not known, and what would prove it

The staged image verified on-device before APPLY, and the
install mechanism (RAM-resident copy-down) is unchanged in form
from the successful build 6 install with identical RAM addresses,
so an install-path fault is possible but not the leading
suspect. The leading suspect, unproven: builds 7 and 8 carry a
new boot path (spec 005 bond-store initialisation and BLE
security/pairing setup) that had never run on hardware before
today, because build 7 was held and never flashed. A hang or
fault in that path, before BLE advertising starts, fits the
evidence. A 12V power event at the bench during the install
cannot be excluded or confirmed remotely.

There is no remote recovery path: the board runs on 12V only and
is not on USB (its normal state since 2026-12-16), and it is not
on BLE. Discriminating between the suspects, and any recovery,
needs the board in hand:

1. Power-cycle the 12V feed and watch for BLE advertising.
2. Put the board on USB: the bench serial shows the boot log
   (where setup stops, if it stops), and the documented
   1200-baud-touch + bossac route can write a known-good signed
   image directly (that route bypasses the OTA engine; the OTA
   anti-rollback counter only binds OTA applies).

## Still owed after recovery

- INFO readback of the running build, then the TC-AUTH-08 legs
  and TC-REBOOT-09 on-air legs exactly as planned (phases are
  scripted and staged on the tower in
  `~/.syncyard/worktrees/stroker-arduino/build8-reboot-2026-12-22/flash/`).
- Spec 005 T012 and spec 006 T010 closure, the EdgeLab record's
  final FLASH verdict, and the task-list E4 annotation. All stay
  open until the device is back and the legs are run.
