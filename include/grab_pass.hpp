#pragma once

namespace UnityEngine { class Camera; }

namespace BeatCam::GrabPass {
void install();
void render(UnityEngine::Camera* camera);
void release();
}
