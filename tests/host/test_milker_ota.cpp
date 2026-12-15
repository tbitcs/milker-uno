// Host tests for the pure MILKER-UNO identity/update protocol
// (firmware/milker_uno_r4/milker_ota.h). No Arduino, no hardware: storage,
// signature verification, and apply are fakes behind the Hooks seam, which
// is exactly why passing here proves protocol logic only - never the bridge,
// the bootloader, or a physical board (spec 002 hardware proofs).
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include "../../firmware/milker_uno_r4/milker_ota.h"

using namespace milker_ota;

static int checks = 0, failures = 0;
#define CHECK(cond) do { checks++; if (!(cond)) { failures++; \
  std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); } } while (0)

static std::string hex(const uint8_t *p, size_t n) {
  std::string s; char b[3];
  for (size_t i = 0; i < n; i++) { std::snprintf(b, 3, "%02x", p[i]); s += b; }
  return s;
}

struct Fake {
  std::vector<uint8_t> stored;
  int verifyCalls = 0, applyCalls = 0;
  bool storeOk = true, applyOk = true; uint32_t applySize=0; uint8_t applySha[32]={0};
  uint8_t lastDigest[32] = {0};
};
static bool fakeVerify(void *ctx, const uint8_t d[32], const uint8_t sig[64]) {
  Fake *f = (Fake *)ctx; f->verifyCalls++; memcpy(f->lastDigest, d, 32);
  return sig[0] == 0x5A;  // test marker only; no key material anywhere
}
static bool fakeStore(void *ctx, uint32_t off, const uint8_t *d, uint8_t n) {
  Fake *f = (Fake *)ctx;
  if (!f->storeOk) return false;
  if (off == 0) f->stored.clear();
  if (off != f->stored.size()) return false;
  f->stored.insert(f->stored.end(), d, d + n);
  return true;
}
static bool fakeApply(void *ctx, uint32_t n, const uint8_t sha[32]) { Fake *f=(Fake*)ctx; f->applyCalls++; f->applySize=n; memcpy(f->applySha,sha,32); return f->applyOk; }
static Hooks hooks(Fake *f) { return Hooks{f, fakeVerify, fakeStore, fakeApply}; }

static std::vector<uint8_t> image(size_t n) {
  std::vector<uint8_t> v(n);
  for (size_t i = 0; i < n; i++) v[i] = (uint8_t)(i * 37 + 11);  // includes 0x00/0xFF/CR/LF
  return v;
}

// 144-byte package; parameters let each test break exactly one thing.
static std::vector<uint8_t> package(const std::vector<uint8_t> &img,
    uint32_t build = 2, uint32_t target = TARGET_ID, uint32_t proto = 1,
    uint32_t sizeOverride = 0, uint8_t sigMark = 0x5A) {
  std::vector<uint8_t> p(144, 0);
  memcpy(p.data(), "MFM1", 4);
  p[4] = 1; putU16(p.data() + 6, 80); putU32(p.data() + 8, target);
  p[12] = 1; p[13] = 1; p[14] = 0;
  putU32(p.data() + 16, build);
  putU32(p.data() + 20, sizeOverride ? sizeOverride : (uint32_t)img.size());
  putU32(p.data() + 24, proto);
  uint8_t d[32]; sha256(img.data(), img.size(), d);
  memcpy(p.data() + 28, d, 32);
  memcpy(p.data() + 68, "a1b2c3d4", 8);
  p[80] = sigMark;
  return p;
}

static void send(Engine &e, std::vector<uint8_t> d, uint32_t now = 1000, bool act = false) {
  e.handle(d.data(), d.size(), now, act);
}
static void beginPkg(Engine &e, const std::vector<uint8_t> &p, uint32_t now = 1000, bool act = false) {
  std::vector<uint8_t> d(7); d[0] = CMD_BEGIN_MANIFEST;
  putU16(d.data() + 1, 144); putU32(d.data() + 3, crc32(p.data(), p.size()));
  send(e, d, now, act);
}
static void sendManifest(Engine &e, const std::vector<uint8_t> &p, uint32_t now = 1000) {
  for (size_t off = 0; off < p.size();) {
    size_t n = std::min<size_t>(64, p.size() - off);
    std::vector<uint8_t> d(3 + n); d[0] = CMD_MANIFEST_DATA;
    putU16(d.data() + 1, (uint16_t)off);
    memcpy(d.data() + 3, p.data() + off, n);
    send(e, d, now); off += n;
  }
}
static void sendImage(Engine &e, const std::vector<uint8_t> &img, uint32_t now = 1000) {
  for (size_t off = 0; off < img.size();) {
    size_t n = std::min<size_t>(64, img.size() - off);
    std::vector<uint8_t> d(5 + n); d[0] = CMD_IMAGE_DATA;
    putU32(d.data() + 1, (uint32_t)off);
    memcpy(d.data() + 5, img.data() + off, n);
    send(e, d, now); off += n;
  }
}
static Engine ready(Fake &f, const std::vector<uint8_t> &img) {
  Engine e(1, true, hooks(&f));
  auto p = package(img);
  beginPkg(e, p); sendManifest(e, p); send(e, {CMD_COMMIT_MANIFEST});
  sendImage(e, img); send(e, {CMD_FINISH});
  return e;
}

int main() {
  // Published vectors: FIPS 180-4 SHA-256, CRC-32 check value.
  uint8_t d[32];
  sha256((const uint8_t *)"", 0, d);
  CHECK(hex(d, 32) == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
  sha256((const uint8_t *)"abc", 3, d);
  CHECK(hex(d, 32) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
  CHECK(crc32((const uint8_t *)"123456789", 9) == 0xCBF43926UL);
  CHECK(crc32((const uint8_t *)"", 0) == 0);
  // Streaming equals one-shot at every awkward split, incl. block edges.
  auto big = image(1000);
  uint8_t want[32]; sha256(big.data(), big.size(), want);
  for (size_t split : {1, 55, 56, 63, 64, 65, 119, 120, 128, 999}) {
    Sha256 s; s.update(big.data(), split);
    s.update(big.data() + split, big.size() - split);
    s.digest(d); CHECK(memcmp(d, want, 32) == 0);
  }
  CHECK(TARGET_ID == 591466498UL);

  // INFO exact layout, unconfigured and configured.
  Identity id{1, 1, 0, 1, {0}, false};
  uint8_t info[32]; encodeInfo(id, info);
  CHECK(info[0] == 1 && info[1] == 0x0B);  // staged+sig+usb, not configured
  CHECK(info[2] == 1 && info[3] == 1 && info[4] == 0 && info[5] == 0);
  CHECK(getU32(info + 6) == 1 && getU32(info + 10) == TARGET_ID);
  CHECK(getU16(info + 22) == 2 && getU16(info + 24) == 64 && getU16(info + 26) == 1);
  // INFO actuator protocol is 2 (spec 003); the manifest protocol field
  // stays 1 by the pinned contract (package() below still sends 1, and a
  // manifest claiming 2 is refused in the manifest-refusal tests).
  for (int i = 14; i < 22; i++) CHECK(info[i] == 0);
  for (int i = 28; i < 32; i++) CHECK(info[i] == 0);
  parseBuildId("a1B2c3D4", id.buildId); id.configured = true;
  encodeInfo(id, info);
  CHECK(info[1] == 0x0F && memcmp(info + 14, "a1B2c3D4", 8) == 0);
  parseBuildId("nope", id.buildId); CHECK(id.buildId[0] == 0);
  parseBuildId("zzzzzzzz", id.buildId); CHECK(id.buildId[0] == 0);

  uint8_t key[64];
  CHECK(!parsePublicKeyHex("", key));
  CHECK(!parsePublicKeyHex(std::string(128, '0').c_str(), key));
  CHECK(!parsePublicKeyHex(std::string(127, 'a').c_str(), key));
  CHECK(!parsePublicKeyHex(std::string(128, 'g').c_str(), key));
  CHECK(parsePublicKeyHex(std::string(128, 'a').c_str(), key) && key[0] == 0xAA);

  auto img = image(200);
  auto pkg = package(img);

  // Unconfigured refuses BEGIN before any transfer; activity refuses too.
  { Fake f; Engine e(1, false, hooks(&f)); beginPkg(e, pkg);
    CHECK(e.state() == STATE_FAILED && e.error() == ERR_UNCONFIGURED && !e.inhibited());
    uint8_t st[24]; e.encodeStatus(st);
    CHECK(st[0] == 1 && st[1] == 6 && st[2] == 4 && st[3] == 0);
    send(e, {CMD_CLEAR}); CHECK(e.state() == STATE_IDLE && e.error() == ERR_NONE); }
  { Fake f; Engine e(1, true, hooks(&f)); beginPkg(e, pkg, 1000, true);
    CHECK(e.state() == STATE_FAILED && e.error() == ERR_ACTIVE_OUTPUT && !e.inhibited()); }

  // Malformed BEGIN / unknown / oversized writes.
  { Fake f; Engine e(1, true, hooks(&f));
    send(e, {CMD_BEGIN_MANIFEST, 1, 2}); CHECK(e.error() == ERR_MALFORMED);
    send(e, {0x7F}); CHECK(e.error() == ERR_MALFORMED && e.state() == STATE_IDLE);
    std::vector<uint8_t> huge(73, 0); huge[0] = CMD_IMAGE_DATA;
    send(e, huge); CHECK(e.error() == ERR_MALFORMED);
    send(e, {CMD_IMAGE_DATA, 0,0,0,0, 1}); CHECK(e.error() == ERR_BAD_STATE); }

  // Happy path to READY, status fields, inhibit, apply one-way.
  { Fake f; Engine e = ready(f, img);
    CHECK(e.state() == STATE_READY && e.error() == ERR_NONE && e.inhibited());
    CHECK(f.stored == img && f.verifyCalls == 1);
    uint8_t md[32]; sha256(pkg.data(), 80, md);
    CHECK(memcmp(f.lastDigest, md, 32) == 0);  // signature is over manifest only
    uint8_t st[24]; e.encodeStatus(st);
    CHECK(st[1] == 4 && st[3] == 0x07);
    CHECK(getU32(st + 4) == 200 && getU32(st + 8) == 200);
    CHECK(getU32(st + 12) == 2 && getU32(st + 16) == 144 && getU32(st + 20) == 0);
    std::vector<uint8_t> wrong(5); wrong[0] = CMD_APPLY; putU32(wrong.data()+1, 3);
    send(e, wrong); CHECK(e.state() == STATE_READY && e.error() == ERR_MALFORMED && f.applyCalls == 0);
    std::vector<uint8_t> ok(5); ok[0] = CMD_APPLY; putU32(ok.data()+1, 2);
    send(e, ok); CHECK(e.state() == STATE_APPLYING && f.applyCalls == 1 && e.inhibited());
    { uint8_t d[32]; sha256(img.data(), img.size(), d); CHECK(f.applySize == img.size() && memcmp(f.applySha, d, 32)==0); }
    send(e, {CMD_ABORT}); CHECK(e.state() == STATE_APPLYING);
    e.onDisconnect(); CHECK(e.state() == STATE_APPLYING);
    e.tick(1000 + 10000000); CHECK(e.state() == STATE_APPLYING); }
  // Apply hook failure still stays APPLYING (timeout != not flashing).
  { Fake f; f.applyOk = false; Engine e = ready(f, img);
    std::vector<uint8_t> ok(5); ok[0] = CMD_APPLY; putU32(ok.data()+1, 2);
    send(e, ok); CHECK(e.state() == STATE_APPLYING && e.error() == ERR_INTERNAL); }

  // Manifest refusals, each exactly one defect.
  auto refuse = [&](std::vector<uint8_t> p, Error want) {
    Fake f; Engine e(1, true, hooks(&f));
    beginPkg(e, p); sendManifest(e, p); send(e, {CMD_COMMIT_MANIFEST});
    CHECK(e.state() == STATE_FAILED && e.error() == want && !e.inhibited());
    CHECK(f.stored.empty() && f.applyCalls == 0);
  };
  refuse(package(img, 1), ERR_DOWNGRADE_OR_SAME);          // same build
  refuse(package(img, 0), ERR_DOWNGRADE_OR_SAME);          // downgrade
  refuse(package(img, 2, 0xDEADBEEF), ERR_BAD_TARGET);
  refuse(package(img, 2, TARGET_ID, 2), ERR_MALFORMED);   // protocol
  refuse(package(img, 2, TARGET_ID, 1, 122881), ERR_TOO_LARGE);
  refuse(package(img, 2, TARGET_ID, 1, 0, 0x00), ERR_BAD_SIGNATURE);
  { auto p = package(img); putU32(p.data()+20, 0); refuse(p, ERR_SIZE); }
  { auto p = package(img); p[5] = 1; refuse(p, ERR_MALFORMED); }        // flags
  { auto p = package(img); p[0] = 'X'; refuse(p, ERR_MALFORMED); }      // magic
  { auto p = package(img); putU32(p.data()+76, 1); refuse(p, ERR_MALFORMED); }
  { auto p = package(img); putU32(p.data()+60, 0x00050002); refuse(p, ERR_MALFORMED); }
  // Max size itself is accepted at manifest stage.
  { Fake f; Engine e(1, true, hooks(&f)); auto p = package(img, 2, TARGET_ID, 1, 122880);
    beginPkg(e, p); sendManifest(e, p); send(e, {CMD_COMMIT_MANIFEST});
    CHECK(e.state() == STATE_RECEIVING_IMAGE); }
  // CRC mismatch (package altered after BEGIN announced its CRC).
  { Fake f; Engine e(1, true, hooks(&f)); beginPkg(e, pkg);
    auto p = pkg; p[68] ^= 1; sendManifest(e, p); send(e, {CMD_COMMIT_MANIFEST});
    CHECK(e.state() == STATE_FAILED && e.error() == ERR_HASH); }

  // Sequential offsets only; recoverable errors keep the session.
  { Fake f; Engine e(1, true, hooks(&f)); beginPkg(e, pkg);
    std::vector<uint8_t> d2(4); d2[0] = CMD_MANIFEST_DATA; putU16(d2.data()+1, 64); d2[3] = 1;
    send(e, d2); CHECK(e.state() == STATE_RECEIVING_MANIFEST && e.error() == ERR_BAD_OFFSET);
    send(e, {CMD_COMMIT_MANIFEST}); CHECK(e.error() == ERR_SIZE && e.inhibited());
    sendManifest(e, pkg); CHECK(e.error() == ERR_NONE);
    send(e, {CMD_COMMIT_MANIFEST}); CHECK(e.state() == STATE_RECEIVING_IMAGE);
    std::vector<uint8_t> i2(6); i2[0] = CMD_IMAGE_DATA; putU32(i2.data()+1, 64); i2[5] = 1;
    send(e, i2); CHECK(e.error() == ERR_BAD_OFFSET && f.stored.empty());
    send(e, {CMD_FINISH}); CHECK(e.error() == ERR_SIZE && e.state() == STATE_RECEIVING_IMAGE);
    sendImage(e, img);
    std::vector<uint8_t> extra(6); extra[0] = CMD_IMAGE_DATA; putU32(extra.data()+1, 200); extra[5] = 1;
    send(e, extra); CHECK(e.error() == ERR_SIZE);  // past signed size
    send(e, {CMD_FINISH}); CHECK(e.state() == STATE_READY); }

  // Hash mismatch and storage failure are terminal, inhibit clears.
  { Fake f; Engine e(1, true, hooks(&f));
    beginPkg(e, pkg); sendManifest(e, pkg); send(e, {CMD_COMMIT_MANIFEST});
    auto bad = img; bad[10] ^= 0xFF; sendImage(e, bad); send(e, {CMD_FINISH});
    CHECK(e.state() == STATE_FAILED && e.error() == ERR_HASH && !e.inhibited()); }
  { Fake f; f.storeOk = false; Engine e(1, true, hooks(&f));
    beginPkg(e, pkg); sendManifest(e, pkg); send(e, {CMD_COMMIT_MANIFEST});
    sendImage(e, img);
    CHECK(e.state() == STATE_FAILED && e.error() == ERR_STORAGE); }

  // Abort, clear rules, timeouts, disconnect, overflow.
  { Fake f; Engine e(1, true, hooks(&f)); beginPkg(e, pkg);
    send(e, {CMD_CLEAR}); CHECK(e.error() == ERR_BAD_STATE && e.inhibited());
    send(e, {CMD_ABORT}); CHECK(e.state() == STATE_IDLE && !e.inhibited()); }
  { Fake f; Engine e(1, true, hooks(&f)); beginPkg(e, pkg, 1000);
    e.tick(1000 + MANIFEST_TIMEOUT_MS); CHECK(e.inhibited());
    e.tick(1000 + MANIFEST_TIMEOUT_MS + 1);
    CHECK(e.state() == STATE_FAILED && e.error() == ERR_TIMEOUT && !e.inhibited()); }
  { Fake f; Engine e = ready(f, img); e.tick(1000 + IMAGE_TIMEOUT_MS + 1);
    CHECK(e.state() == STATE_FAILED && e.error() == ERR_TIMEOUT);
    uint8_t st[24]; e.encodeStatus(st); CHECK((st[3] & STATUS_FLAG_VERIFIED) == 0); }
  { Fake f; Engine e(1, true, hooks(&f)); beginPkg(e, pkg); e.onDisconnect();
    CHECK(e.state() == STATE_FAILED && e.error() == ERR_DISCONNECTED); }
  { Fake f; Engine e(1, true, hooks(&f)); beginPkg(e, pkg); e.onQueueOverflow();
    CHECK(e.state() == STATE_FAILED && e.error() == ERR_INTERNAL); }
  // BEGIN again from FAILED works (no CLEAR ceremony required).
  { Fake f; Engine e(1, true, hooks(&f)); beginPkg(e, pkg); e.onDisconnect();
    beginPkg(e, pkg, 5000); CHECK(e.state() == STATE_RECEIVING_MANIFEST); }
  // Millis wraparound: inactivity math is signed-difference.
  { Fake f; Engine e(1, true, hooks(&f)); beginPkg(e, pkg, 0xFFFFF000UL);
    e.tick((uint32_t)(0xFFFFF000UL + 60000UL)); CHECK(e.inhibited()); }

  std::printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
