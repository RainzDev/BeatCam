#pragma once

#include "frame_schedule.hpp"

#include <chrono>
#include <cstdint>

namespace UnityEngine {
class Camera;
class RenderTexture;
}

namespace BeatCam {

class Publisher {
public:
    bool configure(UnityEngine::Camera* camera);
    bool start(UnityEngine::Camera* camera);
    bool frameDue(UnityEngine::Camera* camera);
    UnityEngine::RenderTexture* render(UnityEngine::Camera* camera);
    bool isActive() const { return capturing; }
    void suspend(UnityEngine::Camera* camera);
    void stop(UnityEngine::Camera* camera);
    bool isRegistered() const { return registered; }

private:
    using Register = bool (*)(int, int, int, int, const char*, const char*);
    using Unregister = void (*)(int);
    using IsCapturing = bool (*)(int);
    using SetTexture = void (*)(void*);
    using GetRenderEvent = void* (*)();

    bool initialize();
    bool ensureTextures(bool& recreated);
    void releaseTextures();
    UnityEngine::RenderTexture* texture(int index);

    void* library = nullptr;
    Register registerCamera = nullptr;
    Unregister unregisterCamera = nullptr;
    IsCapturing isCapturing = nullptr;
    SetTexture setTexture = nullptr;
    GetRenderEvent getRenderEvent = nullptr;
    uint32_t textures[2] = {};
    void* nativeTextures[2] = {};
    int captureResolution = -1;
    int captureFps = 0;
    bool registered = false;
    bool capturing = false;
    FrameSchedule frames;
    std::chrono::steady_clock::time_point nextTextureRetry{};
};

} // namespace BeatCam
