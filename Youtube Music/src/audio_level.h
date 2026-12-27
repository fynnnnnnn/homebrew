// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <chrono>
#include <cstddef>

// How much of the written sound was not heard yet. Nobody reports that, so it is worked out: writing fills the buffer,
// time empties it, and it never holds more than kFull. A write that had to wait for room ends with a full buffer, so
// small errors do not add up.
class AudioLevel {
public:
    // Half a second in the worker (ring_frames in vendor/shell/worker.cpp) and 32 KB on each side of the connection
    static constexpr double kRate = 48000, kFull = 24000 + 2 * 32768 / 4;
    void wrote(size_t frames) { level = std::min(kFull, now() + double(frames)); }
    void dropped() { level = 0; at = Clock::now(); }
    size_t frames() { return size_t(level = now()); }

private:
    using Clock = std::chrono::steady_clock;
    double level = 0;
    Clock::time_point at = Clock::now();
    double now() {
        const auto t = Clock::now();
        const double gone = std::chrono::duration<double>(t - at).count() * kRate;
        at = t;
        return std::max(0.0, level - gone);
    }
};
