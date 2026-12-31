#include "../include/turn_smoothing.hpp"
#include <cassert>

int main() {
    using BeatCam::smoothLaneYaw;
    constexpr float dt = 1.0f / 90;
    using BeatCam::cameraSmoothingBlend;
    assert(cameraSmoothingBlend(dt, 0) == 1.0f);
    assert(cameraSmoothingBlend(dt, 20) < cameraSmoothingBlend(dt, 5));
    for (int fps : {72, 90, 120}) {
        float position = 0;
        const float blend = cameraSmoothingBlend(1.0f / fps, 5);
        for (int i = 0; i < fps / 6; ++i) position += (1 - position) * blend;
        assert(std::abs(position - (1 - std::exp(-2.0f))) < 0.0001f);
        position = 0;
        for (int i = 0; i < fps; ++i) {
            const float jitter = i % 2 ? -1.0f : 1.0f;
            position += (jitter - position) * blend;
            assert(std::abs(position) < 0.2f);
        }
    }
    assert(smoothLaneYaw(0, 90, dt, 0) == 90);
    const float original = 90 * (1 - std::exp(-12.0f * dt));
    assert(std::abs(smoothLaneYaw(0, 90, dt, BeatCam::defaultTurnSmoothing) - original) < 0.0001f);
    assert(smoothLaneYaw(0, 90, dt, 20) < original);
    assert(smoothLaneYaw(179, -179, dt, 5) > 179);
    assert(smoothLaneYaw(-179, 179, dt, 5) < -179);
    const float half = smoothLaneYaw(0, 90, dt / 2, 5);
    assert(std::abs(smoothLaneYaw(half, 90, dt / 2, 5) - original) < 0.0001f);
}
