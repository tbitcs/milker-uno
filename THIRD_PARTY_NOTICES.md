# Third-party notices

Original MILKER-UNO code and documentation in this tree are MIT licensed
([LICENSE](LICENSE)); no restrictive vendored code ships here.

Optional, builder-supplied, not redistributed: the RA4M1 code-flash
driver used only when `MILKER_OTA_BRIDGE_FS_VERIFIED` is enabled
(`r_flash_lp_cf.c` / `.h`, gitignored, absent from a fresh clone). The
reduced Renesas FSP driver carries Renesas Electronics terms (Renesas
products only, no intellectual-property license granted, redistribution
not clearly authorized) and its header is LGPL-2.1-or-later. We cannot
relicense code we do not own, so it was removed rather than relabelled.
Builders who enable OTA obtain it themselves under its own terms; see
[docs/OTA-FLASH-DRIVER.md](docs/OTA-FLASH-DRIVER.md), including why the
shipped Arduino core driver cannot self-program and why a guessed
original driver is not shipped. This notice is a pointer, not legal
advice.

Build-time dependencies, not vendored here: Arduino Renesas UNO core
1.5.1 and ArduinoBLE 2.1.1, under their own licenses.
