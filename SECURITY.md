# Security

Known posture, stated plainly:

- **BLE control is authenticated from firmware 1.1.0 build 7
  (spec 005).** Pump, valve, pattern, and update writes require an
  encrypted link (LE Secure Connections bonding); bonds persist on
  the device (up to 4) and a new bond is accepted only inside a
  pairing window (first-run boot window, or a window the operator
  opens from the USB bench console). STOP stays writable on any
  connected link by design: it can only safe the machine, and
  authentication must never make STOP harder to send. Identity and
  telemetry reads are likewise open. Residual risks, stated
  plainly: a central with no display and no keyboard pairs with
  Just Works (encryption and a bond, but no MITM proof); a central
  that does not offer Secure Connections can still negotiate legacy
  pairing, which the pinned stack cannot refuse; and none of this
  bounds what a *bonded* host can command — the firmware interlocks
  and the dead-man remain the safety layer. **Builds before build 7
  are unauthenticated**: anyone in radio range can command them.
  Power off when not in use.
- **REBOOT (build 8, spec 006) follows the bond state.** The
  standalone reset command is open on any connected link while the
  device holds no bonds (the enrollment state; the boot after it
  reopens the first-run pairing window, which is its recovery
  purpose) and requires the encrypted link once any bond exists.
  Its worst case is a reset, which fails safe: the machine safes
  itself first and every boot is outputs off. It is enforced by a
  firmware policy check, not the ATT permission, because the rule
  is state-dependent; the actuation writes above keep the stronger
  ATT enforcement.
- **OTA is signed and off by default.** Default builds have no public
  key and a closed gate, and refuse update sessions. Enabled builds
  verify an ECDSA P-256 manifest signature before image data, require
  a strictly increasing build, sequential offsets, and the signed
  image hash. No rollback, no A/B slot. A leaked private signing key
  compromises every board configured for it; there is no revocation
  short of USB reflashing a new key.
- WiFi is never started. No credentials, telemetry, or cloud service.

Report a vulnerability privately to the maintainer through GitHub
security advisories if enabled, otherwise open an issue saying only
that you have a security report and how to reach you. Do not post key
material or a working actuation exploit in a public issue. This is a
hobby project: no response-time promise, but safety reports go first.
