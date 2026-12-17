#include <Arduino.h>
#include "USB.h"
#include "USBHID.h"

// ==========================================
// 1. Pin Configuration (ESP32-S2 Mini Layout)
// ==========================================
#define PIN_SCLK   3
#define PIN_MFIO   5

// Sensor A (90° East, 45° South)
#define PIN_SDIO_A 7
#define PIN_NCS_A  9

// Sensor B (90° West, 45° South)
#define PIN_SDIO_B 11
#define PIN_NCS_B  12

// Dedicated Scroll Ring Encoder
#define PIN_ENC_A  16
#define PIN_ENC_B  18

// Mouse Button Pins (Active-LOW)
#define PIN_BTN_LR 33 // Lower Right: Right Click
#define PIN_BTN_UR 35 // Upper Right: Forward (Tap) / Back (Hold) Macro
#define PIN_BTN_LL 37 // Lower Left:  Left Click
#define PIN_BTN_UL 39 // Upper Left:  Middle Click

// ==========================================
// 2. Sensor Registers & Tuning Constants
// ==========================================
#define REG_PROD_ID1      0x00
#define REG_PROD_ID2      0x01
#define REG_MOTION_STATUS 0x02
#define REG_DELTA_X_LO    0x03
#define REG_DELTA_Y_LO    0x04
#define REG_DELTA_X_HI    0x11
#define REG_DELTA_Y_HI    0x12

// Scroll & Encoder Tuning (Tuned for Windows "Lines to scroll" = 1)
const int16_t ENCODER_HI_RES_STEP = 90;
const int32_t HI_RES_GAIN_Q8      = 200;
const bool    INVERT_ENCODER      = true;

// Button Debounce & Macro Timing
const uint32_t DEBOUNCE_MS       = 15;
const uint32_t HOLD_THRESHOLD_MS = 300;

// ==========================================
// 3. Pure High-Res 5-Button Mouse HID Descriptor
// ==========================================
#define REPORT_ID_MOUSE 0x01

static const uint8_t mouse_hid_descriptor[] = {
  0x05, 0x01,        // Usage Page (Generic Desktop Ctrls)
  0x09, 0x02,        // Usage (Mouse)
  0xA1, 0x01,        // Collection (Application)
  0x85, REPORT_ID_MOUSE,
  0x09, 0x01,        //   Usage (Pointer)
  0xA1, 0x00,        //   Collection (Physical)
  // 5 Buttons (Left, Right, Middle, Back, Forward)
  0x05, 0x09,        //     Usage Page (Button)
  0x19, 0x01,        //     Usage Minimum (0x01)
  0x29, 0x05,        //     Usage Maximum (0x05)
  0x15, 0x00,        //     Logical Minimum (0)
  0x25, 0x01,        //     Logical Maximum (1)
  0x95, 0x05,        //     Report Count (5)
  0x75, 0x01,        //     Report Size (1)
  0x81, 0x02,        //     Input (Data,Var,Abs)
  0x95, 0x01,        //     Report Count (1)
  0x75, 0x03,        //     Report Size (3)
  0x81, 0x03,        //     Input (Const,Var,Abs)
  // X and Y Axes (16-bit signed)
  0x05, 0x01,        //     Usage Page (Generic Desktop Ctrls)
  0x09, 0x30,        //     Usage (X)
  0x09, 0x31,        //     Usage (Y)
  0x16, 0x01, 0x80,  //     Logical Minimum (-32767)
  0x26, 0xFF, 0x7F,  //     Logical Maximum (32767)
  0x75, 0x10,        //     Report Size (16)
  0x95, 0x02,        //     Report Count (2)
  0x81, 0x06,        //     Input (Data,Var,Rel)
  // High-Res Vertical Wheel Collection (Resolution Multiplier 0x48)
  0xA1, 0x02,        //     Collection (Logical)
  0x09, 0x48,        //       Usage (Resolution Multiplier)
  0x15, 0x00,        //       Logical Minimum (0)
  0x25, 0x01,        //       Logical Maximum (1)
  0x35, 0x01,        //       Physical Minimum (1)
  0x45, 0x78,        //       Physical Maximum (120)
  0x75, 0x02,        //       Report Size (2)
  0x95, 0x01,        //       Report Count (1)
  0xB1, 0x02,        //       Feature (Data,Var,Abs)
  0x75, 0x06,        //       Report Size (6)
  0x95, 0x01,        //       Report Count (1)
  0xB1, 0x03,        //       Feature (Const,Var,Abs)
  0x09, 0x38,        //       Usage (Wheel)
  0x16, 0x01, 0x80,  //       Logical Minimum (-32767)
  0x26, 0xFF, 0x7F,  //       Logical Maximum (32767)
  0x35, 0x00,        //       Physical Minimum (0)
  0x45, 0x00,        //       Physical Maximum (0)
  0x75, 0x10,        //       Report Size (16)
  0x95, 0x01,        //       Report Count (1)
  0x81, 0x06,        //       Input (Data,Var,Rel)
  0xC0,              //     End Collection (Logical)
  0xC0,              //   End Collection (Physical)
  0xC0               // End Collection (Application)
};

// ==========================================
// 4. Report Struct & USB HID Device Class
// ==========================================
typedef struct __attribute__((packed)) {
  uint8_t buttons;
  int16_t x;
  int16_t y;
  int16_t wheel;
} HiResMouseReport;

class HiResTrackballDevice : public USBHIDDevice {
public:
  USBHID hid;
  uint8_t resolutionMultiplier = 1;

  HiResTrackballDevice() {
    static bool initialized = false;
    if (!initialized) {
      initialized = true;
      hid.addDevice(this, sizeof(mouse_hid_descriptor));
    }
  }

  void begin() {
    hid.begin();
  }

  uint16_t _onGetDescriptor(uint8_t* buffer) override {
    memcpy(buffer, mouse_hid_descriptor, sizeof(mouse_hid_descriptor));
    return sizeof(mouse_hid_descriptor);
  }

  void _onSetFeature(uint8_t report_id, const uint8_t* buffer, uint16_t len) override {
    if (report_id == REPORT_ID_MOUSE && len >= 1) {
      resolutionMultiplier = buffer[0] & 0x03;
    }
  }

  uint16_t _onGetFeature(uint8_t report_id, uint8_t* buffer, uint16_t len) override {
    if (report_id == REPORT_ID_MOUSE && len >= 1) {
      buffer[0] = resolutionMultiplier;
      return 1;
    }
    return 0;
  }

  void sendMouse(uint8_t buttons, int16_t x, int16_t y, int16_t wheel) {
    if (!hid.ready()) return;
    HiResMouseReport report = {buttons, x, y, wheel};
    hid.SendReport(REPORT_ID_MOUSE, &report, sizeof(report));
  }
};

HiResTrackballDevice Trackball;

// ==========================================
// 5. State Variables, ISRs & Setup
// ==========================================
#define HID_BTN_LEFT    (1 << 0)
#define HID_BTN_RIGHT   (1 << 1)
#define HID_BTN_MIDDLE  (1 << 2)
#define HID_BTN_BACK    (1 << 3)
#define HID_BTN_FORWARD (1 << 4)

volatile int32_t encoderTicks = 0;
volatile uint8_t lastEncState = 0;
const int8_t QEM[16] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};

void IRAM_ATTR onEncoderISR() {
  uint8_t state = (digitalRead(PIN_ENC_A) << 1) | digitalRead(PIN_ENC_B);
  uint8_t idx = (lastEncState << 2) | state;
  encoderTicks += QEM[idx];
  lastEncState = state;
}

struct DebouncedButton {
  uint8_t pin;
  bool stableState;
  bool lastRawState;
  uint32_t lastDebounceTime;
  uint32_t pressStartTime;
  bool holdActionTriggered;
};

DebouncedButton btnLL = {PIN_BTN_LL, false, false, 0, 0, false};
DebouncedButton btnLR = {PIN_BTN_LR, false, false, 0, 0, false};
DebouncedButton btnUL = {PIN_BTN_UL, false, false, 0, 0, false};
DebouncedButton btnUR = {PIN_BTN_UR, false, false, 0, 0, false};

uint8_t lastSentButtons = 0;
uint8_t macroPulseButtons = 0;

// Function Signatures
void writeRegister(uint8_t ncsPin, uint8_t sdioPin, uint8_t reg, uint8_t data);
uint8_t readRegister(uint8_t ncsPin, uint8_t sdioPin, uint8_t reg);
bool initPAW3805(uint8_t ncsPin, uint8_t sdioPin, const char* sensorName, uint8_t ledStep);
void readSensorDeltas(uint8_t ncsPin, uint8_t sdioPin, int16_t &dx, int16_t &dy);
void readBurst4Bytes(uint8_t ncsPin, uint8_t sdioPin, int16_t &dx, int16_t &dy);
void readBothSensorsBurst(int16_t &s1_dx, int16_t &s1_dy, int16_t &s2_dx, int16_t &s2_dy);
bool updateButton(DebouncedButton &btn);

void setup() {
  Serial.begin(115200);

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

  pinMode(PIN_BTN_LL, INPUT_PULLUP);
  pinMode(PIN_BTN_UL, INPUT_PULLUP);
  pinMode(PIN_BTN_LR, INPUT_PULLUP);
  pinMode(PIN_BTN_UR, INPUT_PULLUP);

  delay(50);

  Trackball.begin();
  USB.begin();

  while (!Serial && millis() < 3000) {
    delay(10);
  }

  bool sensorA_OK = initPAW3805(PIN_NCS_A, PIN_SDIO_A, "Sensor A (East)", 14);
  bool sensorB_OK = initPAW3805(PIN_NCS_B, PIN_SDIO_B, "Sensor B (West)", 15);

  if (sensorA_OK && sensorB_OK) {
    Serial.println("[SUCCESS] High-Res Trackball + Encoder + 4 Buttons Online.");
  } else {
    Serial.println("[CRITICAL] Sensor verification failed. System Halted.");
    while (1);
  }
}

void loop() {
  uint32_t now = millis();

  // --- A. Process Standard Buttons ---
  updateButton(btnLL);
  updateButton(btnLR);
  updateButton(btnUL);

  uint8_t currentButtons = 0;
  if (btnLL.stableState) currentButtons |= HID_BTN_LEFT;
  if (btnLR.stableState) currentButtons |= HID_BTN_RIGHT;
  if (btnUL.stableState) currentButtons |= HID_BTN_MIDDLE;

  // --- B. Process Upper Right Forward / Back Macro ---
  bool prevUR = btnUR.stableState;
  bool currUR = updateButton(btnUR);

  if (currUR && !prevUR) {
    btnUR.pressStartTime = now;
    btnUR.holdActionTriggered = false;
  } else if (currUR && !btnUR.holdActionTriggered && (now - btnUR.pressStartTime >= HOLD_THRESHOLD_MS)) {
    macroPulseButtons |= HID_BTN_BACK;
    btnUR.holdActionTriggered = true;
  } else if (!currUR && prevUR) {
    if (!btnUR.holdActionTriggered) {
      macroPulseButtons |= HID_BTN_FORWARD;
    }
  }

  uint8_t reportButtons = currentButtons | macroPulseButtons;

  // --- C. Process Dedicated Scroll Ring Encoder ---
  noInterrupts();
  int32_t rawEnc = encoderTicks;
  encoderTicks = 0;
  interrupts();

  if (INVERT_ENCODER) rawEnc = -rawEnc;

  int16_t ringScroll = 0;
  if (rawEnc != 0) {
    if (Trackball.resolutionMultiplier == 1) {
      ringScroll = rawEnc * ENCODER_HI_RES_STEP;
    } else {
      static int32_t fallbackEncRem = 0;
      fallbackEncRem += rawEnc;
      ringScroll = fallbackEncRem / 4;
      fallbackEncRem %= 4;
    }
  }

  // --- D. Poll Optical Sensors (Pure High-Res Mouse Integer Ratio Fusion) ---
  int16_t s1_dx = 0, s1_dy = 0;
  int16_t s2_dx = 0, s2_dy = 0;
  // readSensorDeltas(PIN_NCS_A, PIN_SDIO_A, s1_dx, s1_dy);
  // readSensorDeltas(PIN_NCS_B, PIN_SDIO_B, s2_dx, s2_dy);
  readBothSensorsBurst(s1_dx, s1_dy, s2_dx, s2_dy);

  int16_t moveX = 0;
  int16_t moveY = 0;
  int16_t twistScroll = 0;

  if (s1_dx != 0 || s1_dy != 0 || s2_dx != 0 || s2_dy != 0) {
    int32_t wx = ((int32_t)(s2_dy - s1_dy)) << 8;
    int32_t wy = -362L * (int32_t)(s1_dx - s2_dx);
    int32_t wz = -362L * (int32_t)(s1_dx + s2_dx);

    uint32_t wx_s = (uint32_t)(abs(wx) >> 8);
    uint32_t wy_s = (uint32_t)(abs(wy) >> 8);
    uint32_t wz_s = (uint32_t)(abs(wz) >> 8);

    uint32_t c2 = (wx_s * wx_s) + (wy_s * wy_s);
    uint32_t z2 = (wz_s * wz_s);

    uint16_t wCursorQ8 = 256;
    uint16_t wScrollQ8 = 0;

    if (z2 > c2) {
      if (z2 <= c2 * 100) {
        uint32_t ratioSq100 = (z2 * 100) / c2;
        uint32_t r10 = 10;
        while ((r10 + 1) * (r10 + 1) <= ratioSq100) {
          r10++;
        }
        if (ratioSq100 - (r10 * r10) > ((r10 + 1) * (r10 + 1)) - ratioSq100) {
          r10++;
        }
        if (r10 > 100) r10 = 100;

        wCursorQ8 = (uint16_t)(2560 / r10);

        if (r10 <= 11) {
          wScrollQ8 = 0;
        } else if (r10 >= 25) {
          wScrollQ8 = 256;
        } else {
          wScrollQ8 = (uint16_t)(((r10 - 11) * 256) / 14);
        }
      } else {
        wCursorQ8 = 0;
        wScrollQ8 = 256;
      }
    }

    static int32_t remXQ8 = 0;
    static int32_t remYQ8 = 0;
    static int32_t remZQ8 = 0;

    remXQ8 += (wx * (int32_t)wCursorQ8) >> 8;
    remYQ8 += (wy * (int32_t)wCursorQ8) >> 8;

    moveX = (int16_t)(remXQ8 >> 8);
    moveY = (int16_t)(remYQ8 >> 8);

    remXQ8 -= ((int32_t)moveX << 8);
    remYQ8 -= ((int32_t)moveY << 8);

    int32_t weightedWzQ8 = (wz * (int32_t)wScrollQ8) >> 8;

    if (Trackball.resolutionMultiplier == 1) {
      remZQ8 += (weightedWzQ8 * HI_RES_GAIN_Q8) >> 8;
    } else {
      remZQ8 += (weightedWzQ8 * 20) >> 8;
    }

    twistScroll = (int16_t)(remZQ8 >> 8);
    remZQ8 -= ((int32_t)twistScroll << 8);
  }

  // --- E. Merge Ring + Twist Scroll & Send Pure High-Res Mouse Report ---
  int16_t totalScroll = ringScroll + twistScroll;

  if (moveX != 0 || moveY != 0 || totalScroll != 0 || reportButtons != lastSentButtons) {
    Trackball.sendMouse(reportButtons, moveX, moveY, totalScroll);
    lastSentButtons = reportButtons;
    if (macroPulseButtons != 0) {
      macroPulseButtons = 0;
    }
  }

  delay(8); // 125Hz polling cadence
}

// ==========================================
// 6. Hardware & SPI Helper Functions
// ==========================================
bool updateButton(DebouncedButton &btn) {
  bool rawPressed = (digitalRead(btn.pin) == LOW);
  if (rawPressed != btn.lastRawState) {
    btn.lastDebounceTime = millis();
  }
  if ((millis() - btn.lastDebounceTime) > DEBOUNCE_MS) {
    btn.stableState = rawPressed;
  }
  btn.lastRawState = rawPressed;
  return btn.stableState;
}

void readSensorDeltas(uint8_t ncsPin, uint8_t sdioPin, int16_t &dx, int16_t &dy) {
  uint8_t motionState = readRegister(ncsPin, sdioPin, REG_MOTION_STATUS);
  if (motionState & 0x80) {
    uint8_t xLo = readRegister(ncsPin, sdioPin, REG_DELTA_X_LO);
    uint8_t yLo = readRegister(ncsPin, sdioPin, REG_DELTA_Y_LO);
    uint8_t xHi = readRegister(ncsPin, sdioPin, REG_DELTA_X_HI);
    uint8_t yHi = readRegister(ncsPin, sdioPin, REG_DELTA_Y_HI);

    dx = (int16_t)((xHi << 8) | xLo);
    dy = (int16_t)((yHi << 8) | yLo);
  } else {
    dx = 0;
    dy = 0;
  }
}

void readBurst4Bytes(uint8_t ncsPin, uint8_t sdioPin, int16_t &dx, int16_t &dy) {
  uint8_t b[4] = {0};
  pinMode(sdioPin, INPUT_PULLUP);
  digitalWrite(ncsPin, LOW);
  delayMicroseconds(1);
  for (int byteIdx = 0; byteIdx < 4; byteIdx++) {
    uint8_t val = 0;
    for (int bit = 7; bit >= 0; bit--) {
      digitalWrite(PIN_SCLK, LOW);
      delayMicroseconds(1);
      digitalWrite(PIN_SCLK, HIGH);
      if (digitalRead(sdioPin)) val |= (1 << bit);
      delayMicroseconds(1);
    }
    b[byteIdx] = val;
  }
  if (b[0] == 0xFF && b[1] == 0xFF && b[2] == 0xFF && b[3] == 0xFF) {
    dx = 0;
    dy = 0;
    return;
  }
  digitalWrite(ncsPin, HIGH);
  dx = (int16_t)((b[2] << 8) | b[0]);
  dy = (int16_t)((b[3] << 8) | b[1]);
}

void readBothSensorsBurst(int16_t &s1_dx, int16_t &s1_dy, int16_t &s2_dx, int16_t &s2_dy) {
  digitalWrite(PIN_MFIO, HIGH);
  delayMicroseconds(3); // tQB >= 2 us (latches both sensors simultaneously)
  digitalWrite(PIN_MFIO, LOW);
  delayMicroseconds(1); // tQB_NCS_LOW >= 500 ns
  readBurst4Bytes(PIN_NCS_A, PIN_SDIO_A, s1_dx, s1_dy);
  readBurst4Bytes(PIN_NCS_B, PIN_SDIO_B, s2_dx, s2_dy);
}

void writeRegister(uint8_t ncsPin, uint8_t sdioPin, uint8_t reg, uint8_t data) {
  reg |= 0x80;
  pinMode(sdioPin, OUTPUT);
  digitalWrite(ncsPin, LOW);
  delayMicroseconds(1);

  for (int i = 7; i >= 0; i--) {
    digitalWrite(PIN_SCLK, LOW);
    digitalWrite(sdioPin, (reg >> i) & 0x01);
    delayMicroseconds(1);
    digitalWrite(PIN_SCLK, HIGH);
    delayMicroseconds(1);
  }

  for (int i = 7; i >= 0; i--) {
    digitalWrite(PIN_SCLK, LOW);
    digitalWrite(sdioPin, (data >> i) & 0x01);
    delayMicroseconds(1);
    digitalWrite(PIN_SCLK, HIGH);
    delayMicroseconds(1);
  }

  delayMicroseconds(5);
  digitalWrite(ncsPin, HIGH);
}

uint8_t readRegister(uint8_t ncsPin, uint8_t sdioPin, uint8_t reg) {
  reg &= 0x7F;
  uint8_t value = 0;

  pinMode(sdioPin, OUTPUT);
  digitalWrite(ncsPin, LOW);
  delayMicroseconds(1);

  for (int i = 7; i >= 0; i--) {
    digitalWrite(PIN_SCLK, LOW);
    digitalWrite(sdioPin, (reg >> i) & 0x01);
    delayMicroseconds(1);
    digitalWrite(PIN_SCLK, HIGH);
    delayMicroseconds(1);
  }

  pinMode(sdioPin, INPUT_PULLUP);
  delayMicroseconds(35);

  for (int i = 7; i >= 0; i--) {
    digitalWrite(PIN_SCLK, LOW);
    delayMicroseconds(1);
    digitalWrite(PIN_SCLK, HIGH);
    if (digitalRead(sdioPin)) {
      value |= (1 << i);
    }
    delayMicroseconds(1);
  }

  digitalWrite(ncsPin, HIGH);
  return value;
}

bool initPAW3805(uint8_t ncsPin, uint8_t sdioPin, const char* sensorName, uint8_t ledStep) {
  digitalWrite(ncsPin, HIGH);
  delay(5);
  digitalWrite(ncsPin, LOW);
  delay(5);
  digitalWrite(ncsPin, HIGH);
  delay(10);

  uint8_t id1 = readRegister(ncsPin, sdioPin, REG_PROD_ID1);
  uint8_t id2 = readRegister(ncsPin, sdioPin, REG_PROD_ID2);

  Serial.printf("%s Bus ID Check -> Received ID1: 0x%02X | ID2: 0x%02X\n", sensorName, id1, id2);
  // return (id1 == 0x31 && id2 == 0x61);
  if (id1 != 0x31 || id2 != 0x61) return false;

  writeRegister(ncsPin, sdioPin, 0x09, 0x5A);    // Unlock write-protected registers
  writeRegister(ncsPin, sdioPin, 0x26, 0x1C);    // Set MFIO pin to Quick-Burst mode
  writeRegister(ncsPin, sdioPin, 0x51, ledStep); // Set LED current (14 for A, 15 for B)
  writeRegister(ncsPin, sdioPin, 0x09, 0x00);    // Re-lock write protection
  writeRegister(ncsPin, sdioPin, 0x05, 0xB8);    // Enable Sleep1 and Sleep2
  writeRegister(ncsPin, sdioPin, 0x06, 0x30);    // Enable Sleep3

  Serial.printf("%s MFIO_Config (0x26) -> 0x%02X\n", sensorName, readRegister(ncsPin, sdioPin, 0x26));

  return true;
}
