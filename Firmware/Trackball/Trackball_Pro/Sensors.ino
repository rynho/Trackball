#include <Arduino.h>
#include <soc/gpio_struct.h>
#include "Config.h"

// ==========================================
// Sensor Registers & Tuning Constants
// ==========================================
enum PawReg : uint8_t {
  REG_PROD_ID1      = 0x00,
  REG_PROD_ID2      = 0x01,
  REG_MOTION_STATUS = 0x02,
  REG_DELTA_X_LO    = 0x03,
  REG_DELTA_Y_LO    = 0x04,
  REG_OP_MODE       = 0x05,
  REG_CONFIG        = 0x06,
  REG_WRITE_PROTECT = 0x09,
  REG_CPI_X         = 0x0D,
  REG_CPI_Y         = 0x0E,
  REG_DELTA_X_HI    = 0x11,
  REG_DELTA_Y_HI    = 0x12,
  REG_IQ            = 0x13,
  REG_SHUTTER       = 0x15,
  REG_MFIO_CONFIG   = 0x26,
  REG_LED_CURRENT   = 0x51,
  REG_FRAME_AVG     = 0x61
};

uint8_t readRegister(uint8_t ncsPin, uint8_t sdioPin, uint8_t reg);
void writeRegister(uint8_t ncsPin, uint8_t sdioPin, uint8_t reg, uint8_t data);
void restoreBurstInputs();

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
  if (id1 != 0x31 || id2 != 0x61) return false;

  writeRegister(ncsPin, sdioPin, REG_WRITE_PROTECT, 0x5A);    // Unlock write-protected registers
  writeRegister(ncsPin, sdioPin, REG_MFIO_CONFIG, 0x1C);    // Set MFIO pin to Quick-Burst mode
  writeRegister(ncsPin, sdioPin, REG_LED_CURRENT, ledStep); // Set LED current (14 for A, 15 for B)
  writeRegister(ncsPin, sdioPin, REG_WRITE_PROTECT, 0x00);    // Re-lock write protection
  writeRegister(ncsPin, sdioPin, REG_OP_MODE, 0xB8);    // Enable Sleep1 and Sleep2
  writeRegister(ncsPin, sdioPin, REG_CONFIG, 0x30);    // Enable Sleep3

  Serial.printf("%s MFIO_Config (0x26) -> 0x%02X\n", sensorName, readRegister(ncsPin, sdioPin, REG_MFIO_CONFIG));
  restoreBurstInputs();
  return true;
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
  restoreBurstInputs();
}

// Bitmasks for GPIO 0-31 fast register access
const uint32_t MASK_SCLK   = (1UL << PIN_SCLK);
const uint32_t MASK_MFIO   = (1UL << PIN_MFIO);
const uint32_t MASK_SDIO_A = (1UL << PIN_SDIO_A);
const uint32_t MASK_NCS_A  = (1UL << PIN_NCS_A);
const uint32_t MASK_SDIO_B = (1UL << PIN_SDIO_B);
const uint32_t MASK_NCS_B  = (1UL << PIN_NCS_B);
const uint32_t MASK_BOTH_SDIO = MASK_SDIO_A | MASK_SDIO_B;
const uint32_t MASK_BOTH_NCS  = MASK_NCS_A  | MASK_NCS_B;

portMUX_TYPE spiMux = portMUX_INITIALIZER_UNLOCKED;

void readBothSensorsBurst(int16_t &s1_dx, int16_t &s1_dy, int16_t &s2_dx, int16_t &s2_dy) {
  uint8_t bA[4] = {0}, bB[4] = {0};
  
  portENTER_CRITICAL(&spiMux);

  GPIO.out_w1ts = MASK_MFIO;
  delayMicroseconds(3);
  GPIO.out_w1tc = MASK_MFIO;
  delayMicroseconds(1);

  GPIO.enable_w1tc = MASK_BOTH_SDIO;
  GPIO.out_w1tc = MASK_BOTH_NCS;
  delayMicroseconds(1);

  for (int byteIdx = 0; byteIdx < 4; byteIdx++) {
    uint8_t valA = 0, valB = 0;
    for (int bit = 7; bit >= 0; bit--) {
      GPIO.out_w1tc = MASK_SCLK;
      delayMicroseconds(1);
      GPIO.out_w1ts = MASK_SCLK;
      uint32_t pins = GPIO.in;
      if (pins & MASK_SDIO_A) valA |= (1 << bit);
      if (pins & MASK_SDIO_B) valB |= (1 << bit);
      delayMicroseconds(1);
    }
    bA[byteIdx] = valA;
    bB[byteIdx] = valB;
  }

  GPIO.out_w1ts = MASK_BOTH_NCS;

  portEXIT_CRITICAL(&spiMux);

  s1_dx = (int16_t)((bA[2] << 8) | bA[0]);
  s1_dy = (int16_t)((bA[3] << 8) | bA[1]);
  s2_dx = (int16_t)((bB[2] << 8) | bB[0]);
  s2_dy = (int16_t)((bB[3] << 8) | bB[1]);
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


// Live register helpers for WebHID tuning & telemetry (Sensors.ino)
const uint8_t CPI_X_VALS[4] = {0x1F, 0x2E, 0x3C, 0x5B};
const uint8_t CPI_Y_VALS[4] = {0x22, 0x32, 0x43, 0x64};

void restoreBurstInputs() {
  pinMode(PIN_SDIO_A, INPUT_PULLUP);
  pinMode(PIN_SDIO_B, INPUT_PULLUP);
}

void applySensorCPI(uint8_t idx) {
  if (idx >= NUM_CPI) return;
  uint8_t pairs[2][2] = {{PIN_NCS_A, PIN_SDIO_A}, {PIN_NCS_B, PIN_SDIO_B}};
  for (int i = 0; i < 2; i++) {
    writeRegister(pairs[i][0], pairs[i][1], REG_WRITE_PROTECT, 0x5A);
    writeRegister(pairs[i][0], pairs[i][1], REG_CPI_X, CPI_X_VALS[idx]);
    writeRegister(pairs[i][0], pairs[i][1], REG_CPI_Y, CPI_Y_VALS[idx]);
    writeRegister(pairs[i][0], pairs[i][1], REG_WRITE_PROTECT, 0x00);
  }
  restoreBurstInputs();
}

void applySensorLED(uint8_t stepA, uint8_t stepB) {
  writeRegister(PIN_NCS_A, PIN_SDIO_A, REG_WRITE_PROTECT, 0x5A);
  writeRegister(PIN_NCS_A, PIN_SDIO_A, REG_LED_CURRENT, stepA & 0x1F);
  writeRegister(PIN_NCS_A, PIN_SDIO_A, REG_WRITE_PROTECT, 0x00);

  writeRegister(PIN_NCS_B, PIN_SDIO_B, REG_WRITE_PROTECT, 0x5A);
  writeRegister(PIN_NCS_B, PIN_SDIO_B, REG_LED_CURRENT, stepB & 0x1F);
  writeRegister(PIN_NCS_B, PIN_SDIO_B, REG_WRITE_PROTECT, 0x00);
  restoreBurstInputs();
}

void applySensorSleep(bool enable) {
  uint8_t op  = enable ? 0xB8 : 0xA1;
  uint8_t cfg = enable ? 0x30 : 0x10;
  writeRegister(PIN_NCS_A, PIN_SDIO_A, REG_OP_MODE, op);
  writeRegister(PIN_NCS_A, PIN_SDIO_A, REG_CONFIG, cfg);
  writeRegister(PIN_NCS_B, PIN_SDIO_B, REG_OP_MODE, op);
  writeRegister(PIN_NCS_B, PIN_SDIO_B, REG_CONFIG, cfg);
  restoreBurstInputs();
}

SensorTelemetry readSensorTelemetry() {
  SensorTelemetry t;
  uint8_t stA = readRegister(PIN_NCS_A, PIN_SDIO_A, REG_MOTION_STATUS);
  t.iqA       = readRegister(PIN_NCS_A, PIN_SDIO_A, REG_IQ);
  t.shutterA  = readRegister(PIN_NCS_A, PIN_SDIO_A, REG_SHUTTER);
  t.frameAvgA = readRegister(PIN_NCS_A, PIN_SDIO_A, REG_FRAME_AVG);
  t.ovfA      = (stA >> 4) & 0x03;

  uint8_t stB = readRegister(PIN_NCS_B, PIN_SDIO_B, REG_MOTION_STATUS);
  t.iqB       = readRegister(PIN_NCS_B, PIN_SDIO_B, REG_IQ);
  t.shutterB  = readRegister(PIN_NCS_B, PIN_SDIO_B, REG_SHUTTER);
  t.frameAvgB = readRegister(PIN_NCS_B, PIN_SDIO_B, REG_FRAME_AVG);
  t.ovfB      = (stB >> 4) & 0x03;

  t.ledStepA  = cfg.ledStepA;
  t.ledStepB  = cfg.ledStepB;
  t.sleepEnabled = isTuningBenchMode ? tuningSleepEnabled : true;
  restoreBurstInputs();
  return t;
}

