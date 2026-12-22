// Host tests for the last-fault record codec (milker_fault.h,
// build 9): round-trip, layout pins, and fail-closed decoding.
// Logic only: the handler, the EEPROM, and the reset are the
// sketch's; the on-hardware capture is exercised by the bench
// `fault` path in the build 9 gate record.
#include <cstdio>
#include <cstring>

#include "../../firmware/milker_uno_r4/milker_fault.h"

using namespace milker_fault;

static int checks = 0, failures = 0;
#define CHECK(cond) do { checks++; if (!(cond)) { failures++; \
  std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); } } while (0)

int main() {
  FaultRecord in;
  in.cfsr = 0x00008200;   // the build 8 signature: PRECISERR+BFARVALID
  in.hfsr = 0x40000000;   // FORCED
  in.bfar = 0x2001a32a;
  in.stackedPc = 0x00008e19;
  in.stackedLr = 0x000145ad;
  in.build = 8;
  in.count = 3;

  uint8_t buf[RECORD_SIZE];
  encodeRecord(in, buf);

  // Layout pins.
  CHECK(buf[0] == 'M' && buf[1] == 'F' && buf[2] == 1 && buf[3] == 3);
  CHECK(get32(buf + 4) == 0x00008200);
  CHECK(get32(buf + 12) == 0x2001a32a);
  CHECK(RECORD_SIZE == 32);
  CHECK(EEPROM_OFFSET >= milker_bond::IMAGE_SIZE);

  FaultRecord out;
  CHECK(decodeRecord(buf, out));
  CHECK(out.cfsr == in.cfsr && out.hfsr == in.hfsr && out.bfar == in.bfar);
  CHECK(out.stackedPc == in.stackedPc && out.stackedLr == in.stackedLr);
  CHECK(out.build == 8 && out.count == 3);

  // Fail closed: any single-byte corruption is rejected.
  for (uint16_t i = 0; i < RECORD_SIZE; i++) {
    uint8_t bad[RECORD_SIZE];
    memcpy(bad, buf, RECORD_SIZE);
    bad[i] ^= 0x01;
    FaultRecord junk;
    CHECK(!decodeRecord(bad, junk));
    CHECK(junk.cfsr == 0 && junk.count == 0);
  }

  // An erased EEPROM (all 0xFF) and a zeroed one both read as
  // "no fault on record".
  uint8_t erased[RECORD_SIZE], zeroed[RECORD_SIZE];
  memset(erased, 0xFF, RECORD_SIZE);
  memset(zeroed, 0x00, RECORD_SIZE);
  FaultRecord none;
  CHECK(!decodeRecord(erased, none));
  CHECK(!decodeRecord(zeroed, none));

  std::printf("milker_fault: %d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
