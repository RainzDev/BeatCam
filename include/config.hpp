#pragma once

#include "config-utils/config-utils.hpp"
#include "UnityEngine/Vector3.hpp"
#include "turn_smoothing.hpp"

#include <algorithm>
#include <array>
#include <string_view>

namespace BeatCam {
inline constexpr int thirdPerson = 0;
inline constexpr int headsetView = 1;
inline constexpr std::array<std::string_view, 2> cameraModes{"Third-Person", "Headset View"};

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
inline constexpr float cameraAspect = 16.0f / 9.0f;
inline constexpr int minCaptureFps = 1;
inline constexpr int maxCaptureFps = 60;
}

DECLARE_CONFIG(Config) {
    // Create a config value
    // Parameters: (C++ name, type, title, default value, optional description)
    CONFIG_VALUE(CameraMode, int, "Camera Mode", BeatCam::thirdPerson,
                 "Headset View follows your head from 20 cm behind it. Position, rotation and turn smoothing apply only to Third-Person.");
    CONFIG_VALUE(HeadsetSmoothing, int, "Headset Smoothing", 5,
                 "Reduces head shake in Headset View. Higher values add more delay. Set to 0 for direct tracking.");
    CONFIG_VALUE(CameraPosition, UnityEngine::Vector3, "Camera Position", UnityEngine::Vector3(2.5f, 0.25f, 2.5f));
    CONFIG_VALUE(AutoCameraRotation, bool, "Auto Camera Rotation", true,
                 "Aim at the player's tracking anchor. Turn off to adjust camera rotation manually.");
    CONFIG_VALUE(CameraRotation, UnityEngine::Vector3, "Camera Rotation", UnityEngine::Vector3(4.0f, -45.0f, 0.0f),
                 "X pitch, Y yaw, Z roll in degrees. Yaw follows lane turns on 90° and 360° maps.");
    CONFIG_VALUE(CameraFOV, float, "Camera Field of View", 70.0f);
    CONFIG_VALUE(CameraTurnSmoothing, int, "Camera Turn Smoothing", BeatCam::defaultTurnSmoothing,
                 "On rotating maps, higher values make camera turns more gradual. Set to 0 for instant turns.");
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
