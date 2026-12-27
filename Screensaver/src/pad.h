// SPDX-License-Identifier: GPL-3.0-or-later
// Turns controller states into "somebody did something".
#pragma once
#include <cstdint>
#include <cstring>

struct PadWatch {
    std::uint32_t buttons = 0;
    std::uint8_t axis[6] = {}; // left x/y, right x/y, L2, R2
    bool known = false, connected = false;
    // Sticks count when they moved away from the last noted position, so drift and a resting position do not matter
    static constexpr int kMove = 24;
    bool activity(const unsigned char *data) { // the start of the console's ScePadData
        std::uint32_t b;
        memcpy(&b, data, 4);
        b &= 0x7fffffffu; // bit 31: another program gets the input
        const bool on = data[0x4c] != 0;
        bool active = known && (b != buttons || (on && !connected)); // switching a controller on counts as well
        active |= b != 0;
        for (int i = 0; i < 6; i++) {
            const int d = int(data[4 + i]) - int(axis[i]);
            if (!known || d > kMove || d < -kMove) { axis[i] = data[4 + i]; active |= known; }
        }
        buttons = b;
        connected = on;
        known = true;
        return active;
    }
};
