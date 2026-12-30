// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// The HUD demo (src/cluster/video/demo) for a browser: the same drawing, built as WebAssembly for page.html.
#include "cluster/video/demo/show.hpp"
using namespace aa_cluster::demo;

#define NBT_EXPORT extern "C" __attribute__((visibility("default")))
static Show show;
static uint8_t picture[W * H * 4];   // BGRA from the show, RGBA for the page

NBT_EXPORT uint8_t* demo_picture() { return picture; }
NBT_EXPORT int demo_scenes() { return SceneCount; }
NBT_EXPORT unsigned demo_scene_ms(int s) { return unsigned(sceneSeconds(s) * 1000); }
NBT_EXPORT int demo_frame(unsigned mask, unsigned ms) {
    const bool on = show.frame(mask, ms, picture, W * 4);
    for (int i = 0; i < W * H * 4; i += 4) { const uint8_t b = picture[i]; picture[i] = picture[i + 2]; picture[i + 2] = b; }
    return on;
}
