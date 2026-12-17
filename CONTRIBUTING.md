# Contributing

Small, proven changes beat large plausible ones, especially where a
pump is attached to a person.

- Read [SAFETY.md](SAFETY.md). Changes that raise a limit, weaken the
  dead-man, make coils-off claim a release, or enable OTA by default
  need bench evidence and will usually be refused.
- Protocol v2 is a contract with clients. Changing bytes, limits, or
  semantics is a protocol change: say so, update firmware README,
  BLE integration, build guide, and tests in the same pull request.
- No keys, tokens, personal data, hostnames, or local paths in commits.
  Signing keys live outside the repo, always.
- Run before opening a pull request:

  ```sh
  sh tests/host/run.sh
  arduino-cli compile --fqbn arduino:renesas_uno:unor4wifi firmware/milker_uno_r4
  ```

  Pinned: core `arduino:renesas_uno` 1.5.1, ArduinoBLE 2.1.1. The
  GitHub Actions workflow runs the same checks; if Actions is
  unavailable for the repository, the local run on the exact tree is
  the verdict, and the pull request should say which ran.
- Hardware claims state the unit, wiring, firmware build, what was
  measured, and what was not. "Works for me" is a report, not proof.
- Dated specs and measurement notes are history. Correct current
  documents; do not rewrite history to look prescient. Add a dated
  amendment when a spec itself changes.
- Keep the Arduino a dumb actuator with interlocks. Session logic
  belongs in clients.
