// milker_reboot.h - pure (no Arduino, no I/O) policy for the
// REBOOT command (spec 006): the bond-aware gate and the safe
// reset sequencer. The sketch owns the characteristic, the bond
// store, the link state, and the actual NVIC reset; everything
// decidable without them lives here so the host suite can prove
// it.
//
// Design (specs/006-reboot-command/spec.md): REBOOT (720b) is a
// standalone reset on command, outside OTA. Its gate is dynamic
// (owner ruling 2026-12-22): open while the bond table is empty,
// a bonded encrypted link required once any bond exists. ATT
// permissions are static, so the characteristic is declared
// without BLEEncryption and this policy is the gate, applied in
// the command path. An accepted request safes the machine first
// (the sketch's forceSafeState: active release if trapped, else
// all off) and resets only when the machine is idle or a bounded
// grace has elapsed, so a wedged state can never veto a reset
// forever. A reset is itself a safe state (boot is outputs off).

#ifndef MILKER_REBOOT_H
#define MILKER_REBOOT_H

#include <stdint.h>

namespace milker_reboot {

// Signed elapsed, same convention as milker_bond.h /
// milker_actuator.h: correct across millis() wrap for spans
// under ~24 days.
inline int32_t elapsedMs(uint32_t now, uint32_t start) {
  return (int32_t)(now - start);
}

// ---------------------------------------------------------------------------
// The gate (spec 006 R-1). bondCount is the bond store's live
// count; linkEncrypted is the stack's report that the connected
// peer's link is AES-encrypted (BLE.paired() in the sketch).
// Empty table: the device is in its enrollment state and a boot
// opens the first-run pairing window, so a reset is the remote
// recovery for a missed window and stays open. Any bond: the
// command takes the same protection as the actuation writes.
// ---------------------------------------------------------------------------

inline bool rebootCommandPermitted(uint8_t bondCount, bool linkEncrypted) {
  return bondCount == 0 || linkEncrypted;
}

// ---------------------------------------------------------------------------
// Reset sequencer (spec 006 R-2). The sketch arms it at the
// moment a request is accepted, having first safed the machine;
// tick() then answers whether the reset may fire: the machine
// reports idle (release finished, outputs off), or the grace
// bound elapsed since acceptance. The grace is 3 s: the active
// release is 2 s and the pump ramp-down is slew-bound well
// inside the remainder. Once fired, the sequencer is spent
// (the reset it authorises ends the boot anyway).
// ---------------------------------------------------------------------------

static const uint32_t REBOOT_GRACE_MS = 3000;

class RebootSequencer {
 public:
  RebootSequencer() : armed_(false), armedMs_(0) {}

  void arm(uint32_t now) {
    armed_ = true;
    armedMs_ = now;
  }

  void disarm() { armed_ = false; }
  bool armed() const { return armed_; }

  // True exactly once the reset should fire. machineActive is
  // the actuator's active() (anything driven, releasing, or
  // trapped-held).
  bool shouldReset(uint32_t now, bool machineActive) const {
    if (!armed_) return false;
    if (!machineActive) return true;
    return elapsedMs(now, armedMs_) >= (int32_t)REBOOT_GRACE_MS;
  }

 private:
  bool armed_;
  uint32_t armedMs_;
};

}  // namespace milker_reboot

#endif  // MILKER_REBOOT_H
