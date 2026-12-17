# OTA code-flash driver: why it is builder-supplied

Everything in this tree is MIT licensed. The optional signed-OTA
apply path needs one thing this repository deliberately does not ship:
a RAM-resident RA4M1 code-flash program/erase driver. The default
build (OTA gate closed) needs none of this and compiles clean from a
fresh clone.

## Does the original Arduino core driver work? No, as shipped

Verified 2026-12-16 in the installed Arduino Renesas UNO core 1.5.1,
UNO R4 WiFi variant:

- `r_flash_lp_cfg.h` sets
  `FLASH_LP_CFG_CODE_FLASH_PROGRAMMING_ENABLE (0)` and
  `FLASH_LP_CFG_DATA_FLASH_PROGRAMMING_ENABLE (1)`.
- The prebuilt `libfsp.a` therefore contains the public
  `R_FLASH_LP_*` entry points and data-flash helpers
  (`r_flash_lp_df_enter_pe_mode` and friends), but no code-flash
  enter/write/erase functions at all.
- Its flash functions are ordinary `.text.*` sections, none in
  `.code_in_ram`. The header only gives `PLACE_IN_RAM_SECTION` a RAM
  section when code-flash programming is enabled, which it is not.

That is why a separate, reduced driver existed at all: code flash
cannot be fetched while it is being programmed or erased, so the
copy-down and every driver function it calls must execute from SRAM.
A flash-resident driver would erase itself mid-apply.

## Why not relicense it, and why not write our own yet?

We cannot change the license of code we do not own. The reduced driver
previously vendored here carried Renesas Electronics terms (Renesas
products only, no intellectual-property license granted, redistribution
not clearly authorized) and an LGPL-2.1-or-later header. Retaining those
per-file terms in a notice, which this repo previously did, does not
make the repo cleanly open source, so the files were removed from the
current tree rather than relabelled.

An original minimal MIT driver was investigated first, and is not
shipped because the public facts are not sufficient to make it safe:
the RA4M1 hardware manual (R01UH0887EJ0110, Rev. 1.10, chapter 44)
documents geometry (256 KB code flash, 64-bit program unit, 2 KB erase
blocks, erased value 0xFF), flash cache and usage cautions, but not
the flash-control (FCB) P/E registers or command sequence. Related
Renesas manuals that do document a sequencer disagree with each other
and with the RA4M1 register layout on exactly the safety-critical
facts: program unit (32-bit vs 64-bit), P/E mode value, erase and
blank-check command values, discharge steps and timings. Guessing a
sequencer that erases the running image is not a driver; it is a way
to brick boards. If Renesas publishes the RA4M1 sequencer, or a driver
is proven on a sacrificial board under a clean license, it can replace
this arrangement behind the same two calls. Until then, no guessed
driver ships, and none is claimed proven.

## Enabling OTA (builder-supplied optional dependency)

Builders who want OTA obtain the driver themselves, under its own
terms, and place it uncommitted beside the sketch (both filenames are
gitignored):

- Source used by the hardware-proven reference build:
  JAndrassy/ArduinoOTA, commit `b3e8d9cdf04c4922f2d847ab2e84367d2e88f49f`,
  files `src/utility/r_flash_lp_cf.c` and `src/utility/r_flash_lp_cf.h`,
  copied to `firmware/milker_uno_r4/`.
- Read those terms yourself before use or any redistribution of a
  binary built with them. This project does not redistribute them,
  does not relicense them, and this page is not legal advice.
- Then build through `tools/release.py --bridge-fs-verified` with your
  own signing key and public key, as in the build guide. The tool
  refuses an OTA build without the driver files, and after linking it
  proves from the ELF that the copy-down and the driver erase/write
  entry points are in SRAM (0x20000000..0x20008000), refusing the
  build otherwise.

## Proof status

The reference-unit OTA proof (2026-12-15, build 4 back on BLE 18.6 s
after APPLY) used exactly that builder-supplied driver and this apply
flow; removing the files from the repository changed no firmware
behavior. Re-verified 2026-12-16 without touching hardware: clean
default compile, clean OTA-gate compile with the pinned driver supplied
locally and a dummy public key, image under the 122,880-byte ceiling,
and copy-down plus driver symbols in SRAM. Compile and placement are
not a new hardware proof: any future change to the driver, the
copy-down, or the apply flow owes a fresh bench OTA proof on a board
with USB recovery in hand before it may be called proven.

Note for maintainers: deleting files from the current tree does not
remove them from earlier Git history. Before any public release of a
repository whose history contains them, decide history rewrite versus
a fresh clean export first.
