// Host tests for the pure REBOOT-command policy (milker_reboot.h,
// spec 006) and its composition with the spec 005 bond/window
// policy: the gating matrix, the reset sequencer, the recovery
// script, and the no-mutation property. Logic only: the radio,
// the EEPROM, and the real NVIC reset are the sketch's, and
// every on-air behaviour is TC-REBOOT-09, owned by the flash
// pass. Time is caller-supplied, so the grace boundary and the
// window are exercised exactly.
#include <cstdio>
#include <cstring>

#include "../../firmware/milker_uno_r4/milker_bond.h"
#include "../../firmware/milker_uno_r4/milker_reboot.h"

using namespace milker_bond;
using namespace milker_reboot;

static int checks = 0, failures = 0;
#define CHECK(cond) do { checks++; if (!(cond)) { failures++; \
  std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); } } while (0)

static void addr(uint8_t out[6], uint8_t seed) {
  for (int i = 0; i < 6; i++) out[i] = (uint8_t)(seed + i);
}
static void key(uint8_t out[16], uint8_t seed) {
  for (int i = 0; i < 16; i++) out[i] = (uint8_t)(seed + i);
}
static void completeBond(BondStore &s, uint8_t seed) {
  uint8_t a[6], k[16];
  addr(a, seed);
  key(k, (uint8_t)(seed + 0x40));
  s.upsertIrk(a, k);
  key(k, (uint8_t)(seed + 0x60));
  s.upsertLtk(a, k);
}

int main() {
  // ---- TC-REBOOT-01: gating matrix ----------------------------------
  CHECK(rebootCommandPermitted(0, false));   // enrollment state: open
  CHECK(rebootCommandPermitted(0, true));
  for (uint8_t n = 1; n <= MAX_BONDS; n++) {
    CHECK(!rebootCommandPermitted(n, false));  // bonded table: encrypted only
    CHECK(rebootCommandPermitted(n, true));
  }

  // ---- TC-REBOOT-02: static matrix unchanged ------------------------
  CHECK(!requiresEncryptedLink(CHAR_REBOOT));  // dynamic gate, not ATT
  int gated = 0;
  for (int c = 0; c < CHAR_COUNT; c++) {
    if (requiresEncryptedLink((CharId)c)) gated++;
  }
  CHECK(gated == 4);  // still exactly PUMP/VALVE/PATTERN/UPDATE

  // ---- TC-REBOOT-03: reset sequencer --------------------------------
  {
    RebootSequencer s;
    CHECK(!s.armed());
    CHECK(!s.shouldReset(1000, false));  // never armed -> never resets
    s.arm(1000);
    CHECK(s.armed());
    CHECK(s.shouldReset(1000, false));   // idle at acceptance: next pass
    CHECK(!s.shouldReset(1000, true));   // active: wait
    CHECK(!s.shouldReset(1000 + 2000, true));  // release window (2 s)
    CHECK(!s.shouldReset(1000 + (int)REBOOT_GRACE_MS - 1, true));
    CHECK(s.shouldReset(1000 + (int)REBOOT_GRACE_MS, true));  // grace bound
    CHECK(s.shouldReset(1000 + (int)REBOOT_GRACE_MS + 5000, true));
    CHECK(s.shouldReset(2500, false));   // idle mid-wait fires at once
    s.disarm();
    CHECK(!s.shouldReset(1000 + (int)REBOOT_GRACE_MS + 1, true));
    // Wrap-safe elapsed: arm just before the millis() wrap.
    RebootSequencer w;
    w.arm(0xFFFFFF00u);
    CHECK(!w.shouldReset(0xFFFFFF00u + 100, true));
    CHECK(w.shouldReset(0xFFFFFF00u + (int)REBOOT_GRACE_MS, true));
  }

  // ---- TC-REBOOT-04 + TC-REBOOT-05: recovery script, no mutation ----
  {
    BondStore store;
    uint8_t imgBefore[IMAGE_SIZE], imgAfter[IMAGE_SIZE];
    uint16_t n = 0;
    CHECK(encodeImage(store, imgBefore, sizeof(imgBefore), &n));
    CHECK(n == IMAGE_SIZE);

    // Empty table: an unencrypted reboot write is permitted, the
    // sequencer runs the reset, and the bond image is untouched
    // by every reboot step.
    CHECK(rebootCommandPermitted(store.count(), false));
    RebootSequencer seq;
    seq.arm(5000);
    CHECK(seq.shouldReset(5000, false));
    CHECK(encodeImage(store, imgAfter, sizeof(imgAfter), &n));
    CHECK(memcmp(imgBefore, imgAfter, IMAGE_SIZE) == 0);

    // The boot after that reset is a first-run boot: the window
    // opens (spec 005 boot rule), and a bond completes inside it.
    PairingWindow win;
    CHECK(PairingWindow::bootWindowApplies(store.count() == 0));
    win.openNow(6000);
    CHECK(win.admitPairing(6000));
    completeBond(store, 0x10);
    win.onBondCompleted();
    CHECK(store.count() == 1);
    CHECK(!win.admitPairing(6000));

    // The bond step is the ONLY step that changed the image.
    CHECK(encodeImage(store, imgAfter, sizeof(imgAfter), &n));
    CHECK(memcmp(imgBefore, imgAfter, IMAGE_SIZE) != 0);

    // With a bond in place the gate flips: unencrypted refused,
    // encrypted permitted, and a refused write arms nothing.
    CHECK(!rebootCommandPermitted(store.count(), false));
    CHECK(rebootCommandPermitted(store.count(), true));

    // A bonded boot opens no window (reconnect is never gated).
    CHECK(!PairingWindow::bootWindowApplies(store.count() == 0));
  }

  std::printf("milker_reboot: %d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
