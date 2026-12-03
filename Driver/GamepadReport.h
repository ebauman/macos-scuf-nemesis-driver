// Xbox 360 input report -> Xbox Wireless Controller (Bluetooth) HID report.
//
// The driver presents the SCUF as an Xbox Series X|S controller connected over
// Bluetooth LE (045E:0B13). SDL, which Obelisk and many games use, recognizes
// that product ID and parses its HID reports natively; it picks the Bluetooth
// parser from the device's Transport property, which the driver sets.
//
// Plain C++ with no DriverKit dependencies so it can be unit tested on the
// host (see Tests/GamepadReportTests.cpp).

#ifndef ScufGamepadReport_h
#define ScufGamepadReport_h

#include <stddef.h>
#include <stdint.h>

namespace scuf {

constexpr uint16_t kXboxVendorID = 0x045E;
constexpr uint16_t kXboxSeriesXBLEProductID = 0x0B13;

// 17-byte input report (report ID 0x01), the Xbox Series X|S Bluetooth layout
// SDL parses in HIDAPI_DriverXboxOneBluetooth_HandleStatePacket:
//   [0]      report ID 0x01
//   [1..8]   LX LY RX RY  uint16 LE, centered at 0x8000, Y positive = down
//   [9..12]  LT RT        10-bit (0-1023) in uint16 LE
//   [13]     hat          1-8 clockwise from up, 0 = centered
//   [14]     A 0x01, B 0x02, X 0x08, Y 0x10, LB 0x40, RB 0x80
//   [15]     View 0x04, Menu 0x08, Guide 0x10, LS 0x20, RS 0x40
//   [16]     Share 0x01
constexpr size_t kGamepadReportSize = 17;
constexpr uint8_t kGamepadReportID = 0x01;

static const uint8_t kReportDescriptor[] = {
    0x05, 0x01,                     // Usage Page (Generic Desktop)
    0x09, 0x05,                     // Usage (Gamepad)
    0xA1, 0x01,                     // Collection (Application)
    0x85, kGamepadReportID,         //   Report ID (1)

    0x09, 0x30,                     //   Usage (X)
    0x09, 0x31,                     //   Usage (Y)
    0x09, 0x32,                     //   Usage (Z)
    0x09, 0x35,                     //   Usage (Rz)
    0x15, 0x00,                     //   Logical Minimum (0)
    0x27, 0xFF, 0xFF, 0x00, 0x00,   //   Logical Maximum (65535)
    0x75, 0x10,                     //   Report Size (16)
    0x95, 0x04,                     //   Report Count (4)
    0x81, 0x02,                     //   Input (Data, Var, Abs)

    0x05, 0x02,                     //   Usage Page (Simulation Controls)
    0x09, 0xC5,                     //   Usage (Brake) - LT
    0x15, 0x00,                     //   Logical Minimum (0)
    0x26, 0xFF, 0x03,               //   Logical Maximum (1023)
    0x75, 0x0A,                     //   Report Size (10)
    0x95, 0x01,                     //   Report Count (1)
    0x81, 0x02,                     //   Input (Data, Var, Abs)
    0x75, 0x06,                     //   Report Size (6)
    0x81, 0x03,                     //   Input (Const) - padding
    0x09, 0xC4,                     //   Usage (Accelerator) - RT
    0x75, 0x0A,                     //   Report Size (10)
    0x81, 0x02,                     //   Input (Data, Var, Abs)
    0x75, 0x06,                     //   Report Size (6)
    0x81, 0x03,                     //   Input (Const) - padding

    0x05, 0x01,                     //   Usage Page (Generic Desktop)
    0x09, 0x39,                     //   Usage (Hat Switch)
    0x15, 0x01,                     //   Logical Minimum (1)
    0x25, 0x08,                     //   Logical Maximum (8)
    0x35, 0x00,                     //   Physical Minimum (0)
    0x46, 0x3B, 0x01,               //   Physical Maximum (315)
    0x65, 0x14,                     //   Unit (Degrees)
    0x75, 0x04,                     //   Report Size (4)
    0x81, 0x42,                     //   Input (Data, Var, Abs, Null State)
    0x15, 0x00,                     //   Logical Minimum (0)
    0x25, 0x00,                     //   Logical Maximum (0)
    0x35, 0x00,                     //   Physical Minimum (0)
    0x45, 0x00,                     //   Physical Maximum (0)
    0x65, 0x00,                     //   Unit (None)
    0x81, 0x03,                     //   Input (Const) - padding

    0x05, 0x09,                     //   Usage Page (Button)
    0x19, 0x01,                     //   Usage Minimum (1)
    0x29, 0x0F,                     //   Usage Maximum (15)
    0x25, 0x01,                     //   Logical Maximum (1)
    0x75, 0x01,                     //   Report Size (1)
    0x95, 0x0F,                     //   Report Count (15)
    0x81, 0x02,                     //   Input (Data, Var, Abs)
    0x95, 0x01,                     //   Report Count (1)
    0x81, 0x03,                     //   Input (Const) - padding

    0x05, 0x0C,                     //   Usage Page (Consumer)
    0x0A, 0xB2, 0x00,               //   Usage (Record) - Share
    0x95, 0x01,                     //   Report Count (1)
    0x81, 0x02,                     //   Input (Data, Var, Abs)
    0x75, 0x07,                     //   Report Size (7)
    0x81, 0x03,                     //   Input (Const) - padding

    0xC0,                           // End Collection
};

inline int16_t readAxis(const uint8_t *r, size_t i)
{
    return static_cast<int16_t>(static_cast<uint16_t>(r[i]) | static_cast<uint16_t>(r[i + 1]) << 8);
}

inline uint16_t readU16(const uint8_t *r, size_t i)
{
    return static_cast<uint16_t>(r[i] | r[i + 1] << 8);
}

inline void writeU16(uint8_t *out, size_t i, uint16_t v)
{
    out[i] = static_cast<uint8_t>(v & 0xFF);
    out[i + 1] = static_cast<uint8_t>(v >> 8);
}

// Signed 360 axis -> unsigned centered at 0x8000
inline uint16_t centered(int16_t v)
{
    return static_cast<uint16_t>(static_cast<int32_t>(v) + 0x8000);
}

// 360 Y is up-positive; Xbox Bluetooth Y is down-positive
inline uint16_t centeredInverted(int16_t v)
{
    // -32768..32767 maps onto 65535..0, so this can't overflow
    return static_cast<uint16_t>(0x7FFF - static_cast<int32_t>(v));
}

// 8-bit trigger -> 10-bit, mapping 255 to 1023
inline uint16_t trigger10(uint8_t v)
{
    return static_cast<uint16_t>(v << 2 | v >> 6);
}

// 360 report: 00 14, d-pad/menu bits, face/shoulder bits, LT, RT, LX LY RX RY.
// Returns false (leaving out untouched) for anything that isn't an input report.
inline bool translate(const uint8_t *r, size_t length, uint8_t out[kGamepadReportSize])
{
    if (length < 14 || r[0] != 0x00 || r[1] != 0x14) {
        return false;
    }

    bool up = r[2] & 0x01, down = r[2] & 0x02;
    bool left = r[2] & 0x04, right = r[2] & 0x08;

    uint8_t hat = 0;
    if (up && !down && !left && !right)      hat = 1;
    else if (up && right && !down && !left)  hat = 2;
    else if (right && !up && !down && !left) hat = 3;
    else if (down && right && !up && !left)  hat = 4;
    else if (down && !up && !left && !right) hat = 5;
    else if (down && left && !up && !right)  hat = 6;
    else if (left && !up && !down && !right) hat = 7;
    else if (up && left && !down && !right)  hat = 8;

    uint8_t face = 0;
    if (r[3] & 0x10) face |= 0x01;  // A
    if (r[3] & 0x20) face |= 0x02;  // B
    if (r[3] & 0x40) face |= 0x08;  // X
    if (r[3] & 0x80) face |= 0x10;  // Y
    if (r[3] & 0x01) face |= 0x40;  // LB
    if (r[3] & 0x02) face |= 0x80;  // RB

    uint8_t menu = 0;
    if (r[2] & 0x20) menu |= 0x04;  // Back -> View
    if (r[2] & 0x10) menu |= 0x08;  // Start -> Menu
    if (r[3] & 0x04) menu |= 0x10;  // Guide
    if (r[2] & 0x40) menu |= 0x20;  // LS
    if (r[2] & 0x80) menu |= 0x40;  // RS

    out[0] = kGamepadReportID;
    writeU16(out, 1, centered(readAxis(r, 6)));
    writeU16(out, 3, centeredInverted(readAxis(r, 8)));
    writeU16(out, 5, centered(readAxis(r, 10)));
    writeU16(out, 7, centeredInverted(readAxis(r, 12)));
    writeU16(out, 9, trigger10(r[4]));
    writeU16(out, 11, trigger10(r[5]));
    out[13] = hat;
    out[14] = face;
    out[15] = menu;
    out[16] = 0;
    return true;
}

} // namespace scuf

#endif /* ScufGamepadReport_h */
