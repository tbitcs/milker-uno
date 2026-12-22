# MILKER-UNO and Buttplug / Intiface — adoption assessment

**Date:** 2026-12-22 · **Question (owner):** is there an existing
Intiface/Buttplug device profile or protocol the Milker already
matches well enough to migrate onto? If not, the fallback is to make
sure our own API is fully documented (done alongside this memo; see
the last section).

**Verdict: no match.** No existing Buttplug protocol expresses what
this device is. The closest candidates are single-scalar vibrator
protocols wearing vendor identities; adopting one would turn the
Milker into a bad impersonation of someone else's toy and discard
most of its protocol. One Intiface route *can* host the device
unchanged (the `raw` protocol, below), but that is transport hosting,
not a profile match: every client would still have to speak the
Milker protocol byte for byte. The native-protocol route (new Rust
code in Buttplug) is real but only standardizes the pump level and
STOP; the device's core semantics have no Buttplug messages to land
on. **Recommendation: keep the native BLE protocol and the EdgeLab
bridge as the primary interface.** Revisit the raw hosting option
only if a concrete need to sit inside Intiface Central appears.

## How Buttplug device support actually works

Two layers, and the distinction decides everything:

1. **The device configuration file** (YAML in the library, shipped as
   JSON; format v3 in buttplug 8/9, `buttplug-device-config-v5.json`
   in Intiface Central 3.x) maps *identities* to protocols: BLE
   advertised names, service/characteristic UUIDs (as named
   endpoints: `tx`, `rx`, `generic0..31`, …), and the feature list
   each device exposes. Users can add entries for their own hardware
   in a user device config file — this is how rebranded toys get
   supported with no code.
2. **Protocols are code.** Each protocol is a Rust implementation in
   the Buttplug server (an identifier/initializer/handler triple,
   ~75 protocols in buttplug 7.0.1's protocol module, more since).
   The config file's own header says it plainly: *"The only thing
   users can't define is new protocols, since those have to be
   implemented in source code."*

What a protocol can expose to applications is fixed by the Buttplug
message model. Actuator features are `ScalarCmd` values over a closed
type set — `Unknown, Vibrate, Rotate, Oscillate, Constrict, Inflate,
Position` (buttplug 9.0.8 core) — plus `LinearCmd` and `RotateCmd`.
Sensor inputs are a small fixed set (battery, pressure, RSSI class).
There is no message for a discrete mode select, no timed pattern
primitive, no limits/capabilities handshake, no interlock or lockout
state, no trapped-vacuum state, and no firmware update. `StopDeviceCmd`
exists and maps naturally onto our STOP. That is the whole surface.

## Candidates examined

| Candidate | Its shape (from its config/implementation) | Fit |
| --- | --- | --- |
| **PrettyLove** (simplest real protocol) | Advertised name `Aogu BLE *`, service `0000ffe5-…`, one `tx` characteristic; one `Vibrate` scalar, steps 0..3; handler writes a 2-byte packet (`[0x00, level]`, `0xff` = off) | Pump level only, quantized from 101 steps to 4. No valve, no pattern, no telemetry |
| **Galaku Pump** (the only protocol with "pump" in its name) | One device (Nebula, advertised `V415`), service `00001000-…`, one `tx`; features `Oscillate` 0..100 and `Vibrate` 0..100. The "pump" is a suction cup toy exposed as two scalars | Two scalars, still no modes, states, or limits. Adopting it means impersonating a Galaku Nebula exactly, packet format included |
| **Lovense** (the ecosystem's biggest protocol) | Nordic-UART-style services, ASCII command strings (`Vibrate:10;`, …), per-device query handshake on connect | String protocol for a different device family; only vibration/rotation-style features. No fit |
| **`raw` protocol** (the documented DIY escape hatch) | A user config assigns protocol `raw` to a device and names its characteristics as endpoints; clients then use `RawWriteCmd` / `RawReadCmd` / `RawSubscribeCmd`. Raw access must be explicitly enabled server-side (Intiface Central "Allow Raw Messages", engine `--allowraw`, or the per-device config assignment) precisely because it bypasses Buttplug's abstraction and safety/privacy layer — the raw spec itself warns it can reach firmware endpoints | **Partial: hosting, not a match.** See below |

Everything else in the protocol list (We-Vibe, Satisfyer, Magic
Motion, Svakom, Kiiroo, Hismith, …) is a vendor-framed packet or
string protocol for that vendor's hardware, with the same
scalar-only feature shape. None was found whose wire format is
"several byte-exact command characteristics plus a structured
telemetry frame", because that is not a shape Buttplug's model
carries.

## What adopting a scalar protocol would actually require

Taking the cheapest case (PrettyLove or Galaku Pump) seriously, the
firmware would have to:

- **Change identity**: advertise the vendor's name pattern and expose
  the vendor's service and characteristic UUIDs instead of
  `9e731000-…`. Our GATT service — CAPS, PUMP, VALVE, PATTERN, STOP,
  STATUS, INFO, UPDATE — becomes invisible to Buttplug; no Buttplug
  client would ever read or write it.
- **Speak the vendor's packets**: implement that protocol's exact
  write format and any connect behaviour its handler performs.
- **Quantize and amputate**: pump 0..100 becomes the protocol's step
  range (4 steps for PrettyLove). VALVE (suction / blow / auto),
  PATTERN timing, and the auto cycle have no incoming message at all,
  so they become unreachable through Intiface — suction/blow is the
  product's core function, not an extra.
- **Break the dead-man contract**: stock Buttplug handlers send on
  change (the generic command manager caches values); nothing
  re-sends a command every 250 ms. Our 750 ms dead-man would stop the
  device under normal Intiface use unless the firmware's dead-man
  were disabled or stretched for this mode — a safety-semantics
  change to the device, made to suit a host that cannot feed it. The
  one mechanism that could feed it (a protocol-specific keepalive
  strategy) exists only inside a native protocol implementation,
  i.e. only on the code route below.
- **Lose the safety surface**: CAPS limits negotiation, STATUS
  (actual pump/coil, lockout flags, release-active, trapped flag,
  vacuum reading), and the signed OTA path (INFO/UPDATE/
  UPDATE_STATUS) have no Buttplug representation. Generic Intiface
  applications would drive a pump-and-valve machine while seeing a
  4-step vibrator.

That is not a migration; it is a downgrade with a costume on.

## The `raw` hosting route (partial match, real but narrow)

With a user device config assigning the `raw` protocol to
`MILKER-UNO` and mapping our characteristics to endpoints, Intiface
Central could connect to the device and pass bytes. Cost/benefit,
stated plainly:

- **Firmware cost: zero.** No change to the device at all.
- **Gain: transport only.** Intiface holds the BLE link instead of
  the EdgeLab bridge. Nothing else changes: the client still has to
  implement CAPS parsing, the 250 ms dead-man refresh, STATUS
  decoding, release/lockout handling, and the OTA protocol — i.e.
  the whole of [BLE-INTEGRATION.md](BLE-INTEGRATION.md) — because
  raw messages are bytes with no semantics attached.
- **Losses/risks:** generic Intiface applications see a device with
  no controllable features (no sliders, no script players); raw mode
  has to be opted into because it bypasses the server's checks, and
  it exposes the UPDATE characteristic to any client the user lets
  use raw — the signed-manifest gate still stands, but the exposure
  is real and is exactly what the raw documentation warns about.
- **Verdict on this route:** legitimate as a future *option* if the
  device ever needs to live inside Intiface Central next to other
  toys. It is not a reason to change the firmware or retire the
  bridge, and it is not support in the sense the other protocols
  are support.

## The native protocol route (what "real" support would take)

Implementing a `milker-uno` protocol in Buttplug means: a Rust
`ProtocolIdentifier` / `ProtocolInitializer` / `ProtocolHandler` in
`buttplug_server`, a device-config entry (our real name and UUIDs),
device test-case YAMLs in their test harness, and either an upstream
pull request (buttplugio/buttplug and the device-config repo —
subject to that project's review and release cadence) or a locally
maintained fork of Intiface Engine/Central rebuilt against every
upstream release we want to track.

What it could honestly expose: pump duty as an `Inflate` (or
`Vibrate`) `ScalarCmd` over 0..100, STOP via `StopDeviceCmd`, and —
in the handler's keepalive strategy — the 250 ms dead-man refresh,
implemented host-side where it belongs for this route. What it
still could not expose without changes to the Buttplug spec itself:
valve mode as a first-class control, PATTERN, CAPS, STATUS beyond
the fixed sensor classes, lockout/trapped state, and OTA. A native
protocol buys ecosystem presence for the pump scalar; the machine's
defining behaviours stay Milker-only either way.

## Decision recorded

- No protocol adoption. The firmware keeps its own GATT protocol
  (currently v2), and EdgeLab's bridge remains the reference client.
- The owner's fallback applies: the API documentation has been
  audited against the firmware source and completed in the same
  change as this memo (lockout/latch command semantics, silent-write
  rules, and the full INFO / UPDATE / UPDATE_STATUS / manifest byte
  maps are now in [BLE-INTEGRATION.md](BLE-INTEGRATION.md) §§4–6
  and 10).
- If Intiface presence is ever wanted, the order of preference is:
  (1) `raw` user-config hosting (no firmware change, transport
  only), then (2) a native Rust protocol (ecosystem presence for
  the pump scalar), never (3) vendor impersonation.

## Sources (read 2026-12-22)

- Buttplug device configuration file, header and format (config
  binds identities to protocols; new protocols are source code):
  https://docs.rs/crate/buttplug/5.1.10/source/buttplug-device-config/buttplug-device-config.yml
  and the v2-format config in buttplug 7.1.16:
  https://docs.rs/crate/buttplug/7.1.16/source/buttplug-device-config/buttplug-device-config.yml
- Protocol implementation list (`mod.rs`, buttplug 7.0.1):
  https://docs.rs/crate/buttplug/7.0.1/source/src/server/device/protocol/mod.rs
- `ActuatorType` / feature model (buttplug 9.0.8 core):
  https://docs.rs/buttplug/9.0.8/src/buttplug/core/message/client_device_message_attributes.rs.html
- Galaku Pump device config (buttplug_server_device_config 12.0.1):
  https://docs.rs/crate/buttplug_server_device_config/latest/source/device-config/protocols/galaku-pump.yml
- PrettyLove protocol implementation (2-byte `tx` write):
  https://docs.rs/buttplug/0.7.1/src/buttplug/device/protocol/prettylove.rs.html
- Implementing a protocol handler (identifier/initializer/handler,
  keepalive strategy, generic-setup macros):
  https://deepwiki.com/buttplugio/buttplug/5.2-implementing-a-protocol-handler
- Raw messages spec (endpoints, opt-in, firmware-endpoint warning):
  https://tangled.org/buttplug.io/buttplug/blob/buttplug_derive-0.8.0/spec/docs/raw.md
- Raw activation routes incl. per-device `raw` config assignment:
  https://deepwiki.com/buttplugio/docs.buttplug.io/4.5-advanced-features
- User device config in current Intiface Central (worked example):
  https://developer.velvetrituals.com/docs/intiface/
