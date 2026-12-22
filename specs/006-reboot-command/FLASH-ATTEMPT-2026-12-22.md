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

## Recovery, 2026-12-22 evening: build 8 faults on central connection; build 6 restored over USB

Outcome (b) of the recovery brief, with one correction to the
brief's premise: build 8 does not hang at boot. It boots,
advertises, and answers the bench console. It faults when a BLE
central connects. Build 6 was restored by the documented
1200-baud-touch + bossac route and verified; build 8 was NOT
re-attempted. Spec 005 T012 and spec 006 T010 stay OPEN.

### Timeline and evidence (all EST, tower-compute)

- 17:31 The owner power-cycled the 12V feed and put the board
  on USB: `usb-Arduino_UNO_WiFi_R4_CMSIS-DAP_C04E3011D9DC-if01
  -> ../../ttyACM6` in /dev/serial/by-id (lsusb device 2341:1002).
- ~17:33 A bluetoothctl scan found `MILKER-UNO`
  (C0:4E:30:11:D9:DD) advertising again, alongside healthy
  control advertisers. The power cycle alone had brought the
  radio back.
- Bench serial across a reset window captured zero bytes. That
  is by design, recorded here so the empty capture is not
  misread later: setup() prints no banner ("No banner here: on
  the UNO R4 WiFi, opening the USB port does NOT reset the
  board... The UART answers when spoken to", milker_uno_r4.ino
  setup()).
- ~17:36 Read-only BLE connect attempt 1 (identity/STATUS
  check, no writes): device found in 0.3 s, then the connection
  stalled inside GATT service discovery and hit the bleak 30 s
  timeout. Afterwards the device was no longer advertising
  (30 s scan, controls healthy), and the bench console was dead
  (no echo, no answer to the read-only `i` command).
- OpenOCD over the board's CMSIS-DAP (SWD, R7FA4M1AB.cfg)
  attached and reported, verbatim: `Error: ra4m1.cpu --
  clearing lockup after double fault`. The CPU had escalated
  to lockup. OpenOCD cleared it and reset the target.
- After that reset, build 8 booted clean: advertising, and the
  bench console answered `i` verbatim:
  `MILKER-UNO fw=1.1.0 build=8 buildId=none target=0x23411002
  protocol=2 updateProtocol=1 configured=yes bonds=0`.
  So setup() completes, including loadBondStore(), BLE.begin(),
  and advertise; bonds=0 confirms no pairing ever completed.
- Connect attempt 2 reproduced the stall identically. The CPU
  was then halted in the debugger and read in the fault state:
  xPSR 0x21000003 (IPSR 3, inside the HardFault handler),
  CFSR 0x00008200 (BFSR: PRECISERR + BFARVALID), HFSR
  0x40000000 (FORCED: a configurable fault escalated),
  BFAR 0x2001a32a (an SRAM address), MSP 0x20007c48.
  A precise bus fault on a wild or offset SRAM pointer,
  escalated to HardFault, in code a central connection
  exercises. The original incident fits the same trigger: the
  bench client's post-APPLY reconnect was the first central
  connection build 8 ever took.
- Build 6 never showed any of this: the whole 400 s build 8
  OTA transfer ran over a build 6 BLE connection, and the
  restored build 6 connects cleanly (below). The host stack
  (BlueZ/bleak, adapter AC:F2:3C:77:E9:22) is exonerated by the
  same-day controls.

### Restore (bossac, bypassing the OTA engine)

- Image: `milker-uno-1.1.0+6.bin`, 98,280 bytes, sha256
  `b38d1b9f5b6ab4261b2d8691ae79c227a88808f9d6c659897791d761c2576bce`,
  matching the EdgeLab production catalog's build 6 entry
  exactly (the raw RA4M1 bin; the signed manifest lives in the
  catalog, not in the bin). The OTA anti-rollback counter binds
  OTA applies only, so the USB route may write build 6.
- 1200-baud touch on /dev/ttyACM6, then bossac 1.9.1-arduino5
  `-d --port=ttyACM6 -U -e -w <bin> -R`: 24/24 pages written,
  "Done in 5.839 seconds", reset() issued. (A first bossac run
  ~30 s after an earlier touch reported "No device found"; the
  touch and the write must be one motion.)
- Verification: bench console `i` ->
  `MILKER-UNO fw=1.1.0 build=6 buildId=none target=0x23411002
  protocol=2 updateProtocol=1 configured=yes`. The staged
  read-only precheck then PASSED over BLE: connect clean
  (ATT MTU 242), CAPS `0264ee02204e08` (unchanged), INFO build
  6, UPDATE_STATUS state 0 / error 0, and 6 STATUS samples with
  pump/mode/coil/flags all zero (fan=1 in the first samples is
  the designed boot fan tail). The device is back in normal
  service on build 6.
- The build 8 image and the production catalog (builds 6 and
  8) are left exactly as they were; this record is the
  explanation of that state. The EEPROM bond-store image build
  8 wrote remains in EEPROM; build 6 ignores it (bonds=0 was
  read from build 8 before the restore; no bond ever existed).

### Root cause, as far as the evidence goes

PROVEN: the fault is in the builds 7/8 delta, on the central
connection path, and it is a precise bus fault at an SRAM
address (BFAR 0x2001a32a), not a boot hang, not a radio
failure, and not the install path (the image verified
on-device and boots).

NOT PROVEN, stated as correlation only: which new code faults.
The candidates are the spec 005 ArduinoBLE 2.1.1 security
machinery (the bond-store callbacks registered with
setStoreIRK/setStoreLTK/setGetLTK/setGetIRKs/setDisplayCode
and the pairable state machine; the stack invokes IRK
resolution on connections from resolvable-address centrals)
and build 8's added REBOOT characteristic (720b) in the GATT
table. Builds 7 and 8 were never separated on hardware (build
7 was held and never flashed), so this record does not
attribute the fault between spec 005 and spec 006. The
sketch-side bond callbacks read as bounded on inspection
(count <= MAX_BONDS 4, static pools); nothing there is
convicted either.

Evidence limit, recorded plainly: the faulting function could
not be symbolicated. The production build 8 ELF was produced
in a temporary directory that the release tooling deleted;
the surviving sketch-cache ELFs do not symbolicate the
captured exception-frame slots to firmware code (they land in
libc formatting routines), so no function name is claimed.

### What build 9 must do

1. Bisect on the bench before any OTA: a spec-005-only build
   and a spec-006-only build, each connection-tested (scan,
   connect, service discovery, reads) against the real central
   stack, so the fault is attributed to one spec before the
   combined build is attempted again.
2. Retain the production ELF and map file with the catalog,
   permanently, so any future fault can be symbolicated.
3. Add a fault-capture path: a HardFault handler that records
   CFSR/HFSR/BFAR and the stacked PC somewhere a bench session
   can read (EEPROM or the bench console at next boot), so the
   next fault names itself instead of needing a debugger.
4. Make a connection test against BlueZ/bleak and the EdgeLab
   bridge (discovery, open reads, an SMP pairing, a bonded
   reconnect) a release gate for any build carrying spec 005
   or 006 content, run on hardware before OTA is offered.
5. Only then re-run TC-AUTH-08 and TC-REBOOT-09 in full and
   close spec 005 T012 / spec 006 T010.
