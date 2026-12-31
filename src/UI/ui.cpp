#include "ui.hpp"

#include "bsml/BSML.hpp"
#include "bsml/Helpers/getters.hpp"
#include "beatsaber-hook/safeptr.hpp"
#include "config.hpp"
#include "grab_pass.hpp"

#include <chrono>
#include <cmath>

#include "UnityEngine/Camera.hpp"
#include "UnityEngine/Canvas.hpp"
#include "UnityEngine/Color.hpp"
#include "UnityEngine/Experimental/Rendering/GraphicsFormat.hpp"
#include "UnityEngine/GameObject.hpp"
#include "UnityEngine/HideFlags.hpp"
#include "UnityEngine/Object.hpp"
#include "UnityEngine/RectTransform.hpp"
#include "UnityEngine/RenderMode.hpp"
#include "UnityEngine/RenderTexture.hpp"
#include "UnityEngine/RenderTextureFormat.hpp"
#include "UnityEngine/Transform.hpp"
#include "UnityEngine/UI/RawImage.hpp"

namespace {
safe_ptr<HMUI::ViewController*, true> settingsView;
safe_ptr<UnityEngine::GameObject*, true> previewFrame;
safe_ptr<UnityEngine::Canvas*, true> previewCanvas;
bool previewPlaced = false;
safe_ptr<UnityEngine::UI::RawImage*, true> previewImage;
std::array<safe_ptr<UnityEngine::RenderTexture*, true>, 2> previewTextures;
std::size_t previewBuffer = 0;
bool usingCapture = false;
std::chrono::steady_clock::time_point nextPreviewFrame{};

void addPreviewEdge(UnityEngine::RectTransform* parent, UnityEngine::Vector2 anchorMin, UnityEngine::Vector2 anchorMax,
                    UnityEngine::Vector2 offsetMin, UnityEngine::Vector2 offsetMax) {
    auto* edgeObject = UnityEngine::GameObject::New_ctor("BeatCam Preview Edge");
    auto* edge = edgeObject->AddComponent<UnityEngine::UI::RawImage*>();
    edge->set_material(BSML::Helpers::GetUINoGlowMat());
    edge->set_color({0.72f, 0.76f, 0.82f, 1.0f});
    edge->set_raycastTarget(false);
    auto rect = edge->get_rectTransform();
    rect->SetParent(parent, false);
    rect->set_anchorMin(anchorMin);
    rect->set_anchorMax(anchorMax);
    rect->set_offsetMin(offsetMin);
    rect->set_offsetMax(offsetMax);
}

void placePreview(UnityEngine::Transform* head) {
    // Anchor once toward the settings menu so looking down doesn't move the panel.
    const auto eye = head->get_position();
    const auto menu = settingsView->get_transform()->get_position();
    const float dx = menu.x - eye.x;
    const float dz = menu.z - eye.z;
    const float distance = std::hypot(dx, dz);
    const float x = distance > 0.01f ? dx / distance : 0.0f;
    const float z = distance > 0.01f ? dz / distance : 1.0f;
    auto origin = head->get_parent();
    const float originY = origin ? origin->get_position().y : 0.0f;
    const float floor = originY < eye.y - 0.6f ? originY : 0.0f;
    auto panel = previewFrame->get_transform();
    // A small gap prevents flickering against the floor mesh.
    const UnityEngine::Vector3 center(eye.x + 0.65f * x, floor + 0.005f, eye.z + 0.65f * z);
    panel->set_position(center);
    // The canvas faces along -Z. Point +Z down and the top edge toward the menu.
    panel->LookAt(UnityEngine::Vector3(center.x, center.y - 1.0f, center.z), UnityEngine::Vector3(x, 0, z));
    previewPlaced = true;
}

void hidePreview() {
    previewPlaced = false;
    if (nextPreviewFrame != std::chrono::steady_clock::time_point{}) BeatCam::GrabPass::release();
    if (previewFrame) previewFrame->SetActive(false);
    if (previewImage) previewImage->set_texture(nullptr);
    for (auto& texture : previewTextures) {
        if (texture) {
            texture->Release();
            UnityEngine::Object::Destroy(texture.ptr());
        }
        texture.clear();
    }
    nextPreviewFrame = {};
    usingCapture = false;
}
}

void BeatCam::Settings::hideCameraPreview() {
    if (previewPlaced || usingCapture || nextPreviewFrame != std::chrono::steady_clock::time_point{}) hidePreview();
}

void BeatCam::Settings::destroyCameraPreview() {
    hidePreview();
    if (previewFrame) UnityEngine::Object::Destroy(previewFrame.ptr());
    previewFrame.clear();
    previewCanvas.clear();
    previewImage.clear();
    settingsView.clear();
}

bool BeatCam::Settings::previewVisible(bool capturing, UnityEngine::Transform* head) {
    const bool visible = getConfig().ShowCameraPreview.GetValue() && settingsView && previewFrame && previewCanvas && previewImage &&
        settingsView->get_isActivated() && settingsView->get_isInViewControllerHierarchy() &&
        settingsView->get_gameObject()->get_activeInHierarchy();
    if (!visible || capturing != usingCapture) hideCameraPreview();
    if (visible && !previewPlaced) placePreview(head);
    return visible;
}

void BeatCam::Settings::setPreviewCanvasEnabled(bool enabled) {
    if (previewCanvas) previewCanvas->set_enabled(enabled);
}

bool BeatCam::Settings::previewDue() {
    return std::chrono::steady_clock::now() >= nextPreviewFrame;
}

void BeatCam::Settings::updateCameraPreview(UnityEngine::Camera* camera, UnityEngine::RenderTexture* captured) {
    if (captured) {
        // Borrow the publisher's frame; only standalone previews own textures.
        usingCapture = true;
        previewImage->set_texture(captured);
        if (!previewFrame->get_activeSelf()) previewFrame->SetActive(true);
        return;
    }
    const auto now = std::chrono::steady_clock::now();
    nextPreviewFrame = now + std::chrono::milliseconds{50};

    // Render into the buffer the UI is not displaying.
    auto& texture = previewTextures[previewBuffer];
    if (!texture) {
        auto* created = UnityEngine::RenderTexture::New_ctor(640, 360, 0, UnityEngine::RenderTextureFormat::ARGB32);
        if (!created) return;
        created->set_hideFlags(UnityEngine::HideFlags::DontUnloadUnusedAsset);
        created->set_depthStencilFormat(UnityEngine::Experimental::Rendering::GraphicsFormat::D24_UNorm_S8_UInt);
        texture = created;
    }
    if (!texture->IsCreated() && !texture->Create()) {
        nextPreviewFrame = now + std::chrono::seconds{1};
        return;
    }

    auto previousTarget = camera->get_targetTexture();
    camera->set_targetTexture(texture.ptr());
    GrabPass::render(camera);
    camera->set_targetTexture(previousTarget ? previousTarget.ptr() : nullptr);

    previewImage->set_texture(texture.ptr());
    if (!previewFrame->get_activeSelf()) previewFrame->SetActive(true);
    previewBuffer = 1 - previewBuffer;
}

// addedToHierarchy and screenSystemEnabling are generally not needed
void DidActivate(HMUI::ViewController* self, bool firstActivation, bool, bool) {
    if (!firstActivation)
        return;

    auto container = BSML::Lite::CreateScrollableSettingsContainer(self);

    BeatCam::Settings::destroyCameraPreview();
    settingsView = self;
    AddConfigValueToggle(container, getConfig().ShowCameraPreview);

    constexpr float borderWidth = 0.5f;
    System::Type* rectTransformType = i2c::cs_type_of<UnityEngine::RectTransform*>();
    auto* frameObject = UnityEngine::GameObject::New_ctor(
        "BeatCam Preview Frame", ArrayW<System::Type*>{rectTransformType});
    frameObject->SetActive(false);
    UnityEngine::Object::DontDestroyOnLoad(frameObject);
    auto* frameRect = frameObject->GetComponent<UnityEngine::RectTransform*>();
    auto* canvas = frameObject->AddComponent<UnityEngine::Canvas*>();
    canvas->set_renderMode(UnityEngine::RenderMode::WorldSpace);
    previewCanvas = canvas;
    frameRect->set_localScale({0.02f, 0.02f, 0.02f});
    frameRect->set_sizeDelta({49.0f, 28.0f});
    previewFrame = frameObject;

    addPreviewEdge(frameRect, {0, 1}, {1, 1}, {0, -borderWidth}, {0, 0});
    addPreviewEdge(frameRect, {0, 0}, {1, 0}, {0, 0}, {0, borderWidth});
    addPreviewEdge(frameRect, {0, 0}, {0, 1}, {0, 0}, {borderWidth, 0});
    addPreviewEdge(frameRect, {1, 0}, {1, 1}, {-borderWidth, 0}, {0, 0});

    auto* imageObject = UnityEngine::GameObject::New_ctor("BeatCam Camera Preview");
    auto* image = imageObject->AddComponent<UnityEngine::UI::RawImage*>();
    // Keep the preview visible without feeding its opacity into Beat Saber's bloom.
    image->set_material(BSML::Helpers::GetUINoGlowMat());
    image->set_raycastTarget(false);
    auto rect = image->get_rectTransform();
    rect->SetParent(frameRect, false);
    rect->set_anchorMin({0.0f, 0.0f});
    rect->set_anchorMax({1.0f, 1.0f});
    rect->set_offsetMin({borderWidth, borderWidth});
    rect->set_offsetMax({-borderWidth, -borderWidth});
    previewImage = image;

    auto& mode = getConfig().CameraMode;
    if (mode.GetValue() != BeatCam::headsetView) mode.SetValue(BeatCam::thirdPerson, false);
    AddConfigValueDropdownEnum(container, mode, BeatCam::cameraModes);
    AddConfigValueIncrementInt(container, getConfig().HeadsetSmoothing, 1, 0, BeatCam::maxTurnSmoothing);

    AddConfigValueIncrementVector3(container, getConfig().CameraPosition, 2, 0.05f);
    auto& automatic = getConfig().AutoCameraRotation;
    auto axes = AddConfigValueIncrementVector3(container, getConfig().CameraRotation, 0, 1.0f);
    auto updateAxes = [axes](bool autoAim) {
        for (auto* axis : axes) axis->set_interactable(!autoAim);
    };
    updateAxes(automatic.GetValue());
    auto* toggle = BSML::Lite::CreateToggle(container, automatic.GetName(), automatic.GetValue(), [updateAxes](bool autoAim) {
        getConfig().AutoCameraRotation.SetValue(autoAim);
        updateAxes(autoAim);
    });
    toggle->get_transform()->SetSiblingIndex(axes.front()->get_transform()->GetSiblingIndex());
    BSML::Lite::AddHoverHint(toggle, automatic.GetHoverHint());

    AddConfigValueIncrementFloat(container, getConfig().CameraFOV, 1, 1.0f, 1.0f, 179.0f);
    AddConfigValueIncrementInt(container, getConfig().CameraTurnSmoothing, 1, 0, BeatCam::maxTurnSmoothing);

    auto& fps = getConfig().CameraFPS;
    fps.SetValue(BeatCam::configuredCaptureFps(), false);
    AddConfigValueIncrementInt(container, fps, 1, BeatCam::minCaptureFps, BeatCam::maxCaptureFps);

    std::array<std::string_view, BeatCam::captureResolutions.size()> resolutionLabels{};
    for (std::size_t i = 0; i < resolutionLabels.size(); ++i) {
        resolutionLabels[i] = BeatCam::captureResolutions[i].label;
    }
    auto& resolution = getConfig().CameraResolution;
    resolution.SetValue(BeatCam::configuredCaptureResolution(), false);
    AddConfigValueDropdownEnum(container, resolution, resolutionLabels);
}
