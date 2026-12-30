// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// A made-up 800x480 phone picture for the icon tests: a day map with parks, water, roads and a blue route, and the
// green maneuver card with the places and colour measured in the car. No real route is in it.
#pragma once
#include <stdint.h>
#include <string.h>
#include "cluster/video/banner_icon.hpp"

namespace banner_picture {

enum { W = 800, H = 480 };
struct Look { int card_x, card_y, noise; bool card, icon, then_row; int bend; bool night; int minutes, traffic; };   // traffic: 0..3, the time's colour   // bend: the arrow's head, + right
inline Look usual() { Look l = {331, 94, 0, true, true, true, 1, false, 2, 0}; return l; }

inline void fill(uint8_t* px, int stride, int x0, int y0, int w, int h, int r, int g, int b) {
    for (int y = y0; y < y0 + h; ++y)
        for (int x = x0; x < x0 + w; ++x) {
            if (x < 0 || y < 0 || x >= W || y >= H) continue;
            uint8_t* p = px + y * stride + x * 4;
            p[0] = uint8_t(b); p[1] = uint8_t(g); p[2] = uint8_t(r); p[3] = 255;
        }
}
// The icon's box within the picture for this look.
inline aa_cluster::BannerBox icon_box(const Look& l) {
    aa_cluster::BannerBox b = {l.card_x + 49, l.card_y + 32, l.card_x + 81, l.card_y + 79};
    return b;
}
inline void draw(uint8_t* px, int stride, const Look& l) {
    fill(px, stride, 0, 0, W, H, 233, 236, 239);          // land
    fill(px, stride, 0, 0, 300, 140, 195, 236, 207);      // a park
    fill(px, stride, 500, 380, 300, 100, 144, 218, 238);  // water
    fill(px, stride, 120, 0, 24, H, 170, 185, 201);       // a road
    fill(px, stride, 200, 60, 22, 420, 15, 83, 255);      // the route
    if (l.night) {   // the colours that misled the first version in the car: parks and the edges of a route and labels
        fill(px, stride, 0, 0, W, H, 49, 64, 84);
        fill(px, stride, 232, 0, 533, 88, 0, 78, 102);
        fill(px, stride, 200, 60, 22, 420, 32, 106, 127);
        for (int k = 0; k < 40; ++k) fill(px, stride, 240 + (k * 37) % 88, 100 + k * 4, 4, 4, 0, 109, 111);
        fill(px, stride, 236, 150, 80, 40, 230, 230, 230);
    }
    if (l.card) {
        const int x = l.card_x, y = l.card_y;
        fill(px, stride, x, y, 425, 175, 0, 109, 111);
        fill(px, stride, x, y + 175, 425, 70, 255, 255, 255);             // the arrival row
        for (int k = 0; k < 8; ++k) {                                       // rounded corners: the map shows
            fill(px, stride, x, y + k, 8 - k, 1, 233, 236, 239);
            fill(px, stride, x + 417 + k, y + k, 8 - k, 1, 233, 236, 239);
        }
        // "12 min . 4 km" with the colours measured in the car; as blocks, the i with its dot.
        static const int kDay[4][3] = {{32, 32, 32}, {26, 102, 51}, {176, 96, 0}, {165, 45, 40}};
        static const int kNight[4][3] = {{230, 230, 230}, {129, 201, 149}, {253, 187, 44}, {235, 185, 185}};
        if (l.night) fill(px, stride, x, y + 175, 425, 70, 19, 19, 19);
        const int* c = (l.night ? kNight : kDay)[l.traffic], grey = l.night ? 196 : 71, t = y + 175 + 23;
        int at = x + 21;
        for (int k = 0; k < l.minutes; ++k, at += 14) fill(px, stride, at, t, 10, 20, c[0], c[1], c[2]);
        at += 5;
        fill(px, stride, at, t + 6, 16, 14, c[0], c[1], c[2]);
        fill(px, stride, at + 19, t + 6, 3, 14, c[0], c[1], c[2]);
        fill(px, stride, at + 19, t, 3, 3, c[0], c[1], c[2]);
        fill(px, stride, at + 25, t + 6, 10, 14, c[0], c[1], c[2]);
        if (l.minutes) fill(px, stride, at + 43, t + 9, 4, 4, grey, grey, grey);
        fill(px, stride, at + 55, t, 12, 20, grey, grey, grey);
        fill(px, stride, at + 72, t + 6, 40, 14, grey, grey, grey);
        if (l.minutes) fill(px, stride, at + 120, t + 9, 4, 4, grey, grey, grey);
        for (int k = 0; k < 4; ++k) fill(px, stride, at + 132 + k * 14 + (k > 1 ? 8 : 0), t, 10, 20, grey, grey, grey);   // 15:31
        fill(px, stride, at + 161, t + 6, 3, 14, grey, grey, grey);
        for (int k = 0; k < 14; ++k) fill(px, stride, x + 119 + k * 20, y + 22, 12, 30, 255, 255, 255);   // distance
        for (int k = 0; k < 20; ++k) fill(px, stride, x + 119 + k * 14, y + 66, 9, 28, 255, 255, 255);    // road
        if (l.icon) {
            const aa_cluster::BannerBox b = icon_box(l);
            const int stem = l.bend > 0 ? b.x0 : b.x1 - 8;
            fill(px, stride, stem, b.y0 + 10, 8, 37, 255, 255, 255);
            fill(px, stride, b.x0, b.y0 + 10, 32, 8, 255, 255, 255);
            fill(px, stride, l.bend > 0 ? b.x1 - 8 : b.x0, b.y0, 8, 28, 255, 255, 255);
            fill(px, stride, b.x0 + 12, b.y0 + 30, 8, 17, 115, 175, 176);  // another road, half see-through
        }
        if (l.then_row) {   // "Potem" and a right turn, 25 x 21
            for (int k = 0; k < 5; ++k) fill(px, stride, x + 23 + k * 15, y + 127, 11, 21, 255, 255, 255);
            fill(px, stride, x + 117, y + 130, 4, 18, 255, 255, 255);
            fill(px, stride, x + 117, y + 130, 25, 4, 255, 255, 255);
            fill(px, stride, x + 134, y + 127, 4, 10, 255, 255, 255);
        }
    }
    if (l.noise) {   // the video's colour error
        unsigned seed = unsigned(l.noise) * 7919u;
        for (int y = 0; y < H; ++y)
            for (int i = 0; i < W * 4; ++i) {
                if (i % 4 == 3) continue;
                seed = seed * 1103515245u + 12345u;
                const int v = px[y * stride + i] + int((seed >> 16) % 25) - 12;
                px[y * stride + i] = uint8_t(v < 0 ? 0 : v > 255 ? 255 : v);
            }
    }
}
} // namespace banner_picture
