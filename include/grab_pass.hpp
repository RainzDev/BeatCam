#pragma once

namespace UnityEngine { class Camera; }

namespace BeatCam::GrabPass {
void install();
void issuePluginEvent(void* callback, int id);
void render(UnityEngine::Camera* camera);
void release();
}
