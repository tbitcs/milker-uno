// milker_identity.h - compile-time firmware identity and update gates.
//
// Every value can be injected at build time with -D (see
// tools/release.py) without making the source tree dirty. Defaults are
// the initial OTA-capable identity and, deliberately, an UNCONFIGURED
// updater: no public key and the bridge-filesystem hardware-proof gate
// closed, so a default build reports its identity, refuses BEGIN with
// ERR_UNCONFIGURED, and can never stage or apply anything.
//
// Owner key setup gate (spec 002): the production ECDSA P-256 keypair is
// generated and held by the owner outside this repo, never by tooling in
// it. Only the 64-byte public key (X||Y, 128 hex chars) enters a build,
// through -DMILKER_OTA_PUBLIC_KEY_HEX=... or by defining it here in a
// reviewed commit. A public key is not a secret; a private key must
// never appear in this repo, its logs, or its build artifacts.

#ifndef MILKER_IDENTITY_H
#define MILKER_IDENTITY_H

// tools/release.py injects identity through a generated
// milker_build_config.h on the include path (outside the repo), which
// keeps string defines out of command-line quoting and the tree clean.
#if defined(__has_include)
#if __has_include("milker_build_config.h")
#include "milker_build_config.h"
#endif
#endif

#ifndef MILKER_FW_MAJOR
#define MILKER_FW_MAJOR 1
#endif
#ifndef MILKER_FW_MINOR
#define MILKER_FW_MINOR 1
#endif
#ifndef MILKER_FW_PATCH
#define MILKER_FW_PATCH 0
#endif
// Monotonic build number. Every signed release must raise it; the device
// refuses same-build and downgrade manifests, so reusing a build number
// makes a release uninstallable on devices already running it.
#ifndef MILKER_FW_BUILD
#define MILKER_FW_BUILD 1
#endif
// Optional 8 ASCII hex chars, e.g. -DMILKER_BUILD_ID='"a1b2c3d4"'.
// Anything else encodes as eight zero bytes in INFO.
#ifndef MILKER_BUILD_ID
#define MILKER_BUILD_ID ""
#endif

// 128 hex chars = 64-byte P-256 public key X||Y. Empty = unconfigured.
#ifndef MILKER_OTA_PUBLIC_KEY_HEX
#define MILKER_OTA_PUBLIC_KEY_HEX ""
#endif

// Hardware-proof gate. Set to 1 only after the bench proofs in spec 002
// (binary-exact bridge +FS write/append read back byte for byte, AT
// commands interleaved with BLE HCI, update(path) behavior on a
// sacrificial board, USB recovery) are on record. Compile success is
// not that proof. With this at 0 the bridge storage/apply adapter is
// not even compiled in.
#ifndef MILKER_OTA_BRIDGE_FS_VERIFIED
#define MILKER_OTA_BRIDGE_FS_VERIFIED 0
#endif

#endif  // MILKER_IDENTITY_H
