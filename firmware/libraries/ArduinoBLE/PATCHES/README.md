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

## 0002-hci-ltk-store-at-pairing-completion.patch (spec 005, 2026-12-22)

Second defect in the same responder path, convicted by the build
10 bench gate: pairing completed (BlueZ bonded) but the device
stored no bond (`bonds=0`), so no bond could survive a reset.
Upstream stores the LTK only in the Identity Address distribution
handler (`L2CAPSignaling`), but a central that negotiates no
initiator IdKey distribution never sends that message: BlueZ with
a public address offers initiator distribution 0x0d (no IdKey),
this stack's pairing response forces 0x02 for both fields, and
the negotiated initiator distribution is therefore 0x00 (traced
in btmon, build 10 gate). In LE Secure Connections the LTK is
derived (f5), not distributed, so the store belongs at pairing
completion.

Fix: in the HCI encryption-change handler's pairing branch, after
the local key distribution, call the registered `_storeLTK` with
the derived LTK (`HCI.LTK`) under the connection's peer address,
the same key the LTK-request handler looks up
(`ATT.getPeerAddrWithType`, `&peerAddr[1]`). Centrals that do
distribute identity store the same record again through the
original path (upsert, same key and byte order). The pairing
response's key-distribution fields are deliberately NOT changed:
claiming responder distribution bits the stack does not implement
(EncKey/Sign/LinkKey) would be a broader interop change than the
defect requires.
