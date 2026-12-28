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
            nativeTextures[i] = nullptr;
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
            nativeTextures[i] = nullptr;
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

bool Publisher::frameDue(UnityEngine::Camera* camera) {
    if (!registered) return false;
    auto now = std::chrono::steady_clock::now();
    if (!isCapturing(cameraId)) {
        if (capturing) {
            suspend(camera);
            logger.info("Spectator capture stopped");
        }
        if (textures[0] || textures[1]) releaseTextures();
        return false;
    }
    if (now < nextTextureRetry || (!frames.pending && now < frames.next)) return false;
    bool recreated = false;
    if (!ensureTextures(recreated)) {
        logger.error("Spectator textures unavailable; retrying in 5 seconds");
        suspend(camera);
        nextTextureRetry = now + std::chrono::seconds{5};
        releaseTextures();
        return false;
    }
    if (recreated && capturing) {
        logger.warn("Recreated spectator render textures after they were lost");
        suspend(camera);
    }
    if (!capturing) {
        capturing = true;
        frames.next = now;
        logger.info("Spectator capture started");
    }
    if (frames.pending) {
        // GetNativeTexturePtr can synchronize with Unity's render thread. Keep
        // the GLES name only for the lifetime of this render texture allocation.
        auto& nativeTexture = nativeTextures[frames.previous()];
        if (!nativeTexture) nativeTexture = texture(frames.previous())->GetNativeTexturePtr().m_value.convert();
        auto* callback = getRenderEvent();
        if (!nativeTexture || !callback) {
            logger.error("Publisher texture or render callback is null; stopping capture");
            stop(camera);
            return false;
        }
        setTexture(nativeTexture);
        UnityEngine::GL::IssuePluginEvent(System::IntPtr(cordl_internals::Ptr<void>(callback)), 0);
        frames.pending = false;
    }
    return frames.due(now, captureFps);
}

UnityEngine::RenderTexture* Publisher::render(UnityEngine::Camera* camera) {
    auto* target = texture(frames.draw);
    camera->set_targetTexture(target);
    GrabPass::render(camera);
    camera->set_targetTexture(nullptr);
    frames.rendered();
    return target;
}

void Publisher::suspend(UnityEngine::Camera* camera) {
    if (capturing) GrabPass::release();
    // Drop a not-yet-submitted frame from the previous scene. The native camera
    // stays registered, so it remains selectable while tracking is unavailable.
    capturing = false;
    frames = {};
    if (camera) camera->set_targetTexture(nullptr);
}

void Publisher::stop(UnityEngine::Camera* camera) {
    if (capturing) GrabPass::release();
    if (registered) unregisterCamera(cameraId);
    registered = false;
    capturing = false;
    frames = {};
    nextTextureRetry = {};
    if (camera) camera->set_targetTexture(nullptr);
    releaseTextures();
}

void Publisher::releaseTextures() {
    nativeTextures[0] = nativeTextures[1] = nullptr;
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
