#pragma once

#include <algorithm>
#include <cmath>

namespace BeatCam {
inline constexpr int defaultTurnSmoothing = 5;
inline constexpr int maxTurnSmoothing = 20;

inline float cameraSmoothingBlend(float elapsed, int smoothing) {
    if (smoothing <= 0) return 1.0f;
    // Scale the original 12/s response time proportionally to the setting.
    const float rate = 12.0f * defaultTurnSmoothing / std::min(smoothing, maxTurnSmoothing);
    return 1.0f - std::exp(-rate * elapsed);
}

inline float smoothLaneYaw(float yaw, float target, float elapsed, int smoothing) {
    const float turn = std::remainder(target - yaw, 360.0f);
    if (smoothing <= 0 || std::abs(turn) < 0.1f) return target;
    return yaw + turn * cameraSmoothingBlend(elapsed, smoothing);
}
}
