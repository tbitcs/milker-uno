// fault_capture.cpp - the HardFault capture handler (build 9).
// Kept out of the .ino so the extern "C" capture entry and the
// naked trampoline compile without the sketch prototype
// generator getting between them.
//
// The handler does plain register stores only: it copies
// CFSR/HFSR/BFAR and the stacked LR/PC into the VBATT backup
// registers and resets, returning the machine to its safe boot
// state. setup() then persists the record to EEPROM
// (milker_fault.h) and the bench `fault` command reads it back.
// No library calls, no allocation, no flash writes in handler
// context.
//
// Why VBTBKR: the boot path clears SRAM on reset, so a .noinit
// RAM slot does not survive (bench-proven). VBTBKR is retained
// across a system reset; bytes 0..3 are cleared by the boot
// path, so the staging starts at offset 4 (32 bytes, offsets
// 4..35, pattern-proven to survive reset on this board).
//
// Access sequence (R7FA4M1AB header + FSP register-protection
// discipline): unlock the system/battery-backup register group
// (PRCR = key 0xA5 in the top byte | PRC1 bit), set VBTBER.VBAE
// to enable backup-register access, copy bytes, relock.

#include <Arduino.h>

#include "fault_capture.h"
#include "milker_identity.h"

namespace {

volatile uint16_t *const PRCR = (volatile uint16_t *)0x4001E3FE;
volatile uint8_t *const VBTBER = (volatile uint8_t *)0x4001E4C0;
volatile uint8_t *const VBTBKR = (volatile uint8_t *)0x4001E500;

const uint32_t STAGE_MAGIC = 0x4D464C54;  // 'MFLT'
const unsigned STAGE_OFF = 4;             // bytes 0..3 do not survive

void stageAccessBegin() {
  *PRCR = (uint16_t)(0xA500 | 0x0002);  // unlock PRC1 group
  *VBTBER = (uint8_t)(*VBTBER | 0x08);  // VBAE: backup access on
}

void stageAccessEnd() {
  *PRCR = (uint16_t)0xA500;  // relock (key + no group bits)
}

void stagePut32(unsigned off, uint32_t v) {
  for (unsigned i = 0; i < 4; i++) {
    VBTBKR[STAGE_OFF + off + i] = (uint8_t)(v >> (8 * i));
  }
}

uint32_t stageGet32(unsigned off) {
  uint32_t v = 0;
  for (unsigned i = 0; i < 4; i++) {
    v |= (uint32_t)VBTBKR[STAGE_OFF + off + i] << (8 * i);
  }
  return v;
}

uint32_t stageCheck(const milker_fault::FaultRecord &r) {
  return STAGE_MAGIC ^ r.cfsr ^ r.hfsr ^ r.bfar ^ r.stackedPc ^
         r.stackedLr ^ r.build;
}

}  // namespace

// Staging layout (offsets relative to STAGE_OFF):
//   0..3   magic 'MFLT'      4..7   CFSR    8..11  HFSR
//   12..15 BFAR   16..19 stacked PC   20..23 stacked LR
//   24..27 build   28..31 integrity check word
void faultStageWrite(const milker_fault::FaultRecord &rec) {
  stageAccessBegin();
  stagePut32(4, rec.cfsr);
  stagePut32(8, rec.hfsr);
  stagePut32(12, rec.bfar);
  stagePut32(16, rec.stackedPc);
  stagePut32(20, rec.stackedLr);
  stagePut32(24, rec.build);
  stagePut32(28, stageCheck(rec));
  stagePut32(0, STAGE_MAGIC);  // magic last: a torn write reads absent
  stageAccessEnd();
}

bool faultStageRead(milker_fault::FaultRecord &rec) {
  stageAccessBegin();
  bool ok = stageGet32(0) == STAGE_MAGIC;
  if (ok) {
    rec.cfsr = stageGet32(4);
    rec.hfsr = stageGet32(8);
    rec.bfar = stageGet32(12);
    rec.stackedPc = stageGet32(16);
    rec.stackedLr = stageGet32(20);
    rec.build = stageGet32(24);
    rec.count = 0;
    ok = stageGet32(28) == stageCheck(rec);
  }
  stageAccessEnd();
  return ok;
}

void faultStageClear() {
  stageAccessBegin();
  stagePut32(0, 0);
  stageAccessEnd();
}

extern "C" __attribute__((used, noinline)) void
milkerFaultCapture(uint32_t *frame) {
  milker_fault::FaultRecord rec;
  rec.cfsr = *(volatile uint32_t *)0xE000ED28;
  rec.hfsr = *(volatile uint32_t *)0xE000ED2C;
  rec.bfar = *(volatile uint32_t *)0xE000ED38;
  rec.stackedLr = frame[5];
  rec.stackedPc = frame[6];
  rec.build = MILKER_FW_BUILD;
  rec.count = 0;  // assigned at persist time
  faultStageWrite(rec);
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
