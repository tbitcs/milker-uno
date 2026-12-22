// milker_bond.h - pure (no Arduino, no I/O) BLE bond store, pairing
// window policy, and encryption-enforcement matrix for spec 005
// (BLE authentication). The sketch owns the radio, the EEPROM, and
// the serial console; everything decidable without them lives here
// so the host suite can prove it.
//
// Design (specs/005-ble-authentication/spec.md): LE Secure
// Connections bonding via the pinned ArduinoBLE stack. This header
// holds the LTK/IRK records the stack's storage callbacks ask for,
// the integrity-checked persistence image the sketch writes to data
// flash, the pairing-window state machine (physical presence), and
// the table that says which characteristics require an encrypted
// link. Addresses are opaque 6-byte keys in the stack's own internal
// order: the stack hands identity addresses to the store callbacks
// and asks for them back in the same order, so no byte is ever
// interpreted here.

#ifndef MILKER_BOND_H
#define MILKER_BOND_H

#include <stdint.h>
#include <string.h>

namespace milker_bond {

// Signed elapsed, same convention as milker_actuator.h: correct
// across millis() wrap for spans under ~24 days, never wraps huge.
inline int32_t elapsedMs(uint32_t now, uint32_t start) {
  return (int32_t)(now - start);
}

// ---------------------------------------------------------------------------
// Enforcement matrix (spec 005 R-1/R-5). Exactly the actuation and
// update writes require an encrypted link. STOP can only safe the
// machine and stays open on any connected link; identity, telemetry,
// and update state stay readable unpaired.
// ---------------------------------------------------------------------------

enum CharId : uint8_t {
  CHAR_CAPS = 0,
  CHAR_PUMP,
  CHAR_VALVE,
  CHAR_PATTERN,
  CHAR_STOP,
  CHAR_STATUS,
  CHAR_INFO,
  CHAR_UPDATE,
  CHAR_UPDATE_STATUS,
  // Spec 006: REBOOT is deliberately NOT in the statically gated
  // set. Its rule is dynamic (open while the bond table is
  // empty, encrypted link required once a bond exists) and ATT
  // permissions are static, so the characteristic is declared
  // without BLEEncryption and the gate lives in the command
  // path as milker_reboot::rebootCommandPermitted.
  CHAR_REBOOT,
  CHAR_COUNT
};

inline bool requiresEncryptedLink(CharId c) {
  return c == CHAR_PUMP || c == CHAR_VALVE || c == CHAR_PATTERN ||
         c == CHAR_UPDATE;
}

// ---------------------------------------------------------------------------
// Bond store. A record is keyed by the peer identity address (opaque
// 6 bytes, stack order). It becomes usable when it carries an LTK;
// the IRK half is what lets the stack resolve the peer's resolvable
// private addresses on reconnect. Records are created only by the
// stack's storage callbacks during a pairing the pairing window
// admitted, so insertion here is inherently a pairing completion.
// ---------------------------------------------------------------------------

static const uint8_t MAX_BONDS = 4;

struct BondRecord {
  uint8_t address[6];
  uint8_t ltk[16];
  uint8_t irk[16];
  bool hasLtk;
  bool hasIrk;
  uint32_t seq;  // insertion order; lowest is the eviction candidate
};

class BondStore {
 public:
  BondStore() : count_(0), nextSeq_(1) {}

  uint8_t count() const { return count_; }
  const BondRecord &at(uint8_t i) const { return records_[i]; }

  int find(const uint8_t address[6]) const {
    for (uint8_t i = 0; i < count_; i++) {
      if (memcmp(records_[i].address, address, 6) == 0) return i;
    }
    return -1;
  }

  // Usable-bond lookup for the stack's LTK request: copies the LTK
  // only when the record exists and carries one.
  bool ltkFor(const uint8_t address[6], uint8_t ltkOut[16]) const {
    int i = find(address);
    if (i < 0 || !records_[i].hasLtk) return false;
    memcpy(ltkOut, records_[i].ltk, 16);
    return true;
  }

  // Identity half (storeIRK in the stack): creates or refreshes the
  // record's IRK. Called back-to-back with upsertLtk for the same
  // address when a pairing completes (identity address information
  // is the last key-distribution step in the stack's SMP).
  void upsertIrk(const uint8_t address[6], const uint8_t irk[16]) {
    BondRecord *r = open(address);
    memcpy(r->irk, irk, 16);
    r->hasIrk = true;
  }

  // Key half (storeLTK in the stack): creates or refreshes the
  // record's LTK, which is what makes the bond usable.
  void upsertLtk(const uint8_t address[6], const uint8_t ltk[16]) {
    BondRecord *r = open(address);
    memcpy(r->ltk, ltk, 16);
    r->hasLtk = true;
  }

  bool remove(const uint8_t address[6]) {
    int i = find(address);
    if (i < 0) return false;
    for (uint8_t j = (uint8_t)(i + 1); j < count_; j++) {
      records_[j - 1] = records_[j];
    }
    count_--;
    return true;
  }

  void clear() { count_ = 0; }

 private:
  // Find or create the record for an address, evicting the oldest
  // record first when the table is full. Eviction is reachable only
  // from the two upserts, i.e. only from a pairing completion.
  BondRecord *open(const uint8_t address[6]) {
    int i = find(address);
    if (i >= 0) return &records_[i];
    if (count_ >= MAX_BONDS) {
      uint8_t oldest = 0;
      for (uint8_t j = 1; j < count_; j++) {
        if (records_[j].seq < records_[oldest].seq) oldest = j;
      }
      remove(records_[oldest].address);
    }
    BondRecord *r = &records_[count_++];
    memset(r, 0, sizeof(*r));
    memcpy(r->address, address, 6);
    r->seq = nextSeq_++;
    return r;
  }

  BondRecord records_[MAX_BONDS];
  uint8_t count_;
  uint32_t nextSeq_;

  friend bool encodeImage(const BondStore &store, uint8_t *out,
                          uint16_t cap, uint16_t *outLen);
  friend bool decodeImage(BondStore &store, const uint8_t *buf,
                          uint16_t len);
};

// ---------------------------------------------------------------------------
// Persistence image: one fixed-size, integrity-checked blob the
// sketch stores in data flash (EEPROM). Layout (all integers LE):
//   0..3   magic "MBND"
//   4      image version (1)
//   5      record count (0..MAX_BONDS)
//   6..7   reserved 0
//   8..11  next sequence counter
//   12..   records, each 44 bytes: address[6], ltk[16], irk[16],
//          flags (bit0 hasLtk, bit1 hasIrk), reserved 0, seq u32
//   end-2  CRC-16/CCITT-FALSE over everything before it
// Decode is fail-closed: any mismatch (magic, version, count,
// length, CRC) leaves the store empty and returns false. A stored
// key is never partially recovered.
// ---------------------------------------------------------------------------

static const uint16_t IMAGE_HEADER_SIZE = 12;
static const uint16_t IMAGE_RECORD_SIZE = 44;
static const uint16_t IMAGE_SIZE =
    IMAGE_HEADER_SIZE + IMAGE_RECORD_SIZE * MAX_BONDS + 2;

inline uint16_t crc16Ccitt(const uint8_t *data, uint16_t len) {
  uint16_t crc = 0xFFFF;
  for (uint16_t i = 0; i < len; i++) {
    crc = (uint16_t)(crc ^ ((uint16_t)data[i] << 8));
    for (int b = 0; b < 8; b++) {
      crc = (crc & 0x8000) ? (uint16_t)((crc << 1) ^ 0x1021)
                           : (uint16_t)(crc << 1);
    }
  }
  return crc;
}

inline void putU32(uint8_t *p, uint32_t v) {
  p[0] = (uint8_t)(v & 0xFF);
  p[1] = (uint8_t)((v >> 8) & 0xFF);
  p[2] = (uint8_t)((v >> 16) & 0xFF);
  p[3] = (uint8_t)((v >> 24) & 0xFF);
}
inline uint32_t getU32(const uint8_t *p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
         ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

inline bool encodeImage(const BondStore &store, uint8_t *out,
                        uint16_t cap, uint16_t *outLen) {
  if (cap < IMAGE_SIZE) return false;
  memset(out, 0, IMAGE_SIZE);
  memcpy(out, "MBND", 4);
  out[4] = 1;
  out[5] = store.count_;
  putU32(out + 8, store.nextSeq_);
  for (uint8_t i = 0; i < store.count_; i++) {
    uint8_t *r = out + IMAGE_HEADER_SIZE + i * IMAGE_RECORD_SIZE;
    const BondRecord &rec = store.records_[i];
    memcpy(r, rec.address, 6);
    memcpy(r + 6, rec.ltk, 16);
    memcpy(r + 22, rec.irk, 16);
    r[38] = (rec.hasLtk ? 0x01 : 0) | (rec.hasIrk ? 0x02 : 0);
    putU32(r + 40, rec.seq);
  }
  uint16_t crc = crc16Ccitt(out, IMAGE_SIZE - 2);
  out[IMAGE_SIZE - 2] = (uint8_t)(crc & 0xFF);
  out[IMAGE_SIZE - 1] = (uint8_t)((crc >> 8) & 0xFF);
  if (outLen) *outLen = IMAGE_SIZE;
  return true;
}

inline bool decodeImage(BondStore &store, const uint8_t *buf,
                        uint16_t len) {
  store.clear();
  store.nextSeq_ = 1;
  if (len != IMAGE_SIZE) return false;
  if (memcmp(buf, "MBND", 4) != 0 || buf[4] != 1) return false;
  if (buf[5] > MAX_BONDS) return false;
  uint16_t want = (uint16_t)buf[IMAGE_SIZE - 2] |
                  ((uint16_t)buf[IMAGE_SIZE - 1] << 8);
  if (crc16Ccitt(buf, IMAGE_SIZE - 2) != want) return false;
  store.nextSeq_ = getU32(buf + 8);
  if (store.nextSeq_ == 0) store.nextSeq_ = 1;
  for (uint8_t i = 0; i < buf[5]; i++) {
    const uint8_t *r = buf + IMAGE_HEADER_SIZE + i * IMAGE_RECORD_SIZE;
    BondRecord *rec = &store.records_[store.count_++];
    memcpy(rec->address, r, 6);
    memcpy(rec->ltk, r + 6, 16);
    memcpy(rec->irk, r + 22, 16);
    rec->hasLtk = (r[38] & 0x01) != 0;
    rec->hasIrk = (r[38] & 0x02) != 0;
    rec->seq = getU32(r + 40);
  }
  return true;
}

// ---------------------------------------------------------------------------
// Pairing window (spec 005 R-4). Pairing is admitted only while a
// window is open. The sketch drives setPairable from isOpen(); the
// window itself is pure policy over caller-supplied time:
//   - bootWindowApplies: a boot window may open only when the bond
//     table is empty (first run / after a wipe);
//   - openBench: the bench serial command opens a window any time
//     (physical presence at the device);
//   - a completed bond or the timeout closes the window.
// Reconnecting a known bond never consults this state machine.
// ---------------------------------------------------------------------------

static const uint32_t PAIRING_WINDOW_MS = 180000;  // 3 minutes

class PairingWindow {
 public:
  PairingWindow() : open_(false), untilMs_(0) {}

  static bool bootWindowApplies(bool bondTableEmpty) {
    return bondTableEmpty;
  }

  void openNow(uint32_t now) {
    open_ = true;
    untilMs_ = now + PAIRING_WINDOW_MS;
  }

  bool isOpen(uint32_t now) const {
    return open_ && elapsedMs(now, untilMs_) < 0;
  }

  // The only path by which the stack may proceed with a pairing.
  bool admitPairing(uint32_t now) const { return isOpen(now); }

  void onBondCompleted() { open_ = false; }
  void close() { open_ = false; }

 private:
  bool open_;
  uint32_t untilMs_;
};

}  // namespace milker_bond

#endif  // MILKER_BOND_H
