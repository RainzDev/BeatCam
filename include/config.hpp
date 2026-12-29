#pragma once

#include "config-utils/config-utils.hpp"
#include "UnityEngine/Vector3.hpp"

#include <algorithm>
#include <array>
#include <string_view>

namespace BeatCam {
struct CaptureResolution {
    std::string_view label;
    int width;
    int height;
};

inline constexpr std::array<CaptureResolution, 5> captureResolutions{{
    {"640 x 360 (360p)", 640, 360},
    {"960 x 540 (540p)", 960, 540},
    {"1280 x 720 (720p)", 1280, 720},
    {"1920 x 1080 (1080p)", 1920, 1080},
    {"2560 x 1440 (1440p)", 2560, 1440},
}};
inline constexpr int defaultCaptureResolution = 2;
inline constexpr int minCaptureFps = 1;
inline constexpr int maxCaptureFps = 60;
}

DECLARE_CONFIG(Config) {
    // Create a config value
    // Parameters: (C++ name, type, title, default value, optional description)
    CONFIG_VALUE(CameraPosition, UnityEngine::Vector3, "Camera Position", UnityEngine::Vector3(2.5f, 0.25f, 2.5f));
    CONFIG_VALUE(CameraFOV, float, "Camera Field of View", 70.0f);
    CONFIG_VALUE(ShowCameraPreview, bool, "Show Camera Preview", false);
    CONFIG_VALUE(CameraFPS, int, "Camera FPS", 30, "Applies when the spectator camera is not being captured.");
    CONFIG_VALUE(CameraResolution, int, "Camera Resolution", BeatCam::defaultCaptureResolution, "Applies when the spectator camera is not being captured.");

};

namespace BeatCam {
inline int configuredCaptureResolution() {
    const int index = getConfig().CameraResolution.GetValue();
    return index >= 0 && index < static_cast<int>(captureResolutions.size()) ? index : defaultCaptureResolution;
}

inline int configuredCaptureFps() {
    return std::clamp(getConfig().CameraFPS.GetValue(), minCaptureFps, maxCaptureFps);
}
}
