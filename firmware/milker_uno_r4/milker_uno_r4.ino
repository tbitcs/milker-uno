/*
 * milker_uno_r4.ino - MILKER-UNO firmware, actuator protocol v2
 *
 * Board: Arduino UNO R4 WiFi (BLE only; WiFi is never started), ArduinoBLE.
 * Role: DUMB ACTUATOR + INTERLOCKS. Session/edging logic lives in EdgeLab.
 * The only built-in pattern is the host-configured suction/blow auto-cycle.
 *
 * Proven hardware (owner bench 2026-12-11, twice, manual selection):
 * red coil = suction, one lead on shield B+ and the other on GND, D13
 * HIGH selects it; yellow coil = blow/pressure, B-/GND, D13 LOW; D11
 * Channel B enable, D8 brake LOW; the coils are mutually exclusive.
 * No passive vent is proven and parallel drive was wrong, so coils-off
 * is HOLD, never a claimed release. Releasing possibly trapped vacuum
 * is an active 2 s blow at 100% pump; that product release timing is
 * NOT hardware-proven yet (spec 003). The screw-plugged right manifold
 * barb is likely the common-gallery end, unproven, and left alone.
 *
 * Pins: D3 pump PWM (Channel A), D12 pump direction HIGH, D9 brake LOW;
 * D11 Channel B enable (digital), D13 coil select, D8 brake LOW; D7 fan
 * relay IN (HIGH trigger, fan through NC: LOW = fan ON default, HIGH =
 * held off at idle). A0/A1 product-unimplemented (the coil returns go
 * to GND and bypass the shield sense anyway); A2 EMG deferred; A3
 * unused; A4/A5 optional XGZP I2C sensor behind VACUUM_SENSOR.
 *
 * The Renesas core's pinMode resets a prior output latch (D12/D13
 * written HIGH before pinMode read back LOW on the bench), so setup()
 * puts enables low/safe first and writes every desired level, D12 HIGH
 * included, explicitly AFTER pinMode. Boot/reset: outputs off, NO boot
 * blow. Power-loss trapped vacuum and a manual dump/relief remain
 * residual hardware items (TODO.md).
 *
 * Limits and protocol v2 live in milker_actuator.h (pure, host-tested):
 * pump clamp 100%, slew 50 points/100 ms, 180 s pump run, 20 s suction,
 * 10 s blow, 750 ms dead-man (30 s bench), trapped tracking, active
 * release, lockouts. Priority: emergency release > lockouts/limits >
 * host commands. Signed elapsed checks throughout, no 0-sentinel timers
 * (the 2026-12-11 Channel B timestamp inversion cannot recur).
 *
 * Identity + signed update (spec 002): INFO/UPDATE/UPDATE_STATUS, INFO
 * actuator protocol 2, BEGIN refused when active, releasing, or trapped.
 * Default builds stay unconfigured (no production key, bridge filesystem
 * unverified) and refuse updates. Bench: USB serial 115200, "test" to
 * enter, status only on "s", every interlock active.
 *
 * BLE authentication (spec 005): PUMP/VALVE/PATTERN/UPDATE require an
 * encrypted link (LE Secure Connections bonding; bonds persist in data
 * flash). STOP and the read-only characteristics stay open on any
 * connected link: STOP can only safe the machine and is never gated.
 * Pairing is accepted only inside a pairing window (first-run boot
 * window while no bonds exist, otherwise the bench "pair" command).
 * Policy lives in milker_bond.h; this sketch owns the radio glue.
 *
 * REBOOT (spec 006): a standalone reset on command (720b), outside
 * OTA. Its gate is dynamic (owner ruling 2026-12-22): open while the
 * bond table is empty, a bonded encrypted link required once any
 * bond exists, so ATT permissions cannot express it and the
 * characteristic carries none; the pure policy in milker_reboot.h
 * gates it in the command path. An accepted reboot safes the
 * machine (forceSafeState) and resets once idle or after a 3 s
 * grace. With an empty bond table the boot reopens the first-run
 * pairing window: the command is the remote recovery for a missed
 * window. It never feeds the dead-man and mutates no state.
 */

#include <ArduinoBLE.h>
#include <EEPROM.h>

#include "milker_actuator.h"
#include "milker_bond.h"
#include "milker_fault.h"
#include "milker_identity.h"
#include "milker_ota.h"
#include "milker_reboot.h"

#if MILKER_OTA_BRIDGE_FS_VERIFIED
// Stock-core bridge adapters, compiled only behind the hardware-proof
// gate (milker_identity.h). OTAUpdate/WiFiFileSystem/SoftwareATSE are AT
// shims to the ESP32-S3 bridge over the same ModemClass singleton the BLE
// HCI transport uses, which is why update AT work runs in loop() between
// BLE polls and never inside a BLE callback.
//
// The RA4M1 code-flash driver is NOT in this repository and is not MIT:
// it is a builder-supplied optional dependency, obtained and reviewed
// by the builder under its own terms and placed, uncommitted, beside
// this sketch. See docs/OTA-FLASH-DRIVER.md for why (the Arduino core
// ships code-flash programming disabled, and the RA4M1 hardware manual
// does not document the flash-control registers) and for the exact
// pinned files the proven build used. We cannot relicense Renesas
// code, so this repository does not redistribute it.
#if !__has_include("r_flash_lp_cf.h")
#error "OTA gate on but r_flash_lp_cf.h missing: supply the builder-obtained code-flash driver, see docs/OTA-FLASH-DRIVER.md"
#endif
extern "C" {
#include "r_flash_lp_cf.h"  // builder-supplied RAM driver, see otaHookApply
}
// Our own RAM placement, independent of any driver header macro: the
// core linker script copies .code_in_ram into SRAM inside .data.
// tools/release.py proves the copy-down and driver symbols landed in
// SRAM after every OTA-gate link; a flash-resident copy-down would
// erase itself.
#define MILKER_RAM_FUNC __attribute__((noinline, section(".code_in_ram")))
#include <SoftwareATSE.h>
#include <WiFiFileSystem.h>
#endif

// ---------------------------------------------------------------------------
// Configuration
// ---------------------------------------------------------------------------

// Set to 1 to compile in the optional I2C vacuum sensor (XGZP6847, 0x6D).
#ifndef VACUUM_SENSOR
#define VACUUM_SENSOR 0
#endif

#if VACUUM_SENSOR
#include <Wire.h>
#endif

// Motor Shield (L298P) channel routing — fixed by the shield hardware.
static const uint8_t  PIN_PUMP       = 3;   // D3, Channel A PWM out
static const uint8_t  PIN_PUMP_DIR   = 12;  // D12, Channel A direction (const HIGH)
static const uint8_t  PIN_PUMP_BRAKE = 9;   // D9, Channel A brake (const LOW = released)
static const uint8_t  PIN_VALVE       = 11; // D11, Channel B enable (digital)
static const uint8_t  PIN_VALVE_DIR   = 13; // D13, coil select: HIGH red/suction, LOW yellow/blow
static const uint8_t  PIN_VALVE_BRAKE = 8;  // D8, Channel B brake (const LOW = released)
static const uint8_t  PIN_FAN   = 7;   // D7, relay IN: LOW = fan on, HIGH = fan off
// A0 (Channel A current sense) and A1 (Channel B current sense) are
// driven by the shield and are deliberately never configured or read.
// A2 is unused for now (EMG is a planned future add-on on that pin) and
// A3 is unused (aux pressure board removed); both are likewise never
// configured or read.

// Protocol v2 constants, state machine, CAPS/STATUS encoding: the pure
// host-tested header. This sketch owns pins, BLE, serial, fan, sensor, OTA.
using namespace milker_actuator;
static const uint32_t FAN_COOLDOWN_MS    = 90000;   // 90 s
static const uint32_t STATUS_PERIOD_MS   = 500;     // min notify interval

// ---------------------------------------------------------------------------
// BLE GATT — fixed custom 128-bit UUIDs (see README.md for the full spec)
// ---------------------------------------------------------------------------

BLEService strokerService("9e731000-4b1e-4f6a-b3c2-1a5d8e0f7201");

// CAPS (read, 7 bytes): [0]=2, [1]=100, [2..3]=750 dead-man ms LE,
// [4..5]=20000 max continuous suction ms LE, [6] flags 0x04 vacuum
// sensor fitted, 0x08 active suction/blow release capable
BLECharacteristic capsCharacteristic(
    "9e731000-4b1e-4f6a-b3c2-1a5d8e0f7202", BLERead, 7);

// PUMP (write, 1 byte): commanded pump duty 0-100, clamped to MAX_PUMP_DUTY.
// Spec 005: BLEEncryption - the ATT layer refuses (and holds) the write
// on an unencrypted link; see milker_bond.h requiresEncryptedLink.
BLEByteCharacteristic pumpCharacteristic(
    "9e731000-4b1e-4f6a-b3c2-1a5d8e0f7203",
    BLEWrite | BLEWriteWithoutResponse | BLEEncryption);

// VALVE (write, 1 byte): 0=off/hold, 1=suction, 2=blow, 3=auto; unknown -> 0
BLEByteCharacteristic valveCharacteristic(
    "9e731000-4b1e-4f6a-b3c2-1a5d8e0f7204",
    BLEWrite | BLEWriteWithoutResponse | BLEEncryption);

// PATTERN (write, 4 bytes): period u16 LE, suction ms u16 LE;
// deterministic clamps in milker_actuator.h
BLECharacteristic patternCharacteristic(
    "9e731000-4b1e-4f6a-b3c2-1a5d8e0f7205",
    BLEWrite | BLEWriteWithoutResponse | BLEEncryption, 4);

// STOP (write, any byte): active release if trapped, else all off now.
// Deliberately NOT encryption-gated (spec 005 R-5): STOP can only safe
// the machine and must never be harder to send.
BLEByteCharacteristic stopCharacteristic(
    "9e731000-4b1e-4f6a-b3c2-1a5d8e0f7206", BLEWrite | BLEWriteWithoutResponse);

// STATUS (notify, 14 bytes): [0] actual pump %, [1] commanded mode 0-3
// (0 during release), [2] fan, [3] flags 0x01 running-open, 0x02 pump
// lockout, 0x04 suction lockout, 0x08 release, 0x10 possibly trapped,
// [4..7] uptime s LE, [8..9] vacuum kPa x10 LE, [10] actual coil
// 0/1/2, [11..13] reserved 0
BLECharacteristic statusCharacteristic(
    "9e731000-4b1e-4f6a-b3c2-1a5d8e0f7207", BLENotify, 14);

// INFO (read, exactly 32 bytes): firmware identity + update capability
// (spec 002; layout in milker_ota.h encodeInfo). Fixed for the build.
BLECharacteristic infoCharacteristic(
    "9e731000-4b1e-4f6a-b3c2-1a5d8e0f7208", BLERead, 32, true);

// UPDATE (write, max 72 bytes): signed-update commands, <=64-byte payloads.
// Both write flavors declared; EdgeLab uses write-with-response.
// Spec 005: BLEEncryption on top of the ECDSA signature gate (R-6).
BLECharacteristic updateCharacteristic(
    "9e731000-4b1e-4f6a-b3c2-1a5d8e0f7209",
    BLEWrite | BLEWriteWithoutResponse | BLEEncryption, 72);

// UPDATE_STATUS (read, exactly 24 bytes): poll-only update state; no
// second notify characteristic.
BLECharacteristic updateStatusCharacteristic(
    "9e731000-4b1e-4f6a-b3c2-1a5d8e0f720a", BLERead, 24, true);

// REBOOT (write, 1 byte, any value): standalone reset on command
// (spec 006). Deliberately NO BLEEncryption permission: the gate is
// dynamic (open while the bond table is empty, encrypted link
// required once a bond exists) and ATT permissions are static, so
// milker_reboot::rebootCommandPermitted gates the write in the
// command path instead. A refused write is dropped silently (the
// protocol's no-NAK rule). See specs/006-reboot-command/spec.md.
BLEByteCharacteristic rebootCharacteristic(
    "9e731000-4b1e-4f6a-b3c2-1a5d8e0f720b",
    BLEWrite | BLEWriteWithoutResponse);

// ---------------------------------------------------------------------------
// State
// ---------------------------------------------------------------------------

static Actuator actuator;
static bool     fanOn = false;
static bool     lastActivityValid = false;
static uint32_t lastActivityMs = 0;
static uint32_t lastStatusMs = 0;

// Bench test state (USB serial; see the bench section below)
static bool     benchMode = false;    // bench mode active
static int8_t   fanOverride = -1;     // bench fan override: -1 auto, 0 off, 1 on
static uint8_t  lastStatus[14];
static bool     statusSentOnce = false;

#if VACUUM_SENSOR
static const uint8_t  SENSOR_ADDR = 0x6D;
// XGZP6847 pressure scale depends on the fitted part's range. This constant
// is for the -100..0 kPa gauge variant read as positive suction magnitude
// and MUST be checked against the actual part at bench bring-up.
static const float    SENSOR_KPA_PER_COUNT = 100.0f / 8388608.0f;
static uint16_t vacuumKpaX10 = 0;
static uint8_t  sensorState = 0;        // 0 idle, 1 converting
static uint32_t sensorStateMs = 0;
static bool     highDutyActive = false;
static uint32_t highDutyStartMs = 0;    // running-open detection timer
#endif

// ---------------------------------------------------------------------------
// Output helpers
// ---------------------------------------------------------------------------

// Mirror the pure state machine onto the pins. Channel B is switched
// enable-first: D11 LOW, then D13 selects the coil, then D11 HIGH, so
// the two coils can never overlap and a direction change is never made
// under drive. Unchanged outputs are not rewritten.
static Coil    pinCoil = COIL_OFF;
static uint8_t pinPump = 0;
static void syncOutputs() {
  if (actuator.coil() != pinCoil) {
    digitalWrite(PIN_VALVE, LOW);
    if (actuator.coil() != COIL_OFF) {
      digitalWrite(PIN_VALVE_DIR,
                   actuator.coil() == COIL_SUCTION ? HIGH : LOW);
      digitalWrite(PIN_VALVE, HIGH);
    }
    pinCoil = actuator.coil();
  }
  if (actuator.pumpActual() != pinPump) {
    pinPump = actuator.pumpActual();
    analogWrite(PIN_PUMP, (int)((uint16_t)pinPump * 255 / 100));
  }
}

static void setFan(bool on) {
  if (on == fanOn) return;
  fanOn = on;
  // Relay module with HIGH-level trigger; the fan's +12V lead runs
  // through the NC contact, so LOW releases the relay (fan on) and
  // HIGH energizes it (fan off).
  digitalWrite(PIN_FAN, on ? LOW : HIGH);
}

// The one safe-state path (OTA transitions, overflow): active release
// if vacuum may be trapped, else all off immediately. Never a bare
// coils-off presented as a release.
static void forceSafeState(uint32_t now) {
  actuator.inhibitOutputs(now);
  syncOutputs();
}

// ---------------------------------------------------------------------------
// Firmware identity + signed BLE-staged update (spec 002)
//
// Route: EdgeLab transfers a signed raw RA4M1 .bin over BLE in <=64-byte
// chunks, staged in bridge SPIFFS; APPLY self-programs it (upper-flash
// staging, re-hash, RAM copy-down, NVIC reset; see otaHookApply). The
// stock bridge apply is never used (its reset leaves the MCU in the
// SAM-BA bootloader, proven 2026-12-15) and the no-path OTAUpdate forms
// that update the ESP32 bridge are forbidden. No rollback: USB reflash
// is the recovery path, and power loss during copy-down can need it.
//
// Default builds cannot do any of this: MILKER_OTA_PUBLIC_KEY_HEX is empty
// and MILKER_OTA_BRIDGE_FS_VERIFIED is 0, so the adapter below is not
// compiled in and BEGIN is refused ERR_UNCONFIGURED. See
// milker_identity.h for the owner key gate and the hardware proofs that
// must be on record before the gate opens.
// ---------------------------------------------------------------------------

static uint8_t otaPublicKey[64];
static bool otaKeyParsed = false;
static bool otaKeyPresent = false;

static bool otaConfigured() {
  if (!otaKeyParsed) {
    otaKeyPresent =
        milker_ota::parsePublicKeyHex(MILKER_OTA_PUBLIC_KEY_HEX, otaPublicKey);
    otaKeyParsed = true;
  }
  return otaKeyPresent && (MILKER_OTA_BRIDGE_FS_VERIFIED != 0);
}

#if MILKER_OTA_BRIDGE_FS_VERIFIED
static const char *OTA_STAGED_PATH = "/milker-update.bin";
static bool otaBridgeStarted = false;
static uint32_t otaStagedBytes = 0;  // bytes storage accepted this transfer

// One-time bridge bring-up for update work, in loop() context. modem.begin()
// inside these calls is a no-op once BLE has started the shared modem, so
// this does not soft-reset the radio. SPIFFS is mounted WITH
// format-on-fault, exactly as the stock bridge OTA begin does (bridge
// 0.5.1+: "enable spiffs formatOnFail by default"). Measured 2026-12-15 on
// the real unit (bridge 0.5.2): the 512 KiB SPIFFS partition was
// unformatted, mount(false) failed (-10025) and, because the core modem
// parser cannot parse an ERROR reply (RESULT_ERROR is defined as "OK\r\n"),
// burned the full 10 s modem timeout; format-on-fault formatted in 5.2 s
// and every later mount took 7 ms. Certs and NVS are separate partitions,
// so formatting SPIFFS cannot touch them. Without this, OTA can never work
// on a fresh unit.
static bool otaBridgeStart() {
  if (otaBridgeStarted) return true;
  WiFiFileSystem fs;
  fs.mount(true);
  if (!SATSE.begin()) return false;
  otaBridgeStarted = true;
  return true;
}

static bool otaHookVerify(void *, const uint8_t digest[32],
                          const uint8_t sig[64]) {
  if (!otaBridgeStart()) return false;
  // Bridge-executed P-256 verify: SHA-256(manifest), r||s, X||Y.
  return SATSE.ecdsaVerify(digest, sig, otaPublicKey) == 1;
}

static bool otaHookStore(void *, uint32_t offset, const uint8_t *data,
                         uint8_t len) {
  if (!otaBridgeStart()) return false;
  WiFiFileSystem fs;
  // Exact stock-core syntax (WiFiFileSystem.cpp): AT+FS=0,<op>,<name>,<size>
  // then the raw bytes via modem.passthrough. Chunks are <=64 bytes, under
  // the bridge's <=255-byte size truncation. Offset 0 uses WRITE
  // (create/truncate, so a stale staged file can never be extended or
  // applied), later chunks APPEND. The core exposes no usable delete, so
  // abort/failure cleanup is state-side: APPLY requires a fresh verified
  // transfer in this boot. This call blocks on the bridge reply (modem
  // timeout 10 s worst case) with outputs already inhibited and safe;
  // that is the honest cost of the AT transport, and why chunks stay small
  // and this never runs in a BLE callback.
  int op = (offset == 0) ? WIFI_FILE_WRITE : WIFI_FILE_APPEND;
  if (fs.writefile(OTA_STAGED_PATH, (const char *)data, len, op) != len) {
    return false;
  }
  otaStagedBytes = offset + len;
  return true;
}

// Cheap staged-size proof before the one-way door. The bridge +FS handler
// only errors when file.write() returns 0, so a partial write on a full
// filesystem would still answer OK; reading the last byte and the EOF
// catches truncation/extension without a full readback. (Full binary-exact
// readback was hardware-proven 2026-12-15; FINISH already hashes the bytes
// received.)
static bool otaStagedSizeOk() {
  if (otaStagedBytes == 0) return false;
  for (int i = 0; i < 2; i++) {
    uint32_t off = i == 0 ? otaStagedBytes - 1 : otaStagedBytes;
    std::string res;
    modem.avoid_trim_results();
    if (!modem.write(DO_NOT_CHECK_CMD, res, "%s%d,%d,%s,%d,%d\r\n",
                     CMD_WRITE(_FILESYSTEM), 0, WIFI_FILE_READ,
                     OTA_STAGED_PATH, (int)off, 512)) {
      return false;
    }
    if (res.size() != (i == 0 ? 1u : 0u)) return false;
  }
  return true;
}

// ---- Self-programmed apply + self-reset (owner order 2026-12-15) --------
// The stock bridge apply is NOT used: bridge 0.5.2 (and 0.6.1, same code)
// double-pin-resets into the SAM-BA bootloader, flashes, then single
// pin-resets, and the new application never starts (proven 2026-12-15,
// boot-logger). Instead this firmware does what ArduinoOTA's Renesas
// storage does: copy the signed, hash-verified SPIFFS file into the upper
// half of the application flash, re-hash it there, then RAM-resident code
// erases/copies it down over the running image and NVIC_SystemReset()s.
// The stock bridge and the Arduino RA4M1 bootloader (0x0..0x4000) are
// never touched, so proven USB recovery (1200-baud touch + bossac) always
// remains, including after power loss mid-copy. Cost: OTA images and the
// running image must each fit 122880 bytes (milker_ota.h).
static const uint32_t OTA_APP_ADDR = 0x4000UL;
static const uint32_t OTA_STAGE_ADDR = 0x22000UL;  // 0x4000 + 122880
static flash_lp_instance_ctrl_t otaFlashCtrl;

extern "C" char __etext, __data_start__, __data_end__;

// RAM only: no flash code or constants may be touched here (the running
// image is being erased). Calls only the RAM flash driver and the CMSIS
// inline reset. Interrupts are already off.
MILKER_RAM_FUNC
static void otaCopyDownAndReset(uint32_t padded) {
  uint8_t buf[512];
  uint32_t blocks = (padded + 2047UL) / 2048UL;
  if (r_flash_lp_cf_erase(&otaFlashCtrl, 0x4000UL, blocks, 2048UL) ==
      FSP_SUCCESS) {
    for (uint32_t off = 0; off < padded; off += 512UL) {
      uint32_t n = padded - off < 512UL ? padded - off : 512UL;
      const volatile uint8_t *s =
          (const volatile uint8_t *)(0x22000UL + off);
      for (uint32_t i = 0; i < n; i++) buf[i] = s[i];
      if (r_flash_lp_cf_write(&otaFlashCtrl, (uint32_t)buf, 0x4000UL + off,
                              n) != FSP_SUCCESS) {
        break;  // reset anyway: bootloader/USB recovery, never run torn code here
      }
    }
  }
  // Direct SCB AIRCR reset: NVIC_SystemReset() is a flash function here
  // (RAM veneer to 0x4100 measured 2026-12-15), and that flash just changed.
  __DSB();
  *(volatile uint32_t *)0xE000ED0CUL = 0x05FA0004UL;
  __DSB();
  while (true) {}
}

static bool otaHookApply(void *, uint32_t imageSize,
                         const uint8_t imageSha256[32]) {
  if (imageSize == 0 || imageSize > milker_ota::MAX_IMAGE_SIZE ||
      imageSize != otaStagedBytes || !otaStagedSizeOk()) {
    return false;
  }
  // The running image must not reach into staging flash.
  uint32_t runningEnd = (uint32_t)&__etext +
                        (uint32_t)(&__data_end__ - &__data_start__);
  if (runningEnd > OTA_STAGE_ADDR) return false;

  // Quiesce BLE for the whole apply (shared modem UART; live-connection
  // apply was measured bad 2026-12-15). The host rescans for INFO.
  BLE.disconnect();
  delay(1000);
  flash_cfg_t cfg;
  memset(&cfg, 0, sizeof(cfg));
  cfg.data_flash_bgo = false;
  cfg.ipl = (BSP_IRQ_DISABLED);
  cfg.irq = FSP_INVALID_VECTOR;
  cfg.err_ipl = (BSP_IRQ_DISABLED);
  cfg.err_irq = FSP_INVALID_VECTOR;
  if (R_FLASH_LP_Open(&otaFlashCtrl, &cfg) != FSP_SUCCESS) return false;

  uint32_t padded = (imageSize + 7UL) & ~7UL;  // 8-byte flash write unit
  // Erase staging a block at a time (interrupts off only per block; code
  // flash cannot be fetched during program/erase).
  for (uint32_t a = OTA_STAGE_ADDR; a < OTA_STAGE_ADDR + padded; a += 2048UL) {
    __disable_irq();
    fsp_err_t r = r_flash_lp_cf_erase(&otaFlashCtrl, a, 1, 2048UL);
    __enable_irq();
    if (r != FSP_SUCCESS) return false;
  }
  // SPIFFS -> staging flash, 512-byte AT reads (binary-exact proven
  // 2026-12-15). Outputs are inhibited and safe for the whole apply.
  for (uint32_t off = 0; off < imageSize; off += 512UL) {
    uint32_t want = imageSize - off < 512UL ? imageSize - off : 512UL;
    std::string res;
    modem.avoid_trim_results();
    if (!modem.write(DO_NOT_CHECK_CMD, res, "%s%d,%d,%s,%d,%d\r\n",
                     CMD_WRITE(_FILESYSTEM), 0, WIFI_FILE_READ,
                     OTA_STAGED_PATH, (int)off, 512) ||
        res.size() != want) {
      return false;
    }
    uint8_t buf[512];
    memset(buf, 0xFF, sizeof(buf));
    memcpy(buf, res.data(), want);
    uint32_t n = (want + 7UL) & ~7UL;
    __disable_irq();
    fsp_err_t r =
        r_flash_lp_cf_write(&otaFlashCtrl, (uint32_t)buf, OTA_STAGE_ADDR + off, n);
    __enable_irq();
    if (r != FSP_SUCCESS) return false;
  }
  // Prove the staged flash bytes are the signed image, and that its vector
  // table points into RAM / itself, before the one-way door.
  uint8_t digest[32];
  milker_ota::sha256((const uint8_t *)OTA_STAGE_ADDR, imageSize, digest);
  if (memcmp(digest, imageSha256, 32) != 0) return false;
  uint32_t msp = *(const volatile uint32_t *)OTA_STAGE_ADDR;
  uint32_t reset = *(const volatile uint32_t *)(OTA_STAGE_ADDR + 4);
  if (msp < 0x20000000UL || msp > 0x20008000UL || !(reset & 1UL) ||
      (reset & ~1UL) < OTA_APP_ADDR ||
      (reset & ~1UL) >= OTA_APP_ADDR + imageSize) {
    return false;
  }
  __disable_irq();
  otaCopyDownAndReset(padded);  // never returns
  return true;
}
#else
// Gate closed: hooks that can never succeed, and BEGIN is refused before
// any of them could be reached anyway (configured is false).
static bool otaHookVerify(void *, const uint8_t[32], const uint8_t[64]) {
  return false;
}
static bool otaHookStore(void *, uint32_t, const uint8_t *, uint8_t) {
  return false;
}
static bool otaHookApply(void *, uint32_t, const uint8_t[32]) { return false; }
#endif

static milker_ota::Engine otaEngine(
    MILKER_FW_BUILD, otaConfigured(),
    milker_ota::Hooks{nullptr, otaHookVerify, otaHookStore, otaHookApply});

// Bounded command queue: the BLE callback only copies bytes; all protocol,
// crypto, storage, and apply work runs in loop(), one command per pass.
static const uint8_t OTA_QUEUE_DEPTH = 4;
static uint8_t otaQueue[OTA_QUEUE_DEPTH][milker_ota::MAX_UPDATE_WRITE];
static uint8_t otaQueueLen[OTA_QUEUE_DEPTH];
static uint8_t otaQueueHead = 0, otaQueueCount = 0;
static bool otaQueueOverflow = false;
static bool otaDisconnectPending = false;
static uint8_t lastUpdateStatus[24];
static bool updateStatusSentOnce = false;

static bool otaActivityPresent() {
  // BEGIN refused when active, releasing, or trapped (active() covers
  // all three, trapped hold included), or in bench mode.
  return actuator.active() || benchMode;
}

static void publishUpdateStatus() {
  uint8_t status[24];
  otaEngine.encodeStatus(status);
  if (!updateStatusSentOnce ||
      memcmp(status, lastUpdateStatus, sizeof(status)) != 0) {
    updateStatusCharacteristic.writeValue(status, sizeof(status));
    memcpy(lastUpdateStatus, status, sizeof(status));
    updateStatusSentOnce = true;
  }
}

// Loop-context update service: disconnect/overflow first, then at most one
// queued command, then the inactivity timeout. An accepted BEGIN safes the
// machine and releases the fan relay (fan on) in the same pass; the inhibit
// then holds pump/valve/pattern/bench outputs safe until a defined terminal
// transition (abort, failure, timeout, disconnect), and through APPLY for
// the rest of the boot. STOP stays allowed and never clears the inhibit.
static void serviceOta(uint32_t now) {
  if (otaDisconnectPending) {
    otaDisconnectPending = false;
    otaQueueCount = 0;
    otaQueueHead = 0;
    otaEngine.onDisconnect();
    forceSafeState(now);
  }
  if (otaQueueOverflow) {
    otaQueueOverflow = false;
    otaQueueCount = 0;
    otaQueueHead = 0;
    bool updating = otaEngine.inhibited();
    otaEngine.onQueueOverflow();
    // Spec 004: an overflow with no update in progress (for example
    // malformed UPDATE writes while idle or holding) must not force
    // the safe state and blow a trapped hold. Only an inhibited
    // update session is shut down this way.
    if (updating) forceSafeState(now);
  }
  if (otaQueueCount > 0) {
    bool wasInhibited = otaEngine.inhibited();
    otaEngine.handle(otaQueue[otaQueueHead], otaQueueLen[otaQueueHead], now,
                     otaActivityPresent());
    otaQueueHead = (uint8_t)((otaQueueHead + 1) % OTA_QUEUE_DEPTH);
    otaQueueCount--;
    if (otaEngine.inhibited() || wasInhibited) {
      // Accepted session, or a terminal transition out of one: outputs are
      // (re)asserted safe either way, outputs off or releasing,
      // and the fan relay released so the fan runs.
      forceSafeState(now);
      setFan(true);
    }
  }
  bool wasInhibited = otaEngine.inhibited();
  otaEngine.tick(now);
  if (wasInhibited && !otaEngine.inhibited()) forceSafeState(now);
  publishUpdateStatus();
}

// ---------------------------------------------------------------------------
// BLE authentication (spec 005) — glue between the ArduinoBLE stack's
// bond-storage/display callbacks and milker_bond.h. The stack calls
// storeIRK then storeLTK back-to-back with the same identity address
// when a pairing completes (its IDENTITY_ADDRESS handling), asks
// getIRKs to resolve resolvable private addresses and getLTK for the
// key on reconnect. Addresses are opaque here, in the stack's order.
// Persistence is the whole-image EEPROM write-through: a bond change
// happens once per completed pairing, and persisting inside the
// callback means a reset straight after pairing cannot lose it.
// ---------------------------------------------------------------------------

static milker_bond::BondStore bondStore;
static milker_bond::PairingWindow pairingWindow;
static bool pairableNow = false;  // last state pushed to the stack

static bool bondPersistenceAvailable() {
  return (uint32_t)milker_bond::IMAGE_SIZE <= (uint32_t)EEPROM.length();
}

static void persistBondStore() {
  if (!bondPersistenceAvailable()) return;  // pairing still works for
                                            // the session; bonds just
                                            // do not survive a reset
  uint8_t img[milker_bond::IMAGE_SIZE];
  uint16_t n = 0;
  if (!milker_bond::encodeImage(bondStore, img, sizeof(img), &n)) return;
  for (uint16_t i = 0; i < n; i++) EEPROM.update((int)i, img[i]);
}

static void loadBondStore() {
  if (!bondPersistenceAvailable()) return;
  uint8_t img[milker_bond::IMAGE_SIZE];
  for (uint16_t i = 0; i < milker_bond::IMAGE_SIZE; i++) {
    img[i] = EEPROM.read((int)i);
  }
  // Fail closed: a bad image leaves the store empty (decodeImage
  // clears first), so the first-run pairing window opens at boot.
  milker_bond::decodeImage(bondStore, img, milker_bond::IMAGE_SIZE);
}

static int bondCbStoreIrk(uint8_t *address, uint8_t *irk) {
  bondStore.upsertIrk(address, irk);
  persistBondStore();
  return 1;
}

static int bondCbStoreLtk(uint8_t *address, uint8_t *ltk) {
  bondStore.upsertLtk(address, ltk);
  persistBondStore();
  pairingWindow.onBondCompleted();  // a completed bond closes the window
  return 1;
}

static int bondCbGetLtk(uint8_t *address, uint8_t *ltk) {
  return bondStore.ltkFor(address, ltk) ? 1 : 0;
}

// OWNERSHIP CONTRACT (build 9 fix, root-caused 2026-12-22): the
// pinned stack's HCIClass::tryResolveAddress takes ownership of
// everything this callback returns and delete[]s the three arrays
// AND every per-entry buffer (HCI.cpp; the library's own
// EncryptedBatteryMonitor example allocates with new[] for the
// same reason). Builds 7/8 returned pointers to the static pools
// that used to live here; the stack delete[]d static memory on
// EVERY connection (tryResolveAddress runs from the ATT connect
// handler, bond table empty or not), corrupting the heap free
// list until an ATT discovery handler walked into a stomped
// attribute object and hard-faulted. That was the build 8
// connection fault. Everything returned here is therefore heap
// allocated, per entry, exactly as the example does; the stack
// frees it all. Counts are tiny (<= MAX_BONDS entries).
static int bondCbGetIrks(uint8_t *nIRKs, uint8_t **types,
                         uint8_t ***addrs, uint8_t ***irks) {
  uint8_t n = 0;
  for (uint8_t i = 0; i < bondStore.count(); i++) {
    if (bondStore.at(i).hasIrk) n++;
  }
  *nIRKs = n;
  *types = new uint8_t[n];
  *addrs = new uint8_t *[n];
  *irks = new uint8_t *[n];
  uint8_t k = 0;
  for (uint8_t i = 0; i < bondStore.count(); i++) {
    const milker_bond::BondRecord &r = bondStore.at(i);
    if (!r.hasIrk) continue;
    (*types)[k] = 0;  // the stack drops the identity address type
                      // on its way to this callback; type is
                      // trace-only in the pinned stack's path
    (*addrs)[k] = new uint8_t[6];
    memcpy((*addrs)[k], r.address, 6);
    (*irks)[k] = new uint8_t[16];
    memcpy((*irks)[k], r.irk, 16);
    k++;
  }
  return 1;
}

// Numeric-comparison code display: the bench serial is the device's
// only display. Printing here never blocks; the confirmation itself
// happens on the central (DisplayOnly association), so a pairing with
// no terminal attached still completes by the host's own dialog.
static void bondCbDisplayCode(uint32_t code) {
  Serial.print("PAIRING CODE ");
  char digits[7];
  digits[6] = '\0';
  for (int i = 5; i >= 0; i--) {
    digits[i] = (char)('0' + (code % 10));
    code /= 10;
  }
  Serial.print(digits);
  Serial.println(" - confirm on the host if it shows the same code.");
}

// Push the window state into the stack when it changes. Called from
// loop() and once in setup(); the library default is pairable, so the
// NO state is asserted explicitly, never assumed.
static void servicePairing(uint32_t now) {
  bool want = pairingWindow.isOpen(now);
  if (want != pairableNow) {
    pairableNow = want;
    BLE.setPairable(want ? Pairable::YES : Pairable::NO);
  }
}

// ---------------------------------------------------------------------------
// REBOOT command (spec 006) — an accepted request (BLE write that
// passes the gate, or the bench twin) safes the machine through
// forceSafeState and arms the sequencer; the reset fires from
// loop() once the machine is idle or the grace bound elapses.
// The sequence, once armed, is committed: a disconnect does not
// cancel it (disconnect safes the machine anyway).
// ---------------------------------------------------------------------------

static bool rebootBleRequested = false;  // set by onRebootWritten
static milker_reboot::RebootSequencer rebootSeq;

static void armReboot(uint32_t now) {
  forceSafeState(now);  // active release if trapped, else all off
  rebootSeq.arm(now);
}

static void serviceReboot(uint32_t now) {
  if (rebootBleRequested) {
    rebootBleRequested = false;
    // An OTA session owns resets while it runs (APPLY resets
    // itself), and the dynamic gate decides the rest. A dropped
    // request is silent by design (no-NAK rule).
    if (!otaEngine.inhibited() &&
        milker_reboot::rebootCommandPermitted(bondStore.count(),
                                              BLE.paired())) {
      armReboot(now);
    }
  }
  if (rebootSeq.armed() &&
      rebootSeq.shouldReset(now, actuator.active())) {
    NVIC_SystemReset();  // never returns; boot is outputs off
    while (true) {}
  }
}

// ---------------------------------------------------------------------------
// Fault capture (build 9) — a HardFault must name itself without a
// debugger. The core replaces the HardFault vector with its own
// print-and-spin Stacktrace_Handler during init; setup() replaces
// it again (the vector table is in RAM) with the handler below.
// The handler does plain stores only: it copies CFSR/HFSR/BFAR and
// the stacked LR/PC into a .noinit RAM slot (survives the reset,
// not startup-zeroed) and resets, returning the machine to its
// safe boot state. setup() then persists the record to EEPROM
// through milker_fault.h, and the bench `fault` command reads it
// back. Console only: the record is not on the BLE wire (INFO is
// a fixed 32-byte layout; see milker_fault.h).
// ---------------------------------------------------------------------------

struct FaultRamSlot {
  uint32_t magic;  // FAULT_RAM_MAGIC when a capture is pending
  milker_fault::FaultRecord rec;
  uint32_t bootCount;  // boots since the slot was last cold
};
static const uint32_t FAULT_RAM_MAGIC = 0x4D464C54;  // 'MFLT'
__attribute__((section(".noinit"))) static FaultRamSlot faultRam;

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
  while (true) {}
}

__attribute__((naked)) static void milkerHardFaultHandler() {
  __asm volatile(
      "tst lr, #4\n"
      "ite eq\n"
      "mrseq r0, msp\n"
      "mrsne r0, psp\n"
      "b milkerFaultCapture\n");
}

static void installFaultCapture() {
  uint32_t vtor = *(volatile uint32_t *)0xE000ED08;  // SCB->VTOR
  if (vtor == 0) return;  // no relocatable table; keep the core's
  uint32_t *table = (uint32_t *)vtor;
  table[3] = (uint32_t)&milkerHardFaultHandler;  // HardFault vector
}

static bool faultPersistenceAvailable() {
  return (uint32_t)(milker_fault::EEPROM_OFFSET +
                    milker_fault::RECORD_SIZE) <=
         (uint32_t)EEPROM.length();
}

// Called once from setup(): count the boot, and if the RAM slot
// holds a capture, persist it to EEPROM with the next count.
static void persistFaultRecord() {
  if (faultRam.magic != FAULT_RAM_MAGIC) {
    faultRam.bootCount = 0;
  }
  faultRam.bootCount++;
  if (faultRam.magic != FAULT_RAM_MAGIC) return;
  if (faultPersistenceAvailable()) {
    uint8_t img[milker_fault::RECORD_SIZE];
    for (uint16_t i = 0; i < milker_fault::RECORD_SIZE; i++) {
      img[i] = EEPROM.read((int)(milker_fault::EEPROM_OFFSET + i));
    }
    milker_fault::FaultRecord prev;
    uint8_t count = 1;
    if (milker_fault::decodeRecord(img, prev) && prev.count < 255) {
      count = (uint8_t)(prev.count + 1);
    }
    faultRam.rec.count = count;
    milker_fault::encodeRecord(faultRam.rec, img);
    for (uint16_t i = 0; i < milker_fault::RECORD_SIZE; i++) {
      EEPROM.update((int)(milker_fault::EEPROM_OFFSET + i), img[i]);
    }
  }
  faultRam.magic = 0;  // persisted (or nowhere to persist); spent
}

static void printFaultRecord() {
  Serial.print("FAULT CAPTURE vector=");
  uint32_t vtor = *(volatile uint32_t *)0xE000ED08;
  uint32_t installed = vtor ? ((uint32_t *)vtor)[3] : 0;
  Serial.print(installed == (uint32_t)&milkerHardFaultHandler
                   ? "milker"
                   : "core");
  Serial.print(" boots=");
  Serial.print((unsigned long)faultRam.bootCount);
  if (!faultPersistenceAvailable()) {
    Serial.println(" eeprom=unavailable");
    return;
  }
  uint8_t img[milker_fault::RECORD_SIZE];
  for (uint16_t i = 0; i < milker_fault::RECORD_SIZE; i++) {
    img[i] = EEPROM.read((int)(milker_fault::EEPROM_OFFSET + i));
  }
  milker_fault::FaultRecord rec;
  if (!milker_fault::decodeRecord(img, rec)) {
    Serial.println(" record=none");
    return;
  }
  Serial.print(" count=");
  Serial.print((unsigned)rec.count);
  Serial.print(" build=");
  Serial.print((unsigned long)rec.build);
  Serial.print(" CFSR=0x");
  Serial.print(rec.cfsr, HEX);
  Serial.print(" HFSR=0x");
  Serial.print(rec.hfsr, HEX);
  Serial.print(" BFAR=0x");
  Serial.print(rec.bfar, HEX);
  Serial.print(" PC=0x");
  Serial.print(rec.stackedPc, HEX);
  Serial.print(" LR=0x");
  Serial.println(rec.stackedLr, HEX);
}

static void clearFaultRecord() {
  if (!faultPersistenceAvailable()) {
    Serial.println("FAULT record=unavailable");
    return;
  }
  for (uint16_t i = 0; i < milker_fault::RECORD_SIZE; i++) {
    EEPROM.update((int)(milker_fault::EEPROM_OFFSET + i), 0);
  }
  Serial.println("FAULT RECORD CLEARED");
}

// ---------------------------------------------------------------------------
// Command application — the single internal command path. The BLE write
// callbacks and the serial bench test both land here, so clamping and
// dead-man feeding can never diverge between hosts. These functions only
// record intent + the dead-man timestamp; all ramping and interlock work
// happens in loop(), never here.
// ---------------------------------------------------------------------------

static void applyPumpCommand(uint8_t v) {
  if (otaEngine.inhibited()) { actuator.feed(millis()); return; }
  actuator.commandPump(v, millis());  // clamp; ignored during release
}

static void applyValveCommand(uint8_t v) {
  if (otaEngine.inhibited()) { actuator.feed(millis()); return; }
  actuator.commandValve(v, millis());  // unknown -> off, never suction
}

static void applyStopCommand() {
  // STOP stays allowed under the OTA inhibit and never clears it; it
  // never cancels a release in progress.
  actuator.commandStop(millis());
  syncOutputs();
}

// ---------------------------------------------------------------------------
// BLE write callbacks — thin wrappers over the command path above.
// ---------------------------------------------------------------------------

static void onPumpWritten(BLEDevice /*central*/, BLECharacteristic /*ch*/) {
  applyPumpCommand(pumpCharacteristic.value());
}

static void onValveWritten(BLEDevice /*central*/, BLECharacteristic /*ch*/) {
  applyValveCommand(valveCharacteristic.value());
}

static void onPatternWritten(BLEDevice /*central*/, BLECharacteristic /*ch*/) {
  if (otaEngine.inhibited()) { actuator.feed(millis()); return; }
  if (patternCharacteristic.valueLength() >= 4) {
    const uint8_t *b = patternCharacteristic.value();
    uint16_t period = (uint16_t)b[0] | ((uint16_t)b[1] << 8);
    uint16_t suction = (uint16_t)b[2] | ((uint16_t)b[3] << 8);
    actuator.commandPattern(period, suction, millis());
  }
}

static void onStopWritten(BLEDevice /*central*/, BLECharacteristic /*ch*/) {
  applyStopCommand();
}

// REBOOT write callback (spec 006): record the request and nothing
// else. No dead-man feed (a reboot write must never keep outputs
// alive), no policy or reset work in callback context; loop()
// services it through serviceReboot. (The flag itself is declared
// with the service, above the command-application section.)
static void onRebootWritten(BLEDevice /*central*/, BLECharacteristic /*ch*/) {
  rebootBleRequested = true;
}

// UPDATE write callback: copy into the bounded queue and return. No
// protocol, storage, crypto, or apply work happens in callback context.
static void onUpdateWritten(BLEDevice /*central*/, BLECharacteristic /*ch*/) {
  int n = updateCharacteristic.valueLength();
  if (n <= 0 || n > (int)milker_ota::MAX_UPDATE_WRITE ||
      otaQueueCount >= OTA_QUEUE_DEPTH) {
    otaQueueOverflow = true;
    return;
  }
  uint8_t slot = (uint8_t)((otaQueueHead + otaQueueCount) % OTA_QUEUE_DEPTH);
  memcpy(otaQueue[slot], updateCharacteristic.value(), (size_t)n);
  otaQueueLen[slot] = (uint8_t)n;
  otaQueueCount++;
}

static void onDisconnected(BLEDevice /*central*/) {
  actuator.disconnect(millis());  // release if trapped, else off now
  syncOutputs();
  otaDisconnectPending = true;               // session ends in loop()
}

// ---------------------------------------------------------------------------
// Optional vacuum sensor (non-blocking two-step read)
// ---------------------------------------------------------------------------

#if VACUUM_SENSOR
static void pollSensor(uint32_t now) {
  if (sensorState == 0) {
    // Trigger a combined pressure+temperature conversion (XGZP6847 reg 0x30).
    Wire.beginTransmission(SENSOR_ADDR);
    Wire.write(0x30);
    Wire.write(0x0A);
    if (Wire.endTransmission() == 0) {
      sensorState = 1;
      sensorStateMs = now;
    }
  } else if (elapsedMs(now, sensorStateMs) >= 10) {
    // Read the 24-bit pressure result starting at reg 0x06.
    Wire.beginTransmission(SENSOR_ADDR);
    Wire.write(0x06);
    Wire.endTransmission(false);
    if (Wire.requestFrom(SENSOR_ADDR, (uint8_t)3) == 3) {
      uint32_t raw = ((uint32_t)Wire.read() << 16) |
                     ((uint32_t)Wire.read() << 8) | (uint32_t)Wire.read();
      if (raw & 0x800000UL) raw |= 0xFF000000UL;  // sign-extend (not expected
      int32_t counts = (int32_t)raw;              // for a gauge part)
      float kpa = counts * SENSOR_KPA_PER_COUNT;
      if (kpa < 0.0f) kpa = -kpa;                 // suction magnitude
      vacuumKpaX10 = (uint16_t)(kpa * 10.0f + 0.5f);
    }
    sensorState = 0;
  }

  // Running-open protection: high duty sustained with (almost) no vacuum
  // means the line is open or disconnected. Latch and release actively
  // if trapped; never evaluated during a release (blow at 100% pump is
  // supposed to read no vacuum).
  if (!actuator.runningOpenLatched() && !actuator.releasing()) {
    if (actuator.pumpActual() >= 70 && vacuumKpaX10 < 20) {  // < 2.0 kPa
      if (!highDutyActive) { highDutyActive = true; highDutyStartMs = now; }
      if (elapsedMs(now, highDutyStartMs) > 3000) {
        highDutyActive = false;
        actuator.tripRunningOpen(now);
        syncOutputs();
      }
    } else {
      highDutyActive = false;
    }
  } else {
    highDutyActive = false;
  }
}
#endif

// ---------------------------------------------------------------------------
// Bench test — USB serial, no BLE host required.
//
// Send the line "test" to enter bench mode. While bench mode is active
// the dead-man window extends to BENCH_DEADMAN_MS (30 s) and any bench
// command refreshes it; if BLE is connected at the same time, bench
// mode is the dead-man source (the 30 s window governs). Bench commands
// go through the same apply* command path as BLE writes, and every
// interlock stays fully active. Exiting bench mode ("x") releases
// actively if vacuum may be trapped, else stops everything, and
// returns to BLE-only control. During a release only read-only "s"/"i"
// answer; every command is ignored, "x" included.
// ---------------------------------------------------------------------------

static const char *modeName(Mode m) {
  return m == MODE_SUCTION ? "suction" : m == MODE_BLOW ? "blow"
       : m == MODE_AUTO ? "auto" : "off";
}
static void printBenchStatus(uint32_t now) {
  Serial.print("STATUS pump=");
  Serial.print(actuator.pumpActual());
  Serial.print("% mode=");
  Serial.print(modeName(actuator.mode()));
  Serial.print(" coil=");
  Serial.print(actuator.coil() == COIL_SUCTION ? "suction"
             : actuator.coil() == COIL_BLOW ? "blow" : "off");
  Serial.print(" fan=");
  Serial.print(fanOn ? "on" : "off");
  Serial.print(" flags=0x");
  if (actuator.flags() < 16) Serial.print("0");
  Serial.print(actuator.flags(), HEX);
  Serial.print(" uptime=");
  Serial.print(now / 1000);
  Serial.println("s");
}

// Read-only identity line ("i"), answered in or out of bench mode. The
// firmware still prints nothing autonomously: this runs only on request.
static void printIdentity() {
  Serial.print("MILKER-UNO fw=");
  Serial.print(MILKER_FW_MAJOR); Serial.print(".");
  Serial.print(MILKER_FW_MINOR); Serial.print(".");
  Serial.print(MILKER_FW_PATCH);
  Serial.print(" build="); Serial.print((unsigned long)MILKER_FW_BUILD);
  uint8_t id[8];
  milker_ota::parseBuildId(MILKER_BUILD_ID, id);
  Serial.print(" buildId=");
  bool any = false;
  for (int i = 0; i < 8; i++) any = any || id[i] != 0;
  if (any) { for (int i = 0; i < 8; i++) Serial.write(id[i]); }
  else Serial.print("none");
  Serial.print(" target=0x23411002 protocol=2 updateProtocol=1 configured=");
  Serial.print(otaConfigured() ? "yes" : "no");
  Serial.print(" bonds=");
  Serial.println(bondStore.count());
}

static void printBenchHelp() {
  Serial.println("Commands (one per line):");
  Serial.println("  p N   pump duty 0-100 (clamped to 100, slewed)");
  Serial.println("  v 0   off/hold (both coils off, NO release)");
  Serial.println("  v 1   suction (red)   v 2   blow (yellow)");
  Serial.println("  v 3   auto suction-blow pattern (default 4s/2s)");
  Serial.println("  f 0   fan off       f 1   fan on (override until exit)");
  Serial.println("  pair        open the 180 s pairing window (a new host may bond)");
  Serial.println("  pair clear  wipe all bonds; next boot reopens the first-run window");
  Serial.println("  reboot      safe the machine and reset (spec 006; reopens the first-run window while no bonds exist)");
  Serial.println("  faulttest   bench-only: plant a synthetic fault capture and reset (build 9 plumbing proof)");
  Serial.println("  fault       print the last fault capture (works outside bench mode too)");
  Serial.println("  fault clear wipe the stored fault capture (outside bench mode too)");
  Serial.println("  s     print status now");
  Serial.println("  i     print firmware identity (read-only)");
  Serial.println("  x     release if trapped, else stop; exit bench mode");
}

static void handleBenchLine(const char *line) {
  if (!benchMode) {
    if (strcmp(line, "i") == 0) { printIdentity(); return; }
    if (strcmp(line, "fault") == 0) { printFaultRecord(); return; }
    if (strcmp(line, "fault clear") == 0) { clearFaultRecord(); return; }
    if (strcmp(line, "test") == 0) {
      benchMode = true;
      fanOverride = -1;
      actuator.feed(millis());
      Serial.println("BENCH MODE ON - interlocks active, dead-man 30 s. Send 's' for status.");
      printBenchHelp();
    }
    return;   // anything else outside bench mode is ignored
  }

  if (strcmp(line, "s") == 0 || strcmp(line, "i") == 0) {
    if (!actuator.releasing()) actuator.feed(millis());
    if (line[0] == 's') printBenchStatus(millis()); else printIdentity();
    return;
  }
  if (actuator.releasing()) {
    Serial.println("release in progress - commands ignored");
    return;
  }
  actuator.feed(millis());  // any other bench command refreshes dead-man

  if (strcmp(line, "x") == 0) {
    applyStopCommand();  // active release if trapped, else off now
    fanOverride = -1;
    benchMode = false;
    Serial.println(actuator.releasing()
        ? "Bench mode OFF - releasing trapped vacuum (2 s blow), then BLE control."
        : "Bench mode OFF - stopped; back to BLE control (750 ms dead-man).");
    return;
  }
  if (strcmp(line, "test") == 0) { printBenchHelp(); return; }
  if (otaEngine.inhibited() &&
      (line[0] == 'p' || line[0] == 'v' || line[0] == 'f')) {
    Serial.println("update in progress - outputs inhibited");
    return;
  }

  if (strcmp(line, "pair") == 0) {
    pairingWindow.openNow(millis());
    Serial.println("PAIRING WINDOW OPEN - 180 s. Pair from the host now; the window closes when a bond completes.");
    return;
  }
  if (strcmp(line, "pair clear") == 0) {
    bondStore.clear();
    persistBondStore();
    Serial.println("BONDS CLEARED - the next boot opens the first-run pairing window.");
    return;
  }
  if (strcmp(line, "reboot") == 0) {
    // Bench twin of the BLE REBOOT command (spec 006 R-6): bench
    // mode is physical presence, so no gate applies; an OTA
    // session still owns resets while it runs.
    if (otaEngine.inhibited()) {
      Serial.println("update in progress - reboot refused");
      return;
    }
    Serial.println("REBOOTING - outputs safed first, then reset.");
    armReboot(millis());
    return;
  }
  if (strcmp(line, "faulttest") == 0) {
    // Bench-only plumbing proof for the fault capture (build 9):
    // plant a synthetic record in the RAM slot exactly as the
    // handler would, then reset; after the boot, `fault` must
    // show it persisted. Physical presence only (bench mode).
    forceSafeState(millis());
    faultRam.rec.cfsr = 0x00008200;
    faultRam.rec.hfsr = 0x40000000;
    faultRam.rec.bfar = 0x20000000;
    faultRam.rec.stackedPc = 0x0000F001;
    faultRam.rec.stackedLr = 0x0000F005;
    faultRam.rec.build = MILKER_FW_BUILD;
    faultRam.rec.count = 0;
    faultRam.magic = FAULT_RAM_MAGIC;
    Serial.println("FAULTTEST - synthetic capture planted, resetting.");
    Serial.flush();
    NVIC_SystemReset();
    while (true) {}
  }
  if (line[0] == 'p' && line[1] == ' ' && line[2] >= '0' && line[2] <= '9') {
    // Strict numeric parse (spec 004): digits only to end of line,
    // saturating, so trailing junk is rejected and a long digit run
    // can never overflow atoi.
    int n = 0;
    bool strict = true;
    for (const char *c = line + 2; *c; c++) {
      if (*c < '0' || *c > '9') { strict = false; break; }
      if (n < 1000) n = n * 10 + (*c - '0');
    }
    if (!strict) {
      Serial.println("unknown command - send 'test' for help, 'x' to exit");
      return;
    }
    if (n > 100) n = 100;
    applyPumpCommand((uint8_t)n);       // clamps to MAX_PUMP_DUTY inside
    Serial.print("pump commanded ");
    Serial.print(n);
    Serial.println("%");
    return;
  }
  if (line[0] == 'v' && line[1] == ' ' &&
      line[2] >= '0' && line[2] <= '3' && line[3] == '\0') {
    applyValveCommand((uint8_t)(line[2] - '0'));
    Serial.print("valve ");
    Serial.println(modeName(actuator.mode()));
    return;
  }
  if (line[0] == 'f' && line[1] == ' ' &&
      (line[2] == '0' || line[2] == '1') && line[3] == '\0') {
    fanOverride = (int8_t)(line[2] - '0');
    Serial.println(line[2] == '1' ? "fan override ON" : "fan override OFF");
    return;
  }
  Serial.println("unknown command - send 'test' for help, 'x' to exit");
}

// Non-blocking line assembler with terminal echo: accumulates serial
// bytes into a line buffer and dispatches complete lines. Typed
// characters are echoed (screen and most terminals do not echo locally,
// so the firmware does it), backspace/delete edit the line, and a
// submitted line is terminated with CRLF before its response prints, so
// responses always start on a fresh line. Both CR and LF terminate a
// line; a CRLF pair counts once.
static void pollSerial() {
  static char lineBuf[24];
  static uint8_t lineLen = 0;
  static bool skipLF = false;
  static bool overlong = false;
  // Bounded RX work per loop pass (spec 004): a serial flood can
  // delay, never starve, the actuator tick. The rest waits in the
  // UART buffer for the next pass.
  for (unsigned budget = 16; budget && Serial.available() > 0; --budget) {
    char c = (char)Serial.read();
    if (c == '\r' || c == '\n') {
      if (c == '\n' && skipLF) { skipLF = false; continue; }
      skipLF = (c == '\r');
      if (overlong) {  // rejected whole, never truncated into a command
        overlong = false;
        lineLen = 0;
        Serial.print("\r\n");
      } else if (lineLen > 0) {
        Serial.print("\r\n");
        lineBuf[lineLen] = '\0';
        handleBenchLine(lineBuf);
        lineLen = 0;
      }
    } else if (c == '\b' || c == 0x7F) {
      skipLF = false;
      if (!overlong && lineLen > 0) { lineLen--; Serial.print("\b \b"); }
    } else if (c >= 32 && c < 127) {
      skipLF = false;
      if (lineLen < sizeof(lineBuf) - 1) {
        lineBuf[lineLen++] = c;
        Serial.write((uint8_t)c);
      } else {
        overlong = true;  // discard to the terminator, no echo
      }
    }
  }
}

// ---------------------------------------------------------------------------
// Setup
// ---------------------------------------------------------------------------

void setup() {
  // SAFE PIN INITIALIZATION - first code in setup(). The Renesas core's
  // pinMode RESETS a prior output latch (bench 2026-12-11: D12/D13
  // written HIGH before pinMode read back LOW), so nothing here relies
  // on a pre-pinMode write: enables are made outputs and driven LOW
  // first, then brakes and fan, and only then are the directions made
  // outputs and written explicitly AFTER pinMode (D12 HIGH, D13 LOW
  // with the enable low, so no coil is driven). Boot/reset is outputs
  // off with NO boot blow: power-loss trapped vacuum is a residual
  // hardware item (manual dump/relief), not something firmware guesses
  // at on power-up. Before setup() the pins float and the shield inputs
  // idle low; the fan relay is released, so the fan is ON.
  // A0, A1, A2, and A3 are never configured anywhere in this firmware.
  pinMode(PIN_PUMP, OUTPUT);
  digitalWrite(PIN_PUMP, LOW);
  analogWrite(PIN_PUMP, 0);
  pinMode(PIN_VALVE, OUTPUT);
  digitalWrite(PIN_VALVE, LOW);        // Channel B enable low first
  pinMode(PIN_PUMP_BRAKE, OUTPUT);
  digitalWrite(PIN_PUMP_BRAKE, LOW);
  pinMode(PIN_VALVE_BRAKE, OUTPUT);
  digitalWrite(PIN_VALVE_BRAKE, LOW);
  pinMode(PIN_FAN, OUTPUT);
  digitalWrite(PIN_FAN, LOW);          // relay released, fan ON
  pinMode(PIN_PUMP_DIR, OUTPUT);
  digitalWrite(PIN_PUMP_DIR, HIGH);    // explicitly AFTER pinMode
  pinMode(PIN_VALVE_DIR, OUTPUT);
  digitalWrite(PIN_VALVE_DIR, LOW);    // explicitly AFTER pinMode
  fanOn = true;   // fan is ON from boot (relay released); the fan logic
                  // in loop() holds it off only after full idle

  Serial.begin(115200);
  // No banner here: on the UNO R4 WiFi, opening the USB port does NOT
  // reset the board and the bridge exposes no attach event, so a
  // setup()-time banner would print once at flash time and never be
  // seen. The UART answers when spoken to: any command line gets a
  // response, and typed characters are echoed (see pollSerial).

#if VACUUM_SENSOR
  Wire.begin();
#endif

  // Retry radio bring-up instead of halting forever: a transient
  // BLE.begin() failure must not brick the device in setup(). This is
  // defensive only (OTA self-reset lives in otaHookApply). Outputs are
  // already safe and stay safe across retries.
  delay(500);  // let the bridge finish any OTA reply / UART re-begin
  {
    int attempts = 0;
    while (!BLE.begin()) {
      if (++attempts >= 5) {
        // Self-reset rather than halt forever. Outputs are safe.
        NVIC_SystemReset();
        while (true) {}
      }
      delay(1000);
    }
  }

  // Fault capture (build 9): take over the HardFault vector (the
  // core's print-and-spin handler was installed during init) and
  // persist any capture the previous boot left in the RAM slot.
  installFaultCapture();
  persistFaultRecord();

  // BLE authentication (spec 005): load the bond store, register the
  // storage and display callbacks, and assert the not-pairable state
  // before anything can connect (the library default is pairable).
  // The first-run pairing window opens only when no bonds exist.
  loadBondStore();
  BLE.setStoreIRK(bondCbStoreIrk);
  BLE.setStoreLTK(bondCbStoreLtk);
  BLE.setGetLTK(bondCbGetLtk);
  BLE.setGetIRKs(bondCbGetIrks);
  BLE.setDisplayCode(bondCbDisplayCode);
  BLE.setPairable(Pairable::NO);
  if (milker_bond::PairingWindow::bootWindowApplies(
          bondStore.count() == 0)) {
    pairingWindow.openNow(millis());
  }
  servicePairing(millis());

  BLE.setLocalName("MILKER-UNO");
  BLE.setAdvertisedService(strokerService);

  strokerService.addCharacteristic(capsCharacteristic);
  strokerService.addCharacteristic(pumpCharacteristic);
  strokerService.addCharacteristic(valveCharacteristic);
  strokerService.addCharacteristic(patternCharacteristic);
  strokerService.addCharacteristic(stopCharacteristic);
  strokerService.addCharacteristic(statusCharacteristic);
  strokerService.addCharacteristic(infoCharacteristic);
  strokerService.addCharacteristic(updateCharacteristic);
  strokerService.addCharacteristic(updateStatusCharacteristic);
  strokerService.addCharacteristic(rebootCharacteristic);
  BLE.addService(strokerService);

  // CAPS limits handshake: fixed for the life of the firmware build.
  uint8_t caps[7];
  encodeCaps(VACUUM_SENSOR != 0, caps);
  capsCharacteristic.writeValue(caps, sizeof(caps));

  // INFO identity: fixed for the life of the build, like CAPS.
  milker_ota::Identity identity;
  identity.major = MILKER_FW_MAJOR;
  identity.minor = MILKER_FW_MINOR;
  identity.patch = MILKER_FW_PATCH;
  identity.build = MILKER_FW_BUILD;
  milker_ota::parseBuildId(MILKER_BUILD_ID, identity.buildId);
  identity.configured = otaConfigured();
  uint8_t info[32];
  milker_ota::encodeInfo(identity, info);
  infoCharacteristic.writeValue(info, sizeof(info));
  publishUpdateStatus();

  pumpCharacteristic.setEventHandler(BLEWritten, onPumpWritten);
  valveCharacteristic.setEventHandler(BLEWritten, onValveWritten);
  patternCharacteristic.setEventHandler(BLEWritten, onPatternWritten);
  stopCharacteristic.setEventHandler(BLEWritten, onStopWritten);
  updateCharacteristic.setEventHandler(BLEWritten, onUpdateWritten);
  rebootCharacteristic.setEventHandler(BLEWritten, onRebootWritten);
  BLE.setEventHandler(BLEDisconnected, onDisconnected);

  actuator.feed(millis());
  lastActivityMs = millis(); lastActivityValid = true;  // boot fan tail

  if (!BLE.advertise()) {
    // Radio up but not advertising: self-reset rather than sit silent.
    delay(500);
    NVIC_SystemReset();
    while (true) {}
  }
}

// ---------------------------------------------------------------------------
// Main loop — fully non-blocking, no delay()
// ---------------------------------------------------------------------------

void loop() {
  BLE.poll();
  pollSerial();
  uint32_t now = millis();
  serviceOta(now);  // one queued update command max, between BLE polls
  bool connected = BLE.connected();
  now = millis();  // one sample after the library calls (spec 004)
  servicePairing(now);  // pairing window -> setPairable, on change only
  serviceReboot(now);   // spec 006: gate + safe + sequencer-driven reset

  // --- Actuator: release > lockouts/limits > host commands ----------------
  // Bench mode governs the dead-man window (30 s) whenever it is active;
  // otherwise 750 ms. The dead-man is armed unconditionally (spec 004):
  // expiry only acts when something is active, so a missed disconnect
  // callback or a link the library reports down can never leave outputs
  // running unfed. Idle expiry simply re-arms.
  actuator.tick(now, true,
                benchMode ? BENCH_DEADMAN_MS : DEADMAN_MS,
                otaEngine.inhibited());
  syncOutputs();

  // --- Fan: on during activity + 90 s cooldown tail -----------------------
  bool activity = actuator.pumpActual() > 0 || actuator.coil() != COIL_OFF;
  if (activity) { lastActivityMs = now; lastActivityValid = true; }
  bool fanWant = activity || !lastActivityValid ||
                 elapsedMs(now, lastActivityMs) < (int32_t)FAN_COOLDOWN_MS;
  if (fanOverride >= 0 && !actuator.releasing()) fanWant = (fanOverride != 0);
  if (otaEngine.inhibited() || actuator.releasing()) fanWant = true;
  setFan(fanWant);

#if VACUUM_SENSOR
  pollSensor(now);
#endif

  // --- STATUS notify: on change, and at least every 500 ms ----------------
  uint8_t status[14];
#if VACUUM_SENSOR
  actuator.encodeStatus(now, fanOn, vacuumKpaX10, status);
#else
  actuator.encodeStatus(now, fanOn, 0, status);
#endif

  bool changed = !statusSentOnce ||
                 memcmp(status, lastStatus, sizeof(status)) != 0;
  if (connected && (changed || elapsedMs(now, lastStatusMs) >= (int32_t)STATUS_PERIOD_MS)) {
    statusCharacteristic.writeValue(status, sizeof(status));
    memcpy(lastStatus, status, sizeof(status));
    statusSentOnce = true;
    lastStatusMs = now;
  }

  // Bench mode prints nothing on its own: status comes only when the
  // operator sends "s". (Periodic status, first as scrolling lines and
  // then as a one-line redraw, was removed at the operator's request.)
}
