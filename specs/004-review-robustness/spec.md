# Spec 004: external-review robustness set

Tier 2 standard project work (firmware logic, release tooling, docs).
Source: external engineering review of 2026-12-16 against main
06aa76a, candidate patches 01-11, adjudicated item by item before any
code changed. Scope bounds: no hardware contact, no OTA, no flashing,
no private key, no purchase, and the quarantine/containment image is
not applied. Host tests and a compile are the only evidence claimed.

## Adjudication

| Item | Ruling | What landed / why not |
|---|---|---|
| 01 identical AUTO/PATTERN retrigger | Accepted, after checking the host | EdgeLab's driver (tower checkout, branch build/milker-uno-2026-12-15, src/devices/milker.ts) refreshes the dead-man by re-writing PUMP duty only, explicitly never VALVE/PATTERN because a re-write could restart the phase; AUTO/PATTERN writes are user acts, not an intentional phase-restart mechanism. Identical AUTO and identical post-clamp PATTERN are now idempotent (dead-man still fed, no phase restart), a changed pattern still restarts, and a long cycle rebases its phase origin. BLE docs fixed. |
| 02 lockout remembered intent | Rejected / held | Clearing commanded intent through lockouts changes the tested v2 contract (stock tests pin resumption) and the host's commanded-state model. Needs a protocol decision with EdgeLab, not a patch. |
| 03 ATT frame buffer (+1 byte, exact sizes) | Held, proof owed | Whether ArduinoBLE clips or rejects overlength ATT writes is an on-air fact. No hardware in this task, so no frame-buffer change; owed: overlength/empty write proof on a bare board before touching characteristic sizes. |
| 04 dead-man arming | Accepted, simplified | Dead-man armed unconditionally in loop(), one millis() sample taken after BLE.connected(). No lease redesign, no second sample. |
| 05 OTA queue overflow | Accepted | Overflow forces the safe state only if an update was already inhibited; malformed UPDATE writes while idle or holding can no longer blow a trapped hold. |
| 06 serial bench console | Subset only | Bounded RX (16 bytes per loop pass), overlong lines rejected whole, strict saturating numeric parse for `p N`. Bench console, echo, and 30 s bench dead-man kept; removing bench motion rejected. |
| 07 publish | Modified, low-risk | --unsigned precedence over any configured key, no artifact clobber (package and build), monotonic `>=`, existing catalog must verify before extension, supplied public key must match the signer, atomic catalog replace, signing stderr not echoed. `package` stays enabled and no public key is required, so the existing CLI flow is unchanged. |
| 08 catalog verify | Modified, low-risk | Nonempty releases, strict base64, manifest/signature length before unpack, typed fields, duplicate JSON keys refused, symlink and size guards, malformation is FAIL not a traceback. Structural verify without a key is preserved exactly. |
| 09 provenance | Modified, low-risk | Shadow milker_build_config.h refused, build range checked, builder-supplied driver checked against reviewed Git blob OIDs (c 00b376fc2237c0dffd00b05f2a04264279aabfff, h d7142f6fc2ea696aacde952af19306c7144a7fb4) only when the OTA gate is on, no bootloader .bin fallback. --allow-unpinned kept. |
| 10 quarantine / containment | Rejected for main | A motion-disabled diagnostic image does not relieve a trapped device and must never become the product firmware. Not applied. |
| 11 identity for disabled protocol | Rejected for main | Depends on 10; CAPS/INFO keep protocol v2. |

Docs: docs/kit-and-qualification.md and docs/bom.csv adapt the review's
kit paths as unverified planning only, donor verify-before-buy, manual
relief and pressure sensor as required safety upgrades, no medical
claims, no qualified-kit claim. BUILD-GUIDE.md is not replaced.

## Claims

See aee-claims.json: MILKER-ROBUST-001 (idempotent writes),
MILKER-ROBUST-002 (dead-man/overflow/serial), MILKER-ROBUST-003
(release hardening), MILKER-KIT-001 (planning docs claim nothing
qualified).

## Test cases

- TC-01 Identical AUTO in blow phase: stays blow, dead-man fed, later
  expiry still releases. tests/host/test_milker_actuator.cpp
- TC-02 Identical and clamp-identical PATTERN: no restart; changed
  pattern restarts on suction; entering AUTO starts on suction;
  phase rebase across signed-age boundary.
- TC-03 Static firmware checks: overflow gated on prior inhibit,
  unconditional dead-man with one post-connected sample, bounded RX,
  overlong rejection, strict parse, bench console and echo present.
  tests/host/test_consistency.py (sketch logic has no host harness;
  the compile is the syntax proof, hardware behavior is not claimed)
- TC-04 Release: unsigned precedence, no clobber, monotonic below and
  equal, strict catalog negatives (empty, bad b64, short manifest,
  typed fields, duplicate key), structural verify without a key,
  manifest ranges, shadow config, driver OID mismatch.
  tests/host/test_release.py (ephemeral test key in a temp dir only)
- TC-05 Full host suite sh tests/host/run.sh green, sketch compiles
  with the pinned toolchain where available, diff secret-scanned.

## Owed / not claimed

ATT overlength proof (03), lockout-intent protocol decision (02),
manual relief and pressure sensor hardware, STOP dose measurement,
any hardware behavior of the spec-004 firmware (not flashed here),
and every kit qualification gate in docs/kit-and-qualification.md.
