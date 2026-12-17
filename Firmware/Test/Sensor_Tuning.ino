#include <Arduino.h>

const uint8_t SCLK_IO = 3, MFIO_IO = 5;
const uint8_t SDIO_A = 7, CS_A = 9;
const uint8_t SDIO_B = 11, CS_B = 12;

enum PawReg : uint8_t {
  ID1 = 0x00, ID2 = 0x01, STAT = 0x02, DX_L = 0x03, DY_L = 0x04,
  OP_MODE = 0x05, CFG = 0x06, WP = 0x09, DX_H = 0x11, DY_H = 0x12,
  IMG_Q = 0x13, SHUT = 0x15, LED_DRV = 0x51, AVG_LUM = 0x61
};

uint8_t ledStepA = 14, ledStepB = 14;
bool useSleep3 = false;
uint32_t lastReportMs = 0;

void spiWriteByte(uint8_t cs, uint8_t sdio, uint8_t addr, uint8_t val) {
  addr |= 0x80;
  pinMode(sdio, OUTPUT);
  digitalWrite(cs, LOW);
  delayMicroseconds(1);
  for (int b = 7; b >= 0; b--) {
    digitalWrite(SCLK_IO, LOW);
    digitalWrite(sdio, (addr >> b) & 1);
    delayMicroseconds(1);
    digitalWrite(SCLK_IO, HIGH);
    delayMicroseconds(1);
  }
  for (int b = 7; b >= 0; b--) {
    digitalWrite(SCLK_IO, LOW);
    digitalWrite(sdio, (val >> b) & 1);
    delayMicroseconds(1);
    digitalWrite(SCLK_IO, HIGH);
    delayMicroseconds(1);
  }
  delayMicroseconds(5);
  digitalWrite(cs, HIGH);
}

uint8_t spiReadByte(uint8_t cs, uint8_t sdio, uint8_t addr) {
  addr &= 0x7F;
  uint8_t res = 0;
  pinMode(sdio, OUTPUT);
  digitalWrite(cs, LOW);
  delayMicroseconds(1);
  for (int b = 7; b >= 0; b--) {
    digitalWrite(SCLK_IO, LOW);
    digitalWrite(sdio, (addr >> b) & 1);
    delayMicroseconds(1);
    digitalWrite(SCLK_IO, HIGH);
    delayMicroseconds(1);
  }
  pinMode(sdio, INPUT_PULLUP);
  delayMicroseconds(35);
  for (int b = 7; b >= 0; b--) {
    digitalWrite(SCLK_IO, LOW);
    delayMicroseconds(1);
    digitalWrite(SCLK_IO, HIGH);
    if (digitalRead(sdio)) res |= (1 << b);
    delayMicroseconds(1);
  }
  digitalWrite(cs, HIGH);
  return res;
}

void applySensorConfig(uint8_t cs, uint8_t sdio, uint8_t step, bool sleepOn) {
  spiWriteByte(cs, sdio, WP, 0x5A);
  spiWriteByte(cs, sdio, LED_DRV, step & 0x1F);
  spiWriteByte(cs, sdio, WP, 0x00);
  spiWriteByte(cs, sdio, OP_MODE, sleepOn ? 0xB8 : 0xA1);
  spiWriteByte(cs, sdio, CFG, sleepOn ? 0x30 : 0x10);
}

bool bootSensor(uint8_t cs, uint8_t sdio, const char* tag) {
  digitalWrite(cs, HIGH); delay(5);
  digitalWrite(cs, LOW);  delay(5);
  digitalWrite(cs, HIGH); delay(10);
  uint8_t p1 = spiReadByte(cs, sdio, ID1);
  uint8_t p2 = spiReadByte(cs, sdio, ID2);
  Serial.printf("[%s] ID1=0x%02X ID2=0x%02X\n", tag, p1, p2);
  if (p1 != 0x31 || p2 != 0x61) return false;
  applySensorConfig(cs, sdio, 14, false);
  return true;
}

void setup() {
  Serial.begin(115200);
  pinMode(SCLK_IO, OUTPUT);
  pinMode(MFIO_IO, INPUT_PULLUP);
  pinMode(CS_A, OUTPUT);
  pinMode(CS_B, OUTPUT);
  digitalWrite(CS_A, HIGH);
  digitalWrite(CS_B, HIGH);
  digitalWrite(SCLK_IO, HIGH);
  delay(50);

  while (!Serial && millis() < 3000) delay(10);

  bool okA = bootSensor(CS_A, SDIO_A, "Sensor A (East)");
  bool okB = bootSensor(CS_B, SDIO_B, "Sensor B (West)");
  if (!okA || !okB) {
    Serial.println("[HALT] Sensor ID check failed.");
    while (1) delay(100);
  }
  Serial.println("Commands: 0-25 | a0-25 | b0-25 | + | - | s (Sleep3 toggle)");
}

void handleSerial() {
  if (!Serial.available()) return;
  String cmd = Serial.readStringUntil('\n');
  cmd.trim();
  if (cmd.length() == 0) return;

  if (cmd.equalsIgnoreCase("s")) {
    useSleep3 = !useSleep3;
    applySensorConfig(CS_A, SDIO_A, ledStepA, useSleep3);
    applySensorConfig(CS_B, SDIO_B, ledStepB, useSleep3);
    Serial.printf("--> Sleep1/2/3 Mode: %s\n", useSleep3 ? "ENABLED" : "OFF (Always Run)");
    return;
  }

  int targetA = ledStepA, targetB = ledStepB;
  if (cmd == "+") { targetA++; targetB++; }
  else if (cmd == "-") { targetA--; targetB--; }
  else if (cmd.startsWith("a") || cmd.startsWith("A")) {
    targetA = cmd.substring(1).toInt();
  } else if (cmd.startsWith("b") || cmd.startsWith("B")) {
    targetB = cmd.substring(1).toInt();
  } else {
    int val = cmd.toInt();
    if (val == 0 && cmd != "0") return;
    targetA = targetB = val;
  }

  ledStepA = constrain(targetA, 0, 25);
  ledStepB = constrain(targetB, 0, 25);
  applySensorConfig(CS_A, SDIO_A, ledStepA, useSleep3);
  applySensorConfig(CS_B, SDIO_B, ledStepB, useSleep3);
  Serial.printf("--> LED Steps Updated | A: %d (%.1fmA) | B: %d (%.1fmA)\n",
                ledStepA, ledStepA * 1.2f, ledStepB, ledStepB * 1.2f);
}

void loop() {
  handleSerial();

  if (millis() - lastReportMs >= 250) {
    lastReportMs = millis();

    uint8_t stA = spiReadByte(CS_A, SDIO_A, STAT);
    uint8_t iqA = spiReadByte(CS_A, SDIO_A, IMG_Q);
    uint8_t shA = spiReadByte(CS_A, SDIO_A, SHUT);
    uint8_t faA = spiReadByte(CS_A, SDIO_A, AVG_LUM);
    float usA = (shA * 4.0f * 0.128f) + 2.6f;

    uint8_t stB = spiReadByte(CS_B, SDIO_B, STAT);
    uint8_t iqB = spiReadByte(CS_B, SDIO_B, IMG_Q);
    uint8_t shB = spiReadByte(CS_B, SDIO_B, SHUT);
    uint8_t faB = spiReadByte(CS_B, SDIO_B, AVG_LUM);
    float usB = (shB * 4.0f * 0.128f) + 2.6f;

    Serial.printf("A[Step %2d] Avg:%3d IQ:%3d Shut:%5.1fus OVF:%d | B[Step %2d] Avg:%3d IQ:%3d Shut:%5.1fus OVF:%d\n",
                  ledStepA, faA, iqA, usA, (stA >> 4) & 0x03,
                  ledStepB, faB, iqB, usB, (stB >> 4) & 0x03);
  }
}


