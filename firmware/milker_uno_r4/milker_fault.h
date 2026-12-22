// milker_fault.h - pure (no Arduino, no I/O) codec for the
// last-fault record (build 9). The sketch's HardFault handler
// captures the fault registers and the stacked PC/LR into the
// VBATT backup registers and resets (SRAM does not survive this
// board's boot path); at the next boot the sketch persists the
// record to EEPROM through this codec, and the bench console
// reads it back with the `fault` command. The
// record exists because the build 8 connection fault could only
// be read out with a debugger: the next fault must name itself.
//
// The record is deliberately NOT surfaced on the BLE INFO
// characteristic: INFO is a fixed 32-byte wire layout shared
// with the EdgeLab bridge, and a diagnostics record does not
// justify a wire-contract change. Bench console only.

#ifndef MILKER_FAULT_H
#define MILKER_FAULT_H

#include <stdint.h>
#include <string.h>

#include "milker_bond.h"  // crc16Ccitt

namespace milker_fault {

// EEPROM placement: the bond image occupies [0, IMAGE_SIZE);
// the fault record sits at a fixed offset past it, clear of any
// bond-image growth up to 256 bytes.
static const uint16_t EEPROM_OFFSET = 256;
static const uint16_t RECORD_SIZE = 32;

struct FaultRecord {
  uint32_t cfsr;
  uint32_t hfsr;
  uint32_t bfar;
  uint32_t stackedPc;
  uint32_t stackedLr;
  uint32_t build;   // firmware build that faulted
  uint8_t count;    // faults captured this EEPROM record (saturates)
};

inline void put32(uint8_t *p, uint32_t v) {
  p[0] = (uint8_t)(v & 0xFF);
  p[1] = (uint8_t)((v >> 8) & 0xFF);
  p[2] = (uint8_t)((v >> 16) & 0xFF);
  p[3] = (uint8_t)((v >> 24) & 0xFF);
}

inline uint32_t get32(const uint8_t *p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
         ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

// Serialise into out[RECORD_SIZE]. Layout:
//   0..1   magic 'M' 'F'
//   2      format version 1
//   3      fault count
//   4..7   CFSR   8..11  HFSR   12..15 BFAR
//   16..19 stacked PC   20..23 stacked LR   24..27 build
//   28..29 reserved 0
//   30..31 CRC16-CCITT over 0..29 (low byte first, as the bond image)
inline void encodeRecord(const FaultRecord &rec, uint8_t out[RECORD_SIZE]) {
  memset(out, 0, RECORD_SIZE);
  out[0] = 'M';
  out[1] = 'F';
  out[2] = 1;
  out[3] = rec.count;
  put32(out + 4, rec.cfsr);
  put32(out + 8, rec.hfsr);
  put32(out + 12, rec.bfar);
  put32(out + 16, rec.stackedPc);
  put32(out + 20, rec.stackedLr);
  put32(out + 24, rec.build);
  uint16_t crc = milker_bond::crc16Ccitt(out, RECORD_SIZE - 2);
  out[RECORD_SIZE - 2] = (uint8_t)(crc & 0xFF);
  out[RECORD_SIZE - 1] = (uint8_t)((crc >> 8) & 0xFF);
}

// Parse a stored record. Returns false (and zeroes rec) on any
// inconsistency: bad magic, bad version, bad CRC. Fail closed,
// like the bond image: a corrupt record reports "no fault on
// record", never garbage registers.
inline bool decodeRecord(const uint8_t in[RECORD_SIZE], FaultRecord &rec) {
  memset(&rec, 0, sizeof(rec));
  if (in[0] != 'M' || in[1] != 'F' || in[2] != 1) return false;
  uint16_t want = (uint16_t)in[RECORD_SIZE - 2] |
                  ((uint16_t)in[RECORD_SIZE - 1] << 8);
  if (milker_bond::crc16Ccitt(in, RECORD_SIZE - 2) != want) return false;
  rec.count = in[3];
  rec.cfsr = get32(in + 4);
  rec.hfsr = get32(in + 8);
  rec.bfar = get32(in + 12);
  rec.stackedPc = get32(in + 16);
  rec.stackedLr = get32(in + 20);
  rec.build = get32(in + 24);
  return true;
}

}  // namespace milker_fault

#endif  // MILKER_FAULT_H
