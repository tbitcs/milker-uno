# Security

Known posture, stated plainly:

- **BLE control is unauthenticated.** No pairing secret, no access
  control. Anyone in radio range can send pump, valve, pattern, and
  stop commands to a powered device. Firmware interlocks and the
  dead-man still apply. Power off when not in use. Authentication
  proposals are welcome; do not assume it exists.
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
