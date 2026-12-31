#pragma once
#include "HMUI/ViewController.hpp"

namespace UnityEngine {
class Camera;
class RenderTexture;
class Transform;
}

void DidActivate(HMUI::ViewController* self, bool firstActivation, bool, bool);

namespace BeatCam::Settings {
bool previewVisible(bool capturing, UnityEngine::Transform* head);
void setPreviewCanvasEnabled(bool enabled);
bool previewDue();
void hideCameraPreview();
void destroyCameraPreview();
void updateCameraPreview(UnityEngine::Camera* camera, UnityEngine::RenderTexture* captured);
}
