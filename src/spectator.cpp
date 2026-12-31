#include "spectator.hpp"

#include "UI/ui.hpp"
#include "main.hpp"
#include "publisher.hpp"
#include "config.hpp"
#include "beatsaber-hook/hooking.hpp"
#include "beatsaber-hook/safeptr.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <numbers>
#include <optional>

#include "GlobalNamespace/BeatmapObjectSpawnController.hpp"
#include "GlobalNamespace/BloomPrePass.hpp"
#include "GlobalNamespace/BloomPrePassEffectContainerSO.hpp"
#include "GlobalNamespace/BloomPrePassRenderDataSO.hpp"
#include "GlobalNamespace/BloomPrePassRendererSO.hpp"
#include "GlobalNamespace/FloatSO.hpp"
#include "GlobalNamespace/MainEffectContainerSO.hpp"
#include "GlobalNamespace/MainEffectController.hpp"
#include "GlobalNamespace/NoteMovement.hpp"
#include "GlobalNamespace/NoteSpawnData.hpp"
#include "UnityEngine/Camera.hpp"
#include "UnityEngine/CameraClearFlags.hpp"
#include "UnityEngine/Color.hpp"
#include "UnityEngine/GameObject.hpp"
#include "UnityEngine/Material.hpp"
#include "UnityEngine/Object.hpp"
#include "UnityEngine/Quaternion.hpp"
#include "UnityEngine/RenderSettings.hpp"
#include "UnityEngine/StereoTargetEyeMask.hpp"
#include "UnityEngine/Time.hpp"
#include "UnityEngine/Transform.hpp"
#include "UnityEngine/Vector3.hpp"

namespace BeatCam::Spectator {
namespace {
// The spectator survives scene loads; the headset camera may change between scenes.
UnityW<UnityEngine::GameObject> spectatorObject;
UnityW<UnityEngine::Camera> spectatorCamera;
UnityW<UnityEngine::Camera> trackedCamera;
UnityW<UnityEngine::Transform> poseParent;
UnityW<GlobalNamespace::MainEffectController> spectatorEffect;
UnityW<GlobalNamespace::MainEffectController> sourceEffect;
UnityW<GlobalNamespace::BloomPrePass> spectatorBloom;
UnityW<GlobalNamespace::BloomPrePass> sourceBloom;
safe_ptr<GlobalNamespace::BeatmapObjectSpawnController*, true> laneSpawner;
float laneYaw = 0.0f;
float targetLaneYaw = 0.0f;
bool loggedLaneTurn = false;
Publisher publisher;
bool hadTracking = false;
bool hasPoseAnchor = false;
UnityEngine::Vector3 poseAnchor{};
struct HeadPose {
    UnityEngine::Vector3 position;
    UnityEngine::Quaternion rotation;
};
std::optional<HeadPose> filteredHead;
float forwardX = 0.0f;
float forwardZ = 1.0f;
std::chrono::steady_clock::time_point nextRegistrationAttempt{};
std::chrono::seconds registrationRetryDelay{5};

MAKE_HOOK_MATCH(StartLaneTracking, &GlobalNamespace::BeatmapObjectSpawnController::Start,
                void, GlobalNamespace::BeatmapObjectSpawnController* self) {
    laneSpawner = self;
    laneYaw = 0.0f;
    targetLaneYaw = 0.0f;
    loggedLaneTurn = false;
    StartLaneTracking(self);
}

MAKE_HOOK_MATCH(TrackNoteMovement, &GlobalNamespace::NoteMovement::Init, void,
                GlobalNamespace::NoteMovement* self, float noteTime, float worldRotation,
                 by_ref<const GlobalNamespace::NoteSpawnData> spawnData, float flipYSide, float endRotation,
                bool rotateTowardsPlayer, bool useRandomRotation) {
    TrackNoteMovement(self, noteTime, worldRotation, spawnData, flipYSide, endRotation, rotateTowardsPlayer, useRandomRotation);
    if (!laneSpawner || !std::isfinite(worldRotation)) return;

    targetLaneYaw = std::remainder(worldRotation, 360.0f);
    if (!loggedLaneTurn && targetLaneYaw != 0.0f) {
        logger.info("Following note movement lane rotation: {} degrees at song time {}", targetLaneYaw, noteTime);
        loggedLaneTurn = true;
    }
}

float currentLaneYaw() {
    if (!laneSpawner) {
        laneSpawner.clear();
        return 0.0f;
    }
    laneYaw = smoothLaneYaw(laneYaw, targetLaneYaw, UnityEngine::Time::get_unscaledDeltaTime(),
                            getConfig().CameraTurnSmoothing.GetValue());
    return laneYaw;
}

void logCameraEffects(UnityEngine::Camera* camera) {
    UnityW<GlobalNamespace::BloomPrePass> bloom = camera->GetComponent<GlobalNamespace::BloomPrePass*>();
    UnityW<GlobalNamespace::MainEffectController> effect = camera->GetComponent<GlobalNamespace::MainEffectController*>();
    logger.info("Player camera effects: bloom prepass={}, enabled={}, mode={}, main effect={}, enabled={}",
                static_cast<bool>(bloom), bloom ? bloom->get_enabled() : false,
                bloom ? static_cast<int>(bloom->__cordl_internal_get__mode()) : -1,
                static_cast<bool>(effect), effect ? effect->get_enabled() : false);
    if (bloom) {
        logger.info("Player bloom prepass configuration: renderer={}, effect container={}, render data={}",
                    static_cast<bool>(bloom->__cordl_internal_get__bloomPrepassRenderer()),
                    static_cast<bool>(bloom->__cordl_internal_get__bloomPrePassEffectContainer()),
                    static_cast<bool>(bloom->__cordl_internal_get__bloomPrePassRenderData()));
    }
}

void removeSpectatorBloom() {
    if (spectatorBloom) {
        spectatorBloom->set_enabled(false);
        UnityEngine::Object::Destroy(spectatorBloom.ptr());
    }
    spectatorBloom = nullptr;
    sourceBloom = nullptr;
}

void updateSpectatorBloom(UnityEngine::Camera* mainCamera) {
    UnityW<GlobalNamespace::BloomPrePass> source = mainCamera->GetComponent<GlobalNamespace::BloomPrePass*>();
    if (!source || !source->__cordl_internal_get__bloomPrepassRenderer() ||
        !source->__cordl_internal_get__bloomPrePassEffectContainer()) {
        if (spectatorBloom) {
            logger.info("Removing spectator bloom prepass; source configuration unavailable");
            removeSpectatorBloom();
        }
        return;
    }

    if (spectatorBloom && sourceBloom && sourceBloom.ptr() == source.ptr() &&
        spectatorBloom->__cordl_internal_get__bloomPrepassRenderer() == source->__cordl_internal_get__bloomPrepassRenderer() &&
        spectatorBloom->__cordl_internal_get__bloomPrePassEffectContainer() == source->__cordl_internal_get__bloomPrePassEffectContainer() &&
        spectatorBloom->__cordl_internal_get__bloomPrePassRenderData() == source->__cordl_internal_get__bloomPrePassRenderData()) {
        spectatorBloom->SetMode(source->__cordl_internal_get__mode());
        if (spectatorBloom->get_enabled() != source->get_enabled()) {
            spectatorBloom->set_enabled(source->get_enabled());
        }
        return;
    }

    if (spectatorBloom) {
        // Unity destroys components at the end of the frame.
        removeSpectatorBloom();
        return;
    }
    sourceBloom = nullptr;
    spectatorObject->SetActive(false);
    auto* bloom = spectatorObject->AddComponent<GlobalNamespace::BloomPrePass*>();
    if (!bloom) {
        spectatorObject->SetActive(true);
        logger.error("Failed to add spectator bloom prepass");
        return;
    }
    bloom->set_enabled(false);
    bloom->__cordl_internal_set__bloomPrepassRenderer(source->__cordl_internal_get__bloomPrepassRenderer());
    bloom->__cordl_internal_set__bloomPrePassEffectContainer(source->__cordl_internal_get__bloomPrePassEffectContainer());
    bloom->__cordl_internal_set__bloomPrePassRenderData(source->__cordl_internal_get__bloomPrePassRenderData());
    bloom->SetMode(source->__cordl_internal_get__mode());
    // Do not copy _renderData: it is initialized by each component at runtime.
    bloom->set_enabled(source->get_enabled());
    spectatorBloom = bloom;
    sourceBloom = source;
    spectatorObject->SetActive(true);
    logger.info("Configured experimental spectator bloom prepass; shared renderer and effect assets may affect the player view");
}

void removeSpectatorEffect() {
    if (spectatorEffect) {
        spectatorEffect->set_enabled(false);
        UnityEngine::Object::Destroy(spectatorEffect.ptr());
    }
    spectatorEffect = nullptr;
    sourceEffect = nullptr;
}

void updateSpectatorEffect(UnityEngine::Camera* mainCamera) {
    UnityW<GlobalNamespace::MainEffectController> source = mainCamera->GetComponent<GlobalNamespace::MainEffectController*>();
    if (!source || !source->__cordl_internal_get__mainEffectContainer() || !source->__cordl_internal_get__fadeValue()) {
        if (spectatorEffect) {
            logger.info("Removing spectator main effect; source configuration unavailable");
            removeSpectatorEffect();
        }
        return;
    }

    if (spectatorEffect && sourceEffect && sourceEffect.ptr() == source.ptr() &&
        spectatorEffect->__cordl_internal_get__mainEffectContainer() == source->__cordl_internal_get__mainEffectContainer() &&
        spectatorEffect->__cordl_internal_get__fadeValue() == source->__cordl_internal_get__fadeValue()) {
        if (spectatorEffect->get_enabled() != source->get_enabled()) {
            spectatorEffect->set_enabled(source->get_enabled());
        }
        return;
    }

    if (spectatorEffect) {
        // Destroy is deferred until the end of the frame; don't attach a second
        // effect while the previous controller and its image effect still exist.
        removeSpectatorEffect();
        return;
    }
    sourceEffect = nullptr;
    // Prevent OnEnable from running until the new component has its own setup.
    spectatorObject->SetActive(false);
    auto* effect = spectatorObject->AddComponent<GlobalNamespace::MainEffectController*>();
    if (!effect) {
        spectatorObject->SetActive(true);
        logger.error("Failed to add spectator main effect");
        return;
    }
    effect->set_enabled(false);
    effect->__cordl_internal_set__mainEffectContainer(source->__cordl_internal_get__mainEffectContainer());
    effect->__cordl_internal_set__fadeValue(source->__cordl_internal_get__fadeValue());
    effect->set_enabled(source->get_enabled());
    spectatorEffect = effect;
    sourceEffect = source;
    spectatorObject->SetActive(true);
    logger.info("Configured spectator main effect from the player camera");
}
}

void installRotationTracking() {
    INSTALL_HOOK(logger, StartLaneTracking);
    INSTALL_HOOK(logger, TrackNoteMovement);
}

static void updateCameraPose(UnityEngine::Transform* parent, float laneAngle);

void update() {
    // Reacquire each frame so scene transitions cannot leave a stale camera reference.
    auto mainCamera = UnityEngine::Camera::get_main();
    if (!mainCamera) {
        Settings::hideCameraPreview();
        if (hadTracking) {
            logger.info("Waiting for the main camera after a scene change");
            publisher.suspend(spectatorCamera ? spectatorCamera.ptr() : nullptr);
            removeSpectatorBloom();
            removeSpectatorEffect();
            hadTracking = false;
        }
        trackedCamera = nullptr;
        return;
    }
    if (!trackedCamera || trackedCamera.ptr() != mainCamera.ptr()) {
        if (hadTracking) publisher.suspend(spectatorCamera ? spectatorCamera.ptr() : nullptr);
        trackedCamera = mainCamera;
        hadTracking = true;
        hasPoseAnchor = false;
        logger.info("Following the current main camera");
        logger.info("Background diagnostics: main camera clear flags={}, scene skybox={}, main camera skybox={}",
                    static_cast<int>(mainCamera->get_clearFlags()),
                    static_cast<bool>(UnityEngine::RenderSettings::get_skybox()),
                    static_cast<bool>(mainCamera->get_skyboxMaterial()));
        logCameraEffects(mainCamera.ptr());
    }

    auto mainTransform = mainCamera->get_transform();
    if (!mainTransform) {
        filteredHead.reset();
        Settings::hideCameraPreview();
        publisher.suspend(spectatorCamera ? spectatorCamera.ptr() : nullptr);
        return;
    }

    if (!spectatorCamera) {
        publisher.stop(nullptr);
        removeSpectatorBloom();
        removeSpectatorEffect();
        if (spectatorObject) UnityEngine::Object::Destroy(spectatorObject.ptr());
        hasPoseAnchor = false;
        auto* object = UnityEngine::GameObject::New_ctor("BeatCam Spectator");
        UnityEngine::Object::DontDestroyOnLoad(object);
        auto* camera = object->AddComponent<UnityEngine::Camera*>();
        camera->set_enabled(false);
        camera->set_stereoTargetEye(UnityEngine::StereoTargetEyeMask::None);
        camera->set_aspect(cameraAspect);
        spectatorObject = object;
        spectatorCamera = camera;
        logger.info("Created spectator camera");
        nextRegistrationAttempt = {};
        registrationRetryDelay = std::chrono::seconds{5};
    }

    auto parent = mainTransform->get_parent();
    if (!parent) parent = nullptr;
    // Compare identity only: menu cameras can lack a parent, and the previous parent may have been destroyed.
    const bool needsAnchor = !hasPoseAnchor || poseParent.unsafe_ptr() != parent.unsafe_ptr();
    if (needsAnchor) {
        // Custom maps can move or reparent the headset's tracking space.
        // Sample the head position in that space once to keep room-scale motion out of the feed.
        poseAnchor = parent ? mainTransform->get_localPosition() : mainTransform->get_position();
        poseParent = parent;
        hasPoseAnchor = true;
        forwardX = 0.0f;
        forwardZ = 1.0f;
    }

    // Keep the anchor and lane smoothing on headset time, independent of capture FPS.
    const float laneAngle = currentLaneYaw();
    if (publisher.configure(spectatorCamera.ptr())) {
        nextRegistrationAttempt = {};
        registrationRetryDelay = std::chrono::seconds{5};
    }
    auto now = std::chrono::steady_clock::now();
    if (!publisher.isRegistered() && now >= nextRegistrationAttempt) {
        if (publisher.start(spectatorCamera.ptr())) {
            registrationRetryDelay = std::chrono::seconds{5};
        } else {
            logger.warn("Publisher registration failed; retrying in {} seconds", registrationRetryDelay.count());
            nextRegistrationAttempt = now + registrationRetryDelay;
            registrationRetryDelay = std::min(registrationRetryDelay * 2, std::chrono::seconds{60});
        }
    }
    const bool captureFrame = publisher.frameDue(spectatorCamera.ptr());
    const bool preview = Settings::previewVisible(publisher.isActive(), mainTransform.ptr());
    const bool render = captureFrame || (preview && !publisher.isActive() && Settings::previewDue());
    // Filter every headset update so capture FPS and preview throttling don't change the response.
    if (getConfig().CameraMode.GetValue() == headsetView && (publisher.isActive() || preview || render)) {
        HeadPose head{mainTransform->get_position(), mainTransform->get_rotation()};
        const float dt = UnityEngine::Time::get_unscaledDeltaTime();
        const int smoothing = getConfig().HeadsetSmoothing.GetValue();
        if (filteredHead && !needsAnchor && dt < 0.25f && smoothing > 0) {
            const float blend = cameraSmoothingBlend(dt, smoothing);
            head.position = UnityEngine::Vector3::Lerp(filteredHead->position, head.position, blend);
            head.rotation = UnityEngine::Quaternion::Slerp(filteredHead->rotation, head.rotation, blend);
        }
        filteredHead = head;
    } else {
        filteredHead.reset();
    }
    if (!publisher.isActive() && !preview) {
        if (spectatorBloom) removeSpectatorBloom();
        if (spectatorEffect) removeSpectatorEffect();
    }

    if ((parent && render) || needsAnchor) {
        auto forward = parent ? parent->get_forward() : mainTransform->get_forward();
        float horizontalLength = std::sqrt(forward.x * forward.x + forward.z * forward.z);
        if (horizontalLength > 0.001f) {
            forwardX = forward.x / horizontalLength;
            forwardZ = forward.z / horizontalLength;
        }
    }

    if (!render) return;

    spectatorCamera->set_backgroundColor(mainCamera->get_backgroundColor());
    spectatorCamera->set_nearClipPlane(mainCamera->get_nearClipPlane());
    spectatorCamera->set_farClipPlane(mainCamera->get_farClipPlane());
    spectatorCamera->set_cullingMask(mainCamera->get_cullingMask());
    spectatorCamera->set_depthTextureMode(mainCamera->get_depthTextureMode());
    spectatorCamera->set_fieldOfView(std::clamp(getConfig().CameraFOV.GetValue(), 1.0f, 179.0f));
    const auto clearFlags = mainCamera->get_clearFlags();
    // The offscreen spectator has no earlier camera pass to initialize its color buffer.
    spectatorCamera->set_clearFlags(
        clearFlags == UnityEngine::CameraClearFlags::Depth || clearFlags == UnityEngine::CameraClearFlags::Nothing
            ? UnityEngine::CameraClearFlags::SolidColor : clearFlags);
    const bool hadEffect = static_cast<bool>(spectatorEffect);
    const bool hadBloom = static_cast<bool>(spectatorBloom);
    updateSpectatorEffect(mainCamera.ptr());
    updateSpectatorBloom(mainCamera.ptr());
    // Unity destroys old components at frame end. Keep the last published image
    // until the next render can attach the new scene's effects.
    if ((hadEffect && !spectatorEffect) || (hadBloom && !spectatorBloom)) {
        const auto color = mainCamera->get_backgroundColor();
        logger.info("Skipped spectator frame during effect teardown: main={}, bloom={}, clear flags={}, background RGB=({}, {}, {})",
                    hadEffect && !spectatorEffect, hadBloom && !spectatorBloom,
                    static_cast<int>(clearFlags), color.r, color.g, color.b);
        return;
    }
    updateCameraPose(parent ? parent.ptr() : nullptr, laneAngle);

    // Keep the floor panel out of the spectator feed, including when looking down.
    if (preview) Settings::setPreviewCanvasEnabled(false);
    auto* captured = captureFrame ? publisher.render(spectatorCamera.ptr()) : nullptr;
    if (preview) {
        Settings::updateCameraPreview(spectatorCamera.ptr(), captured);
        Settings::setPreviewCanvasEnabled(true);
    }
}

static void updateCameraPose(UnityEngine::Transform* parent, float laneAngle) {
    auto transform = spectatorObject->get_transform();
    if (filteredHead) {
        // Use the filtered orientation for the setback too, so raw head turns cannot shake the position.
        const auto offset = UnityEngine::Quaternion::op_Multiply(filteredHead->rotation, UnityEngine::Vector3(0, 0, -0.20f));
        const auto& p = filteredHead->position;
        transform->SetPositionAndRotation(UnityEngine::Vector3(p.x + offset.x, p.y + offset.y, p.z + offset.z),
                                          filteredHead->rotation);
        return;
    }

    float headingX = forwardX;
    float headingZ = forwardZ;
    if (laneAngle != 0.0f) {
        const float radians = laneAngle * (std::numbers::pi_v<float> / 180.0f);
        const float sinYaw = std::sin(radians);
        const float cosYaw = std::cos(radians);
        headingX = forwardX * cosYaw + forwardZ * sinYaw;
        headingZ = forwardZ * cosYaw - forwardX * sinYaw;
    }

    const auto anchor = parent ? parent->TransformPoint(poseAnchor) : poseAnchor;
    const auto cameraPosition = getConfig().CameraPosition.GetValue();
    transform->set_position(UnityEngine::Vector3(
        anchor.x + cameraPosition.x * headingZ - cameraPosition.z * headingX,
        anchor.y + cameraPosition.y,
        anchor.z - cameraPosition.x * headingX - cameraPosition.z * headingZ));
    if (!getConfig().AutoCameraRotation.GetValue()) {
        // Apply the same smoothed turn as the orbit, relative to the saved yaw.
        auto rotation = getConfig().CameraRotation.GetValue();
        rotation.y += laneAngle;
        transform->set_eulerAngles(rotation);
    } else if (cameraPosition.x != 0 || cameraPosition.y != 0 || cameraPosition.z != 0) {
        transform->LookAt(anchor);
    } else {
        // At the anchor there is no direction to look back along.
        transform->LookAt(UnityEngine::Vector3(anchor.x + headingX, anchor.y, anchor.z + headingZ));
    }
}

void destroy() {
    Settings::destroyCameraPreview();
    publisher.stop(spectatorCamera ? spectatorCamera.ptr() : nullptr);
    removeSpectatorBloom();
    removeSpectatorEffect();
    if (spectatorObject) UnityEngine::Object::Destroy(spectatorObject.ptr());
    spectatorObject = nullptr;
    spectatorCamera = nullptr;
    trackedCamera = nullptr;
    poseParent = nullptr;
    filteredHead.reset();
    laneSpawner.clear();
    hadTracking = false;
    hasPoseAnchor = false;
    nextRegistrationAttempt = {};
    registrationRetryDelay = std::chrono::seconds{5};
}
}
