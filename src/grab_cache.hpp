#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace BeatCam::GrabPass {
// Unity 2022.3.33f1 ARM64. The program, vertex/index buffers, sampler,
// uniform locations and four render-state pointers must travel together.
struct alignas(8) DrawQuad {
    uint32_t program;
    std::byte rest[0x34];
};
static_assert(sizeof(DrawQuad) == 0x38);

struct MonoCache {
    DrawQuad quad{};
    void* context = nullptr;
    bool rendering = false;

    // Queue these transitions on the render thread in camera command order.
    enum Event { Begin, End, Release };
    void event(int id, void* current, void (*dispose)(DrawQuad*)) {
        rendering = id == Begin;
        if (id != Release) return;
        // GL names from a lost context may now identify unrelated resources.
        if (current && current == context && quad.program) dispose(&quad);
        quad = {};
        context = nullptr;
    }

    bool prepare(void* current, bool (*initialize)(DrawQuad*, int, int)) {
        if (!rendering || !current) return false;
        if (current != context) {
            quad = {};
            context = current;
        }
        // Conversion=None, SinglePassStereo=None. Pre-initialize even if
        // Unity's global XR state still says multiview for this render.
        if (!quad.program && !initialize(&quad, 0, 0)) {
            quad = {};
            return false;
        }
        return quad.program != 0;
    }
};

// Only borrow the inline slot for the duration of one native grab. Unity
// can update the quad during the draw, so save the result before restoring.
class ScopedQuad {
    void* slot;
    DrawQuad& mono;
    DrawQuad saved;
public:
    ScopedQuad(void* slot, DrawQuad& mono) : slot(slot), mono(mono) {
        std::memcpy(&saved, slot, sizeof(saved));
        std::memcpy(slot, &mono, sizeof(mono));
    }
    ~ScopedQuad() {
        std::memcpy(&mono, slot, sizeof(mono));
        std::memcpy(slot, &saved, sizeof(saved));
    }
    ScopedQuad(const ScopedQuad&) = delete;
    ScopedQuad& operator=(const ScopedQuad&) = delete;
};
}
