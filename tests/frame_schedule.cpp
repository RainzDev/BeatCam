#include "../include/frame_schedule.hpp"
#include <cassert>
#include <initializer_list>

using namespace std::chrono_literals;
using BeatCam::FrameSchedule;

int main() {
    for (int hz : {72, 90, 120}) {
        for (int fps : {1, 24, 30, 60}) {
            FrameSchedule frames;
            int rendered = 0;
            int submitted = 0;
            for (int tick = 0; tick < hz * 10; ++tick) {
                const auto now = FrameSchedule::Clock::time_point{} + 10s
                    + std::chrono::nanoseconds{1'000'000'000LL * tick / hz};
                if (frames.pending) {
                    assert(frames.previous() == submitted % 2);
                    ++submitted;
                    frames.pending = false;
                }
                if (!frames.due(now, fps)) continue;
                assert(frames.draw == rendered % 2);
                frames.rendered();
                ++rendered;
            }
            assert(rendered == fps * 10);
            assert(submitted + frames.pending == rendered);
            const auto afterStall = FrameSchedule::Clock::time_point{} + 30s;
            frames.pending = false; // Previous frame submitted before checking the next deadline.
            assert(frames.due(afterStall, fps));
            // A scene change can skip a due render while Unity removes effects.
            const int draw = frames.draw;
            assert(!frames.due(afterStall + 1ms, fps));
            assert(frames.due(afterStall + 1'000'000'000ns / fps, fps));
            assert(!frames.pending && frames.draw == draw);
        }
    }
}
