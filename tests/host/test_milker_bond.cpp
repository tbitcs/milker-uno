// Host tests for the pure BLE-authentication policy (milker_bond.h,
// spec 005): bond store, persistence image, pairing window, and the
// encryption-enforcement matrix. Logic only: the ArduinoBLE stack's
// SMP and ATT enforcement are library code (read at 2.1.1, cited in
// the spec), and every on-air behaviour is TC-AUTH-08, owned by the
// flash decision. Time is caller-supplied, so window boundaries are
// exercised exactly.
#include <cstdio>
#include <cstring>

#include "../../firmware/milker_uno_r4/milker_bond.h"

using namespace milker_bond;

static int checks = 0, failures = 0;
#define CHECK(cond) do { checks++; if (!(cond)) { failures++; \
  std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); } } while (0)

static void addr(uint8_t out[6], uint8_t seed) {
  for (int i = 0; i < 6; i++) out[i] = (uint8_t)(seed + i);
}
static void key(uint8_t out[16], uint8_t seed) {
  for (int i = 0; i < 16; i++) out[i] = (uint8_t)(seed + i);
}
// One completed pairing as the stack reports it: identity (IRK)
// first, then the LTK for the same address.
static void completeBond(BondStore &s, uint8_t seed) {
  uint8_t a[6], k[16];
  addr(a, seed);
  key(k, (uint8_t)(seed + 0x40));
  s.upsertIrk(a, k);
  key(k, (uint8_t)(seed + 0x60));
  s.upsertLtk(a, k);
}

int main() {
  uint8_t a1[6], a2[6], a3[6], a4[6], a5[6], out[16], k[16];
  addr(a1, 0x10); addr(a2, 0x20); addr(a3, 0x30); addr(a4, 0x40);
  addr(a5, 0x50);

  // ---- TC-AUTH-04: enforcement matrix --------------------------------
  CHECK(requiresEncryptedLink(CHAR_PUMP));
  CHECK(requiresEncryptedLink(CHAR_VALVE));
  CHECK(requiresEncryptedLink(CHAR_PATTERN));
  CHECK(requiresEncryptedLink(CHAR_UPDATE));
  CHECK(!requiresEncryptedLink(CHAR_STOP));   // R-5: STOP never gated
  CHECK(!requiresEncryptedLink(CHAR_CAPS));
  CHECK(!requiresEncryptedLink(CHAR_INFO));
  CHECK(!requiresEncryptedLink(CHAR_STATUS));
  CHECK(!requiresEncryptedLink(CHAR_UPDATE_STATUS));
  int gated = 0;
  for (int c = 0; c < CHAR_COUNT; c++) {
    if (requiresEncryptedLink((CharId)c)) gated++;
  }
  CHECK(gated == 4);

  // ---- TC-AUTH-01: bond store ----------------------------------------
  {
    BondStore s;
    CHECK(s.count() == 0);
    CHECK(!s.ltkFor(a1, out));                 // unknown peer: no key
    completeBond(s, 0x10);
    CHECK(s.count() == 1);
    key(k, 0x70);
    CHECK(s.ltkFor(a1, out) && memcmp(out, k, 16) == 0);
    // IRK-only record (pairing interrupted before the LTK) is stored
    // for identity purposes but is never a usable bond.
    BondStore s2;
    key(k, 0x55);
    s2.upsertIrk(a2, k);
    CHECK(s2.count() == 1);
    CHECK(!s2.ltkFor(a2, out));
    // Refresh in place: same address, new LTK, still one record.
    key(k, 0x71);
    s.upsertLtk(a1, k);
    CHECK(s.count() == 1);
    CHECK(s.ltkFor(a1, out) && memcmp(out, k, 16) == 0);
    // Remove and clear.
    CHECK(s.remove(a1));
    CHECK(s.count() == 0);
    CHECK(!s.remove(a1));
    completeBond(s, 0x10);
    s.clear();
    CHECK(s.count() == 0);
  }
  {
    // Capacity: the 5th completed bond evicts the oldest (a1).
    BondStore s;
    completeBond(s, 0x10);
    completeBond(s, 0x20);
    completeBond(s, 0x30);
    completeBond(s, 0x40);
    CHECK(s.count() == MAX_BONDS);
    completeBond(s, 0x50);
    CHECK(s.count() == MAX_BONDS);
    CHECK(!s.ltkFor(a1, out));
    CHECK(s.ltkFor(a2, out));
    CHECK(s.ltkFor(a5, out));
    // Refreshing an existing bond in a full table evicts nobody.
    key(k, 0x7E);
    s.upsertLtk(a5, k);
    CHECK(s.count() == MAX_BONDS);
    CHECK(s.ltkFor(a2, out));
  }

  // ---- TC-AUTH-02: persistence image ---------------------------------
  {
    BondStore s, back;
    completeBond(s, 0x10);
    completeBond(s, 0x20);
    uint8_t img[IMAGE_SIZE];
    uint16_t n = 0;
    CHECK(encodeImage(s, img, sizeof(img), &n) && n == IMAGE_SIZE);
    CHECK(decodeImage(back, img, n));
    CHECK(back.count() == 2);
    key(k, 0x70);
    CHECK(back.ltkFor(a1, out) && memcmp(out, k, 16) == 0);
    // Sequence survives the round trip: a post-reload insertion is
    // newer than every restored record (eviction order preserved).
    completeBond(back, 0x30);
    completeBond(back, 0x40);
    completeBond(back, 0x50);
    CHECK(!back.ltkFor(a1, out));
    CHECK(back.ltkFor(a5, out));

    uint8_t bad[IMAGE_SIZE];
    // Bad magic.
    memcpy(bad, img, n); bad[0] ^= 0xFF;
    BondStore t1;
    CHECK(!decodeImage(t1, bad, n) && t1.count() == 0);
    // Bad version.
    memcpy(bad, img, n); bad[4] = 9;
    BondStore t2;
    CHECK(!decodeImage(t2, bad, n) && t2.count() == 0);
    // Corrupted payload byte -> CRC mismatch, fail closed.
    memcpy(bad, img, n); bad[20] ^= 0x01;
    BondStore t3;
    CHECK(!decodeImage(t3, bad, n) && t3.count() == 0);
    // Truncated image.
    BondStore t4;
    CHECK(!decodeImage(t4, img, (uint16_t)(n - 1)) && t4.count() == 0);
    // Absurd count with a *valid* CRC is still refused.
    memcpy(bad, img, n); bad[5] = 0xFF;
    uint16_t crc = crc16Ccitt(bad, IMAGE_SIZE - 2);
    bad[IMAGE_SIZE - 2] = (uint8_t)(crc & 0xFF);
    bad[IMAGE_SIZE - 1] = (uint8_t)(crc >> 8);
    BondStore t5;
    CHECK(!decodeImage(t5, bad, n) && t5.count() == 0);
    // Undersized output buffer refuses to encode.
    CHECK(!encodeImage(s, img, (uint16_t)(IMAGE_SIZE - 1), &n));
  }

  // ---- TC-AUTH-03: pairing window, simulated peer script -------------
  {
    PairingWindow w;
    const uint32_t t0 = 100000;
    // Closed at construction: a peer's pairing attempt is refused.
    CHECK(!w.admitPairing(t0));
    // Boot window applies only to an empty table.
    CHECK(PairingWindow::bootWindowApplies(true));
    CHECK(!PairingWindow::bootWindowApplies(false));
    // Bench-open admits until the first completed bond closes it.
    w.openNow(t0);
    CHECK(w.admitPairing(t0 + 1000));
    BondStore s;
    if (w.admitPairing(t0 + 2000)) {           // peer pairs
      completeBond(s, 0x10);
      w.onBondCompleted();
    }
    CHECK(s.count() == 1);
    CHECK(!w.admitPairing(t0 + 3000));         // window closed by bond
    // Timeout: open at t, closed at t + PAIRING_WINDOW_MS exactly.
    PairingWindow w2;
    w2.openNow(t0);
    CHECK(w2.isOpen(t0 + PAIRING_WINDOW_MS - 1));
    CHECK(!w2.isOpen(t0 + PAIRING_WINDOW_MS));
    CHECK(!w2.admitPairing(t0 + PAIRING_WINDOW_MS));
    // Millis wrap: a window opened just before the wrap still ends
    // PAIRING_WINDOW_MS later, not ~49 days later or instantly.
    PairingWindow w3;
    const uint32_t tw = 0xFFFFFF00u;
    w3.openNow(tw);
    CHECK(w3.isOpen(tw + 1000));               // wrapped clock value
    CHECK(!w3.isOpen(tw + PAIRING_WINDOW_MS));
    // Explicit close.
    PairingWindow w4;
    w4.openNow(t0);
    w4.close();
    CHECK(!w4.admitPairing(t0));
  }

  std::printf("bond: %d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
