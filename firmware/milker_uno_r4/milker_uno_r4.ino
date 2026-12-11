/*
 * stroker_uno_r4.ino — Stroker Arduino Interface firmware
 *
 * Board:   Arduino UNO R4 WiFi (radio runs BLE only; WiFi is never started)
 * Library: ArduinoBLE
 *
 * Role: DUMB ACTUATOR + INTERLOCKS. All session / edging intelligence lives
 * in EdgeLab (the host app). This firmware applies commanded pump duty and
 * valve state, streams status, and enforces the soft limits below no matter
 * what the host sends. It has no arousal logic and no autonomous session
 * behavior; its only built-in pattern is the valve auto-cycle the host
 * configures through the PATTERN characteristic.
 *
 * Hardware: the UNO wears the official Arduino Motor Shield (L298P).
 * The shield's two H-bridge channels are the only power stages — the
 * stock ZX-017 controller, YF-15 timer, and trigger module are removed.
 * The 12V bus feeds the shield's Vin screw terminal; the UNO is powered
 * through the stack.
 *
 * Pin map (all shield functions are fixed by the shield's routing):
 *   D3  pump PWM   Shield Channel A PWM. analogWrite duty maps directly
 *                  to pump duty 0-100%. Firmware zeroes it first thing
 *                  in setup().
 *   D12 pump DIR   Channel A direction. Set HIGH once at init and never
 *                  touched again; direction is a bench-verified constant
 *                  (if the pump blows instead of sucks, flip this or swap
 *                  the motor leads).
 *   D9  pump BRAKE Channel A brake. Set LOW once at init (brake
 *                  released) and never touched again.
 *   D11 valve PWM  Shield Channel B PWM, driven as an on/off output:
 *                  255 = solenoid coil energized = valve applies vacuum,
 *                  0 = valve vents. 0 (vented) is the safe state and the
 *                  boot default.
 *   D13 valve DIR  Channel B direction. Set HIGH once at init, constant.
 *   D8  valve BRAKE Channel B brake. Set LOW once at init (released),
 *                  never touched again.
 *   D7  fan        Songle SRD-05VDC relay module IN pin (module jumper
 *                  set to HIGH-level trigger; VCC from UNO 5V, GND to
 *                  UNO GND). The fan's +12V lead runs through the
 *                  relay's NC contact (COM = +12V bus, NC = fan), so
 *                  D7 LOW = relay released = fan ON — the default and
 *                  the safe state: a dead or booting Arduino leaves the
 *                  fan running. D7 HIGH = relay energized = fan OFF
 *                  (hold-off, only when fully idle).
 *   A0             Shield Channel A current-sense output. NOT USED: the
 *                  owner declined pump current measurement. The pin is
 *                  left unconfigured (see README.md).
 *   A1             Shield Channel B current-sense output. NOT USED, and
 *                  must not be used as an input (the shield drives it).
 *   A4/A5          Optional I2C vacuum sensor (XGZP6847 class, 0x6D),
 *                  compiled in only when VACUUM_SENSOR is 1.
 *   A2             NOT USED for now. The minby EMG muscle-sensor board
 *                  is not connected in this build; EMG is a planned
 *                  future add-on on this pin. The pin is never
 *                  configured or read. STATUS bytes 10-11 (formerly the
 *                  EMG envelope field) are reserved and always 0, and
 *                  CAPS flag bit 0 is retired (always 0).
 *   A3             NOT USED. The CJMCU-36 / MPXV7002DP aux pressure
 *                  board was removed from the design; the pin is never
 *                  configured or read. STATUS bytes 12-13 (formerly the
 *                  aux pressure field) are reserved and always 0, and
 *                  CAPS flag bit 1 is retired (always 0).
 *
 * Soft limits (firmware-enforced, see README.md):
 *   MAX_PUMP_DUTY        85 %   commanded duty is clamped, never rejected
 *   SLEW                 50 percentage points per 100 ms, ramped in loop()
 *   MAX_PUMP_RUN_MS      180 s  continuous run at duty > 0, then forced
 *                        stop + PUMP_LOCKOUT_MS (15 s) lockout
 *   MAX_VALVE_APPLY_MS   20 s   continuous apply, then forced vent for at
 *                        least MIN_VALVE_VENT_MS (2 s)
 *   DEADMAN_MS           750 ms with no PUMP/VALVE/PATTERN/STOP write while
 *                        connected -> pump 0, valve vented. BLE disconnect
 *                        does the same, immediately.
 *
 * Identity + signed update (spec 002): INFO/UPDATE/UPDATE_STATUS
 * characteristics report the firmware identity and stage a signed raw
 * RA4M1 image over BLE into the ESP32-S3 bridge SPIFFS for the EXISTING
 * official Arduino bridge/bootloader to flash (no custom bootloader, no
 * WiFi, no credentials). Default builds are unconfigured (no public key,
 * bridge-filesystem hardware-proof gate closed) and refuse updates; see
 * milker_identity.h, milker_ota.h, and specs/002-.../spec.md. The
 * actuator protocol and behavior with no update in flight are unchanged.
 *
 * Bench test: USB serial at 115200 baud — send the line "test" to enter
 * bench mode and exercise the machine from the Serial Monitor with no
 * BLE host (see README.md, "Bench test"). Every interlock above stays
 * fully active in bench mode; the dead-man window extends to 30 s
 * while bench mode is active.
 */

#include <ArduinoBLE.h>

#include "milker_identity.h"
#include "milker_ota.h"

#if MILKER_OTA_BRIDGE_FS_VERIFIED
// Stock-core bridge adapters, compiled only behind the hardware-proof
// gate (milker_identity.h). OTAUpdate/WiFiFileSystem/SoftwareATSE are AT
// shims to the ESP32-S3 bridge over the same ModemClass singleton the BLE
// HCI transport uses, which is why update AT work runs in loop() between
// BLE polls and never inside a BLE callback.
#include <OTAUpdate.h>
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
static const uint8_t  PIN_VALVE       = 11; // D11, Channel B out (digital: HIGH apply / LOW vent)
static const uint8_t  PIN_VALVE_DIR   = 13; // D13, Channel B direction (const HIGH)
static const uint8_t  PIN_VALVE_BRAKE = 8;  // D8, Channel B brake (const LOW = released)
static const uint8_t  PIN_FAN   = 7;   // D7, relay IN: LOW = fan on, HIGH = fan off
// A0 (Channel A current sense) and A1 (Channel B current sense) are
// driven by the shield and are deliberately never configured or read.
// A2 is unused for now (EMG is a planned future add-on on that pin) and
// A3 is unused (aux pressure board removed); both are likewise never
// configured or read.

static const uint8_t  PROTOCOL_VERSION   = 1;
static const uint8_t  MAX_PUMP_DUTY      = 85;      // percent
static const uint32_t SLEW_PP_PER_100MS  = 50;      // percentage points
static const uint32_t MAX_PUMP_RUN_MS    = 180000;  // 180 s
static const uint32_t PUMP_LOCKOUT_MS    = 15000;   // 15 s
static const uint32_t MAX_VALVE_APPLY_MS = 20000;   // 20 s
static const uint32_t MIN_VALVE_VENT_MS  = 2000;    // 2 s
static const uint32_t DEADMAN_MS         = 750;     // ms
static const uint32_t BENCH_DEADMAN_MS   = 30000;   // bench-mode dead-man
static const uint32_t FAN_COOLDOWN_MS    = 90000;   // 90 s
static const uint32_t STATUS_PERIOD_MS   = 500;     // min notify interval

// Fault / flag bits (STATUS byte 3)
static const uint8_t FAULT_RUNNING_OPEN  = 0x01;  // sensor: no vacuum at high duty
static const uint8_t FAULT_PUMP_LOCKOUT  = 0x02;  // in post-overrun lockout
static const uint8_t FAULT_VALVE_FORCED  = 0x04;  // valve in forced-vent window
// Bit 3 (0x08) was the aux-pressure saturation flag; retired with the
// aux pressure board and never set.

// CAPS byte 6: channel-present flags
// Bit 0 (0x01) was the EMG-present flag; retired (EMG removed for now),
// always 0.
// Bit 1 (0x02) was the aux-pressure-present flag; retired, always 0.
static const uint8_t CAPS_FLAG_VACUUM  = 0x04;  // I2C vacuum (VACUUM_SENSOR)

// Valve modes (VALVE characteristic / STATUS byte 1)
static const uint8_t VALVE_VENT  = 0;
static const uint8_t VALVE_APPLY = 1;
static const uint8_t VALVE_AUTO  = 2;

// ---------------------------------------------------------------------------
// BLE GATT — fixed custom 128-bit UUIDs (see README.md for the full spec)
// ---------------------------------------------------------------------------

BLEService strokerService("9e731000-4b1e-4f6a-b3c2-1a5d8e0f7201");

// CAPS (read, 7 bytes): [0]=protocol version, [1]=max pump duty %,
// [2..3]=dead-man timeout ms (uint16 LE), [4..5]=max valve apply ms
// (uint16 LE), [6]=channel flags (bit0 retired/always 0, bit1
// retired/always 0, bit2 I2C vacuum sensor enabled)
BLECharacteristic capsCharacteristic(
    "9e731000-4b1e-4f6a-b3c2-1a5d8e0f7202", BLERead, 7);

// PUMP (write, 1 byte): commanded pump duty 0-100, clamped to MAX_PUMP_DUTY
BLEByteCharacteristic pumpCharacteristic(
    "9e731000-4b1e-4f6a-b3c2-1a5d8e0f7203", BLEWrite | BLEWriteWithoutResponse);

// VALVE (write, 1 byte): 0 = vent, 1 = apply, 2 = auto-cycle
BLEByteCharacteristic valveCharacteristic(
    "9e731000-4b1e-4f6a-b3c2-1a5d8e0f7204", BLEWrite | BLEWriteWithoutResponse);

// PATTERN (write, 4 bytes): [0..1]=cycle period ms (uint16 LE),
// [2..3]=apply-time ms (uint16 LE)
BLECharacteristic patternCharacteristic(
    "9e731000-4b1e-4f6a-b3c2-1a5d8e0f7205", BLEWrite | BLEWriteWithoutResponse, 4);

// STOP (write, any byte): pump 0 + vent + clear auto-cycle, immediate
BLEByteCharacteristic stopCharacteristic(
    "9e731000-4b1e-4f6a-b3c2-1a5d8e0f7206", BLEWrite | BLEWriteWithoutResponse);

// STATUS (notify, 14 bytes): [0]=pump duty actual %, [1]=valve state,
// [2]=fan state (0 off, 1 on), [3]=fault/flag bits, [4..7]=uptime s
// (uint32 LE), [8..9]=vacuum kPa x10 (uint16 LE, 0 when no sensor),
// [10..11]=reserved, always 0 (formerly EMG envelope),
// [12..13]=reserved, always 0 (formerly aux pressure)
BLECharacteristic statusCharacteristic(
    "9e731000-4b1e-4f6a-b3c2-1a5d8e0f7207", BLENotify, 14);

// INFO (read, exactly 32 bytes): firmware identity + update capability
// (spec 002; layout in milker_ota.h encodeInfo). Fixed for the build.
BLECharacteristic infoCharacteristic(
    "9e731000-4b1e-4f6a-b3c2-1a5d8e0f7208", BLERead, 32, true);

// UPDATE (write, max 72 bytes): signed-update commands, <=64-byte payloads.
// Both write flavors declared; EdgeLab uses write-with-response.
BLECharacteristic updateCharacteristic(
    "9e731000-4b1e-4f6a-b3c2-1a5d8e0f7209",
    BLEWrite | BLEWriteWithoutResponse, 72);

// UPDATE_STATUS (read, exactly 24 bytes): poll-only update state; no
// second notify characteristic.
BLECharacteristic updateStatusCharacteristic(
    "9e731000-4b1e-4f6a-b3c2-1a5d8e0f720a", BLERead, 24, true);

// ---------------------------------------------------------------------------
// State
// ---------------------------------------------------------------------------

static volatile uint32_t lastWriteMs = 0;  // last control write (dead-man)

static uint8_t  pumpCommanded = 0;    // clamped host command, 0..MAX_PUMP_DUTY
static float    pumpActualF   = 0.0f; // slewed duty actually on the pin
static uint8_t  pumpActual    = 0;    // pumpActualF rounded, for STATUS

static uint8_t  valveMode = VALVE_VENT;  // commanded mode
static bool     valveApplying = false;   // physical output right now
static uint16_t patternPeriodMs = 4000;  // auto-cycle defaults
static uint16_t patternApplyMs  = 2000;
static uint32_t autoStartMs     = 0;     // phase reference for auto-cycle

static uint32_t pumpRunStartMs  = 0;     // 0 = pump not running
static uint32_t lockoutUntilMs  = 0;     // pump overrun lockout deadline
static uint32_t applyStartMs    = 0;     // continuous-apply start, 0 = vented
static uint32_t forcedVentUntilMs = 0;   // valve forced-vent deadline

static bool     fanOn = false;
static uint32_t lastActivityMs = 0;

static uint8_t  faultFlags = 0;
static bool     runningOpenLatched = false;

static uint32_t lastRampMs = 0;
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
static uint32_t highDutyStartMs = 0;    // running-open detection timer
#endif

// ---------------------------------------------------------------------------
// Output helpers
// ---------------------------------------------------------------------------

static void setValveOutput(bool apply, uint32_t now = millis()) {
  valveApplying = apply;
  // Channel B is a pure on/off load and is driven with a plain digital
  // write, never the PWM timer; a solenoid has no use for duty control.
  // (The 2026-12-08 no-drive fault was not PWM or BLE: it was the
  // timestamp inversion below, bench-proven 2026-12-11.)
  digitalWrite(PIN_VALVE, apply ? HIGH : LOW);
  if (apply) {
    // Use the caller's loop timestamp, not a fresh millis() read. Work
    // after the loop captures `now` (BLE/OTA service included) can advance
    // the clock a few ms; recording a start a few ms in the future made
    // the unsigned elapsed subtraction wrap to ~49 days and forced an
    // immediate vent (bench-proven 2026-12-11: now=11023, applyStart=11027).
    // Default arg is only for de-energize callers (STOP/inhibit/sensor),
    // which clear the start and never record it.
    if (applyStartMs == 0) applyStartMs = now;
  } else {
    applyStartMs = 0;
  }
}

static void setFan(bool on) {
  if (on == fanOn) return;
  fanOn = on;
  // Relay module with HIGH-level trigger; the fan's +12V lead runs
  // through the NC contact, so LOW releases the relay (fan on) and
  // HIGH energizes it (fan off). Plain digital output, always driven.
  digitalWrite(PIN_FAN, on ? LOW : HIGH);
}

// Immediate safe state: pump target and actual to 0, valve vented, auto off.
// Used by STOP, the dead-man, and BLE disconnect.
static void forceSafeState() {
  pumpCommanded = 0;
  pumpActualF = 0.0f;
  pumpActual = 0;
  analogWrite(PIN_PUMP, 0);
  valveMode = VALVE_VENT;
  setValveOutput(false);
}

// ---------------------------------------------------------------------------
// Firmware identity + signed BLE-staged update (spec 002)
//
// Route: EdgeLab transfers a signed raw RA4M1 .bin over BLE in <=64-byte
// chunks; chunks are staged in the ESP32-S3 bridge SPIFFS through the
// stock core's +FS AT commands; APPLY hands the file to the stock bridge
// (OTAUpdate::update(path)), which flashes the RA4M1 in place through the
// existing official Arduino RA4M1 bootloader. There is no custom
// bootloader, no A/B slot, no rollback, and no WiFi: USB reflash is the
// recovery path, and power loss during apply can leave the board needing
// it. The no-path OTAUpdate forms update the ESP32 BRIDGE firmware and
// are forbidden here; only the path form is ever called.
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

// One-time bridge bring-up for update work, in loop() context. modem.begin()
// inside these calls is a no-op once BLE has started the shared modem, so
// this does not soft-reset the radio. SPIFFS is mounted WITHOUT
// format-on-fault: a mount fault must fail the update, never format the
// bridge filesystem.
static bool otaBridgeStart() {
  if (otaBridgeStarted) return true;
  WiFiFileSystem fs;
  fs.mount(false);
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
  return fs.writefile(OTA_STAGED_PATH, (const char *)data, len, op) == len;
}

static bool otaHookApply(void *) {
  OTAUpdate ota;
  // Path form ONLY: flashes the staged file to the RA4M1 through the stock
  // bridge and the existing Arduino bootloader. One-way door; reply and
  // timing behavior are part of the hardware proof. The no-path form would
  // update the ESP32 bridge and must never be called.
  return ota.update(OTA_STAGED_PATH) == OTAUpdate::OTA_ERROR_NONE;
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
static bool otaHookApply(void *) { return false; }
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
  return pumpCommanded != 0 || pumpActual != 0 || pumpActualF > 0.0f ||
         valveApplying || valveMode != VALVE_VENT || benchMode;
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
    forceSafeState();
  }
  if (otaQueueOverflow) {
    otaQueueOverflow = false;
    otaQueueCount = 0;
    otaQueueHead = 0;
    otaEngine.onQueueOverflow();
    forceSafeState();
  }
  if (otaQueueCount > 0) {
    bool wasInhibited = otaEngine.inhibited();
    otaEngine.handle(otaQueue[otaQueueHead], otaQueueLen[otaQueueHead], now,
                     otaActivityPresent());
    otaQueueHead = (uint8_t)((otaQueueHead + 1) % OTA_QUEUE_DEPTH);
    otaQueueCount--;
    if (otaEngine.inhibited() || wasInhibited) {
      // Accepted session, or a terminal transition out of one: outputs are
      // (re)asserted safe either way, auto-cycle cleared by forceSafeState,
      // and the fan relay released so the fan runs.
      forceSafeState();
      setFan(true);
    }
  }
  bool wasInhibited = otaEngine.inhibited();
  otaEngine.tick(now);
  if (wasInhibited && !otaEngine.inhibited()) forceSafeState();
  publishUpdateStatus();
}

// ---------------------------------------------------------------------------
// Command application — the single internal command path. The BLE write
// callbacks and the serial bench test both land here, so clamping and
// dead-man feeding can never diverge between hosts. These functions only
// record intent + the dead-man timestamp; all ramping and interlock work
// happens in loop(), never here.
// ---------------------------------------------------------------------------

static void applyPumpCommand(uint8_t v) {
  lastWriteMs = millis();
  if (otaEngine.inhibited()) return;  // update inhibit: outputs stay safe
  if (v > MAX_PUMP_DUTY) v = MAX_PUMP_DUTY;   // clamp, never reject
  pumpCommanded = v;
}

static void applyValveCommand(uint8_t v) {
  lastWriteMs = millis();
  if (otaEngine.inhibited()) return;  // update inhibit: outputs stay safe
  if (v > VALVE_AUTO) v = VALVE_VENT;         // unknown mode -> safe state
  valveMode = v;
  if (v == VALVE_AUTO) autoStartMs = millis();  // phase starts on mode entry
}

static void applyStopCommand() {
  lastWriteMs = millis();
  runningOpenLatched = false;               // STOP acknowledges the fault
  faultFlags &= ~FAULT_RUNNING_OPEN;
  forceSafeState();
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
  lastWriteMs = millis();
  if (otaEngine.inhibited()) return;  // PATTERN is inhibited too (spec 002)
  if (patternCharacteristic.valueLength() >= 4) {
    const uint8_t *b = patternCharacteristic.value();
    uint16_t period = (uint16_t)b[0] | ((uint16_t)b[1] << 8);
    uint16_t apply  = (uint16_t)b[0 + 2] | ((uint16_t)b[3] << 8);
    if (period < 100) period = 100;                       // sane floor
    if (apply > period) apply = period;                   // apply <= period
    if (apply > MAX_VALVE_APPLY_MS) apply = (uint16_t)MAX_VALVE_APPLY_MS;
    patternPeriodMs = period;
    patternApplyMs = apply;
    if (valveMode == VALVE_AUTO) autoStartMs = millis();  // restart phase
  }
}

static void onStopWritten(BLEDevice /*central*/, BLECharacteristic /*ch*/) {
  applyStopCommand();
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
  forceSafeState();                          // immediate, per spec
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
  } else if (now - sensorStateMs >= 10) {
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
  // means the line is open or disconnected. Stop, vent, latch the fault.
  if (!runningOpenLatched) {
    if (pumpActual >= 70 && vacuumKpaX10 < 20) {  // < 2.0 kPa
      if (highDutyStartMs == 0) highDutyStartMs = now;
      if (now - highDutyStartMs > 3000) {
        runningOpenLatched = true;
        faultFlags |= FAULT_RUNNING_OPEN;
        pumpCommanded = 0;
        valveMode = VALVE_VENT;
        setValveOutput(false);
      }
    } else {
      highDutyStartMs = 0;
    }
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
// interlock in loop() stays fully active. Exiting bench mode ("x")
// stops everything and returns to BLE-only control.
// ---------------------------------------------------------------------------

static void printBenchStatusText(uint32_t now) {
  Serial.print("STATUS pump=");
  Serial.print(pumpActual);
  Serial.print("% valve=");
  Serial.print(valveApplying ? "apply" : "vent");
  Serial.print(" fan=");
  Serial.print(fanOn ? "on" : "off");
  Serial.print(" faults=0x");
  if (faultFlags < 16) Serial.print("0");
  Serial.print(faultFlags, HEX);
  Serial.print(" uptime=");
  Serial.print(now / 1000);
  Serial.print("s");
}

// Full line, for the "s" command.
static void printBenchStatus(uint32_t now) {
  printBenchStatusText(now);
  Serial.println();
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
  Serial.print(" target=0x23411002 protocol=1 updateProtocol=1 configured=");
  Serial.println(otaConfigured() ? "yes" : "no");
}

static void printBenchHelp() {
  Serial.println("Commands (one per line):");
  Serial.println("  p N   pump duty 0-100 (clamped to 85, slewed)");
  Serial.println("  v 0   vent          v 1   apply vacuum");
  Serial.println("  f 0   fan off       f 1   fan on (override until exit)");
  Serial.println("  s     print status now");
  Serial.println("  i     print firmware identity (read-only)");
  Serial.println("  x     stop everything and exit bench mode");
}

static void handleBenchLine(const char *line) {
  if (!benchMode) {
    if (strcmp(line, "i") == 0) { printIdentity(); return; }
    if (strcmp(line, "test") == 0) {
      benchMode = true;
      fanOverride = -1;
      lastWriteMs = millis();
      Serial.println("BENCH MODE ON - interlocks active, dead-man 30 s. Send 's' for status.");
      printBenchHelp();
    }
    return;   // anything else outside bench mode is ignored
  }

  lastWriteMs = millis();   // any bench command refreshes the dead-man

  if (strcmp(line, "x") == 0) {
    applyStopCommand();                 // pump 0 + vent, immediate
    fanOverride = -1;
    benchMode = false;
    Serial.println("Bench mode OFF - stopped; back to BLE control (750 ms dead-man).");
    return;
  }
  if (strcmp(line, "test") == 0) { printBenchHelp(); return; }
  if (strcmp(line, "s") == 0) { printBenchStatus(millis()); return; }
  if (strcmp(line, "i") == 0) { printIdentity(); return; }
  if (otaEngine.inhibited() &&
      (line[0] == 'p' || line[0] == 'v' || line[0] == 'f')) {
    Serial.println("update in progress - outputs inhibited");
    return;
  }

  if (line[0] == 'p' && line[1] == ' ' && line[2] >= '0' && line[2] <= '9') {
    int n = atoi(line + 1);
    if (n > 100) n = 100;
    applyPumpCommand((uint8_t)n);       // clamps to MAX_PUMP_DUTY inside
    Serial.print("pump commanded ");
    Serial.print(n);
    Serial.println("%");
    return;
  }
  if (line[0] == 'v' && line[1] == ' ' &&
      (line[2] == '0' || line[2] == '1') && line[3] == '\0') {
    applyValveCommand((uint8_t)(line[2] - '0'));
    Serial.println(line[2] == '1' ? "valve apply" : "valve vent");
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
  while (Serial.available() > 0) {
    char c = (char)Serial.read();
    if (c == '\r' || c == '\n') {
      if (c == '\n' && skipLF) { skipLF = false; continue; }
      skipLF = (c == '\r');
      if (lineLen > 0) {
        Serial.print("\r\n");
        lineBuf[lineLen] = '\0';
        handleBenchLine(lineBuf);
        lineLen = 0;
      }
    } else if (c == '\b' || c == 0x7F) {
      skipLF = false;
      if (lineLen > 0) { lineLen--; Serial.print("\b \b"); }
    } else if (c >= 32 && c < 127) {
      skipLF = false;
      if (lineLen < sizeof(lineBuf) - 1) {
        lineBuf[lineLen++] = c;
        Serial.write((uint8_t)c);
      }
    }
  }
}

// ---------------------------------------------------------------------------
// Setup
// ---------------------------------------------------------------------------

void setup() {
  // SAFE PIN INITIALIZATION — the first code that runs in setup(),
  // before Serial, BLE, or anything else. Every output latch is written
  // BEFORE its pinMode, so no pin ever drives a stale level: the write
  // sets the output latch while the pin is still an input, and the
  // pinMode then connects that known level to the pin.
  //
  // Before setup() runs at all (reset, bootloader), the pins float as
  // inputs. During that window the loads are held at idle by the
  // hardware defaults: the motor shield's channel inputs idle low, so
  // the pump is off and both solenoid coils are released (sleeve
  // vented), and the fan relay is released, which puts the fan ON
  // through its NC contact. The states established here are the same
  // states, so there is no glitch at the hand-off:
  //
  //   D3  pump PWM    LOW   pump off
  //   D11 valve PWM   LOW   both coils de-energized, sleeve vented
  //   D12 pump DIR    HIGH  constant
  //   D13 valve DIR   HIGH  constant
  //   D9  pump BRAKE  LOW   released
  //   D8  valve BRAKE LOW   released
  //   D7  fan relay   LOW   relay released, fan ON
  //
  // A0, A1, A2, and A3 are never configured anywhere in this firmware.
  digitalWrite(PIN_PUMP, LOW);
  pinMode(PIN_PUMP, OUTPUT);
  analogWrite(PIN_PUMP, 0);
  digitalWrite(PIN_VALVE, LOW);
  pinMode(PIN_VALVE, OUTPUT);
  digitalWrite(PIN_PUMP_DIR, HIGH);
  pinMode(PIN_PUMP_DIR, OUTPUT);
  digitalWrite(PIN_VALVE_DIR, HIGH);
  pinMode(PIN_VALVE_DIR, OUTPUT);
  digitalWrite(PIN_PUMP_BRAKE, LOW);
  pinMode(PIN_PUMP_BRAKE, OUTPUT);
  digitalWrite(PIN_VALVE_BRAKE, LOW);
  pinMode(PIN_VALVE_BRAKE, OUTPUT);
  digitalWrite(PIN_FAN, LOW);
  pinMode(PIN_FAN, OUTPUT);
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

  if (!BLE.begin()) {
    // No radio: stay a safe, inert actuator. Outputs are already safe.
    while (true) { /* halt in safe state */ }
  }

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
  BLE.addService(strokerService);

  // CAPS limits handshake: fixed for the life of the firmware build.
  uint8_t caps[7];
  caps[0] = PROTOCOL_VERSION;
  caps[1] = MAX_PUMP_DUTY;
  caps[2] = (uint8_t)(DEADMAN_MS & 0xFF);
  caps[3] = (uint8_t)(DEADMAN_MS >> 8);
  caps[4] = (uint8_t)(MAX_VALVE_APPLY_MS & 0xFF);
  caps[5] = (uint8_t)((MAX_VALVE_APPLY_MS >> 8) & 0xFF);
  caps[6] = 0;   // bits 0 and 1 retired (always 0)
#if VACUUM_SENSOR
  caps[6] |= CAPS_FLAG_VACUUM;
#endif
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
  BLE.setEventHandler(BLEDisconnected, onDisconnected);

  lastRampMs = millis();
  lastWriteMs = millis();

  BLE.advertise();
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

  // --- Dead-man ------------------------------------------------------------
  // BLE mode: 750 ms without a control write while connected.
  // Bench mode: 30 s without a bench command, whether or not BLE is up;
  // whenever bench mode is active it is the dead-man source and its
  // 30 s window governs. Expiry safes the machine (pump 0, valve
  // vented); bench mode itself stays active until "x".
  uint32_t deadmanWindow = benchMode ? BENCH_DEADMAN_MS : DEADMAN_MS;
  if ((benchMode || connected) && (now - lastWriteMs > deadmanWindow)) {
    forceSafeState();
    lastWriteMs = now;  // re-arm; stays safe until the host writes again
  }

  // --- Pump target: interlocks gate the commanded duty --------------------
  bool lockout = (int32_t)(lockoutUntilMs - now) > 0;
  if (lockout) faultFlags |= FAULT_PUMP_LOCKOUT;
  else         faultFlags &= ~FAULT_PUMP_LOCKOUT;

  uint8_t pumpTarget = pumpCommanded;
  if (lockout || runningOpenLatched || otaEngine.inhibited()) pumpTarget = 0;

  // Max continuous run: 180 s at any duty > 0 -> stop + 15 s lockout.
  if (pumpActual > 0) {
    if (pumpRunStartMs == 0) pumpRunStartMs = now;
    if (now - pumpRunStartMs >= MAX_PUMP_RUN_MS) {
      pumpTarget = 0;
      pumpCommanded = 0;
      lockoutUntilMs = now + PUMP_LOCKOUT_MS;
      pumpRunStartMs = 0;
    }
  } else {
    pumpRunStartMs = 0;
  }

  // --- Slew limit: at most 50 percentage points per 100 ms ----------------
  uint32_t elapsed = now - lastRampMs;
  if (elapsed > 0) {
    float maxDelta = (float)SLEW_PP_PER_100MS * (float)elapsed / 100.0f;
    if (pumpActualF < (float)pumpTarget) {
      pumpActualF += maxDelta;
      if (pumpActualF > (float)pumpTarget) pumpActualF = (float)pumpTarget;
    } else if (pumpActualF > (float)pumpTarget) {
      pumpActualF -= maxDelta;
      if (pumpActualF < (float)pumpTarget) pumpActualF = (float)pumpTarget;
    }
    lastRampMs = now;
    uint8_t newActual = (uint8_t)(pumpActualF + 0.5f);
    if (newActual != pumpActual) {
      pumpActual = newActual;
      analogWrite(PIN_PUMP, (int)((uint16_t)pumpActual * 255 / 100));
    }
  }

  // --- Valve: mode logic, then the apply/vent interlocks ------------------
  bool wantApply = false;
  if (valveMode == VALVE_APPLY) {
    wantApply = true;
  } else if (valveMode == VALVE_AUTO && patternPeriodMs > 0) {
    uint32_t phase = (now - autoStartMs) % patternPeriodMs;
    wantApply = phase < patternApplyMs;
  }
  if (runningOpenLatched || otaEngine.inhibited()) wantApply = false;

  // Forced vent window after an over-long apply takes priority.
  if ((int32_t)(forcedVentUntilMs - now) > 0) {
    faultFlags |= FAULT_VALVE_FORCED;
    wantApply = false;
  } else {
    faultFlags &= ~FAULT_VALVE_FORCED;
  }

  if (wantApply && !valveApplying) {
    setValveOutput(true, now);
  } else if (!wantApply && valveApplying) {
    setValveOutput(false, now);
  }

  // Max continuous apply: 20 s, then forced vent for at least 2 s.
  if (valveApplying && applyStartMs != 0 &&
      (int32_t)(now - applyStartMs) >= (int32_t)MAX_VALVE_APPLY_MS) {
    setValveOutput(false, now);
    forcedVentUntilMs = now + MIN_VALVE_VENT_MS;
  }

  // --- Fan: on during activity + 90 s cooldown tail -----------------------
  // A bench fan override ("f 0" / "f 1") wins over the automatic logic
  // for as long as bench mode lasts; it is cleared on bench exit.
  bool activity = (pumpActual > 0) || valveApplying;
  if (activity) lastActivityMs = now;
  bool fanWant = activity || (now - lastActivityMs < FAN_COOLDOWN_MS);
  if (fanOverride >= 0) fanWant = (fanOverride != 0);
  if (otaEngine.inhibited()) fanWant = true;  // fan on through any update
  setFan(fanWant);

#if VACUUM_SENSOR
  pollSensor(now);
#endif

  // --- STATUS notify: on change, and at least every 500 ms ----------------
  uint8_t status[14];
  status[0] = pumpActual;
  status[1] = valveMode;
  status[2] = fanOn ? 1 : 0;
  status[3] = faultFlags;
  uint32_t uptime = now / 1000;
  status[4] = (uint8_t)(uptime & 0xFF);
  status[5] = (uint8_t)((uptime >> 8) & 0xFF);
  status[6] = (uint8_t)((uptime >> 16) & 0xFF);
  status[7] = (uint8_t)((uptime >> 24) & 0xFF);
#if VACUUM_SENSOR
  status[8] = (uint8_t)(vacuumKpaX10 & 0xFF);
  status[9] = (uint8_t)(vacuumKpaX10 >> 8);
#else
  status[8] = 0;
  status[9] = 0;
#endif
  status[10] = 0;   // reserved (formerly EMG envelope)
  status[11] = 0;   // reserved (formerly EMG envelope)
  status[12] = 0;   // reserved (formerly aux pressure)
  status[13] = 0;   // reserved (formerly aux pressure)

  bool changed = !statusSentOnce ||
                 memcmp(status, lastStatus, sizeof(status)) != 0;
  if (connected && (changed || now - lastStatusMs >= STATUS_PERIOD_MS)) {
    statusCharacteristic.writeValue(status, sizeof(status));
    memcpy(lastStatus, status, sizeof(status));
    statusSentOnce = true;
    lastStatusMs = now;
  }

  // Bench mode prints nothing on its own: status comes only when the
  // operator sends "s". (Periodic status, first as scrolling lines and
  // then as a one-line redraw, was removed at the operator's request.)
}
