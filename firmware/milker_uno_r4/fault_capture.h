// fault_capture.h - HardFault capture plumbing (build 9).
// The handler and its RAM slot live in fault_capture.cpp (a
// plain .cpp: the naked handler's extern "C" capture entry must
// not go through the .ino prototype generator). The sketch owns
// persistence and reporting (milker_fault.h, EEPROM, bench
// console); this header is the seam between them.

#ifndef FAULT_CAPTURE_H
#define FAULT_CAPTURE_H

#include <stdint.h>

#include "milker_fault.h"

struct FaultRamSlot {
  uint32_t magic;  // FAULT_RAM_MAGIC when a capture is pending
  milker_fault::FaultRecord rec;
  uint32_t bootCount;  // boots since the slot was last cold
};

static const uint32_t FAULT_RAM_MAGIC = 0x4D464C54;  // 'MFLT'

// The capture slot, in the .noinit section (survives a system
// reset; not startup-zeroed). Defined in fault_capture.cpp.
extern FaultRamSlot faultRam;

// Replace the core's print-and-spin HardFault handler with the
// capture handler (the vector table is in RAM). Call early in
// setup(); a fault before this runs still lands in the core
// handler, which is the pre-build-9 behaviour.
void installFaultCapture();

// True when the installed HardFault vector is the capture
// handler (bench `fault` reports it).
bool faultCaptureInstalled();

#endif  // FAULT_CAPTURE_H
