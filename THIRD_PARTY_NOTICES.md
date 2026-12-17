# Third-party notices

Original MILKER-UNO code and documentation are MIT licensed
([LICENSE](LICENSE)). These files are not:

| File | Origin | Terms |
| --- | --- | --- |
| `firmware/milker_uno_r4/r_flash_lp_cf.c` | Reduced Renesas FSP flash driver, vendored 2026-12-15 from JAndrassy/ArduinoOTA `b3e8d9c` | Renesas Electronics terms in the file header, retained unchanged. Notably: supplied for use with Renesas products, no other uses authorized, no intellectual-property license granted. |
| `firmware/milker_uno_r4/r_flash_lp_cf.h` | Juraj Andrassy, same source | LGPL-2.1-or-later, header retained unchanged. |

Both compile only when `MILKER_OTA_BRIDGE_FS_VERIFIED` is enabled; the
default build does not include them. The Renesas terms are **not an
open-source license**. Anyone redistributing this repository, or a
binary built with OTA enabled, needs to satisfy themselves about those
terms first, or remove/replace the vendored driver. This notice is a
pointer, not legal advice.

Build-time dependencies, not vendored here: Arduino Renesas UNO core
1.5.1 and ArduinoBLE 2.1.1, under their own licenses.
