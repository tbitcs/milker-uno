#!/usr/bin/env python3
"""Regression: Channel B timestamp inversion (bench-proven 2026-12-11).

Loop captured now=11023 ms; the old setValveOutput recorded the apply
start with a fresh millis()=11027; unsigned now-start wrapped to ~49
days and the 20 s interlock forced the output off in the same iteration.
Protocol v2 moved the logic into milker_actuator.h, where
tests/host/test_milker_actuator.cpp exercises the real state machine at
this exact inversion, at millis()==0, and across wrap. This file pins
the source discipline the logic tests cannot see: caller timestamps
only, signed elapsed, explicit timer state (no 0 sentinels), safe pin
init after pinMode, and enable-first coil switching.
"""
import pathlib, re, sys
R = pathlib.Path(__file__).resolve().parents[2]
ino = (R / "firmware/milker_uno_r4/milker_uno_r4.ino").read_text()
hdr = (R / "firmware/milker_uno_r4/milker_actuator.h").read_text()
fails = []
def chk(name, cond):
    if not cond: fails.append(name)

chk("pure header never reads a clock", "millis()" not in hdr.replace("millis() wrap", ""))
chk("signed elapsed helper", "return (int32_t)(now - start);" in hdr)
chk("coil stamped with caller time", "coilSinceMs_ = now;" in hdr)
chk("no 0-sentinel timers",
    not re.search(r"(StartMs|SinceMs|UntilMs)_? (==|!=) 0", hdr + ino))
chk("explicit timer state", all(x in hdr for x in (
    "pumpRunActive_", "releaseActive_", "suctionLockoutActive_",
    "pumpLockoutActive_", "lastWriteValid_", "lastRampValid_")))
chk("no unsigned elapsed in sketch",
    not re.search(r"\bnow - \w+(Ms|Ms_) [<>]", ino))
order = [ino.index(x) for x in (
    "pinMode(PIN_VALVE, OUTPUT);",
    "digitalWrite(PIN_VALVE, LOW);        // Channel B enable low first",
    "pinMode(PIN_PUMP_DIR, OUTPUT);",
    "digitalWrite(PIN_PUMP_DIR, HIGH);    // explicitly AFTER pinMode",
    "pinMode(PIN_VALVE_DIR, OUTPUT);",
    "digitalWrite(PIN_VALVE_DIR, LOW);    // explicitly AFTER pinMode")]
chk("safe pin init order", order == sorted(order))
chk("no pre-pinMode latch writes",
    "digitalWrite(PIN_PUMP_DIR, HIGH);\n  pinMode" not in ino)
sync = ino[ino.index("static void syncOutputs()"):ino.index("static void setFan")]
chk("enable-first coil switch",
    sync.index("digitalWrite(PIN_VALVE, LOW);")
    < sync.index("digitalWrite(PIN_VALVE_DIR,")
    < sync.index("digitalWrite(PIN_VALVE, HIGH);"))
chk("suction HIGH blow LOW", "COIL_SUCTION ? HIGH : LOW" in sync)
chk("no boot blow", "NO boot blow" in ino and "commandValve(2" not in ino)

def s32(x):
    x &= 0xFFFFFFFF
    return x - 0x100000000 if x >= 0x80000000 else x
CAP = 20000
chk("old unsigned would trip", ((11023 - 11027) & 0xFFFFFFFF) >= CAP)
chk("inversion does not trip", s32(11023 - 11027) < CAP)
chk("20s trips", s32(31023 - 11023) >= CAP)
chk("millis wrap trips at 20s", s32(15000 - 0xFFFFEC78) >= CAP)

print(f"{'FAIL ' + ', '.join(fails) if fails else 'valve timestamp OK (15 checks)'}")
sys.exit(1 if fails else 0)
