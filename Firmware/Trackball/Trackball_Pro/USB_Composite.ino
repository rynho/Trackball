/*
2026-12-17
• Dual-Protocol Composite HID Descriptors: Includes both the Standard HID Multi-Axis Controller (Usage 0x08) descriptor and the 3Dconnexion SpaceMouse-compatible (Translation + Rotation + Buttons) descriptor, selected cleanly at boot via cfg.multiAxisProto.
• Consistent Report IDs Across Both Profiles:
	- 0x01: High-Res 5-Button Mouse (16-bit X/Y + 120x High-Res Wheel, initialized with cfg.defaultResMult).
	- 0x02 (and 0x03, 0x04 in SpaceMouse mode): 6DOF Multi-Axis reports (X, Y, Z, Rx, Ry, Rz).
	- 0x05: Vendor-Defined WebHID (Usage Page 0xFF00, Usage 0x01) 64-byte bidirectional channel—kept on 0x05 in both protocols so your WebHID browser code never needs to switch Report IDs!
*/

#include "USB.h"
#include "USBHID.h"
#include "Config.h"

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
  uint8_t payload[63];
};
#pragma pack(pop)

// Part 1 Descriptor: High-Res Mouse (RID 0x01) + Resolution Multiplier Feature Report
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
  0x09, 0x48,        //       Usage (Resolution Multiplier)
  0x15, 0x00,        //       Logical Minimum (0)
  0x25, 0x01,        //       Logical Maximum (1)
  0x35, 0x01,        //       Physical Minimum (1)
  0x45, 0x78,        //       Physical Maximum (120)
  0x75, 0x02,        //       Report Size (2)
  0x95, 0x01,        //       Report Count (1)
  0xB1, 0x02,        //       Feature (Data,Var,Abs)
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
  0x75, 0x04,        //     Report Size (4) - Pad remaining 4 bits of Feature byte
  0x95, 0x01,        //     Report Count (1)
  0xB1, 0x03,        //     Feature (Const,Var,Abs)
  0xC0,              //   End Collection (Physical)
  0xC0               // End Collection (Application)
};



