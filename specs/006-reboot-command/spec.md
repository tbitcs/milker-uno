# Spec 006: REBOOT command (remote reset, bond-aware gating)

Tier 2 standard project work (firmware command-surface addition).
Owner orders 2026-12-22: the reboot command itself (13:09 EST),
its gating ruled the same day (13:11 EST), and the flash of the
build that carries it approved as an OTA bench operation (12:54 /
13:06 EST). This spec rides on spec 005 (BLE authentication): it
ships in firmware build 8, which is build 7's content (spec 004 +
spec 005) plus this command. Build 7 was built and signed but
never pushed; build 8 supersedes it.

## Why this command exists

Until now the only remote resets were the OTA APPLY self-reset
(device-side by design since the owner's 2026-12-15 order, proven
on air in the build 6 flash) and physical power. Spec 005's
pairing window opens at boot only when the bond table is empty,
so a missed first-run window after the build 8 flash would strand
first pairing until someone power-cycles the board by hand. A
commanded reset reopens that window remotely: with an empty bond
table, a boot is a first-run boot. The command is the recovery
path for first pairing, and a general remote reset once bonded.

## Design decision (placement and gating)

1. **Placement: a dedicated characteristic.** REBOOT is a new
   write characteristic, UUID
   `9e731000-4b1e-4f6a-b3c2-1a5d8e0f720b` (the next free suffix
   after UPDATE_STATUS 720a), `BLEWrite |
   BLEWriteWithoutResponse`, 1 byte, any value. Two placements
   were rejected:
   - An opcode inside UPDATE (7209): UPDATE carries the static
     `BLEEncryption` ATT permission (spec 005 R-1/R-6), so a
     reboot there would require an encrypted link
     unconditionally. With an empty bond table no peer can be
     encrypted yet, so the command could never serve its
     recovery purpose.
   - An overloaded STOP (7206): STOP's contract is "safe the
     machine", tested as such everywhere; a reset is a different
     act with different preconditions, and overloading the one
     characteristic that must never become harder to use would
     blur exactly the wrong contract.
2. **Gating is dynamic, so it cannot be an ATT permission.**
   ArduinoBLE permissions are fixed at declaration; the rule
   below depends on live bond-table state. REBOOT is therefore
   declared WITHOUT `BLEEncryption`, and the gate is enforced in
   the command path by the pure policy in `milker_reboot.h`:
   a write takes effect only if the bond table is empty OR the
   link is encrypted. A write that fails the gate is dropped
   silently, consistent with the protocol's no-NAK rule (there
   is no error characteristic; STATUS is the only feedback, and
   a dropped reboot is visible as the device simply not
   resetting). The sketch learns the link state from
   `BLE.paired()` (the pinned stack's ATT peer-encryption
   state: any connected peer link AES-encrypted; this device
   serves one central at a time).
3. **The gate, as ruled by the owner 2026-12-22 13:11 EST:**
   open only while the bond table is empty; once any bond
   exists, a bonded, encrypted link is required. The empty-table
   state is already the device's enrollment state (spec 005:
   the first-run window opens at an empty-table boot), so an
   open reboot there adds no new exposure class: anyone in
   range during first run could already pair and take the
   machine over entirely; a reboot only restarts it, outputs
   off. Once a bond exists, that argument inverts, and the
   command takes the same protection as the actuation writes.
4. **Execution is the OTA safe-state path, then reset.** An
   accepted write is recorded by the BLE callback and nothing
   else (no protocol work in callback context, the UPDATE queue
   discipline). In loop() the request is serviced: if an OTA
   session is in progress the request is dropped (the update
   path owns resets while it runs; APPLY resets itself). If
   the gate passes, the firmware safes the machine through the
   existing forceSafeState path (active release if vacuum may
   be trapped, else all off immediately) and resets with
   NVIC_SystemReset() as soon as the machine is idle, bounded
   by a 3 s grace (the release is 2 s; the bound exists so a
   wedged state can never veto a reset forever — a reset is
   itself a safe state: boot is outputs off, no boot blow).
   The sequence, once accepted, is committed: a disconnect
   during it does not cancel it (disconnect safes the machine
   anyway).
5. **The command is not a dead-man feed and mutates nothing.**
   A REBOOT write never calls the actuator's feed path, never
   extends any timer, and touches no bond record, no CAPS or
   INFO content, and no setting. The bond image bytes after a
   commanded reset are the bytes before it (the reset itself
   writes nothing to data flash).

## Requirements

- **R-1** REBOOT (720b) accepts a write on any connected link;
  the write takes effect only when
  `milker_reboot::rebootCommandPermitted(bondCount,
  linkEncrypted)` is true: bond table empty, or link encrypted.
  Otherwise the write is dropped with no response, no state
  change, and no dead-man feed.
- **R-2** An accepted reboot safes the machine first (active
  release if trapped, else all off, via the existing
  forceSafeState path) and resets once the machine is idle or
  3 s have elapsed since acceptance, whichever comes first.
  It never resets with outputs driven.
- **R-3** A reboot request received while an OTA session is in
  progress (the update engine is inhibited) is dropped. The
  OTA APPLY self-reset behaviour is unchanged.
- **R-4** With an empty bond table, the boot that follows a
  commanded reset opens the 180 s first-run pairing window
  (spec 005 R-4 boot rule, unchanged). With a non-empty table
  it does not; bonded reconnect works as before.
- **R-5** The command changes no persistent state: bonds,
  settings, CAPS, INFO, and the OTA staged state rules are
  exactly as before the write. Actuator protocol stays v2;
  CAPS/STATUS/INFO layouts and all existing UUIDs are
  unchanged. Clients learn REBOOT exists from the GATT table.
- **R-6** The bench serial console gains the twin command
  `reboot` (bench mode = physical presence at the device): it
  runs the same accepted path (safe, then reset) and is
  refused while an OTA session is in progress, like the other
  bench actuation commands. Bench dead-man conventions are the
  bench console's own and are unchanged.
- **R-7 (client, EdgeLab)** The tower bridge gains a Milker
  reboot operation over 720b with the same typed-error
  discipline as spec 005 R-8: an insufficient-encryption GATT
  failure on the write (the bonded-table case reached by an
  unbonded bridge) surfaces as `pairing_required`, never a
  generic error; the bridge never reboots autonomously (only
  on an explicit app/operator request). The bridge contract
  change, if any, is named in the client record; app changes
  ship only if the contract requires them.

## Test cases

- TC-REBOOT-01 Gating matrix (pure): (0 bonds, unencrypted)
  permitted; (0, encrypted) permitted; (1..4 bonds,
  unencrypted) refused; (1..4, encrypted) permitted.
  tests/host/test_milker_reboot.cpp
- TC-REBOOT-02 Static matrix unchanged: REBOOT is in the
  CharId matrix as NOT statically encryption-required; the
  statically gated set is still exactly PUMP/VALVE/PATTERN/
  UPDATE. tests/host/test_milker_reboot.cpp +
  tests/host/test_milker_bond.cpp (unchanged expectations)
- TC-REBOOT-03 Reset sequencer (pure): armed while machine
  active -> no reset until idle; armed while idle -> reset on
  the next pass; still active at the 3 s grace -> reset;
  never armed -> never resets; elapsed arithmetic is the
  signed convention (wrap-safe). tests/host/test_milker_reboot.cpp
- TC-REBOOT-04 Recovery script (pure, composed with spec 005
  policy): empty store -> reboot permitted on an unencrypted
  link -> sequencer resets -> simulated boot opens the
  pairing window (PairingWindow::bootWindowApplies) -> a bond
  completes -> the same unencrypted reboot write is now
  refused, and an encrypted one is permitted.
  tests/host/test_milker_reboot.cpp
- TC-REBOOT-05 No mutation: across the TC-REBOOT-04 script,
  the bond persistence image bytes change only at the bond
  completion step, never at a reboot step.
  tests/host/test_milker_reboot.cpp
- TC-REBOOT-06 Sketch wiring (static): REBOOT characteristic
  declared at 720b without BLEEncryption; its callback records
  the request and calls no feed/command path; the loop
  services it behind the OTA-inhibit drop and the pure gate;
  bench `reboot` present. tests/host/test_consistency.py
- TC-REBOOT-07 Full host suite `sh tests/host/run.sh` green;
  sketch compiles with the pinned toolchain in both the
  default configuration and the configured OTA-gate
  configuration (as TC-AUTH-06).
- TC-REBOOT-08 (client) Bridge: reboot issues the 720b write;
  the fake backend can refuse it with the insufficient-
  encryption failure and the bridge surfaces
  `pairing_required`; no code path reboots autonomously.
  EdgeLab bridge tests.
- TC-REBOOT-09 (flash-day, with TC-AUTH-08) On air: with a
  bond in place, an unpaired REBOOT write does not reset the
  device; a bonded REBOOT resets it and the bond reconnects
  with no window (this is TC-AUTH-08's power-cycle leg under
  the owner's recorded ruling that a commanded reset
  satisfies it for bond persistence; a true power cycle
  remains owed opportunistically when the board is next on
  USB). If the first pairing window is missed at the flash,
  an empty-table REBOOT reopens it and pairing completes.

## Claims

See aee-claims.json: MILKER-REBOOT-001 (gating policy),
MILKER-REBOOT-002 (safe reset sequencing), MILKER-REBOOT-003
(first-pairing recovery), MILKER-REBOOT-004 (client behaviour).

## Open risks / not claimed

- **Callback-side gate, not ATT.** Unlike spec 005's actuation
  writes, REBOOT's gate is a policy check in the command path,
  because the rule is state-dependent and ATT permissions are
  static. The consequence of a gate bug is bounded (a reset
  fails safe: outputs off at boot), which is why the owner
  accepted a dynamic rule for this command and not for
  actuation. The pure policy is host-tested; the on-air
  refusal is TC-REBOOT-09.
- **`BLE.paired()` is any-peer.** The pinned stack reports
  whether any known peer link is AES-encrypted. The device
  serves one central at a time in every supported use, so
  any-peer is the connected peer; a hypothetical second
  simultaneous central is outside the product's shape.
- **A dropped reboot is silent by design** (no-NAK rule). A
  client that needs certainty watches STATUS/uptime or INFO
  across the expected reset.
