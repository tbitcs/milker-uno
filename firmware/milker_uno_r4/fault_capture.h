// fault_capture.h - HardFault capture plumbing (build 9).
// The handler and its staging live in fault_capture.cpp (a
// plain .cpp: the naked handler's extern "C" capture entry must
// not go through the .ino prototype generator). The sketch owns
// persistence and reporting (milker_fault.h, EEPROM, bench
// console); this header is the seam between them.
//
// Staging is the RA4M1 VBATT backup registers (VBTBKR), NOT
// SRAM: the board's boot path clears SRAM on every reset (proven
// on the bench 2026-12-22 - a .noinit slot and a debugger-planted
// pattern both read back zero after reset), so a RAM slot cannot
// carry a capture across the handler's reset. VBTBKR bytes from
// offset 4 survive a system reset (pattern-proven on the bench);
// bytes 0..3 are cleared by the boot path and are not used. At
// the next boot the sketch moves the staged record into EEPROM
// (milker_fault.h) and clears the staging.

#ifndef FAULT_CAPTURE_H
#define FAULT_CAPTURE_H

#include <stdint.h>

#include "milker_fault.h"

// Stage a capture for the next boot (the handler does this, and
// the bench `faulttest` command does the same to prove the
// plumbing). Plain register stores only.
void faultStageWrite(const milker_fault::FaultRecord &rec);

// Read a staged capture. Returns false when none is staged or
// the staging integrity check fails (fail closed).
bool faultStageRead(milker_fault::FaultRecord &rec);

// Clear the staging (after persistence, or bench `fault clear`).
void faultStageClear();

// Replace the core's print-and-spin HardFault handler with the
// capture handler (the vector table is in RAM). Call early in
// setup(); a fault before this runs still lands in the core
// handler, which is the pre-build-9 behaviour.
void installFaultCapture();

// True when the installed HardFault vector is the capture
// handler (bench `fault` reports it).
bool faultCaptureInstalled();

#endif  // FAULT_CAPTURE_H
