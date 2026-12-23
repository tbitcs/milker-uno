# Vendored ArduinoBLE 2.1.1 — milker patch set

This directory is a vendored, pinned copy of the ArduinoBLE library
at version 2.1.1 (the `LIB_PIN` in `tools/release.py`). It is byte-
identical to the upstream 2.1.1 install except for the patches in
this folder, applied in filename order. `tools/release.py` builds
against this copy (arduino-cli `--libraries firmware/libraries`)
and refuses to build if the patched files' Git blob OIDs differ
from the pins recorded in `release.py`, or if the version in
`library.properties` is not the pinned one.

## 0001-hci-cmdresponse-snapshot.patch (spec 005, 2026-12-22)

Upstream defect: `HCIClass::_cmdResponse` was a pointer into the
shared receive buffer `_recvBuffer`. `sendCommand()` returns as
soon as a `poll()` drain sees the command-complete opcode, but
that same drain first processes any further inbound packets into
`_recvBuffer`. `leEncrypt()`/`leRand()` therefore read their
results from whatever packet arrived next. During the SMP f4
confirm computation (six sequential LE Encrypt round trips over
the UNO R4 WiFi modem transport), a central's concurrent GATT
discovery traffic overwrote the buffer mid-computation and the
device transmitted corrupted confirm values; BlueZ rejected every
pairing with "Confirm value failed" (0x04). Diagnosis and the
byte-exact reproductions of two captured failures are recorded in
`specs/005-ble-authentication/BUILD10-GATE-2026-12-22.md`.

Fix: the command-complete handler snapshots the return parameters
into a dedicated member buffer (`_cmdResponseData`) at event time
and points `_cmdResponse` at the snapshot. No other behaviour
changes; the SMP f4 formula, key handling, and coordinate handling
were verified spec-correct and are untouched.
