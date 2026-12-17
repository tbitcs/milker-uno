// Host tests for the pure protocol-v2 actuator state machine
// (milker_actuator.h). Logic only: manual red=suction / yellow=blow
// selection is owner bench evidence (2026-12-11, twice); the product
// release timing, trapped behavior on the plant, and every pin are
// hardware proofs still owed (spec 003). Time is caller-supplied, so
// limits are exercised at their exact boundaries.
#include <cstdio>

#include "../../firmware/milker_uno_r4/milker_actuator.h"

using namespace milker_actuator;

static int checks = 0, failures = 0;
#define CHECK(cond) do { checks++; if (!(cond)) { failures++; \
  std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); } } while (0)

// Tick with no dead-man / no inhibit unless a test says otherwise.
static void tick(Actuator &a, uint32_t now) { a.tick(now, false, DEADMAN_MS, false); }
// Keep the dead-man fed while advancing in 250 ms host-refresh steps.
static void runFed(Actuator &a, uint32_t from, uint32_t to) {
  for (uint32_t t = from; t < to; t += 250) {
    a.feed(t);
    a.tick(t, true, DEADMAN_MS, false);
  }
  a.feed(to);
  a.tick(to, true, DEADMAN_MS, false);
}
static Actuator sucking(uint32_t t0 = 1000) {
  Actuator a;
  a.commandPump(60, t0);
  a.commandValve(1, t0);
  tick(a, t0);
  return a;
}

int main() {
  // CAPS pinned bytes, both builds.
  uint8_t caps[7];
  encodeCaps(false, caps);
  CHECK(caps[0] == 2 && caps[1] == 100);
  CHECK(caps[2] == 0xEE && caps[3] == 0x02);          // 750 LE
  CHECK(caps[4] == 0x20 && caps[5] == 0x4E);          // 20000 LE
  CHECK(caps[6] == 0x08);
  encodeCaps(true, caps);
  CHECK(caps[6] == 0x0C);

  // Pattern clamps: pinned formula at and inside every edge, plus an
  // exhaustive sweep of the invariants over representative inputs.
  Pattern p = clampPattern(0, 0);     CHECK(p.periodMs == 400 && p.suctionMs == 100);
  p = clampPattern(400, 65535);       CHECK(p.periodMs == 400 && p.suctionMs == 300);
  p = clampPattern(65535, 0);         CHECK(p.periodMs == 30000 && p.suctionMs == 20000);
  p = clampPattern(30000, 65535);     CHECK(p.periodMs == 30000 && p.suctionMs == 20000);
  p = clampPattern(20000, 0);         CHECK(p.periodMs == 20000 && p.suctionMs == 10000);
  p = clampPattern(10100, 0);         CHECK(p.suctionMs == 100);
  p = clampPattern(4000, 2000);       CHECK(p.periodMs == 4000 && p.suctionMs == 2000);
  for (uint32_t per = 0; per <= 65535; per += 97)
    for (uint32_t suc = 0; suc <= 65535; suc += 131) {
      Pattern q = clampPattern((uint16_t)per, (uint16_t)suc);
      CHECK(q.periodMs >= 400 && q.periodMs <= 30000);
      CHECK(q.suctionMs >= 100 && q.suctionMs <= 20000);
      CHECK(q.periodMs - q.suctionMs >= 100);
      CHECK(q.periodMs - q.suctionMs <= 10000);
    }

  // Boot: everything off, nothing trapped, no boot blow.
  { Actuator a; tick(a, 5000);
    CHECK(a.coil() == COIL_OFF && a.pumpActual() == 0 && !a.active());
    CHECK(a.flags() == 0 && a.pattern().periodMs == 4000); }

  // Pump clamp 100 (not 85), slew 50 points / 100 ms.
  { Actuator a; a.commandPump(255, 1000); tick(a, 1000);
    CHECK(a.pumpCommanded() == 100 && a.pumpActual() == 0);
    tick(a, 1100); CHECK(a.pumpActual() == 50);
    tick(a, 1200); CHECK(a.pumpActual() == 100); }

  // Modes, unknown byte -> off (never suction), hold keeps trapped.
  { Actuator a = sucking();
    CHECK(a.coil() == COIL_SUCTION && a.vacuumPossiblyTrapped());
    CHECK(a.flags() & FLAG_VACUUM_POSSIBLY_TRAPPED);
    a.commandValve(0, 2000); tick(a, 2000);
    CHECK(a.coil() == COIL_OFF && a.vacuumPossiblyTrapped());  // hold
    a.commandValve(99, 2100); tick(a, 2100);
    CHECK(a.mode() == MODE_OFF && a.coil() == COIL_OFF);
    a.commandValve(4, 2200); tick(a, 2200); CHECK(a.mode() == MODE_OFF); }

  // Trapped clears only after >= 2000 ms CONTINUOUS blow.
  { Actuator a = sucking();
    a.commandValve(2, 2000); tick(a, 2000);
    CHECK(a.coil() == COIL_BLOW);
    tick(a, 3999); CHECK(a.vacuumPossiblyTrapped());
    a.commandValve(0, 3999); tick(a, 3999);            // interrupt blow
    a.commandValve(2, 4000); tick(a, 4000);
    tick(a, 5999); CHECK(a.vacuumPossiblyTrapped());
    tick(a, 6000); CHECK(!a.vacuumPossiblyTrapped()); }

  // STOP trapped: 2 s blow + pump 100, mode 0, commands (STOP too)
  // ignored, then all off. STOP untrapped: immediate off, no blow.
  { Actuator a = sucking();
    CHECK(a.commandStop(3000));
    CHECK(a.releasing() && a.coil() == COIL_BLOW && a.pumpActual() == 100);
    CHECK(a.mode() == MODE_OFF && (a.flags() & FLAG_RELEASE_ACTIVE));
    CHECK(!a.commandPump(10, 3100) && !a.commandValve(1, 3100));
    CHECK(!a.commandPattern(400, 100, 3100) && !a.commandStop(3100));
    tick(a, 4999); CHECK(a.releasing() && a.pumpActual() == 100);
    tick(a, 5000);
    CHECK(!a.releasing() && a.coil() == COIL_OFF && a.pumpActual() == 0);
    CHECK(!a.vacuumPossiblyTrapped() && a.pumpCommanded() == 0); }
  { Actuator a; a.commandPump(80, 1000); tick(a, 1200);
    CHECK(a.commandStop(1200));
    CHECK(!a.releasing() && a.pumpActual() == 0 && a.coil() == COIL_OFF); }

  // Dead-man: trapped hold alone is activity; expiry releases.
  // Inside the window nothing happens; idle expiry does nothing.
  { Actuator a = sucking();
    a.commandValve(0, 2000); a.commandPump(0, 2000); tick(a, 2000);
    a.tick(2750, true, DEADMAN_MS, false); CHECK(!a.releasing());
    a.tick(2751, true, DEADMAN_MS, false);
    CHECK(a.releasing() && a.coil() == COIL_BLOW && a.pumpActual() == 100);
    a.tick(4751, true, DEADMAN_MS, false); CHECK(!a.active()); }
  { Actuator a; a.feed(1000); a.tick(99999, true, DEADMAN_MS, false);
    CHECK(!a.releasing() && a.coil() == COIL_OFF); }
  // Bench window is the caller's 30 s.
  { Actuator a = sucking();
    a.commandValve(0, 1000); a.commandPump(0, 1000);  // trapped hold
    a.tick(31000, true, BENCH_DEADMAN_MS, false); CHECK(!a.releasing());
    a.tick(31001, true, BENCH_DEADMAN_MS, false); CHECK(a.releasing()); }

  // Disconnect trapped releases; disconnect untrapped is immediate off.
  { Actuator a = sucking(); a.disconnect(2000);
    CHECK(a.releasing() && a.pumpActual() == 100);
    a.disconnect(2500); CHECK(a.releasing());          // never cancels
    tick(a, 4000); CHECK(!a.active()); }
  { Actuator a; a.commandPump(50, 1000); tick(a, 1100); a.disconnect(1100);
    CHECK(!a.releasing() && a.pumpActual() == 0); }

  // Auto: starts suction, alternates suction/blow, never off; exact
  // clamp pattern (20 s suction / 10 s blow) transitions, no limit trip.
  { Actuator a; a.commandPattern(4000, 2000, 1000); a.commandValve(3, 1000);
    tick(a, 1000); CHECK(a.coil() == COIL_SUCTION);
    tick(a, 2999); CHECK(a.coil() == COIL_SUCTION);
    tick(a, 3000); CHECK(a.coil() == COIL_BLOW);
    tick(a, 4999); CHECK(a.coil() == COIL_BLOW);
    tick(a, 5000); CHECK(a.coil() == COIL_SUCTION && a.mode() == MODE_AUTO); }
  { Actuator a; a.commandPattern(30000, 20000, 0); a.commandValve(3, 0);
    tick(a, 0); CHECK(a.coil() == COIL_SUCTION);
    tick(a, 20000);
    CHECK(a.coil() == COIL_BLOW && !a.releasing() && !a.suctionLockout());
    tick(a, 30000); CHECK(a.coil() == COIL_SUCTION && a.mode() == MODE_AUTO); }
  // A CHANGED pattern write in auto restarts the phase on suction.
  { Actuator a; a.commandValve(3, 1000); tick(a, 3500);
    CHECK(a.coil() == COIL_BLOW);
    a.commandPattern(4100, 2000, 3500); tick(a, 3500);
    CHECK(a.coil() == COIL_SUCTION); }
  // Spec 004: identical AUTO and identical (post-clamp) PATTERN are
  // idempotent - no phase restart - and both still feed the dead-man.
  { Actuator a; a.commandValve(3, 1000); tick(a, 1000); tick(a, 3500);
    CHECK(a.coil() == COIL_BLOW && a.vacuumPossiblyTrapped());
    CHECK(a.commandValve(3, 3500)); tick(a, 3500);
    CHECK(a.coil() == COIL_BLOW && a.mode() == MODE_AUTO);
    a.tick(4250, true, DEADMAN_MS, false);   // fed at 3500: inside window
    CHECK(!a.releasing() && a.coil() == COIL_BLOW);
    a.tick(4251, true, DEADMAN_MS, false);   // then expiry still acts
    CHECK(a.releasing()); }
  { Actuator a; a.commandValve(3, 1000); tick(a, 3500);
    CHECK(a.coil() == COIL_BLOW);
    CHECK(a.commandPattern(4000, 2000, 3500)); tick(a, 3500);
    CHECK(a.coil() == COIL_BLOW);
    a.tick(4250, true, DEADMAN_MS, false);
    CHECK(!a.releasing()); }
  // Clamp-identical is identical: 0/0 clamps to the 400/100 in force.
  { Actuator a; a.commandPattern(400, 100, 1000); a.commandValve(3, 1000);
    tick(a, 1250); CHECK(a.coil() == COIL_BLOW);
    CHECK(a.commandPattern(0, 0, 1250)); tick(a, 1250);
    CHECK(a.coil() == COIL_BLOW && a.pattern().periodMs == 400); }
  // Entering AUTO from another mode still starts on suction, and a
  // long-running cycle rebases instead of inverting at signed age.
  { Actuator a; a.commandValve(3, 1000); tick(a, 3500);
    a.commandValve(0, 3500); a.commandValve(3, 3600); tick(a, 3600);
    CHECK(a.coil() == COIL_SUCTION); }
  { Actuator a; a.commandValve(3, 0);
    tick(a, 2147480000u); CHECK(a.coil() == COIL_SUCTION);
    tick(a, 2147482500u); CHECK(a.coil() == COIL_BLOW);
    tick(a, 2147486500u); CHECK(a.coil() == COIL_BLOW); }  // past 2^31

  // 20 s suction limit: release, then 2 s suction lockout (flag from
  // the trip). Suction gated in lockout, blow still allowed.
  { Actuator a = sucking(1000);
    runFed(a, 1250, 20750); CHECK(!a.releasing());
    a.feed(21000); a.tick(21000, true, DEADMAN_MS, false);
    CHECK(a.releasing() && a.suctionLockout());
    CHECK(a.flags() & FLAG_SUCTION_LOCKOUT);
    tick(a, 23000); CHECK(!a.releasing() && a.suctionLockout());
    a.commandValve(1, 23000); tick(a, 23000); CHECK(a.coil() == COIL_OFF);
    a.commandValve(2, 23100); tick(a, 23100); CHECK(a.coil() == COIL_BLOW);
    a.commandValve(1, 24999); tick(a, 24999); CHECK(a.coil() == COIL_OFF);
    tick(a, 25000); CHECK(!a.suctionLockout() && a.coil() == COIL_SUCTION); }

  // 10 s blow cap: coil off, mode off, no lockout.
  { Actuator a; a.commandValve(2, 1000); tick(a, 1000);
    tick(a, 10999); CHECK(a.coil() == COIL_BLOW);
    tick(a, 11000);
    CHECK(a.coil() == COIL_OFF && a.mode() == MODE_OFF && a.flags() == 0); }

  // 180 s pump run, untrapped: off + 15 s lockout, target held 0.
  { Actuator a; a.commandPump(50, 1000); tick(a, 1000); tick(a, 1100);
    CHECK(a.pumpActual() == 50);                       // run starts 1100
    runFed(a, 1350, 180850); CHECK(a.pumpActual() == 50);
    a.feed(181100); a.tick(181100, true, DEADMAN_MS, false);
    CHECK(a.pumpActual() == 0 && a.pumpLockout() && !a.releasing());
    CHECK(a.flags() & FLAG_PUMP_LOCKOUT);
    a.commandPump(50, 181100); tick(a, 182100); CHECK(a.pumpActual() == 0);
    tick(a, 196100); CHECK(!a.pumpLockout());
    tick(a, 196200); CHECK(a.pumpActual() == 50); }
  // 180 s trapped: release first (exempt from the limit), lockout after.
  { Actuator a; a.commandPump(50, 1000); a.commandValve(1, 1000);
    tick(a, 1000); tick(a, 1100);
    a.commandValve(0, 2000);                           // trapped hold
    runFed(a, 2000, 180850);
    a.feed(181100); a.tick(181100, true, DEADMAN_MS, false);
    CHECK(a.releasing() && a.pumpActual() == 100 && a.pumpLockout());
    tick(a, 183100);
    CHECK(!a.releasing() && a.pumpActual() == 0 && a.pumpLockout());
    tick(a, 198099); CHECK(a.pumpLockout());
    tick(a, 198100); CHECK(!a.pumpLockout()); }

  // Running-open: latch + release if trapped; outputs gated until STOP
  // acknowledges; STOP during the release is ignored, latch survives.
  { Actuator a = sucking(); a.tripRunningOpen(2000);
    CHECK(a.releasing() && a.runningOpenLatched());
    CHECK(!a.commandStop(2100));
    tick(a, 4000); CHECK(a.runningOpenLatched());
    a.commandPump(90, 4000); a.commandValve(1, 4000); tick(a, 5000);
    CHECK(a.pumpActual() == 0 && a.coil() == COIL_OFF);
    CHECK(a.commandStop(5000)); CHECK(!a.runningOpenLatched()); }
  { Actuator a; a.commandPump(90, 1000); tick(a, 1200);
    a.tripRunningOpen(1200);
    CHECK(!a.releasing() && a.pumpActual() == 0 && a.runningOpenLatched()); }

  // OTA activity: active, releasing, and trapped-hold all refuse BEGIN
  // (the sketch passes active() || bench); inhibit holds outputs off
  // and banks no slew time.
  { Actuator a = sucking();
    a.commandValve(0, 2000); a.commandPump(0, 2000); tick(a, 2200);
    CHECK(a.pumpActual() == 0 && a.active());          // trapped hold
    a.commandStop(2200); CHECK(a.active());            // releasing
    tick(a, 4200); CHECK(!a.active());
    a.tick(5000, false, DEADMAN_MS, true);
    a.tick(60000, false, DEADMAN_MS, true);
    CHECK(a.coil() == COIL_OFF && a.pumpActual() == 0);
    a.commandPump(100, 60000); tick(a, 60100);
    CHECK(a.pumpActual() == 50); }                     // no banked jump

  // STATUS pinned layout.
  { Actuator a = sucking(1000); tick(a, 1200);
    uint8_t s[14]; a.encodeStatus(61200, true, 123, s);
    CHECK(s[0] == 60 && s[1] == 1 && s[2] == 1);
    CHECK(s[3] == FLAG_VACUUM_POSSIBLY_TRAPPED);
    CHECK(s[4] == 61 && s[5] == 0 && s[6] == 0 && s[7] == 0);
    CHECK(s[8] == 123 && s[9] == 0 && s[10] == 1);
    CHECK(s[11] == 0 && s[12] == 0 && s[13] == 0);
    a.commandStop(61200); a.encodeStatus(61200, false, 0, s);
    CHECK(s[0] == 100 && s[1] == 0 && s[10] == 2);
    CHECK(s[3] == (FLAG_RELEASE_ACTIVE | FLAG_VACUUM_POSSIBLY_TRAPPED)); }

  // Timestamp inversion regression (2026-12-11) in the new machine:
  // a coil stamped 4 ms ahead of the loop clock must not trip any cap,
  // and no timer uses 0 as a sentinel (start at millis()==0 works).
  { Actuator a; a.commandValve(1, 11027); tick(a, 11027);
    tick(a, 11023); CHECK(a.coil() == COIL_SUCTION && !a.releasing());
    CHECK(elapsedMs(11023, 11027) == -4); }
  { Actuator a; a.commandValve(1, 0); tick(a, 0);
    tick(a, 19999); CHECK(!a.releasing());
    tick(a, 20000); CHECK(a.releasing()); }
  // Millis wrap: suction starting 5 s before wrap trips 20 s later.
  { uint32_t t0 = 0xFFFFEC78UL; Actuator a;
    a.commandValve(1, t0); tick(a, t0);
    tick(a, t0 + 19999); CHECK(!a.releasing());
    tick(a, t0 + 20000); CHECK(a.releasing());
    tick(a, t0 + 22000); CHECK(!a.releasing() && a.suctionLockout()); }

  std::printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
