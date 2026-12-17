// milker_actuator.h - pure (no Arduino, no I/O) MILKER-UNO actuator
// protocol v2 state machine. Spec: specs/003-active-suction-blow/spec.md
//
// Proven on the owner's bench 2026-12-11 (twice, manual selection):
// red coil = suction (one lead shield B+, other GND; D13 HIGH selects
// it), yellow coil = blow/pressure (B-/GND; D13 LOW), D11 is the
// Channel B enable, D8 brake LOW, and the coils are mutually exclusive.
// No passive vent is proven and parallel drive was wrong, so coils-off
// is HOLD, never a claimed release: releasing possibly trapped vacuum
// is an active, timed blow. That product release timing has NOT been
// hardware-proven; host tests prove this logic only.
//
// All elapsed checks are signed 32-bit differences of caller-supplied
// millisecond timestamps (a start a few ms "in the future" can never
// wrap to ~49 days; see the 2026-12-11 timestamp-inversion fix), and
// every timer has an explicit bool/state - no timestamp doubles as a
// 0 sentinel. Non-blocking throughout; the sketch calls tick() once
// per loop pass and mirrors pumpActual()/coil() onto the pins.

#ifndef MILKER_ACTUATOR_H
#define MILKER_ACTUATOR_H

#include <stdint.h>
#include <string.h>

namespace milker_actuator {

static const uint8_t  PROTOCOL_VERSION = 2;
static const uint8_t  MAX_PUMP_DUTY = 100;        // percent (owner ruling)
static const uint32_t DEADMAN_MS = 750;
static const uint32_t BENCH_DEADMAN_MS = 30000;
static const uint32_t MAX_SUCTION_MS = 20000;     // continuous
static const uint32_t MAX_BLOW_MS = 10000;        // continuous
static const uint32_t RELEASE_MS = 2000;          // active blow release
static const uint32_t SUCTION_LOCKOUT_MS = 2000;  // after a limit release
static const uint32_t MAX_PUMP_RUN_MS = 180000;
static const uint32_t PUMP_LOCKOUT_MS = 15000;    // after any release first
static const uint32_t SLEW_PP_PER_100MS = 50;

// STATUS byte 3 flags.
static const uint8_t FLAG_RUNNING_OPEN = 0x01;
static const uint8_t FLAG_PUMP_LOCKOUT = 0x02;
static const uint8_t FLAG_SUCTION_LOCKOUT = 0x04;
static const uint8_t FLAG_RELEASE_ACTIVE = 0x08;
static const uint8_t FLAG_VACUUM_POSSIBLY_TRAPPED = 0x10;

// CAPS byte 6 flags. 0x01/0x02 stay retired (EMG / aux pressure).
static const uint8_t CAPS_FLAG_VACUUM_SENSOR = 0x04;
static const uint8_t CAPS_FLAG_ACTIVE_SUCTION_BLOW = 0x08;

// VALVE byte / STATUS byte 1 (commanded mode; 0 during a release).
enum Mode : uint8_t {
  MODE_OFF = 0,      // both coils off, hold - no release is claimed
  MODE_SUCTION = 1,  // red coil
  MODE_BLOW = 2,     // yellow coil
  MODE_AUTO = 3,     // suction/blow pattern, never off-pretending-vent
};

// STATUS byte 10 (actual coil right now).
enum Coil : uint8_t { COIL_OFF = 0, COIL_SUCTION = 1, COIL_BLOW = 2 };

// Signed elapsed: correct across millis() wrap for spans under ~24 days,
// and negative (never huge) if a start was recorded a few ms ahead.
inline int32_t elapsedMs(uint32_t now, uint32_t start) {
  return (int32_t)(now - start);
}
inline uint32_t clampU32(uint32_t v, uint32_t lo, uint32_t hi) {
  return v < lo ? lo : (v > hi ? hi : v);
}

struct Pattern { uint16_t periodMs; uint16_t suctionMs; };

// Pinned deterministic clamps. They guarantee suction <= 20 s,
// blow = period - suction <= 10 s, and both phases at least 100 ms
// where the period allows it, for every possible host input.
inline Pattern clampPattern(uint16_t period, uint16_t suction) {
  uint32_t p = clampU32(period, 400, 30000);
  uint32_t lo = p > 10100 ? p - 10000 : 100;          // max(100, p-10000)
  uint32_t hi = p - 100 < 20000 ? p - 100 : 20000;    // min(20000, p-100)
  Pattern out;
  out.periodMs = (uint16_t)p;
  out.suctionMs = (uint16_t)clampU32(suction, lo, hi);
  return out;
}

// CAPS, exactly 7 bytes: [0]=2, [1]=100, [2..3]=750 LE,
// [4..5]=20000 LE, [6]=0x08 (+0x04 with a vacuum sensor fitted).
inline void encodeCaps(bool vacuumSensor, uint8_t out[7]) {
  out[0] = PROTOCOL_VERSION;
  out[1] = MAX_PUMP_DUTY;
  out[2] = (uint8_t)DEADMAN_MS; out[3] = (uint8_t)(DEADMAN_MS >> 8);
  out[4] = (uint8_t)MAX_SUCTION_MS; out[5] = (uint8_t)(MAX_SUCTION_MS >> 8);
  out[6] = CAPS_FLAG_ACTIVE_SUCTION_BLOW |
           (vacuumSensor ? CAPS_FLAG_VACUUM_SENSOR : 0);
}

class Actuator {
 public:
  Actuator() {}

  // ---- Observation -------------------------------------------------------
  uint8_t pumpCommanded() const { return pumpCommanded_; }
  uint8_t pumpActual() const { return pumpActual_; }
  Mode mode() const { return mode_; }
  Coil coil() const { return coil_; }
  Pattern pattern() const { return pattern_; }
  bool releasing() const { return releaseActive_; }
  bool vacuumPossiblyTrapped() const { return trapped_; }
  bool runningOpenLatched() const { return runningOpen_; }
  bool pumpLockout() const { return pumpLockoutActive_ || pumpLockoutPending_; }
  bool suctionLockout() const {
    return suctionLockoutActive_ || suctionLockoutPending_;
  }
  // Anything a dead-man or an OTA BEGIN must treat as activity. Trapped
  // vacuum counts even with every output off: hold is not idle.
  bool active() const {
    return pumpCommanded_ != 0 || pumpActual_ != 0 || mode_ != MODE_OFF ||
           coil_ != COIL_OFF || releaseActive_ || trapped_;
  }
  uint8_t flags() const {
    return (uint8_t)((runningOpen_ ? FLAG_RUNNING_OPEN : 0) |
                     (pumpLockout() ? FLAG_PUMP_LOCKOUT : 0) |
                     (suctionLockout() ? FLAG_SUCTION_LOCKOUT : 0) |
                     (releaseActive_ ? FLAG_RELEASE_ACTIVE : 0) |
                     (trapped_ ? FLAG_VACUUM_POSSIBLY_TRAPPED : 0));
  }

  // STATUS, exactly 14 bytes. [1] is the commanded mode (0 during a
  // release), [10] the actual coil, [11..13] reserved zero.
  void encodeStatus(uint32_t now, bool fanOn, uint16_t vacuumKpaX10,
                    uint8_t out[14]) const {
    memset(out, 0, 14);
    out[0] = pumpActual_;
    out[1] = (uint8_t)mode_;
    out[2] = fanOn ? 1 : 0;
    out[3] = flags();
    uint32_t uptime = now / 1000;
    out[4] = (uint8_t)uptime; out[5] = (uint8_t)(uptime >> 8);
    out[6] = (uint8_t)(uptime >> 16); out[7] = (uint8_t)(uptime >> 24);
    out[8] = (uint8_t)vacuumKpaX10; out[9] = (uint8_t)(vacuumKpaX10 >> 8);
    out[10] = (uint8_t)coil_;
  }

  // ---- Host commands ------------------------------------------------------
  // Every command returns false when ignored. During an emergency
  // release ALL host commands are ignored (STOP included: it never
  // cancels a release) and none of them feeds the dead-man.
  bool commandPump(uint8_t duty, uint32_t now) {
    if (releaseActive_) return false;
    feed(now);
    pumpCommanded_ = duty > MAX_PUMP_DUTY ? MAX_PUMP_DUTY : duty;
    return true;
  }
  bool commandValve(uint8_t v, uint32_t now) {
    if (releaseActive_) return false;
    feed(now);
    // Idempotent identical AUTO (spec 004): feeds the dead-man above,
    // but never restarts a running cycle's phase. Entering AUTO from
    // any other mode still starts on suction below.
    if (mode_ == MODE_AUTO && v == MODE_AUTO) return true;
    mode_ = v <= MODE_AUTO ? (Mode)v : MODE_OFF;  // unknown -> off, never suction
    if (mode_ == MODE_AUTO) autoStartMs_ = now;   // auto starts on suction
    return true;
  }
  bool commandPattern(uint16_t period, uint16_t suction, uint32_t now) {
    if (releaseActive_) return false;
    feed(now);
    Pattern next = clampPattern(period, suction);
    // Idempotent identical pattern (compared after clamping, spec 004):
    // feeds the dead-man above, no phase restart. A changed pattern
    // in auto still restarts the phase on suction.
    if (pattern_.periodMs == next.periodMs &&
        pattern_.suctionMs == next.suctionMs) return true;
    pattern_ = next;
    if (mode_ == MODE_AUTO) autoStartMs_ = now;   // restart phase, on suction
    return true;
  }
  // STOP / bench exit: acknowledges running-open, then releases actively
  // if vacuum may be trapped, else everything off immediately.
  bool commandStop(uint32_t now) {
    if (releaseActive_) return false;
    feed(now);
    runningOpen_ = false;
    stopOrRelease(now);
    return true;
  }
  // BLE disconnect and dead-man expiry take the same path, minus the
  // running-open acknowledgement (only an explicit STOP clears it).
  void disconnect(uint32_t now) {
    if (!releaseActive_) stopOrRelease(now);
  }
  // Vacuum-sensor running-open: latch, release first if trapped.
  void tripRunningOpen(uint32_t now) {
    if (releaseActive_) return;  // release already owns the outputs
    runningOpen_ = true;
    stopOrRelease(now);
  }
  // OTA inhibit re-assertion. BEGIN is refused while active/releasing/
  // trapped, so this can only ever meet an untrapped machine; if it
  // somehow did not, the release still wins over the inhibit.
  void inhibitOutputs(uint32_t now) {
    if (!releaseActive_) stopOrRelease(now);
  }

  void feed(uint32_t now) { lastWriteMs_ = now; lastWriteValid_ = true; }

  // ---- One non-blocking pass ---------------------------------------------
  // Priority: emergency release > lockouts/limits > host commands.
  // deadmanEnabled/deadmanWindowMs come from the sketch (BLE 750 ms,
  // bench 30 s; the sketch arms it unconditionally, spec 004).
  void tick(uint32_t now, bool deadmanEnabled, uint32_t deadmanWindowMs,
            bool otaInhibited) {
    if (releaseActive_) { tickRelease(now); noteRamp(now); return; }

    expireLockouts(now);
    clearTrappedAfterBlow(now);

    if (deadmanEnabled && lastWriteValid_ &&
        elapsedMs(now, lastWriteMs_) > (int32_t)deadmanWindowMs) {
      lastWriteMs_ = now;  // re-arm either way
      if (active()) { stopOrRelease(now); noteRamp(now); return; }
    }
    if (otaInhibited) { inhibitOutputs(now); noteRamp(now); return; }

    // Pump run limit before the ramp: 180 s at any actual duty > 0
    // releases first if trapped, then the 15 s lockout starts.
    if (pumpRunActive_ &&
        elapsedMs(now, pumpRunStartMs_) >= (int32_t)MAX_PUMP_RUN_MS) {
      pumpLockoutPending_ = true;
      stopOrRelease(now);  // untrapped: off now, lockout starts now
      noteRamp(now); return;
    }

    Coil want = desiredCoil(now);
    // Continuous-coil limits. A phase that is already ending this pass
    // (auto pattern at its exact clamp, host turning away) is a normal
    // transition, not a limit trip; holding the same coil at the cap is.
    if (coil_ == COIL_SUCTION && want == COIL_SUCTION &&
        elapsedMs(now, coilSinceMs_) >= (int32_t)MAX_SUCTION_MS) {
      suctionLockoutPending_ = true;
      stopOrRelease(now);  // trapped by construction: active release
      noteRamp(now); return;
    }
    if (coil_ == COIL_BLOW && want == COIL_BLOW &&
        elapsedMs(now, coilSinceMs_) >= (int32_t)MAX_BLOW_MS) {
      mode_ = MODE_OFF;    // 10 s blow cap: coil off, no lockout pinned
      want = COIL_OFF;
    }
    setCoil(want, now);
    rampPump(now);
  }

 private:
  // Passes that do not ramp (release, inhibit, limit trips) must not
  // bank slew time the next host command could spend in one jump.
  void noteRamp(uint32_t now) { lastRampMs_ = now; lastRampValid_ = true; }
  void setCoil(Coil c, uint32_t now) {
    if (c == coil_) return;
    coil_ = c;
    coilSinceMs_ = now;              // caller timestamp, never a fresh read
    if (c == COIL_SUCTION) trapped_ = true;
  }
  void setPumpActual(uint8_t duty) {
    pumpActual_ = duty;
    pumpActualF_ = (float)duty;
    if (duty == 0) pumpRunActive_ = false;
  }
  void allOff() {
    pumpCommanded_ = 0;
    mode_ = MODE_OFF;
    coil_ = COIL_OFF;
    setPumpActual(0);
  }
  // The one safe-state path. Trapped: non-blocking yellow blow with the
  // pump overridden to 100% for RELEASE_MS, then all off (tickRelease).
  // Not trapped: all off immediately, pending lockouts start now.
  void stopOrRelease(uint32_t now) {
    if (trapped_) {
      pumpCommanded_ = 0;
      mode_ = MODE_OFF;              // STATUS mode 0 during release
      releaseActive_ = true;
      releaseStartMs_ = now;
      coil_ = COIL_OFF;              // force the blow start to re-stamp
      setCoil(COIL_BLOW, now);
      setPumpActual(MAX_PUMP_DUTY);  // override, exempt from slew/limits
      pumpRunActive_ = false;        // release run never trips 180 s
    } else {
      allOff();
      startPendingLockouts(now);
    }
  }
  void tickRelease(uint32_t now) {
    if (elapsedMs(now, releaseStartMs_) < (int32_t)RELEASE_MS) return;
    releaseActive_ = false;
    trapped_ = false;  // >= 2 s continuous blow is the only clear
    allOff();
    startPendingLockouts(now);
    lastWriteMs_ = now; lastWriteValid_ = true;  // dead-man restarts clean
  }
  void startPendingLockouts(uint32_t now) {
    if (suctionLockoutPending_) {
      suctionLockoutPending_ = false;
      suctionLockoutActive_ = true;
      suctionLockoutStartMs_ = now;
    }
    if (pumpLockoutPending_) {
      pumpLockoutPending_ = false;
      pumpLockoutActive_ = true;
      pumpLockoutStartMs_ = now;
    }
  }
  void expireLockouts(uint32_t now) {
    if (suctionLockoutActive_ &&
        elapsedMs(now, suctionLockoutStartMs_) >= (int32_t)SUCTION_LOCKOUT_MS)
      suctionLockoutActive_ = false;
    if (pumpLockoutActive_ &&
        elapsedMs(now, pumpLockoutStartMs_) >= (int32_t)PUMP_LOCKOUT_MS)
      pumpLockoutActive_ = false;
  }
  void clearTrappedAfterBlow(uint32_t now) {
    if (trapped_ && coil_ == COIL_BLOW &&
        elapsedMs(now, coilSinceMs_) >= (int32_t)RELEASE_MS)
      trapped_ = false;
  }
  Coil desiredCoil(uint32_t now) {
    if (runningOpen_) return COIL_OFF;  // latched until STOP acknowledges
    Coil want = COIL_OFF;
    if (mode_ == MODE_SUCTION) want = COIL_SUCTION;
    else if (mode_ == MODE_BLOW) want = COIL_BLOW;
    else if (mode_ == MODE_AUTO) {
      int32_t e = elapsedMs(now, autoStartMs_);
      uint32_t phase = e <= 0 ? 0 : (uint32_t)e % pattern_.periodMs;
      if (e > 0) autoStartMs_ = now - phase;  // keep signed age short
      want = phase < pattern_.suctionMs ? COIL_SUCTION : COIL_BLOW;
    }
    if (want == COIL_SUCTION && suctionLockout()) return COIL_OFF;
    return want;
  }
  void rampPump(uint32_t now) {
    uint8_t target = (pumpLockout() || runningOpen_) ? 0 : pumpCommanded_;
    if (!lastRampValid_) { lastRampMs_ = now; lastRampValid_ = true; }
    int32_t e = elapsedMs(now, lastRampMs_);
    if (e > 0) {
      float maxDelta = (float)SLEW_PP_PER_100MS * (float)e / 100.0f;
      if (pumpActualF_ < (float)target) {
        pumpActualF_ += maxDelta;
        if (pumpActualF_ > (float)target) pumpActualF_ = (float)target;
      } else if (pumpActualF_ > (float)target) {
        pumpActualF_ -= maxDelta;
        if (pumpActualF_ < (float)target) pumpActualF_ = (float)target;
      }
      lastRampMs_ = now;
      pumpActual_ = (uint8_t)(pumpActualF_ + 0.5f);
    }
    if (pumpActual_ > 0 && !pumpRunActive_) {
      pumpRunActive_ = true;
      pumpRunStartMs_ = now;
    } else if (pumpActual_ == 0) {
      pumpRunActive_ = false;
    }
  }

  uint8_t pumpCommanded_ = 0;
  float pumpActualF_ = 0.0f;
  uint8_t pumpActual_ = 0;
  Mode mode_ = MODE_OFF;
  Coil coil_ = COIL_OFF;
  uint32_t coilSinceMs_ = 0;        // valid whenever coil_ != COIL_OFF
  Pattern pattern_ = {4000, 2000};
  uint32_t autoStartMs_ = 0;        // valid whenever mode_ == MODE_AUTO
  bool trapped_ = false;
  bool runningOpen_ = false;
  bool releaseActive_ = false;
  uint32_t releaseStartMs_ = 0;
  bool suctionLockoutPending_ = false, suctionLockoutActive_ = false;
  uint32_t suctionLockoutStartMs_ = 0;
  bool pumpLockoutPending_ = false, pumpLockoutActive_ = false;
  uint32_t pumpLockoutStartMs_ = 0;
  bool pumpRunActive_ = false;
  uint32_t pumpRunStartMs_ = 0;
  bool lastWriteValid_ = false;
  uint32_t lastWriteMs_ = 0;
  bool lastRampValid_ = false;
  uint32_t lastRampMs_ = 0;
};

}  // namespace milker_actuator

#endif  // MILKER_ACTUATOR_H
