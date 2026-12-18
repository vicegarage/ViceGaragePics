// What the mirror's camera may draw. The game's function at kVolume builds the volume outside which nothing is drawn into a mirror's picture: for our
// made-up mirror that left the studio out whenever the player's camera stood behind ours (measured 2026-12-17). For our mirror only, its four planes through the mirror's corners are replaced by planes nothing is outside of (inside is the negative side):
// the 31 places the game's own planes left out gave a new picture 31 times of 31 with this. So the studio may stand anywhere, whatever the camera does.
#pragma once
#include "camera.h"

namespace volume {

constexpr uint32_t kVolume = 0x329B720;
constexpr CodeSum kVolumeCode{kVolume, 12, 0xF3EEBD372FEDEF28ull};

using Volume = uint64_t (*)(void*, float*);
inline Volume g_volume = nullptr;

// out: two groups of four planes, each as four x, four y, four z, four w; the second group (+0x40) is the one through the mirror's corners; +0x80 how many.
inline uint64_t hkVolume(void* view, float* out) {
    const uint64_t r = g_volume(view, out);
    if (camera::g_drawing && *reinterpret_cast<uint32_t*>(reinterpret_cast<uint8_t*>(out) + 0x80) == 8)
        for (int i = 0; i < 4; i++) out[16 + i] = out[20 + i] = out[24 + i] = 0, out[28 + i] = -1;
    return r;
}
inline bool install() {
    return codeIs(kVolumeCode) && !host::hook(kVolume, reinterpret_cast<void*>(hkVolume), reinterpret_cast<void**>(&g_volume));
}

}  // namespace volume
