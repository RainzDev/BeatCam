// clang++ -std=c++20 tests/grab_cache.cpp -o build/grab_cache_test
#include "../src/grab_cache.hpp"
#include <cassert>
#include <cstdio>
#include <initializer_list>

using namespace BeatCam::GrabPass;

namespace {
int created, disposed;
bool initialize(DrawQuad* quad, int conversion, int stereo) {
    assert(!quad->program && conversion == 0 && stereo == 0);
    quad->program = ++created;
    std::memset(quad->rest, 0x55, sizeof(quad->rest));
    return true;
}
void dispose(DrawQuad* quad) {
    assert(quad->program == unsigned(created));
    ++disposed;
}
}

int main() {
    MonoCache cache;
    int first, second;
    assert(!cache.prepare(&first, initialize));
    cache.event(MonoCache::Begin, &first, dispose);
    assert(!cache.prepare(nullptr, initialize));
    assert(!cache.prepare(&first, [](DrawQuad* quad, int, int) { quad->program = 100; return false; }));
    assert(cache.quad.program == 0);
    cache.event(MonoCache::End, &first, dispose);

    for (bool spectatorFirst : {false, true}) {
        DrawQuad headset{};
        if (!spectatorFirst) std::memset(&headset, 0xa5, sizeof(headset));
        for (int frame = 0; frame < 500; ++frame) {
            const auto saved = headset;
            cache.event(MonoCache::Begin, &first, dispose);
            assert(cache.prepare(&first, initialize));
            {
                ScopedQuad scope(&headset, cache.quad);
                assert(headset.program == unsigned(created));
                assert(headset.rest[0] == std::byte{0x55});
                assert(headset.rest[51] == (frame ? std::byte{0xcc} : std::byte{0x55}));
                headset.rest[51] = std::byte{0xcc}; // lazy state created by Unity
            }
            cache.event(MonoCache::End, &first, dispose);
            assert(!cache.prepare(&first, initialize));
            assert(std::memcmp(&headset, &saved, sizeof(saved)) == 0);
            std::memset(&headset, 0xa5, sizeof(headset));
        }
        cache.event(MonoCache::Release, &first, dispose);
        cache.event(MonoCache::Release, &first, dispose);
        assert(created == disposed);
    }
    assert(created == 2);
    cache.event(MonoCache::Begin, &first, dispose);
    assert(cache.prepare(&first, initialize));
    cache.event(MonoCache::Begin, &second, dispose);
    assert(cache.prepare(&second, initialize));
    assert(created == 4 && disposed == 2);
    cache.event(MonoCache::Release, &second, dispose);
    assert(!cache.rendering && disposed == 3);
    std::puts("PASS: 1000 camera pairs, first-use order, cache reuse, failure, release, context loss");
}
