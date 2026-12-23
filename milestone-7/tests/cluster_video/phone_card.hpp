// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// A made-up phone picture (banner_picture.hpp) with a readable card: a maneuver's arrow, the "then" row and the bar with
// the remaining time, distance and arrival. For previews and tools/hud-tester; the HUD beta cuts its icon out of it.
#pragma once
#include "banner_picture.hpp"
#include "cluster/video/hud_renderer.hpp"

namespace banner_picture {

struct Card {
    bool night;
    int traffic;            // 0..3: plain, green, orange, red
    int type, angle;        // Android Auto's maneuver type, a roundabout's exit angle (0 = not known)
    int next;               // the maneuver in the "then" row, 0 = none
    const char *time, *distance, *clock;
};

inline void draw_card(uint8_t* px, const Card& c) {
    using namespace aa_cluster;
    Look l = usual();
    l.night = c.night;
    l.then_row = l.icon = false;
    draw(px, W * 4, l);
    static const hud::Rgb kDay[] = {{32, 32, 32}, {26, 102, 51}, {176, 96, 0}, {165, 45, 40}},
                          kNight[] = {{230, 230, 230}, {129, 201, 149}, {253, 187, 44}, {235, 185, 185}};
    const uint8_t g = uint8_t(c.night ? 196 : 71);
    const hud::Rgb white = {255, 255, 255}, grey = {g, g, g};
    const int x = l.card_x, y = l.card_y, back = c.night ? 19 : 255;
    fill(px, W * 4, x, y + 175, 425, 70, back, back, back);
    hud::Canvas cv = {px, W, H, W * 4};
    const float line = float(y + 175 + 43);
    float at = x + 21 + hud::draw_text(cv, card::kRegular22, float(x + 21), line, 200, c.time, 1.2f, c.night ? kNight[c.traffic] : kDay[c.traffic]);
    const char* const rest[] = {c.distance, c.clock};
    static hud::Mask mk;
    mk.begin(cv.w, cv.h);
    for (int i = 0; i < 2; ++i) {
        hud::disc(mk, at + 10, line - 9, 2);
        hud::paint(cv, mk, grey);
        at += 20 + hud::draw_text(cv, card::kRegular22, at + 20, line, 120, rest[i], 1.2f, grey);
    }
    hud::Palette pal = hud::default_palette();
    pal.accent = white;
    pal.muted = hud::Rgb();
    pal.muted.r = 129; pal.muted.g = 183; pal.muted.b = 184;   // the unused part of a ring, as in the car
    NavVectorFields f;
    nav_clear(f);
    f.aa_type = uint8_t(c.type);
    if (c.angle) { f.flags |= FlagExitAngle; f.exit_angle = int16_t(c.angle); }
    hud::draw_maneuver(cv, mk, pal, hud::maneuver_of(f), float(x + 36), float(y + 28), 56);
    if (c.next) {
        f.aa_type = uint8_t(c.next);
        const float w = hud::draw_text(cv, card::kRegular22, float(x + 23), float(y + 147), 120, "Potem", 1, white);
        hud::draw_maneuver(cv, mk, pal, hud::maneuver_of(f), x + 23 + w + 8, float(y + 126), 26);
    }
}

} // namespace banner_picture
