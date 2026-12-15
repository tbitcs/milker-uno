// milker_ota.h - pure (no Arduino, no I/O) firmware identity and signed
// BLE-staged update protocol for MILKER-UNO. Spec:
// specs/002-firmware-identity-ota-update/spec.md
//
// Everything in this header is host-testable (tests/host/test_milker_ota.cpp):
// SHA-256, CRC-32, INFO/UPDATE_STATUS encoding, manifest validation, and the
// update state machine. The only effects are through the Hooks function
// pointers the sketch supplies (signature verify, bridge SPIFFS storage,
// bridge apply), so the state machine itself never touches hardware.
//
// Shared BLE contract with EdgeLab (do not change unilaterally):
//   INFO 7208 read 32B, UPDATE 7209 write <=72B, UPDATE_STATUS 720A read 24B.
//   All integers little-endian. Manifest package 144B = 80B manifest +
//   64B raw ECDSA P-256 signature (r||s) over SHA-256(manifest).
//
// SHA-256 below is an original compact implementation written from
// FIPS 180-4 (the round constants and initial values are the standard's
// published constants); no third-party code is copied. CRC-32 is the
// IEEE 802.3 polynomial (reflected, init/xorout 0xFFFFFFFF), identical to
// zlib crc32. Both are pinned by published test vectors in the host tests.

#ifndef MILKER_OTA_H
#define MILKER_OTA_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace milker_ota {

// ---- Identity / protocol constants -----------------------------------------
static const uint32_t TARGET_ID = 0x23411002UL;  // 591466498 decimal
// INFO reports actuator protocol 2 (spec 003). The signed manifest's
// protocol field and the release catalog stay 1: the pinned v2 contract
// changes the INFO actuator field and BEGIN refusal conditions only, so
// manifest validation deliberately keeps its own constant.
static const uint16_t ACTUATOR_PROTOCOL_VERSION = 2;
static const uint32_t MANIFEST_PROTOCOL_VERSION = 1;
static const uint16_t UPDATE_PROTOCOL_VERSION = 1;
static const uint16_t MAX_CHUNK_PAYLOAD = 64;
static const size_t   MAX_UPDATE_WRITE = 72;
// Application region is 245760 (0x4000..0x40000, proven 2026-12-15), but
// self-programmed apply stages the new image in the upper half of it
// (0x22000) before a RAM copy-down, so both the running and the incoming
// image must fit one half: 122880. USB can still flash larger, OTA cannot.
static const uint32_t MAX_IMAGE_SIZE = 122880UL;
static const size_t   MANIFEST_LEN = 80;
static const size_t   SIGNATURE_LEN = 64;
static const size_t   MANIFEST_PACKAGE_LEN = 144;  // 80 + 64
static const uint32_t MANIFEST_TIMEOUT_MS = 120000UL;   // 120 s inactivity
static const uint32_t IMAGE_TIMEOUT_MS = 600000UL;      // 600 s inactivity

// INFO capability bits
static const uint8_t INFO_CAP_STAGED_UPDATE = 0x01;
static const uint8_t INFO_CAP_SIGNATURE_REQUIRED = 0x02;
static const uint8_t INFO_CAP_CONFIGURED = 0x04;  // key present + apply enabled
static const uint8_t INFO_CAP_USB_RECOVERY = 0x08;

// UPDATE_STATUS flags
static const uint8_t STATUS_FLAG_INHIBITED = 0x01;
static const uint8_t STATUS_FLAG_CONFIGURED = 0x02;
static const uint8_t STATUS_FLAG_VERIFIED = 0x04;

enum State : uint8_t {
  STATE_IDLE = 0,
  STATE_RECEIVING_MANIFEST = 1,
  STATE_RECEIVING_IMAGE = 2,
  STATE_VERIFYING = 3,
  STATE_READY = 4,
  STATE_APPLYING = 5,
  STATE_FAILED = 6,
  // 7 = succeeded-last-boot is reserved by the contract and deliberately
  // never emitted: no persisted update result exists in v1, and inventing
  // one would be a false claim. EdgeLab proves success by re-reading INFO.
};

enum Error : uint8_t {
  ERR_NONE = 0,
  ERR_MALFORMED = 1,
  ERR_TOO_LARGE = 2,
  ERR_ACTIVE_OUTPUT = 3,
  ERR_UNCONFIGURED = 4,
  ERR_BAD_SIGNATURE = 5,
  ERR_DOWNGRADE_OR_SAME = 6,
  ERR_BAD_TARGET = 7,
  ERR_BAD_OFFSET = 8,
  ERR_STORAGE = 9,
  ERR_HASH = 10,
  ERR_SIZE = 11,
  ERR_TIMEOUT = 12,
  ERR_DISCONNECTED = 13,
  ERR_INTERNAL = 14,
  ERR_BAD_STATE = 15,
};

enum Command : uint8_t {
  CMD_BEGIN_MANIFEST = 0x01,
  CMD_MANIFEST_DATA = 0x02,
  CMD_COMMIT_MANIFEST = 0x03,
  CMD_IMAGE_DATA = 0x04,
  CMD_FINISH = 0x05,
  CMD_APPLY = 0x06,
  CMD_ABORT = 0x07,
  CMD_CLEAR = 0x08,
};

// ---- Little-endian helpers --------------------------------------------------
inline uint16_t getU16(const uint8_t *p) {
  return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}
inline uint32_t getU32(const uint8_t *p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
         ((uint32_t)p[3] << 24);
}
inline void putU16(uint8_t *p, uint16_t v) {
  p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8);
}
inline void putU32(uint8_t *p, uint32_t v) {
  p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8);
  p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

// ---- CRC-32 (IEEE, zlib-compatible) -----------------------------------------
inline uint32_t crc32(const uint8_t *data, size_t len) {
  uint32_t crc = 0xFFFFFFFFUL;
  for (size_t i = 0; i < len; i++) {
    crc ^= data[i];
    for (int b = 0; b < 8; b++) {
      uint32_t mask = (uint32_t)(-(int32_t)(crc & 1UL));
      crc = (crc >> 1) ^ (0xEDB88320UL & mask);
    }
  }
  return crc ^ 0xFFFFFFFFUL;
}

// ---- SHA-256 (FIPS 180-4), streaming ---------------------------------------
class Sha256 {
 public:
  Sha256() { reset(); }
  void reset() {
    static const uint32_t kInit[8] = {0x6a09e667UL, 0xbb67ae85UL,
      0x3c6ef372UL, 0xa54ff53aUL, 0x510e527fUL, 0x9b05688cUL,
      0x1f83d9abUL, 0x5be0cd19UL};
    memcpy(h_, kInit, sizeof(h_));
    len_ = 0; used_ = 0;
  }
  void update(const uint8_t *data, size_t len) {
    len_ += len;
    while (len > 0) {
      size_t take = 64 - used_;
      if (take > len) take = len;
      memcpy(block_ + used_, data, take);
      used_ += take; data += take; len -= take;
      if (used_ == 64) { compress(block_); used_ = 0; }
    }
  }
  // Finalizes a copy, so the streaming state stays usable.
  void digest(uint8_t out[32]) const {
    Sha256 copy = *this;
    uint64_t bits = (uint64_t)copy.len_ * 8ULL;
    uint8_t pad = 0x80;
    copy.updateRaw(&pad, 1);
    uint8_t zero = 0;
    while (copy.used_ != 56) copy.updateRaw(&zero, 1);
    uint8_t lenbuf[8];
    for (int i = 0; i < 8; i++) lenbuf[i] = (uint8_t)(bits >> (56 - 8 * i));
    copy.updateRaw(lenbuf, 8);
    for (int i = 0; i < 8; i++) {
      out[4 * i]     = (uint8_t)(copy.h_[i] >> 24);
      out[4 * i + 1] = (uint8_t)(copy.h_[i] >> 16);
      out[4 * i + 2] = (uint8_t)(copy.h_[i] >> 8);
      out[4 * i + 3] = (uint8_t)copy.h_[i];
    }
  }

 private:
  void updateRaw(const uint8_t *data, size_t len) {  // like update, no len_
    while (len > 0) {
      size_t take = 64 - used_;
      if (take > len) take = len;
      memcpy(block_ + used_, data, take);
      used_ += take; data += take; len -= take;
      if (used_ == 64) { compress(block_); used_ = 0; }
    }
  }
  static uint32_t rotr(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }
  void compress(const uint8_t *p) {
    static const uint32_t k[64] = {
      0x428a2f98UL,0x71374491UL,0xb5c0fbcfUL,0xe9b5dba5UL,0x3956c25bUL,
      0x59f111f1UL,0x923f82a4UL,0xab1c5ed5UL,0xd807aa98UL,0x12835b01UL,
      0x243185beUL,0x550c7dc3UL,0x72be5d74UL,0x80deb1feUL,0x9bdc06a7UL,
      0xc19bf174UL,0xe49b69c1UL,0xefbe4786UL,0x0fc19dc6UL,0x240ca1ccUL,
      0x2de92c6fUL,0x4a7484aaUL,0x5cb0a9dcUL,0x76f988daUL,0x983e5152UL,
      0xa831c66dUL,0xb00327c8UL,0xbf597fc7UL,0xc6e00bf3UL,0xd5a79147UL,
      0x06ca6351UL,0x14292967UL,0x27b70a85UL,0x2e1b2138UL,0x4d2c6dfcUL,
      0x53380d13UL,0x650a7354UL,0x766a0abbUL,0x81c2c92eUL,0x92722c85UL,
      0xa2bfe8a1UL,0xa81a664bUL,0xc24b8b70UL,0xc76c51a3UL,0xd192e819UL,
      0xd6990624UL,0xf40e3585UL,0x106aa070UL,0x19a4c116UL,0x1e376c08UL,
      0x2748774cUL,0x34b0bcb5UL,0x391c0cb3UL,0x4ed8aa4aUL,0x5b9cca4fUL,
      0x682e6ff3UL,0x748f82eeUL,0x78a5636fUL,0x84c87814UL,0x8cc70208UL,
      0x90befffaUL,0xa4506cebUL,0xbef9a3f7UL,0xc67178f2UL};
    uint32_t w[64];
    for (int i = 0; i < 16; i++)
      w[i] = ((uint32_t)p[4*i] << 24) | ((uint32_t)p[4*i+1] << 16) |
             ((uint32_t)p[4*i+2] << 8) | p[4*i+3];
    for (int i = 16; i < 64; i++) {
      uint32_t s0 = rotr(w[i-15],7) ^ rotr(w[i-15],18) ^ (w[i-15] >> 3);
      uint32_t s1 = rotr(w[i-2],17) ^ rotr(w[i-2],19) ^ (w[i-2] >> 10);
      w[i] = w[i-16] + s0 + w[i-7] + s1;
    }
    uint32_t a=h_[0],b=h_[1],c=h_[2],d=h_[3],e=h_[4],f=h_[5],g=h_[6],h=h_[7];
    for (int i = 0; i < 64; i++) {
      uint32_t s1 = rotr(e,6) ^ rotr(e,11) ^ rotr(e,25);
      uint32_t ch = (e & f) ^ (~e & g);
      uint32_t t1 = h + s1 + ch + k[i] + w[i];
      uint32_t s0 = rotr(a,2) ^ rotr(a,13) ^ rotr(a,22);
      uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
      uint32_t t2 = s0 + maj;
      h=g; g=f; f=e; e=d+t1; d=c; c=b; b=a; a=t1+t2;
    }
    h_[0]+=a; h_[1]+=b; h_[2]+=c; h_[3]+=d;
    h_[4]+=e; h_[5]+=f; h_[6]+=g; h_[7]+=h;
  }
  uint32_t h_[8];
  uint8_t block_[64];
  uint32_t len_;
  size_t used_;
};

inline void sha256(const uint8_t *data, size_t len, uint8_t out[32]) {
  Sha256 s; s.update(data, len); s.digest(out);
}

// ---- Identity ----------------------------------------------------------------
struct Identity {
  uint8_t major, minor, patch;
  uint32_t build;          // monotonic; downgrade/same builds are refused
  uint8_t buildId[8];      // ASCII hex if supplied at compile time, else 0
  bool configured;         // public key present AND apply gate enabled
};

// INFO, exactly 32 bytes (layout in spec 002 / docs/BLE-INTEGRATION.md).
inline void encodeInfo(const Identity &id, uint8_t out[32]) {
  memset(out, 0, 32);
  out[0] = 1;  // schema
  out[1] = INFO_CAP_STAGED_UPDATE | INFO_CAP_SIGNATURE_REQUIRED |
           INFO_CAP_USB_RECOVERY | (id.configured ? INFO_CAP_CONFIGURED : 0);
  out[2] = id.major; out[3] = id.minor; out[4] = id.patch;
  // out[5] reserved 0
  putU32(out + 6, id.build);
  putU32(out + 10, TARGET_ID);
  memcpy(out + 14, id.buildId, 8);
  putU16(out + 22, ACTUATOR_PROTOCOL_VERSION);
  putU16(out + 24, MAX_CHUNK_PAYLOAD);
  putU16(out + 26, UPDATE_PROTOCOL_VERSION);
  // 28..31 reserved 0
}

// Parse a compile-time build id: exactly 8 ASCII hex chars, else all zero.
inline void parseBuildId(const char *s, uint8_t out[8]) {
  memset(out, 0, 8);
  if (!s || strlen(s) != 8) return;
  for (int i = 0; i < 8; i++) {
    char c = s[i];
    bool hex = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
               (c >= 'A' && c <= 'F');
    if (!hex) { memset(out, 0, 8); return; }
  }
  memcpy(out, s, 8);
}

// Parse a 64-byte public key (X||Y) from 128 hex chars. False if absent/bad.
inline bool parsePublicKeyHex(const char *s, uint8_t out[64]) {
  if (!s || strlen(s) != 128) return false;
  bool anyNonzero = false;
  for (int i = 0; i < 64; i++) {
    uint8_t v = 0;
    for (int n = 0; n < 2; n++) {
      char c = s[2 * i + n];
      uint8_t d;
      if (c >= '0' && c <= '9') d = (uint8_t)(c - '0');
      else if (c >= 'a' && c <= 'f') d = (uint8_t)(c - 'a' + 10);
      else if (c >= 'A' && c <= 'F') d = (uint8_t)(c - 'A' + 10);
      else return false;
      v = (uint8_t)((v << 4) | d);
    }
    out[i] = v;
    if (v) anyNonzero = true;
  }
  return anyNonzero;
}

// ---- Manifest ------------------------------------------------------------------
struct Manifest {
  uint8_t major, minor, patch;
  uint32_t build;
  uint32_t imageSize;
  uint8_t imageSha256[32];
  uint8_t buildId[8];
};

// Structural validation only (no trust): magic, schema, flags, length,
// reserved bytes, and the not-yet-enforceable minimum-bridge field, which
// must be 0 in v1 rather than silently ignored.
inline Error parseManifestStructure(const uint8_t *m, Manifest *out) {
  if (memcmp(m, "MFM1", 4) != 0) return ERR_MALFORMED;
  if (m[4] != 1 || m[5] != 0) return ERR_MALFORMED;      // schema, flags
  if (getU16(m + 6) != MANIFEST_LEN) return ERR_MALFORMED;
  if (m[15] != 0 || getU32(m + 76) != 0) return ERR_MALFORMED;  // reserved
  if (getU32(m + 60) != 0) return ERR_MALFORMED;  // min bridge: unenforced in v1
  out->major = m[12]; out->minor = m[13]; out->patch = m[14];
  out->build = getU32(m + 16);
  out->imageSize = getU32(m + 20);
  memcpy(out->imageSha256, m + 28, 32);
  memcpy(out->buildId, m + 68, 8);
  return ERR_NONE;
}

// Semantic validation, run only after the signature verifies.
inline Error validateManifestSemantics(const uint8_t *m, const Manifest &mf,
                                       uint32_t currentBuild) {
  if (getU32(m + 8) != TARGET_ID) return ERR_BAD_TARGET;
  if (getU32(m + 24) != MANIFEST_PROTOCOL_VERSION) return ERR_MALFORMED;
  if (mf.imageSize == 0) return ERR_SIZE;
  if (mf.imageSize > MAX_IMAGE_SIZE) return ERR_TOO_LARGE;
  if (mf.build <= currentBuild) return ERR_DOWNGRADE_OR_SAME;
  return ERR_NONE;
}

// ---- State machine -------------------------------------------------------------
// Hooks run in loop() context in the sketch, never in a BLE callback.
//   verify: ECDSA P-256 verify of sig (r||s) over the 32-byte digest.
//   store:  write one image chunk at offset (offset 0 creates/truncates).
//   apply:  self-program the staged, hash-verified image and reset into
//           it (never returns on success). One-way: whatever it returns,
//           the engine stays STATE_APPLYING for the rest of this boot,
//           outputs inhibited, until reset/power cycle.
struct Hooks {
  void *ctx;
  bool (*verify)(void *ctx, const uint8_t digest[32], const uint8_t sig[64]);
  bool (*store)(void *ctx, uint32_t offset, const uint8_t *data, uint8_t len);
  bool (*apply)(void *ctx, uint32_t imageSize, const uint8_t imageSha256[32]);
};

class Engine {
 public:
  Engine(uint32_t currentBuild, bool configured, Hooks hooks)
      : currentBuild_(currentBuild), configured_(configured), hooks_(hooks) {
    resetSession();
    state_ = STATE_IDLE;
    error_ = ERR_NONE;
  }

  State state() const { return state_; }
  Error error() const { return error_; }
  bool inhibited() const {
    return state_ == STATE_RECEIVING_MANIFEST ||
           state_ == STATE_RECEIVING_IMAGE || state_ == STATE_VERIFYING ||
           state_ == STATE_READY || state_ == STATE_APPLYING;
  }
  bool sessionActive() const { return inhibited() && state_ != STATE_APPLYING; }

  // activity = any actuator activity the sketch can see (pump, mode, coil,
  // release in progress, possibly trapped vacuum, bench mode). Only BEGIN
  // consults it; once a session is accepted the inhibit holds outputs safe.
  void handle(const uint8_t *d, size_t n, uint32_t now, bool activity) {
    if (sessionActive()) lastActivityMs_ = now;  // any UPDATE write is activity
    if (n == 0 || n > MAX_UPDATE_WRITE) { error_ = ERR_MALFORMED; return; }
    // A failed session keeps its diagnosis: trailing chunks from a host
    // that has not polled yet must not overwrite the real error with
    // bad-state. Only BEGIN/ABORT/CLEAR move out of STATE_FAILED.
    if (state_ == STATE_FAILED && d[0] != CMD_BEGIN_MANIFEST &&
        d[0] != CMD_ABORT && d[0] != CMD_CLEAR) return;
    switch (d[0]) {
      case CMD_BEGIN_MANIFEST: begin(d, n, now, activity); break;
      case CMD_MANIFEST_DATA:  manifestData(d, n); break;
      case CMD_COMMIT_MANIFEST:
        if (n != 1) error_ = ERR_MALFORMED; else commit();
        break;
      case CMD_IMAGE_DATA: imageData(d, n); break;
      case CMD_FINISH:
        if (n != 1) error_ = ERR_MALFORMED; else finish();
        break;
      case CMD_APPLY: apply(d, n); break;
      case CMD_ABORT:
        if (n != 1) { error_ = ERR_MALFORMED; break; }
        if (state_ == STATE_APPLYING) { error_ = ERR_BAD_STATE; break; }
        resetSession(); state_ = STATE_IDLE; error_ = ERR_NONE;
        break;
      case CMD_CLEAR:
        if (n != 1) { error_ = ERR_MALFORMED; break; }
        if (state_ != STATE_IDLE && state_ != STATE_FAILED) {
          error_ = ERR_BAD_STATE; break;
        }
        resetSession(); state_ = STATE_IDLE; error_ = ERR_NONE;
        break;
      default: error_ = ERR_MALFORMED; break;
    }
  }

  // Bounded inactivity timeouts, checked from loop() without blocking.
  void tick(uint32_t now) {
    if (!sessionActive()) return;
    uint32_t limit = (state_ == STATE_RECEIVING_MANIFEST)
                         ? MANIFEST_TIMEOUT_MS : IMAGE_TIMEOUT_MS;
    if ((int32_t)(now - lastActivityMs_) > (int32_t)limit) fail(ERR_TIMEOUT);
  }

  void onDisconnect() {
    if (sessionActive()) fail(ERR_DISCONNECTED);
    // STATE_APPLYING deliberately survives disconnect: the bridge is
    // expected to drop the link while it flashes and resets the RA4M1.
  }

  void onQueueOverflow() {
    if (state_ != STATE_APPLYING) fail(ERR_INTERNAL);
  }

  // UPDATE_STATUS, exactly 24 bytes.
  void encodeStatus(uint8_t out[24]) const {
    memset(out, 0, 24);
    out[0] = 1;  // schema
    out[1] = (uint8_t)state_;
    out[2] = (uint8_t)error_;
    out[3] = (inhibited() ? STATUS_FLAG_INHIBITED : 0) |
             (configured_ ? STATUS_FLAG_CONFIGURED : 0) |
             (verified_ ? STATUS_FLAG_VERIFIED : 0);
    putU32(out + 4, imageOffset_);
    putU32(out + 8, manifest_.imageSize);
    putU32(out + 12, manifest_.build);
    putU32(out + 16, (uint32_t)manifestReceived_);
    // 20..23 reserved 0
  }

 private:
  void resetSession() {
    memset(package_, 0, sizeof(package_));
    memset(&manifest_, 0, sizeof(manifest_));
    manifestReceived_ = 0;
    expectedCrc_ = 0;
    imageOffset_ = 0;
    verified_ = false;
    imageHash_.reset();
    lastActivityMs_ = 0;
  }
  // Terminal failure: session fields stay readable for diagnosis until
  // CLEAR/BEGIN, the verified flag drops, and the inhibit clears with the
  // state. The sketch holds outputs safe across this transition. A stale
  // staged file on the bridge is never applied: APPLY requires a fresh
  // verified transfer in this boot, and offset 0 of the next transfer
  // recreates the file.
  void fail(Error e) {
    state_ = STATE_FAILED;
    error_ = e;
    verified_ = false;
  }

  void begin(const uint8_t *d, size_t n, uint32_t now, bool activity) {
    if (state_ != STATE_IDLE && state_ != STATE_FAILED) {
      error_ = ERR_BAD_STATE; return;
    }
    if (n != 7 || getU16(d + 1) != MANIFEST_PACKAGE_LEN) {
      error_ = ERR_MALFORMED; return;
    }
    resetSession();
    if (!configured_) { fail(ERR_UNCONFIGURED); return; }
    if (activity) { fail(ERR_ACTIVE_OUTPUT); return; }
    expectedCrc_ = getU32(d + 3);
    state_ = STATE_RECEIVING_MANIFEST;
    error_ = ERR_NONE;
    lastActivityMs_ = now;
  }

  void manifestData(const uint8_t *d, size_t n) {
    if (state_ != STATE_RECEIVING_MANIFEST) { error_ = ERR_BAD_STATE; return; }
    if (n < 4 || n - 3 > MAX_CHUNK_PAYLOAD) { error_ = ERR_MALFORMED; return; }
    uint16_t offset = getU16(d + 1);
    size_t len = n - 3;
    if (offset != manifestReceived_) { error_ = ERR_BAD_OFFSET; return; }
    if (offset + len > MANIFEST_PACKAGE_LEN) { error_ = ERR_SIZE; return; }
    memcpy(package_ + offset, d + 3, len);
    manifestReceived_ += len;
    error_ = ERR_NONE;
  }

  void commit() {
    if (state_ != STATE_RECEIVING_MANIFEST) { error_ = ERR_BAD_STATE; return; }
    if (manifestReceived_ != MANIFEST_PACKAGE_LEN) { error_ = ERR_SIZE; return; }
    state_ = STATE_VERIFYING;
    if (crc32(package_, MANIFEST_PACKAGE_LEN) != expectedCrc_) {
      fail(ERR_HASH); return;
    }
    Manifest mf;
    Error e = parseManifestStructure(package_, &mf);
    if (e != ERR_NONE) { fail(e); return; }
    uint8_t digest[32];
    sha256(package_, MANIFEST_LEN, digest);
    if (!hooks_.verify || !hooks_.verify(hooks_.ctx, digest, package_ + MANIFEST_LEN)) {
      fail(ERR_BAD_SIGNATURE); return;
    }
    e = validateManifestSemantics(package_, mf, currentBuild_);
    manifest_ = mf;  // readable in status even when semantics refuse it
    if (e != ERR_NONE) { fail(e); return; }
    imageHash_.reset();
    imageOffset_ = 0;
    state_ = STATE_RECEIVING_IMAGE;
    error_ = ERR_NONE;
  }

  void imageData(const uint8_t *d, size_t n) {
    if (state_ != STATE_RECEIVING_IMAGE) { error_ = ERR_BAD_STATE; return; }
    if (n < 6 || n - 5 > MAX_CHUNK_PAYLOAD) { error_ = ERR_MALFORMED; return; }
    uint32_t offset = getU32(d + 1);
    size_t len = n - 5;
    if (offset != imageOffset_) { error_ = ERR_BAD_OFFSET; return; }
    if (len > manifest_.imageSize - imageOffset_) { error_ = ERR_SIZE; return; }
    if (!hooks_.store ||
        !hooks_.store(hooks_.ctx, offset, d + 5, (uint8_t)len)) {
      fail(ERR_STORAGE); return;
    }
    imageHash_.update(d + 5, len);  // hash only what storage accepted
    imageOffset_ += (uint32_t)len;
    error_ = ERR_NONE;
  }

  void finish() {
    if (state_ != STATE_RECEIVING_IMAGE) { error_ = ERR_BAD_STATE; return; }
    if (imageOffset_ != manifest_.imageSize) { error_ = ERR_SIZE; return; }
    state_ = STATE_VERIFYING;
    uint8_t digest[32];
    imageHash_.digest(digest);
    // Note: this proves the bytes RECEIVED over BLE match the signed
    // manifest. It does not read the bridge SPIFFS file back, so a bridge
    // that silently mangles storage is exactly what the hardware-proof
    // gate (MILKER_OTA_BRIDGE_FS_VERIFIED) exists to exclude first.
    if (memcmp(digest, manifest_.imageSha256, 32) != 0) { fail(ERR_HASH); return; }
    verified_ = true;
    state_ = STATE_READY;
    error_ = ERR_NONE;
  }

  void apply(const uint8_t *d, size_t n) {
    if (n != 5) { error_ = ERR_MALFORMED; return; }
    if (state_ != STATE_READY || !verified_) { error_ = ERR_BAD_STATE; return; }
    if (getU32(d + 1) != manifest_.build) { error_ = ERR_MALFORMED; return; }
    state_ = STATE_APPLYING;
    error_ = ERR_NONE;
    bool ok = hooks_.apply && hooks_.apply(hooks_.ctx, manifest_.imageSize, manifest_.imageSha256);
    if (!ok) error_ = ERR_INTERNAL;  // still APPLYING: see Hooks comment
  }

  uint32_t currentBuild_;
  bool configured_;
  Hooks hooks_;
  State state_;
  Error error_;
  uint8_t package_[MANIFEST_PACKAGE_LEN];
  size_t manifestReceived_;
  uint32_t expectedCrc_;
  Manifest manifest_;
  uint32_t imageOffset_;
  bool verified_;
  Sha256 imageHash_;
  uint32_t lastActivityMs_;
};

}  // namespace milker_ota

#endif  // MILKER_OTA_H
