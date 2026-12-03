// Host-side tests for Driver/GamepadReport.h.
// Run: clang++ -std=c++20 -I Driver Tests/GamepadReportTests.cpp -o build/tests && build/tests

#include "GamepadReport.h"

#include <cstdio>
#include <cstring>

static int failures = 0;

#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

static void report360(uint8_t r[20], uint8_t b2, uint8_t b3, uint8_t lt, uint8_t rt,
                      int16_t lx, int16_t ly, int16_t rx, int16_t ry)
{
    std::memset(r, 0, 20);
    r[0] = 0x00; r[1] = 0x14; r[2] = b2; r[3] = b3; r[4] = lt; r[5] = rt;
    scuf::writeU16(r, 6, static_cast<uint16_t>(lx)); scuf::writeU16(r, 8, static_cast<uint16_t>(ly));
    scuf::writeU16(r, 10, static_cast<uint16_t>(rx)); scuf::writeU16(r, 12, static_cast<uint16_t>(ry));
}

// What SDL's Bluetooth Xbox parser computes for a stick axis
static int sdlAxis(const uint8_t *out, size_t i) { return static_cast<int>(scuf::readU16(out, i)) - 0x8000; }

int main()
{
    uint8_t r[20], out[scuf::kGamepadReportSize];

    // Descriptor bit count must add up to the 16-byte payload (plus report ID)
    CHECK(scuf::kGamepadReportSize == 17);

    // Idle: report ID, centered sticks, released triggers, centered hat, nothing pressed
    report360(r, 0, 0, 0, 0, 0, 0, 0, 0);
    CHECK(scuf::translate(r, 20, out));
    CHECK(out[0] == 0x01);
    CHECK(out[13] == 0);
    CHECK(out[14] == 0 && out[15] == 0 && out[16] == 0);
    CHECK(sdlAxis(out, 1) == 0);
    CHECK(sdlAxis(out, 5) == 0);
    CHECK(scuf::readU16(out, 9) == 0 && scuf::readU16(out, 11) == 0);

    // Non-input reports are rejected
    uint8_t other[3] = {0x01, 0x03, 0x0E};
    CHECK(!scuf::translate(other, 3, out));
    CHECK(!scuf::translate(r, 13, out));

    // X passes through; 360 up (positive Y) becomes Bluetooth up (low values)
    report360(r, 0, 0, 0, 0, 32767, 32767, -32768, -32768);
    CHECK(scuf::translate(r, 20, out));
    CHECK(sdlAxis(out, 1) == 32767);                 // LX full right
    CHECK(scuf::readU16(out, 3) == 0);               // LY full up
    CHECK(sdlAxis(out, 5) == -32768);                // RX full left
    CHECK(scuf::readU16(out, 7) == 65535);           // RY full down

    // Triggers scale 0-255 to 0-1023
    report360(r, 0, 0, 128, 255, 0, 0, 0, 0);
    CHECK(scuf::translate(r, 20, out));
    CHECK(scuf::readU16(out, 9) == 514);
    CHECK(scuf::readU16(out, 11) == 1023);

    // D-pad -> hat, 1-8 clockwise from up, 0 centered (and for impossible combos)
    const struct { uint8_t bits, hat; } hats[] = {
        {0x01, 1}, {0x09, 2}, {0x08, 3}, {0x0A, 4},
        {0x02, 5}, {0x06, 6}, {0x04, 7}, {0x05, 8}, {0x03, 0}, {0x00, 0},
    };
    for (auto h : hats) {
        report360(r, h.bits, 0, 0, 0, 0, 0, 0, 0);
        CHECK(scuf::translate(r, 20, out));
        CHECK(out[13] == h.hat);
    }

    // Face and shoulder buttons -> byte 14
    const struct { uint8_t b3, expected; } face[] = {
        {0x10, 0x01}, {0x20, 0x02}, {0x40, 0x08}, {0x80, 0x10}, {0x01, 0x40}, {0x02, 0x80},
    };
    for (auto f : face) {
        report360(r, 0, f.b3, 0, 0, 0, 0, 0, 0);
        CHECK(scuf::translate(r, 20, out));
        CHECK(out[14] == f.expected && out[15] == 0);
    }

    // Menu buttons and stick clicks -> byte 15
    const struct { uint8_t b2, b3, expected; } menu[] = {
        {0x20, 0, 0x04}, {0x10, 0, 0x08}, {0, 0x04, 0x10}, {0x40, 0, 0x20}, {0x80, 0, 0x40},
    };
    for (auto m : menu) {
        report360(r, m.b2, m.b3, 0, 0, 0, 0, 0, 0);
        CHECK(scuf::translate(r, 20, out));
        CHECK(out[15] == m.expected && out[14] == 0);
    }

    std::printf(failures ? "%d failure(s)\n" : "All tests passed\n", failures);
    return failures ? 1 : 0;
}
