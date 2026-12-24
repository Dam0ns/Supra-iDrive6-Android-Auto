// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// The HUD demo: when it may play (demo/gate.hpp), its packet, and that no moment of the show draws outside the picture
// (the sanitizers watch) or stays black.
#include <assert.h>
#include <stdio.h>
#include "cluster/video/demo/show.hpp"
#include "cluster/video/hud_options.hpp"
#include "cluster/video/protocol.hpp"
using namespace aa_cluster;
using namespace aa_cluster::demo;

static const CarStands kParked = {1, false, 0, false}, kDriving = {0, true, 1200, true};

static void test_stands() {
    const CarStands unknown = {-1, false, 0, false}, still = {-1, true, 0, false}, lights = {0, true, 0, false},
                    rolling = {1, true, 40, true}, stale = {1, true, 40, false}, lost = {-1, true, 900, false};
    assert(kParked.yes() && still.yes() && stale.yes());
    assert(!unknown.yes() && !lights.yes() && !rolling.yes() && !kDriving.yes() && !lost.yes());
}

static void test_gate() {
    Gate g;
    assert(g.next(false, true, kParked, 5000, 0) == Gate::Nothing && !g.running());
    assert(g.next(true, true, kParked, 5000, 100) == Gate::Started && g.running());
    assert(g.next(true, true, kParked, 5000, 5099) == Gate::Nothing && g.elapsed(5099) == 4999);
    assert(g.next(true, true, kParked, 5000, 5100) == Gate::Ended && !g.running());
    assert(g.next(true, true, kParked, 5000, 0xfffffff0u) == Gate::Started);               // over the clock's wrap
    assert(g.next(true, true, kDriving, 5000, 20) == Gate::Ended && !strcmp(g.why(), "the car moves or is not in P"));
    assert(g.next(false, true, kDriving, 5000, 30) == Gate::Nothing);
    assert(g.next(true, true, kDriving, 5000, 1000) == Gate::Nothing);                     // waits for P, 10 s at most
    assert(g.next(true, true, kDriving, 5000, 10999) == Gate::Nothing);
    assert(g.next(true, true, kDriving, 5000, 11000) == Gate::Refused && !g.running());
    assert(g.next(true, false, kParked, 5000, 20000) == Gate::Nothing);
    assert(g.next(true, true, kParked, 5000, 21000) == Gate::Started);
    assert(g.next(true, false, kParked, 5000, 21010) == Gate::Ended);                      // something above it took the HUD
    assert(g.next(true, true, kParked, 5000, 22000) == Gate::Started && g.next(false, true, kParked, 5000, 22010) == Gate::Ended);
}

static void test_plan() {
    assert(scenesFor(12, 24) == unsigned(AllScenes) && scenesFor(1, 6) == unsigned(AllScenes) && !(scenesFor(1, 7) >> Christmas & 1) &&
           !(scenesFor(11, 30) >> Christmas & 1));
    assert(showLength(AllScenes) == 148500 && showLength(0) == 0);
    assert(pauseAfter(2, 30) == 31 && pauseAfter(33, 30) == 33 && pauseAfter(120, 30) == 120 && pauseAfter(5000, 30) == 400 && pauseAfter(0, 255) == 16);
    uint8_t p[DemoPayloadSize], h[HeaderSize];
    DemoFields f;
    assert(demo_payload(p, true, 25, 70000, 0xabc) == DemoPayloadSize && parse_demo(p, sizeof(p), f) && f.on && f.fps == 25 && f.at_ms == 70000 && f.scenes == 0xabc);
    assert(!parse_demo(p, sizeof(p) - 1, f));
    header(h, Demo, 1, DemoPayloadSize, 0);
    assert(valid_header(h));
    header(h, Demo, 1, DemoPayloadSize + 1, 0);
    assert(!valid_header(h));
    hud::HudOptions o;
    hud::hud_options_reset(o, 0, 255);
    assert(o.demo_fps == 30);
    const char text[] = "demo_fps = 15\ndemo_fps = 90\n";
    hud::hud_options_parse(o, text, sizeof(text) - 1);
    assert(o.demo_fps == 15 && o.errors == 1);
}

static void test_show() {
    static Show show;
    enum { Pad = 3, Stride = (W + Pad) * 4 };
    static uint8_t px[H * Stride];
    memset(px, 77, sizeof(px));
    unsigned dark = 0, longest = 0;
    for (unsigned ms = 0; ms < showLength(AllScenes); ms += 130) {
        assert(show.frame(AllScenes, ms, px, Stride));
        unsigned lit = 0;
        for (int y = 0; y < H; ++y) {
            for (int x = 0; x < W; ++x) { lit += px[y * Stride + x * 4 + 1] > 60; assert(px[y * Stride + x * 4 + 3] == 255); }
            for (int x = W * 4; x < Stride; ++x) assert(px[y * Stride + x] == 77);
        }
        dark = lit < 20 ? dark + 130 : 0;
        if (dark > longest) longest = dark;
    }
    printf("longest dark moment: %u ms\n", longest);
    assert(longest <= 800);
    assert(!show.frame(AllScenes, showLength(AllScenes), px, Stride));
}

int main() {
    test_stands();
    test_gate();
    test_plan();
    test_show();
    printf("HUD_DEMO_OK\n");
    return 0;
}
