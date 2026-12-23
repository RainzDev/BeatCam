#include "publisher.hpp"

#include "config.hpp"
#include "grab_pass.hpp"
#include "main.hpp"
#include "scotland2/shared/modloader.h"
#include "beatsaber-hook/shared/utils/il2cpp-functions.hpp"

#include <cstring>
#include <dlfcn.h>

#include "UnityEngine/Camera.hpp"
#include "UnityEngine/Experimental/Rendering/GraphicsFormat.hpp"
#include "UnityEngine/GL.hpp"
#include "UnityEngine/HideFlags.hpp"
#include "UnityEngine/Object.hpp"
#include "UnityEngine/RenderTexture.hpp"
#include "UnityEngine/RenderTextureFormat.hpp"
#include "UnityEngine/Rendering/GraphicsDeviceType.hpp"
#include "UnityEngine/SystemInfo.hpp"

namespace BeatCam {
namespace {
constexpr int cameraId = 1;
}

UnityEngine::RenderTexture* Publisher::texture(int index) {
    return textures[index] ? reinterpret_cast<UnityEngine::RenderTexture*>(
        il2cpp_functions::gchandle_get_target(textures[index])) : nullptr;
}

bool Publisher::ensureTextures(bool& recreated) {
    const auto& resolution = captureResolutions[captureResolution];
    for (int i = 0; i < 2; ++i) {
        UnityW<UnityEngine::RenderTexture> rt = texture(i);
        if (!rt) {
            if (textures[i]) {
                il2cpp_functions::gchandle_free(textures[i]);
                textures[i] = 0;
            }
            auto* created = UnityEngine::RenderTexture::New_ctor(resolution.width, resolution.height, 0, UnityEngine::RenderTextureFormat::ARGB32);
            if (!created) return false;
            // A GC handle alone does not prevent Unity's unused-asset unloading.
            created->set_hideFlags(UnityEngine::HideFlags::DontUnloadUnusedAsset);
            textures[i] = il2cpp_functions::gchandle_new(reinterpret_cast<Il2CppObject*>(created), false);
            if (!textures[i]) {
                UnityEngine::Object::Destroy(created);
                return false;
            }
            rt = created;
            rt->set_depthStencilFormat(UnityEngine::Experimental::Rendering::GraphicsFormat::D24_UNorm_S8_UInt);
            recreated = true;
        }
        if (!rt->IsCreated()) {
            recreated = true;
            if (!rt->Create()) {
                logger.error("Failed to create spectator render texture {}", i);
                return false;
            }
        }
    }
    return true;
}

bool Publisher::initialize() {
    if (library) return true;
    auto api = UnityEngine::SystemInfo::get_graphicsDeviceType();
    if (api != UnityEngine::Rendering::GraphicsDeviceType::OpenGLES3) {
        logger.error("BeatCam publisher requires OpenGL ES 3; current Unity graphics API is {}. Vulkan plugin initialization is not implemented.", static_cast<int>(api));
        return false;
    }

    void* publisherHandle = nullptr;
    auto loaded = modloader_get_loaded();
    for (size_t i = 0; i < loaded.size; ++i) {
        const char* path = loaded.array[i].path;
        const char* name = path ? std::strrchr(path, '/') : nullptr;
        name = name ? name + 1 : path;
        if (name && std::strcmp(name, "libVirtualCameraSystem.so") == 0) {
            publisherHandle = loaded.array[i].handle;
            break;
        }
    }
    modloader_free_results(&loaded);
    if (!publisherHandle) {
        logger.error("Meta publisher library was not loaded; check mod loader logs and Horizon OS requirements");
        return false;
    }
    using JniOnLoad = jint (*)(JavaVM*, void*);
    using SetGraphicsApi = void (*)(int);
    auto loadJni = reinterpret_cast<JniOnLoad>(dlsym(publisherHandle, "JNI_OnLoad"));
    auto graphics = reinterpret_cast<SetGraphicsApi>(dlsym(publisherHandle, "SetGraphicsApiType"));
    registerCamera = reinterpret_cast<Register>(dlsym(publisherHandle, "NativeRegisterCamera"));
    unregisterCamera = reinterpret_cast<Unregister>(dlsym(publisherHandle, "NativeUnregisterCamera"));
    isCapturing = reinterpret_cast<IsCapturing>(dlsym(publisherHandle, "NativeIsCapturing"));
    setTexture = reinterpret_cast<SetTexture>(dlsym(publisherHandle, "SetNextTextureToEncode"));
    getRenderEvent = reinterpret_cast<GetRenderEvent>(dlsym(publisherHandle, "GetRenderEventFunc"));
    if (!loadJni || !graphics || !registerCamera || !unregisterCamera || !isCapturing || !setTexture || !getRenderEvent || !modloader_jvm) {
        logger.error("Meta publisher is missing required exports or Java VM");
        return false;
    }
    // Scotland2 loads libraryFiles with dlopen, which does not invoke JNI_OnLoad.
    if (loadJni(modloader_jvm, nullptr) != JNI_VERSION_1_6) {
        logger.error("Meta publisher JNI initialization failed");
        return false;
    }
    graphics(static_cast<int>(api));
    library = publisherHandle;
    return true;
}

bool Publisher::configure(UnityEngine::Camera* camera) {
    const int resolution = configuredCaptureResolution();
    const int fps = configuredCaptureFps();
    if (resolution == captureResolution && fps == captureFps) return false;
    if (registered && (capturing || isCapturing(cameraId))) return false;

    stop(camera);
    captureResolution = resolution;
    captureFps = fps;
    return true;
}

bool Publisher::start(UnityEngine::Camera* camera) {
    if (registered) return true;
    if (captureResolution < 0 || !initialize()) return false;
    bool recreated = false;
    if (!ensureTextures(recreated)) {
        stop(camera);
        return false;
    }
    const auto& resolution = captureResolutions[captureResolution];
    if (!registerCamera(cameraId, resolution.width, resolution.height, captureFps, "Spectator", nullptr)) {
        logger.error("Failed to register spectator camera; check APK permission and Horizon OS logs");
        stop(camera);
        return false;
    }
    registered = true;
    logger.info("Registered spectator virtual camera at {}x{} {}fps", resolution.width, resolution.height, captureFps);
    return true;
}

void Publisher::update(UnityEngine::Camera* camera) {
    if (!registered) return;
    auto now = std::chrono::steady_clock::now();
    if (now < nextTextureRetry) return;
    bool recreated = false;
    if (!ensureTextures(recreated)) {
        logger.error("Spectator textures unavailable; retrying in 5 seconds");
        suspend(camera);
        nextTextureRetry = now + std::chrono::seconds{5};
        return;
    }
    if (recreated) {
        logger.warn("Recreated spectator render textures after they were lost");
        suspend(camera);
    }
    if (!isCapturing(cameraId)) {
        if (capturing) {
            GrabPass::release();
            logger.info("Spectator capture stopped");
        }
        capturing = false;
        pendingFrame = false;
        camera->set_targetTexture(nullptr);
        return;
    }
    if (!capturing) {
        capturing = true;
        pendingFrame = false;
        nextRender = now;
        logger.info("Spectator capture started");
    }
    int draw = frameIndex % 2;
    if (pendingFrame) {
        auto nativeTexture = texture(1 - draw)->GetNativeTexturePtr();
        auto* callback = getRenderEvent();
        if (!nativeTexture.m_value.convert() || !callback) {
            logger.error("Publisher texture or render callback is null; stopping capture");
            stop(camera);
            return;
        }
        setTexture(nativeTexture.m_value.convert());
        UnityEngine::GL::IssuePluginEvent(System::IntPtr(cordl_internals::Ptr<void>(callback)), 0);
        pendingFrame = false;
    }
    if (now >= nextRender) {
        camera->set_targetTexture(texture(draw));
        GrabPass::render(camera);
        const auto frameInterval = std::chrono::duration_cast<std::chrono::steady_clock::duration>(
            std::chrono::duration<double>(1.0 / captureFps));
        // Keep cadence across Unity updates, but skip missed frames after a stall.
        if (now - nextRender >= frameInterval) nextRender = now;
        nextRender += frameInterval;
        pendingFrame = true;
    } else {
        camera->set_targetTexture(nullptr);
    }
    ++frameIndex;
}

void Publisher::suspend(UnityEngine::Camera* camera) {
    if (capturing) GrabPass::release();
    // Drop a not-yet-submitted frame from the previous scene. The native camera
    // stays registered, so it remains selectable while tracking is unavailable.
    capturing = false;
    pendingFrame = false;
    nextRender = {};
    if (camera) camera->set_targetTexture(nullptr);
}

void Publisher::stop(UnityEngine::Camera* camera) {
    if (capturing) GrabPass::release();
    if (registered) unregisterCamera(cameraId);
    registered = false;
    capturing = false;
    pendingFrame = false;
    frameIndex = 0;
    nextTextureRetry = {};
    if (camera) camera->set_targetTexture(nullptr);
    for (auto& handle : textures) {
        if (!handle) continue;
        UnityW<UnityEngine::RenderTexture> rt = reinterpret_cast<UnityEngine::RenderTexture*>(il2cpp_functions::gchandle_get_target(handle));
        if (rt) {
            rt->Release();
            UnityEngine::Object::Destroy(rt.ptr());
        }
        il2cpp_functions::gchandle_free(handle);
        handle = 0;
    }
}
} // namespace BeatCam
