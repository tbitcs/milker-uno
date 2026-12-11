#!/usr/bin/env python3
"""Regression: Channel B timestamp inversion (bench-proven 2026-12-11).

Loop captured now=11023 ms; setValveOutput recorded applyStartMs with a
fresh millis()=11027; unsigned now-start wrapped to ~49 days and the 20 s
interlock forced vent in the same iteration. The sketch cannot be host-
compiled without contorting it, so this pins the source pattern (it fails
on the old code) and checks the signed arithmetic the pattern implements.
Hardware evidence (diagnostic full firmware, not this OTA build): held
D11=1 / A1=119 / faults=0x00, then A1=0 off. No physical venting claimed.
"""
import pathlib, re, sys
R = pathlib.Path(__file__).resolve().parents[2]
ino = (R / "firmware/milker_uno_r4/milker_uno_r4.ino").read_text()
fails = []
def chk(name, cond):
    if not cond: fails.append(name)

chk("takes caller timestamp",
    "static void setValveOutput(bool apply, uint32_t now = millis())" in ino)
chk("records caller timestamp", "if (applyStartMs == 0) applyStartMs = now;" in ino)
chk("never fresh millis for start", "applyStartMs = millis()" not in ino)
chk("only apply call passes loop now",
    re.findall(r"setValveOutput\(true[^)]*\)", ino) == ["setValveOutput(true, now)"])
chk("signed elapsed cap",
    "(int32_t)(now - applyStartMs) >= (int32_t)MAX_VALVE_APPLY_MS" in ino)
chk("no unsigned cap", not re.search(r"^\s*now - applyStartMs >=", ino, re.M))
# OTA inhibit / running-open must still veto apply before the output call.
_veto = "if (runningOpenLatched || otaEngine.inhibited()) wantApply = false;"
chk("inhibit veto before apply",
    _veto in ino and "setValveOutput(true, now)" in ino
    and ino.index(_veto) < ino.index("setValveOutput(true, now)"))
# Every other call site de-energizes (STOP/dead-man/disconnect/OTA/sensor).
calls = re.findall(r"setValveOutput\((\w+)", ino)
chk("call sites", calls.count("true") == 1 and calls.count("false") >= 3)

def s32(x):  # (int32_t)(uint32 subtraction)
    x &= 0xFFFFFFFF
    return x - 0x100000000 if x >= 0x80000000 else x
CAP = 20000
chk("old unsigned would trip", ((11023 - 11027) & 0xFFFFFFFF) >= CAP)
chk("inversion does not trip", s32(11023 - 11027) < CAP)
chk("same-ms start does not trip", s32(11023 - 11023) < CAP)
chk("19.999s holds", s32(31022 - 11023) < CAP)
chk("20s trips", s32(31023 - 11023) >= CAP)
chk("millis wrap trips at 20s", s32(15000 - 0xFFFFEC78) >= CAP)  # start 5s pre-wrap

print(f"{'FAIL ' + ', '.join(fails) if fails else 'valve timestamp OK (14 checks)'}")
sys.exit(1 if fails else 0)
