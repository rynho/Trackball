#pragma once
#include <Arduino.h>
#include "USBCDC.h"
extern USBCDC USBSerial;
#define Serial USBSerial
#include <Preferences.h>

// ==========================================
// 1. Hardware Pin Map (ESP32-S2 Mini)
// ==========================================
constexpr uint8_t PIN_SCLK   = 3;
constexpr uint8_t PIN_MFIO   = 5;
constexpr uint8_t PIN_SDIO_A = 7;
constexpr uint8_t PIN_NCS_A  = 9;
constexpr uint8_t PIN_SDIO_B = 11;
constexpr uint8_t PIN_NCS_B  = 12;

constexpr uint8_t PIN_ENC_A  = 16;
constexpr uint8_t PIN_ENC_B  = 18;

constexpr uint8_t PIN_BTN_LR = 33; // Lower Right: Right Click
constexpr uint8_t PIN_BTN_UR = 35; // Upper Right: Tap=Forward / Hold=Back
constexpr uint8_t PIN_BTN_LL = 37; // Lower Left: Left Click
constexpr uint8_t PIN_BTN_UL = 39; // Upper Left: Middle Click

// Button Bitmasks
constexpr uint8_t BTN_MASK_LEFT    = (1 << 0);
constexpr uint8_t BTN_MASK_RIGHT   = (1 << 1);
constexpr uint8_t BTN_MASK_MIDDLE  = (1 << 2);
constexpr uint8_t BTN_MASK_BACK    = (1 << 3);
constexpr uint8_t BTN_MASK_FORWARD = (1 << 4);

// ==========================================
// 2. Presets & Multi-Axis Protocol Enum
// ==========================================
constexpr uint16_t CPI_PRESETS[]  = {800, 1200, 1600, 2400};
constexpr uint16_t POLL_PRESETS[] = {125, 500, 1000};
constexpr uint8_t  NUM_CPI        = 4;
constexpr uint8_t  NUM_POLL       = 3;

enum MultiAxisProto : uint8_t {
  PROTO_STD_MULTIAXIS = 0, // Standard HID Multi-Axis Controller (Usage 0x08)
  PROTO_SPACEMOUSE    = 1  // 3Dconnexion SpaceMouse compatible reports
};

// ==========================================
// 3. Persistent Configuration Struct (NVS)
// ==========================================
struct TrackballConfig {
  uint8_t  cpiIndex;        // 0..3 (default 1 = 1200 CPI)
  uint8_t  pollIndex;       // 0..2 (default 0 = 125 Hz) [Reboot required]
  uint8_t  multiAxisProto;  // 0=Std Multi-Axis, 1=SpaceMouse [Reboot required]
  uint8_t  defaultResMult;  // 1=High-Res 120x on boot, 0=Legacy [Reboot required]

  int16_t  encoderStep;     // High-res wheel ticks per ring detent (default 90)
  uint16_t twistGainQ8;     // Twist scroll sensitivity in Q8 (default 200)

  uint8_t  blendStartR10;   // Ratio r*10 where blend begins (default 10 -> 1.0)
  uint8_t  cursorZeroR10;   // Ratio r*10 where cursor hits 0% (default 18 -> 1.8)
  uint8_t  scrollFullR10;   // Ratio r*10 where scroll hits 100% (default 20 -> 2.0)

  uint8_t  ledStepA;        // Sensor A IR LED current step 0..25 (default 14)
  uint8_t  ledStepB;        // Sensor B IR LED current step 0..25 (default 15)

  uint8_t  modeToggleMask;  // Trackball button bitmask for 3DOF toggle (0=disabled)
  uint8_t  panModMask;      // Trackball button bitmask for 3DOF Pan shift (0=disabled)
  uint8_t  kbModsToggle;    // Recorded keyboard modifier mask for 3DOF toggle
  uint8_t  kbKeyToggle;     // Recorded keyboard HID keycode for 3DOF toggle
  uint8_t  kbModsPan;       // Recorded keyboard modifier mask for 3DOF Pan
  uint8_t  kbKeyPan;        // Recorded keyboard HID keycode for 3DOF Pan
};

// ==========================================
// 4. Runtime State & WebHID Command IDs
// ==========================================
struct SensorTelemetry {
  uint8_t frameAvgA, iqA, shutterA, ovfA;
  uint8_t frameAvgB, iqB, shutterB, ovfB;
  uint8_t ledStepA, ledStepB;
  bool    sleepEnabled;
};

struct DebouncedBtn {
  uint8_t pin;
  bool stable;
  bool lastRaw;
  uint32_t lastChangeMs;
  uint32_t pressStartMs;
  bool holdFired;
};

struct KinematicsOutput {
  int16_t dx;
  int16_t dy;
  int16_t vWheel;
  int16_t hWheel;
  int16_t tx, ty, tz;
  int16_t rx, ry, rz;
};

enum WebHidCmd : uint8_t {
  CMD_GET_CONFIG      = 0x00,
  CMD_SET_CPI         = 0x01,
  CMD_SET_3DOF_ACTIVE = 0x02,
  CMD_STAGE_POLL      = 0x03,
  CMD_SET_SCROLL_TUNE = 0x04, // encoderStep (int16) + twistGainQ8 (uint16)
  CMD_SET_BLEND_CURVE = 0x05, // blendStartR10, cursorZeroR10, scrollFullR10
  CMD_SET_LED_CURRENT = 0x06, // ledStepA, ledStepB
  CMD_SET_CHORDS      = 0x07, // modeToggleMask, panModMask, kbMods/Keys
  CMD_STAGE_BOOT_OPTS = 0x08, // multiAxisProto, defaultResMult [Reboot required]
  CMD_SET_TUNING_MODE = 0x10, // 1=Enter Tuning Bench (mute mouse), 0=Exit
  CMD_TUNING_SLEEP    = 0x11, // 1=Enable Sleep1/2/3, 0=Force Run Mode (in tuning)
  CMD_GET_TELEMETRY   = 0x12, // Request 64-byte optical sensor telemetry packet
  CMD_COMMIT_REBOOT   = 0x0F  // Save to NVS Preferences & restart ESP32-S2
};

extern TrackballConfig cfg;
extern TrackballConfig stagedCfg;
extern bool is3DofActive;
extern bool isPanModActive;
extern bool isTuningBenchMode;
extern bool tuningSleepEnabled;

void loadConfigFromNVS();
void saveStagedConfigToNVS();

void initUsbComposite();
uint8_t getResolutionMultiplier();
void applySensorCPI(uint8_t idx);
void applySensorLED(uint8_t stepA, uint8_t stepB);
void applySensorSleep(bool enable);
void restoreBurstInputs();
SensorTelemetry readSensorTelemetry();
