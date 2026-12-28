#pragma once
#include "HMUI/ViewController.hpp"

namespace UnityEngine {
class Camera;
class RenderTexture;
}

void DidActivate(HMUI::ViewController* self, bool firstActivation, bool, bool);

namespace BeatCam::Settings {
bool previewVisible(bool capturing);
bool previewDue();
void hideCameraPreview();
void updateCameraPreview(UnityEngine::Camera* camera, UnityEngine::RenderTexture* captured);
}
