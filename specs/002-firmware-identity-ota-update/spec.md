# Feature Specification: MILKER-UNO Firmware Identity and Signed BLE Update

> **Amended by spec 003 (2026-12-11):** CAPS/STATUS are protocol v2, INFO actuator protocol is 2, and BEGIN is refused when active, releasing, or trapped. INFO/UPDATE/UPDATE_STATUS are otherwise unchanged, including manifest and catalog protocol 1. Gates stay closed.

**Feature Branch**: `002-firmware-identity-ota-update`

**Created**: 2026-12-11

**Status**: Hardware-proven 2026-12-15 (see proof record below, including the stock-bridge reset limitation requiring a host/user reset after apply). A
default build reports its identity and refuses every update
(`ERR_UNCONFIGURED`): no public key is configured and the
bridge-filesystem hardware-proof gate (`MILKER_OTA_BRIDGE_FS_VERIFIED`)
is 0. Nothing in this spec presents compile or host tests as proof that
a board can be updated.

**Input**: Owner, 2026-12-11: "also add OTA bootloader and add ability
for firmware updates through EdgeLab".

## What "OTA bootloader" turned out to be

No custom bootloader was written, because the board already has the
only bootloader this route needs. The UNO R4 WiFi carries an official
Arduino RA4M1 bootloader and an ESP32-S3 bridge that can flash the
RA4M1 from a file in its own SPIFFS. The newly added code is identity,
a signed update protocol and state machine, output-inhibit safety, a
bridge staging adapter, verification, and release tooling. The flashing
itself, if the gates ever open, is the existing official
bridge/bootloader path.

## Evidence and architecture decision

Primary-source research (2026-12-11) plus direct inspection of the
installed core during this build. Installed and pinned:
`arduino:renesas_uno` 1.5.1
(`~/.arduino15/packages/arduino/hardware/renesas_uno/1.5.1`, upstream
https://github.com/arduino/ArduinoCore-renesas), ArduinoBLE 2.1.1
(https://github.com/arduino-libraries/ArduinoBLE), stock bridge
https://github.com/arduino/uno-r4-wifi-usb-bridge (0.5.2 studied).

Established:

- `libraries/OTAUpdate` in the core is an AT shim to the ESP32-S3
  bridge (`+OTABEGIN/+OTADOWNLOAD/+OTAVERIFY/+OTAUPDATE`). The path
  forms update the RA4M1; the **no-path forms update the ESP32 bridge
  firmware and are forbidden in this product** (only
  `OTAUpdate::update(path)` is ever called).
- The stock bridge stages the decompressed file in a 512 KiB SPIFFS,
  then erases/writes the RA4M1 in place (BOSSA/SAM-BA) through the
  existing Arduino RA4M1 bootloader. There is no A/B slot, rollback,
  boot counter, signature check, or flash verify. The official WiFi
  download checks magic/HTTP/Content-Length/CRC32 only.
  `update(path)` flashes an existing file and is a one-way door; its
  reply behavior is unproven.
- USB recovery remains available through the bridge's 1200-baud
  bootloader entry while bridge and bootloader are intact; deeper ROM
  DFU / rfp-cli routes exist.
- Core size discrepancy: `boards.txt` says
  `unor4wifi.upload.maximum_size=262144`; linker application-region
  arithmetic gives 245760 (16 KiB bootloader area). This spec budgets
  the smaller (245760) and owes proof of the real ceiling (R-4).
- BLE is HCI over AT to the ESP32: ArduinoBLE's
  `HCIVirtualTransportAT` and the core's OTA/FS/crypto shims all share
  the one `ModemClass` singleton (verified in the installed sources),
  so update AT work must run in `loop()` between BLE polls, never in a
  BLE callback. `BLE.end()` transport end is a no-op; WiFi and BLE
  simultaneously are unsupported.
- The current MILKER BLE link is unauthenticated with no pairing
  secret, so sending Wi-Fi passwords over BLE is not acceptable.
  EdgeLab is loopback/Tailscale-served, so a device WiFi download would
  also need new LAN exposure and provisioning.
- Storage syntax, from the installed core
  (`libraries/WiFiS3/src/WiFiFileSystem.cpp`, `WiFiCommands.h`):
  `AT+FS=0,<op>,<name>,<size>` then raw bytes via `modem.passthrough`,
  ops DELETE=0, WRITE=1, READ=2, APPEND=3; mount is `+MOUNTFS`. The
  core exposes no usable delete call. Modem timeout is 10 s
  (`Modem.h`), so a stuck bridge reply blocks one `loop()` pass that
  long, with outputs already inhibited and safe.
- Crypto: the core's `SoftwareATSE` offers
  `ecdsaVerify(sha256[32], sig[64], pubkey[64])` executed by the
  bridge; there is no general RA4M1 crypto library. SHA-256 and CRC-32
  are therefore small original implementations in `milker_ota.h`
  (FIPS 180-4; IEEE CRC-32), pinned by published test vectors.
- ArduinoBLE ATT supports MTU exchange and long (prepared) writes, but
  the negotiated MTU depends on the HCI buffer; the protocol therefore
  uses at most 64-byte payloads and owes on-air proof (R-3).

### Routes compared

| Route | Verdict |
| --- | --- |
| A. BLE-commanded WiFi OTA (official download) | Rejected: needs Wi-Fi credentials over an unauthenticated BLE link, new LAN exposure/provisioning for a loopback/Tailscale host, WiFi/BLE cannot run together, and the official checks (magic/CRC32) are not a signature. |
| B. BLE transfer into bridge SPIFFS + stock bridge/bootloader apply | **Chosen**: no credentials, no LAN server, signed raw RA4M1 `.bin`, existing official flashing path. Costs: slow chunked transfer, in-place flash with no rollback, several unproven bridge links (below) held behind explicit gates. |
| C. Custom bootloader / direct DFU | Rejected: replaces a working official bootloader to gain A/B or rollback the flash map does not comfortably hold, with bricking risk on the only unit and no recovery story better than USB. |
| D. Arduino Cloud / USB only | Rejected as the feature (cloud account, WiFi, not EdgeLab); USB remains the documented recovery path and the way the first OTA-capable build is installed. |

Critical unproven links (each is a hardware proof below, none is
claimed): binary-exact `+FS` write/append on the bridge (its size field
truncates at 255; chunks here are at most 64), `+FS`/crypto AT commands
interleaved with BLE HCI on the shared modem, BLE MTU/long writes at
69-byte writes, SPIFFS free space, `update(path)` behavior and timing,
power loss during apply, the bridge version on the actual unit, and
flash/RAM headroom in service (compile sizes are known; runtime stack
is not).

## Shared BLE contract (EdgeLab implements exactly this)

Existing service `9e731000-4b1e-4f6a-b3c2-1a5d8e0f7201`; CAPS 7202
(7 bytes) and STATUS 7207 (14 bytes) unchanged. Added in the same
service, all integers little-endian:

- INFO `...7208`, Read, exactly 32 bytes
- UPDATE `...7209`, Write + WriteWithoutResponse, max write 72 bytes
  (EdgeLab uses write-with-response)
- UPDATE_STATUS `...720a`, Read, exactly 24 bytes (poll; no second
  notify)

INFO: 0 schema=1; 1 capability bits (0x01 BLE staged update
implemented, 0x02 signature required, 0x04 public key
configured/apply enabled, 0x08 USB recovery documented); 2-4 firmware
semver; 5 reserved 0; 6-9 monotonic build u32; 10-13 target ID u32 =
`0x23411002` (591466498); 14-21 build ID 8B (ASCII hex if supplied,
else zeros); 22-23 actuator protocol u16=1; 24-25 max chunk payload
u16=64; 26-27 update protocol u16=1; 28-31 reserved 0. Initial OTA
identity: version 1.1.0, build 1; build ID injectable at
compile/release without dirtying the source.

UPDATE_STATUS: 0 schema=1; 1 state; 2 error; 3 flags (0x01 outputs
inhibited, 0x02 configured, 0x04 staged image verified); 4-7 next
expected image offset u32; 8-11 total image size u32; 12-15 target
build u32; 16-19 manifest bytes received u32; 20-23 reserved 0.
States: 0 idle, 1 receiving-manifest, 2 receiving-image, 3 verifying,
4 ready, 5 applying, 6 failed, 7 succeeded-last-boot (**reserved,
never emitted in v1**: no persisted result exists, and inventing one
would be a false claim; EdgeLab proves success by re-reading INFO).
Errors: 0 none, 1 malformed, 2 too-large, 3 active-output,
4 unconfigured, 5 bad-signature, 6 downgrade-or-same-build,
7 bad-target, 8 bad-offset, 9 storage, 10 hash, 11 size, 12 timeout,
13 disconnected, 14 internal, 15 bad-state.

UPDATE commands: `0x01 BEGIN_MANIFEST [cmd,total u16=144,crc32 u32]`;
`0x02 MANIFEST_DATA [cmd,offset u16,payload 1..64]`;
`0x03 COMMIT_MANIFEST [cmd]`; `0x04 IMAGE_DATA [cmd,offset u32,payload
1..64]`; `0x05 FINISH [cmd]`; `0x06 APPLY [cmd,target build u32]`;
`0x07 ABORT [cmd]`; `0x08 CLEAR [cmd]` (only idle/failed; never
bypasses safety).

Manifest package exactly 144 bytes = 80-byte manifest + 64-byte raw
ECDSA P-256 signature (r||s) over SHA-256(manifest). Manifest: 0-3
`MFM1`; 4 schema=1; 5 flags=0 (nonzero rejected); 6-7 length u16=80;
8-11 target `0x23411002`; 12-14 semver; 15 reserved 0; 16-19 monotonic
build u32; 20-23 raw `.bin` size u32; 24-27 actuator protocol u32=1;
28-59 SHA-256 of the raw `.bin`; 60-63 minimum bridge version packed
(major<<16|minor<<8|patch; **must be 0 in v1** - it is not yet
enforceable, and the firmware refuses nonzero rather than silently
ignoring a requirement); 64-67 created unix u32 (informational);
68-75 build ID 8B; 76-79 reserved 0.

Rules: target exact; build strictly greater than current; size
1..245760; protocol exact 1; signature verified before any image data
(structure, then signature, then semantics); sequential offsets only;
streaming SHA-256 over bytes storage accepted; FINISH checks size and
hash; APPLY only from ready with the matching build. Recoverable
errors (bad-offset, size on an early FINISH, malformed in session)
keep the session and report the error; terminal failures keep their
diagnosis until BEGIN/ABORT/CLEAR, so trailing chunks cannot overwrite
the real error.

One honest limit: FINISH proves the bytes **received over BLE** match
the signed manifest. It does not read the bridge SPIFFS file back, so a
bridge that silently mangles storage is exactly what the
hardware-proof gate exists to exclude before the gate opens.

## Requirements

- **FR-001**: INFO/UPDATE/UPDATE_STATUS exactly as above; existing
  UUIDs, layouts, reserved bytes, and actuator behavior with no update
  in flight are unchanged. A0/A1 current sense remains prohibited.
- **FR-002**: BEGIN is refused unconfigured (no public key or gate
  closed) and refused on any activity: pump commanded or actual
  nonzero, valve applying or in apply/auto mode, or bench mode. An
  accepted BEGIN safes the machine, latches an output inhibit across
  BLE and bench (PUMP/VALVE/PATTERN/bench p/v/f), releases the fan
  relay (fan on), and clears auto-cycle. STOP stays allowed and never
  clears the inhibit. Loop enforcement re-asserts the inhibit
  (defense in depth).
- **FR-003**: Disconnect, inactivity timeout (120 s manifest, 600 s
  image/ready, checked without blocking), abort, or failure before
  apply ends the session with outputs safe; the inhibit clears only in
  that defined terminal transition. A stale staged file is never
  applied: APPLY requires a fresh verified transfer in the same boot,
  and offset 0 recreates the file.
- **FR-004**: BLE callbacks only copy into a bounded queue (4 x 72
  bytes; overflow fails the session). Protocol, crypto, storage, and
  apply run in `loop()`, one command per pass. Bridge AT calls can
  block that pass up to the 10 s modem timeout; chunks stay small and
  interlocks are latched first.
- **FR-005**: Storage is the stock bridge `+FS` adapter at
  `/milker-update.bin` (WRITE at offset 0, APPEND after, mount without
  format-on-fault), compiled only behind
  `MILKER_OTA_BRIDGE_FS_VERIFIED=1`. Apply is the path form only. APPLY
  is terminal for the boot: whatever the bridge call returns, the
  engine stays applying with outputs inhibited until reset, because a
  modem timeout does not prove the bridge is not flashing.
- **FR-006**: The public key (64-byte X||Y, 128 hex) enters a build
  only through the documented non-secret config boundary
  (`milker_identity.h` / release tooling). Absent by default. No
  private key, secret, or credential in the repo, logs, or artifacts;
  tooling never generates a production key and refuses repo-contained
  signing keys.
- **FR-007**: Bench identity: read-only `i` line, in or out of bench
  mode, printing only on request (no autonomous printing).
- **FR-008**: Release tooling (`tools/release.py`): pinned core 1.5.1
  and ArduinoBLE 2.1.1 (checked, overridable only explicitly),
  injected identity without dirtying the tree, raw `.bin` export,
  manifest generation, external P-256 signing via openssl, EdgeLab
  catalog JSON (`targetId` 591466498), monotonic-build refusal on
  reuse, and a verify subcommand. Unsigned dry runs produce no catalog.

## Test lanes

- **Lane 1** (targeted): host tests for the pure protocol
  (`tests/host/test_milker_ota.cpp`: SHA-256/CRC-32 published vectors,
  INFO/status layouts, every manifest refusal, offsets, timeouts,
  disconnect, apply one-way) and release tooling
  (`tests/host/test_release.py`, ephemeral test key outside the repo).
- **Lane 2**: Lane 1 plus arduino-cli compiles (default,
  vacuum-sensor, gate-open adapter compile check) and docs/protocol
  consistency checks.
- **Lane 3**: clean rebuilds, unsigned release dry run, signed
  ephemeral-fixture catalog verify, static checks (no no-path OTA call,
  no A0/A1, no secrets). Hardware proofs were run later, 2026-12-15 (below).

## Hardware proofs owed before the gate opens

1. Binary-exact `+FS` WRITE/APPEND read back byte for byte (all 256
   byte values, multi-chunk, realistic image size), SPIFFS free space,
   and the bridge version on the unit.
2. `+FS` and `SoftwareATSE` AT commands interleaved with a live BLE
   connection; MTU/long-write behavior at 69-byte writes from EdgeLab.
3. `update(path)` on a sacrificial board first: reply, timing, reset,
   INFO after, and USB recovery from a deliberately bad (but signed
   test) image and from power loss during apply.
4. Real application flash ceiling (245760 vs 262144) and runtime
   stack/RAM during a transfer.
5. Owner production keypair generated and held outside the repo; only
   the public key enters a build. The first OTA-capable build is
   installed over USB.

## Hardware proof record 2026-12-15 (real unit, bridge 0.5.2, no actuation)

Proven: SPIFFS was unformatted, so the adapter now mounts with
format-on-fault like stock bridge OTA; `+FS` WRITE/APPEND binary-exact
readback up to the full 245760-byte ceiling (all byte values, AT-like
bytes); ECDSA verify good/bad; flash ceiling exactly 245760; AT/BLE
interleaving, bad signature refused; four full signed BLE transfers
(~96 KB, ~7.5 min at ~210-217 B/s, write-with-response) each flashed
correctly after disconnecting BLE before `update(path)`; USB recovery
proven repeatedly. Adapter fixes: format-on-fault, `update(path)==1`,
staged-size check before apply, BLE disconnect before apply.

**Stock-bridge reset limitation (proven, boot-logger):** after flashing,
bridge 0.5.2's pin reset leaves the RA4M1 in its SAM-BA bootloader; the
new application never starts, so no firmware-only fix exists. The host
must finish the update: USB present (host/EdgeLab) = 1200-baud touch +
`bossac -R` on the board identified by USB serial, then BLE rescan and
INFO verify (reset step proven repeatedly; one combined end-to-end run
is the production acceptance). No USB host (phone/Web Bluetooth) = the
user power-cycles or presses reset after apply, then reconnects; the
power cycle itself was not bench-tested. Stale ESP32 advertising means
scan alone is not proof of life; connect + INFO is.

Not tested: power loss during apply (only board, no spare), garbage to
bootloader (refused at firmware layer), same-build on hardware
(host-tested), small-MTU long writes. Default source gate stays 0;
configured release builds inject `MILKER_OTA_BRIDGE_FS_VERIFIED=1` plus
the public key via tools/release.py.

## Open risks

- **R-1 (bridge storage)**: `+FS` binary safety is established as
  syntax from core source, not as bridge behavior. Gate closed.
- **R-2 (no rollback)**: in-place flash; power loss during apply can
  require USB recovery. EdgeLab must warn before APPLY.
- **R-3 (shared modem / MTU)**: AT interleaving and on-air chunk size
  unproven; a 10 s modem stall blocks `loop()` (outputs safe, STATUS
  stale) and the dead-man safes an already-safe machine.
- **R-4 (flash ceiling)**: budgeted 245760, proof owed.
- **R-5 (unauthenticated BLE)**: anyone in range can attempt an update;
  only the signature, monotonic build, and activity refusal stand in
  the way, and a configured device can be held inhibited by repeated
  valid BEGINs from a hostile central. Accepted for a home device,
  stated plainly.
- **R-6 (inherited)**: Channel B root cause found and fixed 2026-12-11: loop captured now=11023 ms, setValveOutput recorded the apply start with a fresh millis()=11027, the unsigned elapsed subtraction wrapped to about 49 days, and the 20 s interlock forced vent immediately. It was not BLE, the shield, PWM, or wiring. Fix: setValveOutput takes the loop timestamp, loop call sites pass now, and the max-apply check is signed (tests/host/test_valve_timestamp.py). Diagnostic full firmware then held D11=1, A1=119, faults=0x00, then A1=0 off; this OTA build has not been hardware-tested; vent safe-state model (MILKER-VENT-001) remains open — two coils are proven, but vacuum valve plus normally-open vent was inference; the owner reported no apparent vent unless somehow in the pump. Physical venting is not claimed and the vent claim stays open. "Outputs safe" here means software safe state (pump 0, coils de-energized, fan on); it is not a claim of physical venting. OTA gates stay closed.

## Amendment 2026-12-15: firmware self-program + self-reset (owner order)

Supersedes the bridge-apply route and the reset limitation above. APPLY
disconnects BLE, copies the signed SPIFFS file to upper application flash
0x22000, re-hashes it against the signed SHA-256 and checks its vector
table, then RAM-resident code (ArduinoOTA/Renesas FACI driver; since 2026-12-16 builder-supplied
and not redistributed, see docs/OTA-FLASH-DRIVER.md) erases/copies it to 0x4000 and resets via SCB AIRCR
directly (NVIC_SystemReset is a flash function here). Stock bridge 0.5.2
and the Arduino bootloader are untouched, so USB recovery always remains;
no ESP32 bridge flash (recovery would need a physical ESP_BOOT jumper).
MAX_IMAGE_SIZE and release tooling: 245760 -> 122880 (one flash half).
Proven 2026-12-15 on the only unit, no actuation: USB bench seed (build
number 3, not the released binary), signed build 4 (98280 B, sha256
477ba08773eca8137ad9e5828edd28c167efea540ba2a2e142ffe798fa4b3995),
451.5 s BLE transfer, APPLY, BLE INFO build 4 at 18.6 s, no USB host
script and no manual reset. Power loss during copy-down still untested.
