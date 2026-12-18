#include <Arduino.h>
#include <Preferences.h>
#include "USB.h"
#include "Config.h"

TrackballConfig cfg;
TrackballConfig stagedCfg;
bool is3DofActive       = false;
bool isPanModActive     = false;
bool isTuningBenchMode  = false;
bool tuningSleepEnabled = false;

Preferences prefs;

void loadConfigFromNVS() {
  prefs.begin("trackball", true);
  cfg.cpiIndex       = prefs.getUChar("cpi", 1);
  cfg.pollIndex      = prefs.getUChar("poll", 0);
  cfg.multiAxisProto = prefs.getUChar("proto", PROTO_STD_MULTIAXIS);
  cfg.defaultResMult = prefs.getUChar("resMult", 1);
  cfg.encoderStep    = prefs.getShort("encStep", 90);
  cfg.twistGainQ8    = prefs.getUShort("twGain", 200);
  cfg.blendStartR10  = prefs.getUChar("bStart", 10);
  cfg.cursorZeroR10  = prefs.getUChar("cZero", 18);
  cfg.scrollFullR10  = prefs.getUChar("sFull", 20);
  cfg.ledStepA       = prefs.getUChar("ledA", 14);
  cfg.ledStepB       = prefs.getUChar("ledB", 15);
  cfg.modeToggleMask = prefs.getUChar("mTog", 0);
  cfg.panModMask     = prefs.getUChar("pMod", 0);
  cfg.kbModsToggle   = prefs.getUChar("kModT", 0);
  cfg.kbKeyToggle    = prefs.getUChar("kKeyT", 0);
  cfg.kbModsPan      = prefs.getUChar("kModP", 0);
  cfg.kbKeyPan       = prefs.getUChar("kKeyP", 0);
  prefs.end();
  stagedCfg = cfg;
}

void saveStagedConfigToNVS() {
  prefs.begin("trackball", false);
  prefs.putUChar("cpi", cfg.cpiIndex);
  prefs.putUChar("poll", stagedCfg.pollIndex);
  prefs.putUChar("proto", stagedCfg.multiAxisProto);
  prefs.putUChar("resMult", stagedCfg.defaultResMult);
  prefs.putShort("encStep", cfg.encoderStep);
  prefs.putUShort("twGain", cfg.twistGainQ8);
  prefs.putUChar("bStart", cfg.blendStartR10);
  prefs.putUChar("cZero", cfg.cursorZeroR10);
  prefs.putUChar("sFull", cfg.scrollFullR10);
  prefs.putUChar("ledA", cfg.ledStepA);
  prefs.putUChar("ledB", cfg.ledStepB);
  prefs.putUChar("mTog", cfg.modeToggleMask);
  prefs.putUChar("pMod", cfg.panModMask);
  prefs.putUChar("kModT", cfg.kbModsToggle);
  prefs.putUChar("kKeyT", cfg.kbKeyToggle);
  prefs.putUChar("kModP", cfg.kbModsPan);
  prefs.putUChar("kKeyP", cfg.kbKeyPan);
  prefs.end();
}

volatile int32_t encoderTicks = 0;
volatile uint8_t lastEncState = 0;
const int8_t QEM[16] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};

void IRAM_ATTR onEncoderISR() {
  uint8_t state = (digitalRead(PIN_ENC_A) << 1) | digitalRead(PIN_ENC_B);
  uint8_t idx = (lastEncState << 2) | state;
  encoderTicks += QEM[idx];
  lastEncState = state;
}

void initTrackballSystem() {
  initUsbComposite();
  USB.begin();
  loadConfigFromNVS();
  if (cfg.multiAxisProto == PROTO_SPACEMOUSE) {
    USB.VID(0x256F);
    USB.PID(0xC635);
  }
  initButtons();
  delay(50);

  bool okA = initPAW3805(PIN_NCS_A, PIN_SDIO_A, "Sensor A", cfg.ledStepA);
  bool okB = initPAW3805(PIN_NCS_B, PIN_SDIO_B, "Sensor B", cfg.ledStepB);
  if (okA && okB) {
    Serial.println("[SUCCESS] High-Res Trackball + Encoder + 4 Buttons Online.");
  } else {
    Serial.println("[CRITICAL] Sensor verification failed. System Halted.");
    while (1) delay(100);
  }

  applySensorCPI(cfg.cpiIndex);
}

void runTrackballCycle(uint32_t nowMs) {
  static uint8_t lastBtns = 0;
  uint8_t btns = updateButtonsAndChords(nowMs);

  noInterrupts();
  int32_t rawEnc = -encoderTicks;
  encoderTicks = 0;
  interrupts();

  int16_t s1_dx = 0, s1_dy = 0, s2_dx = 0, s2_dy = 0;
  readBothSensorsBurst(s1_dx, s1_dy, s2_dx, s2_dy);

  KinematicsOutput k = processKinematics(
    s1_dx, s1_dy, s2_dx, s2_dy, rawEnc, getResolutionMultiplier()
  );

  if (is3DofActive) {
    if (k.tx || k.ty || k.tz || k.rx || k.ry || k.rz) {
      send6DofReport(k.tx, k.ty, k.tz, k.rx, k.ry, k.rz);
    }
    if (btns != lastBtns) {
      sendMouseReport(btns, 0, 0, 0, 0);
      lastBtns = btns;
    }
  } else {
    if (k.dx || k.dy || k.vWheel || k.hWheel || btns != lastBtns) {
      sendMouseReport(btns, k.dx, k.dy, k.vWheel, k.hWheel);
      lastBtns = btns;
    }
  }
}

void setup() {
  Serial.begin(115200);
  initTrackballSystem();

  pinMode(PIN_SCLK, OUTPUT);
  pinMode(PIN_MFIO, OUTPUT);
  pinMode(PIN_NCS_A, OUTPUT);
  pinMode(PIN_NCS_B, OUTPUT);
  digitalWrite(PIN_SCLK, HIGH);
  digitalWrite(PIN_MFIO, LOW);
  digitalWrite(PIN_NCS_A, HIGH);
  digitalWrite(PIN_NCS_B, HIGH);

  pinMode(PIN_ENC_A, INPUT_PULLUP);
  pinMode(PIN_ENC_B, INPUT_PULLUP);
  lastEncState = (digitalRead(PIN_ENC_A) << 1) | digitalRead(PIN_ENC_B);
  attachInterrupt(digitalPinToInterrupt(PIN_ENC_A), onEncoderISR, CHANGE);
  attachInterrupt(digitalPinToInterrupt(PIN_ENC_B), onEncoderISR, CHANGE);

//  delay(50);
  restoreBurstInputs();
}

void loop() {
  static uint32_t lastTickUs = 0;
  if (micros() - lastTickUs >= (1000000UL / POLL_PRESETS[cfg.pollIndex])) {
    lastTickUs = micros();
    runTrackballCycle(millis());
  }
}
