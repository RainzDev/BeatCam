#pragma once

#include <chrono>

namespace BeatCam {
struct FrameSchedule {
    using Clock = std::chrono::steady_clock;
    Clock::time_point next{};
    int draw = 0;
    bool pending = false;

    bool due(Clock::time_point now, int fps) {
        if (now < next) return false;
        const auto interval = std::chrono::duration_cast<Clock::duration>(
            std::chrono::duration<double>(1.0 / fps));
        // Preserve cadence across headset updates, but skip missed frames after a stall.
        if (now - next >= interval) next = now;
        next += interval;
        return true;
    }

    int previous() const { return 1 - draw; }

    void rendered() {
        // Alternate on renders, even at an even multiple of the capture rate.
        draw = previous();
        pending = true;
    }
};
}
