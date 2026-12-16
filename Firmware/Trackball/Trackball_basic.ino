// ==============================
// This is the first working firmware, implemented dual sensor cursor motion, twist precision scroll,
//   dedicated scroll ring with dual-channel optical quadrature encoder, as well as four buttons.
// All sensor registers using default value - about 1,000 CPI and 
// ==============================

#include <Arduino.h>
#include "USB.h"
#include "USBHID.h"

// ==========================================
// 1. Pin Configuration (ESP32-S2 Mini Layout)
// ==========================================
#define PIN_SCLK   3
#define PIN_MFIO   5

// Sensor A (90° East, 60° South)
#define PIN_SDIO_A 7
#define PIN_NCS_A  9

// Sensor B (90° West, 60° South)
#define PIN_SDIO_B 11
#define PIN_NCS_B  12

// Dedicated Scroll Ring Encoder
#define PIN_ENC_A  16
#define PIN_ENC_B  18

// Four Mouse Buttons (Wired between GPIO and GND)
#define PIN_BTN_LR 33 // Lower Right: Right Click
#define PIN_BTN_UR 35 // Upper Right: Forward (Tap) / Back (Double-Tap or Hold)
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

// Ball Kinematics & Twist Scroll Tuning
const float SQRT2 = 1.4142136f;
const float SCROLL_DEADZONE = 0.5f;
const float TWIST_RATIO_THRESH = 1.5f;
const float HI_RES_SCROLL_GAIN = 1.0f;
const float SCROLL_SMOOTHING = 0.35f;    // Low-pass filter (0.1 = super silky/heavy, 1.0 = raw/instant)
const uint32_t SCROLL_LATCH_MS = 120;    // Stays in scroll mode for 120ms after a twist so slow scrolls don't drop out

// Encoder Ring Tuning
// Most mechanical/optical scroll encoders output 4 state transitions per physical detent.
// Adjust ENCODER_HI_RES_STEP to change ring scroll speed (120 = 1 full standard notch per detent).
const int16_t ENCODER_HI_RES_STEP = 20; // 30 * 4 transitions = 120 units (1 notch) per detent
const bool INVERT_ENCODER = true;      // Set to true if ring scrolls backwards

// Button Debounce & Macro Timing
const uint32_t DEBOUNCE_MS = 15;
const uint32_t HOLD_THRESHOLD_MS = 300; // Hold Upper Right >= 300ms for Back, Tap < 300ms for Forward

// ==========================================
// 3. Custom High-Res 5-Button HID Descriptor
// ==========================================
static const uint8_t custom_mouse_report_descriptor[] = {
  0x05, 0x01,        // Usage Page (Generic Desktop Ctrls)
  0x09, 0x02,        // Usage (Mouse)
  0xA1, 0x01,        // Collection (Application)
  0x85, 0x01,        //   Report ID (1)
  0x09, 0x01,        //   Usage (Pointer)
  0xA1, 0x00,        //   Collection (Physical)
  // Buttons (5 buttons: Left, Right, Middle, Back, Forward)
  0x05, 0x09,        //     Usage Page (Button)
  0x19, 0x01,        //     Usage Minimum (0x01)
  0x29, 0x05,        //     Usage Maximum (0x05)
  0x15, 0x00,        //     Logical Minimum (0)
  0x25, 0x01,        //     Logical Maximum (1)
  0x95, 0x05,        //     Report Count (5)
  0x75, 0x01,        //     Report Size (1)
  0x81, 0x02,        //     Input (Data,Var,Abs)
  // Padding (3 bits)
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
  // High-Resolution Wheel Collection
  0xA1, 0x02,        //     Collection (Logical)
  0x09, 0x48,        //       Usage (Resolution Multiplier)
  0x15, 0x00,        //       Logical Minimum (0)
  0x25, 0x01,        //       Logical Maximum (1)
  0x35, 0x01,        //       Physical Minimum (1)
  0x45, 0x78,        //       Physical Maximum (120)
  0x75, 0x02,        //       Report Size (2)
  0x95, 0x01,        //       Report Count (1)
  0xB1, 0x02,        //       Feature (Data,Var,Abs)
  // Padding for Feature Report (6 bits)
  0x75, 0x06,        //       Report Size (6)
  0x95, 0x01,        //       Report Count (1)
  0xB1, 0x03,        //       Feature (Const,Var,Abs)
  // Wheel Input (16-bit signed)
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

// Standard USB HID Mouse Button Bitmasks
#define HID_BTN_LEFT    (1 << 0) // 0x01
#define HID_BTN_RIGHT   (1 << 1) // 0x02
#define HID_BTN_MIDDLE  (1 << 2) // 0x04
#define HID_BTN_BACK    (1 << 3) // 0x08
#define HID_BTN_FORWARD (1 << 4) // 0x10

typedef struct __attribute__((packed)) {
  uint8_t buttons;
  int16_t x;
  int16_t y;
  int16_t wheel;
} HiResMouseReport;

class HiResMouseDevice : public USBHIDDevice {
public:
  USBHID hid;
  uint8_t resolutionMultiplier = 0;

  HiResMouseDevice() {
    static bool initialized = false;
    if (!initialized) {
      initialized = true;
      hid.addDevice(this, sizeof(custom_mouse_report_descriptor));
    }
  }

  void begin() {
    hid.begin();
  }

  uint16_t _onGetDescriptor(uint8_t* buffer) override {
    memcpy(buffer, custom_mouse_report_descriptor, sizeof(custom_mouse_report_descriptor));
    return sizeof(custom_mouse_report_descriptor);
  }

  void _onSetFeature(uint8_t report_id, const uint8_t* buffer, uint16_t len) override {
    if (report_id == 1 && len >= 1) {
      resolutionMultiplier = buffer[0] & 0x03;
    }
  }

  uint16_t _onGetFeature(uint8_t report_id, uint8_t* buffer, uint16_t len) override {
    if (report_id == 1 && len >= 1) {
      buffer[0] = resolutionMultiplier;
      return 1;
    }
    return 0;
  }

  void sendReport(uint8_t buttons, int16_t x, int16_t y, int16_t wheel) {
    if (!hid.ready()) return;
    HiResMouseReport report = {buttons, x, y, wheel};
    hid.SendReport(1, &report, sizeof(report));
  }
};

HiResMouseDevice Mouse;

// ==========================================
// 4. State Variables & Interrupts
// ==========================================
float remX = 0.0f;
float remY = 0.0f;
float remZ = 0.0f;

// Encoder ISR variables
volatile int32_t encoderTicks = 0;
volatile uint8_t lastEncState = 0;
const int8_t QEM[16] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};

void IRAM_ATTR onEncoderISR() {
  uint8_t state = (digitalRead(PIN_ENC_A) << 1) | digitalRead(PIN_ENC_B);
  uint8_t idx = (lastEncState << 2) | state;
  encoderTicks += QEM[idx];
  lastEncState = state;
}

// Button state tracking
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
uint8_t macroPulseButtons = 0; // For single-frame Forward/Back clicks

// Function Signatures
void writeRegister(uint8_t ncsPin, uint8_t sdioPin, uint8_t reg, uint8_t data);
uint8_t readRegister(uint8_t ncsPin, uint8_t sdioPin, uint8_t reg);
bool initPAW3805(uint8_t ncsPin, uint8_t sdioPin, const char* sensorName);
void readSensorDeltas(uint8_t ncsPin, uint8_t sdioPin, int16_t &dx, int16_t &dy);
void calculate_global_movement(float dx1, float dy1, float dx2, float dy2, float &out_wx, float &out_wy, float &out_wz);
bool updateButton(DebouncedButton &btn);

// ==========================================
// 5. Setup & Main Loop
// ==========================================
void setup() {
  Serial.begin(115200);

  // Initialize Optical Sensor Pins
  pinMode(PIN_SCLK, OUTPUT);
  pinMode(PIN_MFIO, INPUT_PULLUP);
  pinMode(PIN_NCS_A, OUTPUT);
  pinMode(PIN_NCS_B, OUTPUT);
  digitalWrite(PIN_NCS_A, HIGH);
  digitalWrite(PIN_NCS_B, HIGH);
  digitalWrite(PIN_SCLK, HIGH);

  // Initialize Encoder Pins & Interrupts
  pinMode(PIN_ENC_A, INPUT_PULLUP);
  pinMode(PIN_ENC_B, INPUT_PULLUP);
  lastEncState = (digitalRead(PIN_ENC_A) << 1) | digitalRead(PIN_ENC_B);
  attachInterrupt(digitalPinToInterrupt(PIN_ENC_A), onEncoderISR, CHANGE);
  attachInterrupt(digitalPinToInterrupt(PIN_ENC_B), onEncoderISR, CHANGE);

  // Initialize Button Pins (Active-LOW with internal pull-ups)
  pinMode(PIN_BTN_LL, INPUT_PULLUP);
  pinMode(PIN_BTN_LR, INPUT_PULLUP);
  pinMode(PIN_BTN_UL, INPUT_PULLUP);
  pinMode(PIN_BTN_UR, INPUT_PULLUP);

  delay(50);

  Mouse.begin();
  USB.begin();

  while (!Serial && millis() < 3000) {
    delay(10);
  }

  bool sensorA_OK = initPAW3805(PIN_NCS_A, PIN_SDIO_A, "Sensor A (East)");
  bool sensorB_OK = initPAW3805(PIN_NCS_B, PIN_SDIO_B, "Sensor B (West)");

  if (sensorA_OK && sensorB_OK) {
    Serial.println("[SUCCESS] Trackball + Encoder + 4 Buttons Online.");
  } else {
    Serial.println("[CRITICAL] Sensor verification failed. System Halted.");
    while (1);
  }
}

void loop() {
  uint32_t now = millis();

  // --- A. Process Standard Buttons (LL, LR, UL) ---
  updateButton(btnLL);
  updateButton(btnLR);
  updateButton(btnUL);

  uint8_t currentButtons = 0;
  if (btnLL.stableState) currentButtons |= HID_BTN_LEFT;
  if (btnLR.stableState) currentButtons |= HID_BTN_RIGHT;
  if (btnUL.stableState) currentButtons |= HID_BTN_MIDDLE;

  // --- B. Process Upper Right Forward / Back Macro Button ---
  bool prevUR = btnUR.stableState;
  bool currUR = updateButton(btnUR);

  if (currUR && !prevUR) {
    // Button just pressed down
    btnUR.pressStartTime = now;
    btnUR.holdActionTriggered = false;
  } else if (currUR && !btnUR.holdActionTriggered && (now - btnUR.pressStartTime >= HOLD_THRESHOLD_MS)) {
    // Held past 300ms -> Trigger Browser Back
    macroPulseButtons |= HID_BTN_BACK;
    btnUR.holdActionTriggered = true;
  } else if (!currUR && prevUR) {
    // Released before 300ms -> Trigger Browser Forward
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
    if (Mouse.resolutionMultiplier == 1) {
      ringScroll = rawEnc * ENCODER_HI_RES_STEP;
    } else {
      // Standard fallback: accumulate 4 transitions per 1 notch
      static int32_t fallbackEncRem = 0;
      fallbackEncRem += rawEnc;
      ringScroll = fallbackEncRem / 4;
      fallbackEncRem %= 4;
    }
  }

  // --- D. Poll Trackball Optical Sensors ---
  int16_t s1_dx = 0, s1_dy = 0;
  int16_t s2_dx = 0, s2_dy = 0;
  readSensorDeltas(PIN_NCS_A, PIN_SDIO_A, s1_dx, s1_dy);
  readSensorDeltas(PIN_NCS_B, PIN_SDIO_B, s2_dx, s2_dy);

  int16_t moveX = 0;
  int16_t moveY = 0;
  int16_t twistScroll = 0;

  static uint32_t lastScrollActiveTime = 0;
  static float filteredWz = 0.0f;

  if (s1_dx != 0 || s1_dy != 0 || s2_dx != 0 || s2_dy != 0) {
    float wx = 0.0f, wy = 0.0f, wz = 0.0f;
    calculate_global_movement((float)s1_dx, (float)s1_dy, (float)s2_dx, (float)s2_dy, wx, wy, wz);

    float cursorMag = sqrt(wx * wx + wy * wy);
    bool isIntentionalTwist = (abs(wz) >= SCROLL_DEADZONE) && (abs(wz) >= (cursorMag * TWIST_RATIO_THRESH));

    if (isIntentionalTwist) {
      lastScrollActiveTime = now;
    }

    // Stay in precision scroll mode while actively twisting OR within the 120ms latch window
    bool inScrollMode = isIntentionalTwist || ((now - lastScrollActiveTime) < SCROLL_LATCH_MS && cursorMag < 4.0f);

    if (inScrollMode) {
      wx = 0.0f; // Lock cursor completely
      wy = 0.0f;
    } else {
      wz = 0.0f; // Cursor mode
    }

    // Apply Exponential Moving Average (EMA) smoothing to wz for trackpad-like fluidity
    filteredWz = (SCROLL_SMOOTHING * wz) + ((1.0f - SCROLL_SMOOTHING) * filteredWz);

    remX += wx;
    remY += wy;
    if (Mouse.resolutionMultiplier == 1) {
      remZ += (filteredWz * HI_RES_SCROLL_GAIN);
    } else {
      remZ += (filteredWz / 15.0f);
    }

    moveX = (int16_t)remX;
    moveY = (int16_t)remY;
    twistScroll = (int16_t)remZ;

    remX -= moveX;
    remY -= moveY;
    remZ -= twistScroll;
  } else {
    // Bleed off any remaining smoothed inertia when the ball stops completely
    if (abs(filteredWz) > 0.05f) {
      filteredWz *= (1.0f - SCROLL_SMOOTHING);
      if (Mouse.resolutionMultiplier == 1) {
        remZ += (filteredWz * HI_RES_SCROLL_GAIN);
      }
      twistScroll = (int16_t)remZ;
      remZ -= twistScroll;
    } else {
      filteredWz = 0.0f;
    }
  }

  // Combine scroll inputs from both the encoder ring and ball twist
  int16_t totalScroll = ringScroll + twistScroll;

  // --- E. Send USB HID Report if Anything Changed ---
  if (moveX != 0 || moveY != 0 || totalScroll != 0 || reportButtons != lastSentButtons) {
    Mouse.sendReport(reportButtons, moveX, moveY, totalScroll);
    lastSentButtons = reportButtons;

    // Clear one-shot macro pulse after sending so the next loop releases the button
    if (macroPulseButtons != 0) {
      macroPulseButtons = 0;
    }
  }

  delay(1);
}

// ==========================================
// 6. Helper Functions
// ==========================================
bool updateButton(DebouncedButton &btn) {
  bool rawPressed = (digitalRead(btn.pin) == LOW); // Active-LOW
  if (rawPressed != btn.lastRawState) {
    btn.lastDebounceTime = millis();
  }
  if ((millis() - btn.lastDebounceTime) > DEBOUNCE_MS) {
    btn.stableState = rawPressed;
  }
  btn.lastRawState = rawPressed;
  return btn.stableState;
}

void calculate_global_movement(float dx1, float dy1, float dx2, float dy2, float &out_wx, float &out_wy, float &out_wz) {
  out_wx = dy2 - dy1;
  out_wy = -SQRT2 * (dx1 - dx2);
  out_wz = -SQRT2 * (dx1 + dx2);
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

bool initPAW3805(uint8_t ncsPin, uint8_t sdioPin, const char* sensorName) {
  digitalWrite(ncsPin, HIGH);
  delay(5);
  digitalWrite(ncsPin, LOW);
  delay(5);
  digitalWrite(ncsPin, HIGH);
  delay(10);

  uint8_t id1 = readRegister(ncsPin, sdioPin, REG_PROD_ID1);
  uint8_t id2 = readRegister(ncsPin, sdioPin, REG_PROD_ID2);

  Serial.printf("%s Bus ID Check -> Received ID1: 0x%02X | ID2: 0x%02X\n", sensorName, id1, id2);
  return (id1 == 0x31 && id2 == 0x61);
}
