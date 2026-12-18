/*
2026-12-18
• Dual-Protocol Composite HID Descriptors: Includes both the Standard HID Multi-Axis Controller (Usage 0x08) descriptor and the 3Dconnexion SpaceMouse-compatible (Translation + Rotation + Buttons) descriptor, selected cleanly at boot via cfg.multiAxisProto.
• Consistent Report IDs Across Both Profiles:
	- 0x01: High-Res 5-Button Mouse (16-bit X/Y + 120x High-Res Wheel, initialized with cfg.defaultResMult).
	- 0x02 (and 0x03, 0x04 in SpaceMouse mode): 6DOF Multi-Axis reports (X, Y, Z, Rx, Ry, Rz).
	- 0x05: Vendor-Defined WebHID (Usage Page 0xFF00, Usage 0x01) 64-byte bidirectional channel—kept on 0x05 in both protocols so your WebHID browser code never needs to switch Report IDs!
*/

#include "USB.h"
#include "USBHID.h"
#include "Config.h"

void applySensorCPI(uint8_t idx);
void applySensorLED(uint8_t stepA, uint8_t stepB);
void applySensorSleep(bool enable);
SensorTelemetry readSensorTelemetry();

void handleWebHidExtended(uint8_t cmd, const uint8_t* buf, uint16_t len);

// Report IDs for Composite HID Interface
enum ReportId : uint8_t {
  RID_MOUSE        = 0x01,
  RID_6DOF_TRANS   = 0x02, // SpaceMouse Translation (X, Y, Z) or Combined 6DOF
  RID_6DOF_ROT     = 0x03, // SpaceMouse Rotation (Rx, Ry, Rz)
  RID_6DOF_BTN     = 0x04, // SpaceMouse Buttons
  RID_WEBHID       = 0x05  // Vendor WebHID Telemetry & Config (64-byte In/Out)
};

#pragma pack(push, 1)
struct MouseReport {
  uint8_t buttons;
  int16_t x;
  int16_t y;
  int16_t wheel;   // High-Res Vertical Scroll (16-bit for smooth Q8/multiplier accumulation)
  int16_t hwheel;  // High-Res Horizontal Pan (AC Pan)
};

struct SpaceMouseAxisReport {
  int16_t a;       // X or Rx
  int16_t b;       // Y or Ry
  int16_t c;       // Z or Rz
};

struct WebHidPacket {
  uint8_t cmd;
  uint8_t payload[62];
};
#pragma pack(pop)

// Descriptor: High-Res Mouse (RID 0x01) + Resolution Multiplier Feature Report
/*
static const uint8_t mouse_hid_descriptor[] = {
  0x05, 0x01,        // Usage Page (Generic Desktop Ctrls)
  0x09, 0x02,        // Usage (Mouse)
  0xA1, 0x01,        // Collection (Application)
  0x85, RID_MOUSE,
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
*/

static const uint8_t desc_hid_mouse[] = {
  0x05, 0x01,        // Usage Page (Generic Desktop Ctrls)
  0x09, 0x02,        // Usage (Mouse)
  0xA1, 0x01,        // Collection (Application)
  0x85, RID_MOUSE,   //   Report ID (1)
  0x09, 0x01,        //   Usage (Pointer)
  0xA1, 0x00,        //   Collection (Physical)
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
  0x81, 0x03,        //     Input (Const,Var,Abs) - Padding
  0x05, 0x01,        //     Usage Page (Generic Desktop Ctrls)
  0x09, 0x30,        //     Usage (X)
  0x09, 0x31,        //     Usage (Y)
  0x16, 0x01, 0x80,  //     Logical Minimum (-32767)
  0x26, 0xFF, 0x7F,  //     Logical Maximum (32767)
  0x75, 0x10,        //     Report Size (16)
  0x95, 0x02,        //     Report Count (2)
  0x81, 0x06,        //     Input (Data,Var,Rel)
  0xA1, 0x02,        //     Collection (Logical) - Hi-Res Vertical Wheel
  0x09, 0x48,        //       Usage (Resolution Multiplier)
  0x15, 0x00,        //       Logical Minimum (0)
  0x25, 0x01,        //       Logical Maximum (1)
  0x35, 0x01,        //       Physical Minimum (1)
  0x45, 0x78,        //       Physical Maximum (120)
  0x75, 0x02,        //       Report Size (2)
  0x95, 0x01,        //       Report Count (1)
  0xB1, 0x02,        //       Feature (Data,Var,Abs)
  0x09, 0x38,        //       Usage (Wheel)
  0x16, 0x01, 0x80,  //       Logical Minimum (-32767)
  0x26, 0xFF, 0x7F,  //       Logical Maximum (32767)
  0x35, 0x00,        //       Physical Minimum (0)
  0x45, 0x00,        //       Physical Maximum (0)
  0x75, 0x10,        //       Report Size (16)
  0x95, 0x01,        //       Report Count (1)
  0x81, 0x06,        //       Input (Data,Var,Rel)
  0xC0,              //     End Collection (Logical)
  0xA1, 0x02,        //     Collection (Logical) - Hi-Res Horizontal Pan
  0x05, 0x0C,        //       Usage Page (Consumer)
  0x0A, 0x38, 0x02,  //       Usage (AC Pan)
  0x16, 0x01, 0x80,  //       Logical Minimum (-32767)
  0x26, 0xFF, 0x7F,  //       Logical Maximum (32767)
  0x35, 0x00,        //       Physical Minimum (0)
  0x45, 0x00,        //       Physical Maximum (0)
  0x75, 0x10,        //       Report Size (16)
  0x95, 0x01,        //       Report Count (1)
  0x81, 0x06,        //       Input (Data,Var,Rel)
  0xC0,              //     End Collection (Logical)
  0x05, 0x01,        //     Usage Page (Generic Desktop Ctrls)
  0x75, 0x06,        //     Report Size (6) - Pad remaining 6 bits of Feature byte
  0x95, 0x01,        //     Report Count (1)
  0xB1, 0x03,        //     Feature (Const,Var,Abs)
  0xC0,              //   End Collection (Physical)
  0xC0               // End Collection (Application)
};

// Vendor WebHID 64-byte Input/Output Descriptor (Report ID 0x05)
static const uint8_t desc_webhid[] = {
    0x06, 0x00, 0xFF,    // Usage Page (Vendor Defined)
    0x09, 0x01,          // Usage (Vendor Defined)
    0xA1, 0x01,          // Collection (Application)
    // Input Report: Device -> Browser
    0x85, 0x05,          //  Report ID (RID_WEBHID)
//  0x09, 0x02,          //    Usage (Input)
    0x19, 0x01, 0x29, 0x3E, // Usage Min 1 .. Usage Max 62
    0x15, 0x00,          //    Logical Minimum (0)
    0x26, 0xFF, 0x00,    //    Logical Maximum (255)
    0x75, 0x08,          //    Report Size (8)
    0x95, 0x3E,          //    Report Count (62)
    0x81, 0x02,          //    Input (variable,absolute)
    // Output Report: Browser -> Device
    0x85, 0x05,          //  Report ID (RID_WEBHID)
//  0x09, 0x03,          //    Usage (Output)
    0x19, 0x01, 0x29, 0x3E, // Usage Min 1 .. Usage Max 62
    0x15, 0x00,          //    Logical Minimum (0)
    0x26, 0xFF, 0x00,    //    Logical Maximum (255)
    0x75, 0x08,          //    Report Size (8)
    0x95, 0x3E,          //    Report Count (62)
    0x91, 0x02,          //    Output (variable,absolute)
    0xC0                 // End Collection
};

// 6DOF Descriptor (Standard Multi-Axis 0x08 vs 3DConnexion SpaceMouse 0x00)
static const uint8_t desc_6dof[] = {
    0x05, 0x01,          // Usage Page (Generic Desktop)
    0x09, 0x08,          // Usage (Multi-Axis)
    0xA1, 0x01,          // Collection (Application)
    // Report 2: Translation
    0x85, 0x02,          //   Report ID (2)
    0x16, 0xA2, 0xFE,    //   Logical Minimum (-350)
    0x26, 0x5E, 0x01,    //   Logical Maximum (350)
    0x36, 0x88, 0xFA,    //   Physical Minimum (-1400)
    0x46, 0x78, 0x05,    //   Physical Maximum (1400)
    0x55, 0x0C,          //   Unit Exponent (-4)
    0x65, 0x11,          //   Unit (System: SI Linear, Length: Centimeter)
    0x09, 0x30,          //   Usage (X)
    0x09, 0x31,          //   Usage (Y)
    0x09, 0x32,          //   Usage (Z)
    0x75, 0x10,          //   Report Size (16)
    0x95, 0x03,          //   Report Count (3)
    0x81, 0x06,          //   Input (Data,Var,Rel,No Wrap,Linear,Preferred State,No Null Position)
    // Report 3: Rotation
    0x85, 0x03,          //   Report ID (3)
    0x16, 0xA2, 0xFE,    //   Logical Minimum (-350)
    0x26, 0x5E, 0x01,    //   Logical Maximum (350)
    0x36, 0x88, 0xFA,    //   Physical Minimum (-1400)
    0x46, 0x78, 0x05,    //   Physical Maximum (1400)
    0x55, 0x0C,          //   Unit Exponent (-4)
    0x65, 0x11,          //   Unit (System: SI Linear, Length: Centimeter)
    0x09, 0x33,          //   Usage (Rx)
    0x09, 0x34,          //   Usage (Ry)
    0x09, 0x35,          //   Usage (Rz)
    0x75, 0x10,          //   Report Size (16)
    0x95, 0x03,          //   Report Count (3)
    0x81, 0x06,          //   Input (Data,Var,Rel,No Wrap,Linear,Preferred State,No Null Position)
    // Report 4: Keys
    0x85, 0x04,          //   Report ID (4)
    0x35, 0x00,          //   Physical Minimum (0)
    0x45, 0x00,          //   Physical Maximum (0)
    0x55, 0x00,          //   Unit Exponent 0)
    0x65, 0x00,          //   Unit (0)
    0x15, 0x00,          //   Logical Minimum (0)
    0x25, 0x01,          //   Logical Maximum (1)
    0x75, 0x01,          //   Report Size (1)
    0x95, 0x20,          //   Report Count (32)
    0x05, 0x09,          //   Usage Page (Button)
    0x19, 0x01,          //   Usage Minimum (Button #1)
    0x29, 0x20,          //   Usage Maximum (Button #32)
    0x81, 0x02,          //   Input (variable,absolute)
    0xC0                 // End Collection (Application)
};

/*
USBHID hid;

class TrackballComposite : public USBHIDDevice {
public:
  uint8_t resolutionMultiplier = 1;
  uint8_t fullDesc[sizeof(desc_hid_mouse) + sizeof(desc_6dof) + sizeof(desc_webhid)];
  uint16_t actualDescLen = 0;

  void begin() {
    resolutionMultiplier = cfg.defaultResMult ? 1 : 0;
    size_t offset = 0;
    memcpy(fullDesc + offset, desc_hid_mouse, sizeof(desc_hid_mouse));
    offset += sizeof(desc_hid_mouse);

    memcpy(fullDesc + offset, desc_6dof, sizeof(desc_6dof));
    if (cfg.multiAxisProto == PROTO_SPACEMOUSE) {
      fullDesc[offset + 3] = 0x00; // Patch Usage 0x08 -> 0x00 for SpaceMouse
    }
    offset += sizeof(desc_6dof);

    memcpy(fullDesc + offset, desc_webhid, sizeof(desc_webhid));
    offset += sizeof(desc_webhid);

    actualDescLen = offset;

//    hid.addDevice(this, sizeof(fullDesc));
    hid.addDevice(this, actualDescLen);
    hid.begin();
  }

  uint16_t _onGetDescriptor(uint8_t* buffer) override {
//    memcpy(buffer, fullDesc, sizeof(fullDesc));
    memcpy(buffer, fullDesc, actualDescLen);
//    return sizeof(fullDesc);
    return actualDescLen;
  }

  void _onSetFeature(uint8_t report_id, const uint8_t* buffer, uint16_t len) override {
    if (report_id == RID_MOUSE && len >= 1) {
      resolutionMultiplier = buffer[0] & 0x03;
    }
  }

  uint16_t _onGetFeature(uint8_t report_id, uint8_t* buffer, uint16_t len) override {
    if (report_id == RID_MOUSE && len >= 1) {
      buffer[0] = resolutionMultiplier;
      return 1;
    }
    return 0;
  }

  void _onOutput(uint8_t report_id, const uint8_t* buf, uint16_t len) override {
    if (report_id != RID_WEBHID || len < 2) return;
    uint8_t cmd = buf[0];

    if (cmd == CMD_SET_CPI && buf[1] < NUM_CPI) {
      cfg.cpiIndex = buf[1];
      applySensorCPI(cfg.cpiIndex);
    } else if (cmd == CMD_SET_3DOF_ACTIVE) {
      is3DofActive = (buf[1] != 0);
    } else if (cmd == CMD_STAGE_POLL && buf[1] < NUM_POLL) {
      stagedCfg.pollIndex = buf[1];
    } else if (cmd == CMD_SET_SCROLL_TUNE && len >= 5) {
      cfg.encoderStep = (int16_t)(buf[1] | (buf[2] << 8));
      cfg.twistGainQ8 = (uint16_t)(buf[3] | (buf[4] << 8));
    } else if (cmd == CMD_SET_BLEND_CURVE && len >= 4) {
      cfg.blendStartR10 = buf[1];
      cfg.cursorZeroR10 = buf[2];
      cfg.scrollFullR10 = buf[3];
    } else if (cmd == CMD_SET_LED_CURRENT && len >= 3) {
      cfg.ledStepA = constrain(buf[1], 0, 25);
      cfg.ledStepB = constrain(buf[2], 0, 25);
      applySensorLED(cfg.ledStepA, cfg.ledStepB);
    }
    handleWebHidExtended(cmd, buf, len);
  }
};
*/

class TrackballComposite : public USBHIDDevice {
public:
  USBHID hid;
  uint8_t resolutionMultiplier = 1;
  uint8_t fullDesc[sizeof(desc_hid_mouse) + sizeof(desc_6dof) + sizeof(desc_webhid)];
  uint16_t actualDescLen = 0;

  TrackballComposite() {
    static bool initialized = false;
    if (!initialized) {
      initialized = true;
      loadConfigFromNVS();
      if (cfg.multiAxisProto == PROTO_SPACEMOUSE) {
        USB.VID(0x256F);
        USB.PID(0xC635);
      }
      resolutionMultiplier = cfg.defaultResMult ? 1 : 0;
      size_t offset = 0;
      memcpy(fullDesc + offset, desc_hid_mouse, sizeof(desc_hid_mouse));
      offset += sizeof(desc_hid_mouse);
      memcpy(fullDesc + offset, desc_6dof, sizeof(desc_6dof));
      if (cfg.multiAxisProto == PROTO_SPACEMOUSE) {
        fullDesc[offset + 3] = 0x00; // Patch Usage 0x08 -> 0x00 for SpaceMouse
      }
      offset += sizeof(desc_6dof);
      memcpy(fullDesc + offset, desc_webhid, sizeof(desc_webhid));
      offset += sizeof(desc_webhid);
      actualDescLen = offset;
      hid.addDevice(this, actualDescLen);
    }
  }

  void begin() {
    hid.begin();
  }

  uint16_t _onGetDescriptor(uint8_t* buffer) override {
//    memcpy(buffer, desc_hid_mouse, sizeof(desc_hid_mouse));
//    return sizeof(desc_hid_mouse);
    memcpy(buffer, fullDesc, actualDescLen);
    return actualDescLen;
  }

  void _onSetFeature(uint8_t report_id, const uint8_t* buffer, uint16_t len) override {
    if (report_id == RID_MOUSE && len >= 1) {
      resolutionMultiplier = buffer[0] & 0x03;
    }
  }

  uint16_t _onGetFeature(uint8_t report_id, uint8_t* buffer, uint16_t len) override {
    if (report_id == RID_MOUSE && len >= 1) {
      buffer[0] = resolutionMultiplier;
      return 1;
    }
    return 0;
  }

  void _onOutput(uint8_t report_id, const uint8_t* buf, uint16_t len) override {
    if (report_id != RID_WEBHID || len < 2) return;
    uint8_t cmd = buf[0];

    if (cmd == CMD_SET_CPI && buf[1] < NUM_CPI) {
      cfg.cpiIndex = buf[1];
      applySensorCPI(cfg.cpiIndex);
    } else if (cmd == CMD_SET_3DOF_ACTIVE) {
      is3DofActive = (buf[1] != 0);
    } else if (cmd == CMD_STAGE_POLL && buf[1] < NUM_POLL) {
      stagedCfg.pollIndex = buf[1];
    } else if (cmd == CMD_SET_SCROLL_TUNE && len >= 5) {
      cfg.encoderStep = (int16_t)(buf[1] | (buf[2] << 8));
      cfg.twistGainQ8 = (uint16_t)(buf[3] | (buf[4] << 8));
    } else if (cmd == CMD_SET_BLEND_CURVE && len >= 4) {
      cfg.blendStartR10 = buf[1];
      cfg.cursorZeroR10 = buf[2];
      cfg.scrollFullR10 = buf[3];
    } else if (cmd == CMD_SET_LED_CURRENT && len >= 3) {
      cfg.ledStepA = constrain(buf[1], 0, 25);
      cfg.ledStepB = constrain(buf[2], 0, 25);
      applySensorLED(cfg.ledStepA, cfg.ledStepB);
    }
    handleWebHidExtended(cmd, buf, len);
  }
};

TrackballComposite Trackball;

void handleWebHidExtended(uint8_t cmd, const uint8_t* buf, uint16_t len) {
  if (cmd == CMD_SET_CHORDS && len >= 7) {
    cfg.modeToggleMask = buf[1];
    cfg.panModMask     = buf[2];
    cfg.kbModsToggle   = buf[3];
    cfg.kbKeyToggle    = buf[4];
    cfg.kbModsPan      = buf[5];
    cfg.kbKeyPan       = buf[6];
  } else if (cmd == CMD_STAGE_BOOT_OPTS && len >= 3) {
    stagedCfg.multiAxisProto = buf[1];
    stagedCfg.defaultResMult = buf[2];
  } else if (cmd == CMD_SET_TUNING_MODE) {
    isTuningBenchMode = (buf[1] != 0);
    applySensorSleep(isTuningBenchMode ? tuningSleepEnabled : true);
  } else if (cmd == CMD_TUNING_SLEEP) {
    tuningSleepEnabled = (buf[1] != 0);
    if (isTuningBenchMode) applySensorSleep(tuningSleepEnabled);
  } else if (cmd == CMD_GET_CONFIG || cmd == CMD_GET_TELEMETRY) {
    sendWebHidStatus(cmd);
  } else if (cmd == CMD_COMMIT_REBOOT) {
    saveStagedConfigToNVS();
    delay(50);
    esp_restart();
  }
}

void sendWebHidStatus(uint8_t cmd) {
  uint8_t pkt[62] = {0};
  pkt[0] = cmd;
  if (cmd == CMD_GET_CONFIG) {
    pkt[1] = cfg.cpiIndex;
    pkt[2] = cfg.pollIndex;
    pkt[3] = cfg.multiAxisProto;
    pkt[4] = cfg.defaultResMult;
    pkt[5] = cfg.encoderStep & 0xFF;
    pkt[6] = (cfg.encoderStep >> 8) & 0xFF;
    pkt[7] = cfg.twistGainQ8 & 0xFF;
    pkt[8] = (cfg.twistGainQ8 >> 8) & 0xFF;
    pkt[9] = cfg.blendStartR10;
    pkt[10] = cfg.cursorZeroR10;
    pkt[11] = cfg.scrollFullR10;
    pkt[12] = cfg.ledStepA;
    pkt[13] = cfg.ledStepB;
    pkt[14] = cfg.modeToggleMask;
    pkt[15] = cfg.panModMask;
    pkt[16] = cfg.kbModsToggle;
    pkt[17] = cfg.kbKeyToggle;
    pkt[18] = cfg.kbModsPan;
    pkt[19] = cfg.kbKeyPan;
    pkt[20] = is3DofActive ? 1 : 0;
  } else if (cmd == CMD_GET_TELEMETRY) {
    SensorTelemetry t = readSensorTelemetry();
    memcpy(&pkt[1], &t, sizeof(SensorTelemetry));
  }
  if (Trackball.hid.ready()) {
    Trackball.hid.SendReport(RID_WEBHID, pkt, sizeof(pkt));
  }
}

void sendMouseReport(uint8_t btns, int16_t dx, int16_t dy, int16_t vWheel, int16_t hWheel) {
  if (!Trackball.hid.ready() || isTuningBenchMode) return;
  MouseReport rpt = {btns, dx, dy, vWheel, hWheel};
  Trackball.hid.SendReport(RID_MOUSE, &rpt, sizeof(rpt));
}

void send6DofReport(int16_t tx, int16_t ty, int16_t tz, int16_t rx, int16_t ry, int16_t rz) {
  if (!Trackball.hid.ready() || isTuningBenchMode) return;
  SpaceMouseAxisReport trans = {tx, ty, tz};
  SpaceMouseAxisReport rot   = {rx, ry, rz};
  Trackball.hid.SendReport(RID_6DOF_TRANS, &trans, sizeof(trans));
  Trackball.hid.SendReport(RID_6DOF_ROT, &rot, sizeof(rot));
}

void initUsbComposite() { Trackball.begin(); }
uint8_t getResolutionMultiplier() { return Trackball.resolutionMultiplier; }
