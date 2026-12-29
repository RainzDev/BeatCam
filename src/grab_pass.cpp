#include "grab_pass.hpp"
#include "grab_cache.hpp"
#include "main.hpp"

#include "beatsaber-hook/hooking.hpp"
#include "UnityEngine/Camera.hpp"
#include "UnityEngine/Graphics.hpp"
#include "UnityEngine/Rendering/CommandBuffer.hpp"
#include "UnityEngine/Rendering/CommandBufferPool.hpp"

#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <link.h>
#include <string_view>

namespace BeatCam::GrabPass {
namespace {
// Offsets in the two known Quest 1.40.8 libunity builds. Never apply this
// private layout to another Unity build, even if its version string matches.
struct Layout {
    const char* buildId;
    uintptr_t grab, initialize, dispose;
};
constexpr Layout builds[] = {
    {"\xd7\x2b\x76\xa2\x1d\x65\x60\xdb", 0x13faac8, 0x13f52e8, 0x13f65c4}, // modded
    {"\xe2\xa6\xef\xf4\xcd\x86\xfb\xbc", 0xc03434, 0xbfe58c, 0xbff6cc},     // stock
};
constexpr size_t quadOffset = 0x230;

bool (*initialize)(DrawQuad*, int, int);
void (*dispose)(DrawQuad*);
thread_local MonoCache cache;
bool installed = false;

bool createMono(DrawQuad* quad, int conversion, int mode) {
    initialize(quad, conversion, mode);
    // Replay can hook the initializer with a void return. Check the actual
    // program instead of depending on the return register in that case.
    GLint linked = GL_FALSE;
    if (quad->program) glGetProgramiv(quad->program, GL_LINK_STATUS, &linked);
    if (linked) return true;
    dispose(quad);
    return false;
}

MAKE_HOOK(GrabIntoRenderTexture, (nullptr), void, void* framebuffer, void* target,
                   int x, int y, int width, int height) {
    if (cache.rendering && cache.prepare(eglGetCurrentContext(), createMono)) {
        ScopedQuad scope(static_cast<std::byte*>(framebuffer) + quadOffset, cache.quad);
        return GrabIntoRenderTexture(framebuffer, target, x, y, width, height);
    }
    GrabIntoRenderTexture(framebuffer, target, x, y, width, height);
}

void onRenderEvent(int id) {
    cache.event(id, id == MonoCache::Release ? eglGetCurrentContext() : nullptr, dispose);
}

void enqueue(int id) {
    auto callback = reinterpret_cast<void*>(&onRenderEvent);
    issuePluginEvent(callback, id);
}

const Layout* findLayout(const dl_phdr_info& image) {
    for (size_t i = 0; i < image.dlpi_phnum; ++i) {
        const auto& ph = image.dlpi_phdr[i];
        if (ph.p_type != PT_NOTE) continue;
        bool mapped = false;
        for (size_t j = 0; j < image.dlpi_phnum; ++j) {
            const auto& load = image.dlpi_phdr[j];
            if (load.p_type == PT_LOAD && (load.p_flags & PF_R) && ph.p_vaddr >= load.p_vaddr &&
                ph.p_vaddr + ph.p_memsz <= load.p_vaddr + load.p_memsz) mapped = true;
        }
        if (!mapped) continue;
        auto pos = image.dlpi_addr + ph.p_vaddr;
        const auto end = pos + ph.p_memsz;
        while (pos + sizeof(ElfW(Nhdr)) <= end) {
            ElfW(Nhdr) note;
            std::memcpy(&note, reinterpret_cast<void*>(pos), sizeof(note));
            const auto name = pos + sizeof(note);
            const auto desc = name + ((size_t(note.n_namesz) + 3) & ~size_t(3));
            pos = desc + ((size_t(note.n_descsz) + 3) & ~size_t(3));
            if (pos > end) break;
            if (note.n_type == NT_GNU_BUILD_ID && note.n_namesz == 4 && note.n_descsz == 8 &&
                !std::memcmp(reinterpret_cast<void*>(name), "GNU", 4)) {
                for (const auto& layout : builds) {
                    if (!std::memcmp(reinterpret_cast<void*>(desc), layout.buildId, 8)) return &layout;
                }
            }
        }
    }
    return nullptr;
}
}

void issuePluginEvent(void* callback, int id) {
    // 1.47 strips GL.IssuePluginEvent. Submit through Unity's render queue
    // in the same order as Camera.Render, reusing pooled command buffers.
    using UnityEngine::Rendering::CommandBufferPool;
    auto* commands = CommandBufferPool::Get();
    commands->IssuePluginEvent(System::IntPtr(callback), id);
    UnityEngine::Graphics::ExecuteCommandBuffer(commands);
    CommandBufferPool::Release(commands);
}

void install() {
    if (installed) return;
    struct UnityImage { uintptr_t base; const Layout* layout; } unity{};
    dl_iterate_phdr([](dl_phdr_info* image, size_t, void* result) {
        if (!image->dlpi_name || !std::string_view(image->dlpi_name).ends_with("libunity.so")) return 0;
        *static_cast<UnityImage*>(result) = {image->dlpi_addr, findLayout(*image)};
        return 1;
    }, &unity);
    if (unity.layout) {
        auto* grab = reinterpret_cast<void*>(unity.base + unity.layout->grab);
        // Leave other detours alone. Replay hooks the inner initializer.
        constexpr uint32_t prologue[] = {0xd10683ff, 0xa9147bfd, 0xa9156ffc, 0xa91667fa, 0xa9175ff8};
        if (!std::memcmp(grab, prologue, sizeof(prologue))) {
            initialize = reinterpret_cast<decltype(initialize)>(unity.base + unity.layout->initialize);
            dispose = reinterpret_cast<decltype(dispose)>(unity.base + unity.layout->dispose);
            INSTALL_HOOK(logger, GrabIntoRenderTexture, grab);
            installed = hook_GrabIntoRenderTexture::GrabIntoRenderTexture != nullptr;
        }
    }
    if (installed) logger.info("Enabled isolated spectator GrabPass");
    else logger.warn("Spectator GrabPass unchanged: unsupported or already hooked libunity");
}

void render(UnityEngine::Camera* camera) {
    if (!installed) return camera->Render();
    enqueue(MonoCache::Begin);
    struct EndRender { ~EndRender() { enqueue(MonoCache::End); } } end;
    camera->Render();
}

void release() {
    if (installed) enqueue(MonoCache::Release);
}
}
