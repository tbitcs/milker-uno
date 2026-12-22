#!/usr/bin/env python3
"""Docs/protocol/static consistency (Lane 2/3)."""
import pathlib, re, sys
R = pathlib.Path(__file__).resolve().parents[2]
ino = (R/"firmware/milker_uno_r4/milker_uno_r4.ino").read_text()
hdr = (R/"firmware/milker_uno_r4/milker_ota.h").read_text()
fails = []
def chk(name, cond):
    if not cond: fails.append(name)
for suffix in ("7201","7202","7203","7204","7205","7206","7207","7208","7209","720a","720b"):
    chk(f"uuid {suffix}", f"9e731000-4b1e-4f6a-b3c2-1a5d8e0f{suffix}" in ino)
chk("caps 7", '7202", BLERead, 7)' in ino)
chk("status 14", '7207", BLENotify, 14)' in ino)
chk("info 32 fixed", '7208", BLERead, 32, true)' in ino)
chk("update status 24 fixed", '720a", BLERead, 24, true)' in ino)
chk("target", "0x23411002" in hdr and 0x23411002 == 591466498)
chk("no wrong decimal", "591904002" not in "".join(p.read_text(errors="ignore")
    for p in R.rglob("*") if p.is_file() and p.suffix in (".md",".py",".h",".ino",".json") and p.name != "test_consistency.py"))
chk("no no-path ota", not re.search(r"ota\.(update|begin|download|verify|reset)\(\s*\)", ino))
chk("self-program apply", "OTAUpdate.h" not in ino and "ota.update(" not in ino
    and 0x4000+122880==0x22000 and "0x22000UL" in ino and "MAX_IMAGE_SIZE = 122880UL" in hdr
    and "MILKER_RAM_FUNC" in ino and ".code_in_ram" in ino and "NVIC_SystemReset" in ino
    and "milker_ota::sha256((const uint8_t *)OTA_STAGE_ADDR" in ino)
chk("no A0/A1 use", not re.search(r"(analogRead|pinMode|digitalRead)\s*\(\s*A[01]\b", ino))
chk("gate default 0", "#define MILKER_OTA_BRIDGE_FS_VERIFIED 0" in
    (R/"firmware/milker_uno_r4/milker_identity.h").read_text())
chk("no private keys", "PRIVATE KEY" not in "".join(p.read_text(errors="ignore")
    for p in R.rglob("*") if p.is_file() and ".git" not in p.parts and p.name != "test_consistency.py"))
act=(R/"firmware/milker_uno_r4/milker_actuator.h").read_text()
chk("protocol v2", "PROTOCOL_VERSION = 2" in act and "MAX_PUMP_DUTY = 100" in act)
chk("info 2 manifest 1", "ACTUATOR_PROTOCOL_VERSION = 2" in hdr
    and "MANIFEST_PROTOCOL_VERSION = 1" in hdr)
chk("bench v0-3", "v 3   auto suction-blow" in ino and "line[2] <= '3'" in ino)
chk("no periodic bench", "printBenchStatus(millis())" in ino
    and ino.count("printBenchStatus(") == 2)
for doc in ("docs/BLE-INTEGRATION.md","firmware/README.md","BUILD-GUIDE.md","README.md"):
    t=(R/doc).read_text()
    chk(f"{doc} v2", "02 64 EE 02 20 4E 08" in t or doc=="README.md")
    chk(f"{doc} no stale model", "01 55 EE 02" not in t and "forced vent" not in t.lower()
        and "normally-open vent" not in t.lower() and "clamped to 85" not in t)
import json
for f in R.glob("specs/*/aee-claims.json"):
    chk(f"{f} json", bool(json.loads(f.read_text())["claims"]))
for doc in ("docs/BLE-INTEGRATION.md","firmware/README.md",
            "specs/002-firmware-identity-ota-update/spec.md"):
    t=(R/doc).read_text()
    chk(f"{doc} contract", "591466498" in t and "UPDATE_STATUS" in t)
import subprocess as _sp
_tracked=_sp.run(["git","-C",str(R),"ls-files","firmware/milker_uno_r4/r_flash_lp_cf.c","firmware/milker_uno_r4/r_flash_lp_cf.h"],capture_output=True,text=True).stdout.strip() if (R/".git").exists() else ""
chk("vendored driver untracked", _tracked=="" and "r_flash_lp_cf.c" in (R/".gitignore").read_text())
chk("driver doc", (R/"docs/OTA-FLASH-DRIVER.md").exists() and "builder-supplied" in ino)
chk("spec004 overflow gated", "bool updating = otaEngine.inhibited();" in ino
    and "if (updating) forceSafeState(now);" in ino)
chk("spec004 deadman always", "actuator.tick(now, true," in ino
    and ino.index("BLE.connected()") < ino.index("now = millis();  // one sample"))
chk("spec004 serial bounded", "unsigned budget = 16" in ino and "overlong = true" in ino
    and "Strict numeric parse" in ino and "atoi(" not in ino)
chk("spec004 bench kept", "v 3   auto suction-blow" in ino and "Serial.write((uint8_t)c)" in ino)
chk("spec004 idempotent", "Idempotent identical AUTO" in act and "Idempotent identical pattern" in act)
chk("spec004 docs", (R/"docs/kit-and-qualification.md").exists()
    and (R/"docs/bom.csv").exists()
    and (R/"specs/004-review-robustness/spec.md").exists())
for doc in ("docs/BLE-INTEGRATION.md","firmware/README.md"):
    chk(f"{doc} idempotent", "idempotent" in (R/doc).read_text())
bond=(R/"firmware/milker_uno_r4/milker_bond.h").read_text()
chk("spec005 enc exactly four", ino.count("BLEWrite | BLEWriteWithoutResponse | BLEEncryption") == 4)
chk("spec005 stop open", '7206", BLEWrite | BLEWriteWithoutResponse);' in ino
    and "Deliberately NOT encryption-gated" in ino)
chk("spec005 pairable off at setup", "BLE.setPairable(Pairable::NO);" in ino
    and "servicePairing(now);" in ino)
chk("spec005 callbacks", all(s in ino for s in (
    "BLE.setStoreIRK(bondCbStoreIrk);", "BLE.setStoreLTK(bondCbStoreLtk);",
    "BLE.setGetLTK(bondCbGetLtk);", "BLE.setGetIRKs(bondCbGetIrks);",
    "BLE.setDisplayCode(bondCbDisplayCode);")))
chk("spec005 bench pair", 'strcmp(line, "pair") == 0' in ino
    and 'strcmp(line, "pair clear") == 0' in ino and "PAIRING WINDOW OPEN" in ino)
chk("spec005 bond header", "requiresEncryptedLink" in bond
    and "MAX_BONDS = 4" in bond and "PAIRING_WINDOW_MS = 180000" in bond
    and (R/"tests/host/test_milker_bond.cpp").exists()
    and (R/"specs/005-ble-authentication/spec.md").exists())
chk("spec005 docs", "encrypted link" in (R/"docs/BLE-INTEGRATION.md").read_text()
    and "build 7" in (R/"SECURITY.md").read_text()
    and "Authentication (spec 005, build 7+)" in (R/"firmware/README.md").read_text())
rbt=(R/"firmware/milker_uno_r4/milker_reboot.h").read_text()
chk("spec006 reboot open", '720b",\n    BLEWrite | BLEWriteWithoutResponse);' in ino
    and "Deliberately NO BLEEncryption permission" in ino)
_cb=ino[ino.index("static void onRebootWritten"):ino.index("static void onUpdateWritten")]
chk("spec006 callback records only", "rebootBleRequested = true;" in _cb
    and "feed(" not in _cb and "actuator." not in _cb and "NVIC" not in _cb)
chk("spec006 service", "serviceReboot(now);" in ino
    and "milker_reboot::rebootCommandPermitted(bondStore.count()," in ino
    and "BLE.paired()" in ino and "otaEngine.inhibited()" in ino
    and "forceSafeState(now);  // active release if trapped, else all off" in ino
    and 'strcmp(line, "reboot") == 0' in ino)
chk("spec006 header", "rebootCommandPermitted" in rbt
    and "REBOOT_GRACE_MS = 3000" in rbt and "class RebootSequencer" in rbt
    and (R/"tests/host/test_milker_reboot.cpp").exists()
    and (R/"specs/006-reboot-command/spec.md").exists())
chk("spec006 docs", "REBOOT" in (R/"docs/BLE-INTEGRATION.md").read_text()
    and "720b" in (R/"firmware/README.md").read_text()
    and "build 8" in (R/"SECURITY.md").read_text())
print(f"{'FAIL '+', '.join(fails) if fails else 'consistency OK'}")
sys.exit(1 if fails else 0)
