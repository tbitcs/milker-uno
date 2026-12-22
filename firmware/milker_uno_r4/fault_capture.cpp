// fault_capture.cpp - the HardFault capture handler (build 9).
// Kept out of the .ino so the extern "C" capture entry and the
// naked trampoline compile without the sketch prototype
// generator getting between them.
//
// The handler does plain stores only: it copies CFSR/HFSR/BFAR
// and the stacked LR/PC into the .noinit RAM slot and resets,
// returning the machine to its safe boot state. setup() then
// persists the record to EEPROM (milker_fault.h) and the bench
// `fault` command reads it back. No library calls, no
// allocation, no flash writes in handler context.

#include <Arduino.h>

#include "fault_capture.h"
#include "milker_identity.h"

__attribute__((section(".noinit"))) FaultRamSlot faultRam;

extern "C" __attribute__((used, noinline)) void
milkerFaultCapture(uint32_t *frame) {
  faultRam.rec.cfsr = *(volatile uint32_t *)0xE000ED28;
  faultRam.rec.hfsr = *(volatile uint32_t *)0xE000ED2C;
  faultRam.rec.bfar = *(volatile uint32_t *)0xE000ED38;
  faultRam.rec.stackedLr = frame[5];
  faultRam.rec.stackedPc = frame[6];
  faultRam.rec.build = MILKER_FW_BUILD;
  faultRam.rec.count = 0;  // assigned at persist time
  faultRam.magic = FAULT_RAM_MAGIC;
  NVIC_SystemReset();  // boot is outputs off; setup() persists
  while (true) {
  }
}

__attribute__((naked)) static void milkerHardFaultHandler() {
  __asm volatile(
      "tst lr, #4\n"
      "ite eq\n"
      "mrseq r0, msp\n"
      "mrsne r0, psp\n"
      "b milkerFaultCapture\n");
}

void installFaultCapture() {
  uint32_t vtor = *(volatile uint32_t *)0xE000ED08;  // SCB->VTOR
  if (vtor == 0) return;  // no relocatable table; keep the core's
  uint32_t *table = (uint32_t *)vtor;
  table[3] = (uint32_t)&milkerHardFaultHandler;  // HardFault vector
}

bool faultCaptureInstalled() {
  uint32_t vtor = *(volatile uint32_t *)0xE000ED08;
  if (vtor == 0) return false;
  return ((uint32_t *)vtor)[3] == (uint32_t)&milkerHardFaultHandler;
}
