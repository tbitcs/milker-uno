#!/usr/bin/env python3
"""Docs/protocol/static consistency (Lane 2/3)."""
import pathlib, re, sys
R = pathlib.Path(__file__).resolve().parents[2]
ino = (R/"firmware/milker_uno_r4/milker_uno_r4.ino").read_text()
hdr = (R/"firmware/milker_uno_r4/milker_ota.h").read_text()
fails = []
def chk(name, cond):
    if not cond: fails.append(name)
for suffix in ("7201","7202","7203","7204","7205","7206","7207","7208","7209","720a"):
    chk(f"uuid {suffix}", f"9e731000-4b1e-4f6a-b3c2-1a5d8e0f{suffix}" in ino)
chk("caps 7", '7202", BLERead, 7)' in ino)
chk("status 14", '7207", BLENotify, 14)' in ino)
chk("info 32 fixed", '7208", BLERead, 32, true)' in ino)
chk("update status 24 fixed", '720a", BLERead, 24, true)' in ino)
chk("target", "0x23411002" in hdr and 0x23411002 == 591466498)
chk("no wrong decimal", "591904002" not in "".join(p.read_text(errors="ignore")
    for p in R.rglob("*") if p.is_file() and p.suffix in (".md",".py",".h",".ino",".json") and p.name != "test_consistency.py"))
chk("no no-path ota", not re.search(r"ota\.(update|begin|download|verify|reset)\(\s*\)", ino))
chk("path apply only", "ota.update(OTA_STAGED_PATH)" in ino)
chk("no A0/A1 use", not re.search(r"(analogRead|pinMode|digitalRead)\s*\(\s*A[01]\b", ino))
chk("gate default 0", "#define MILKER_OTA_BRIDGE_FS_VERIFIED 0" in
    (R/"firmware/milker_uno_r4/milker_identity.h").read_text())
chk("no private keys", "PRIVATE KEY" not in "".join(p.read_text(errors="ignore")
    for p in R.rglob("*") if p.is_file() and ".git" not in p.parts and p.name != "test_consistency.py"))
for doc in ("docs/BLE-INTEGRATION.md","firmware/README.md",
            "specs/002-firmware-identity-ota-update/spec.md"):
    t=(R/doc).read_text()
    chk(f"{doc} contract", "591466498" in t and "UPDATE_STATUS" in t)
print(f"{'FAIL '+', '.join(fails) if fails else 'consistency OK'}")
sys.exit(1 if fails else 0)
