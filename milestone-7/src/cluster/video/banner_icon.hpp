// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// The maneuver icon cut out of the phone's cluster map (HUD beta, docs/hud-vector.md). Google Maps draws the next
// maneuver on a green card over its map; the icon on it shows what the navigation data does not say (a roundabout's
// real exits). It is read from the phone's full 800 x 480 picture, not from the picture scaled for the HUD, and is
// scaled once, when the HUD is drawn (hud_renderer.hpp draw_video_icon).
//
// The card is found by its colour (measured in the car, day and night theme: 0,109,111 give or take 2), not by its place, so another size or
// side of the map works too. The icon is white on it: its red channel alone (card 0, icon 255) is the opacity, which
// keeps smooth edges and drops the map around the card.
// No card (Waze, another layout) = false: the HUD draws its own arrow.
// Pure: tests/cluster_video/test_banner_icon.cpp.
#pragma once
#include <stdint.h>
#include <string.h>

namespace aa_cluster {

enum {
    IconMaxSide = 120,       // larger than this is not an icon
    IconMinSide = 14,
    IconGridX = 4, IconGridY = 4,   // the card is looked for on every fourth pixel both ways
    IconInset = 12           // skips the card's rounded corners, where the map shows
};

struct VideoIcon {
    int w, h;                                  // 0 = none
    uint8_t a[IconMaxSide * IconMaxSide];      // opacity, w bytes a row
    VideoIcon() : w(0), h(0) {}
};
struct BannerBox { int x0, y0, x1, y1; };      // [x0, x1) x [y0, y1)

// The card's green, with room for the video's colour error, and no more: at night the map's parks are 0,78,102 and
// the edges of the route's cyan around 25,100,120.
inline bool banner_green(const uint8_t* bgra) {
    const int b = bgra[0], g = bgra[1], r = bgra[2], d = g - b;
    return r <= 14 && g >= 97 && g <= 121 && b >= 99 && b <= 123 && d >= -14 && d <= 14;
}

// The green card: the tallest stack of rows that are mostly green over one wide stretch.
inline bool find_banner(const uint8_t* px, int w, int h, int stride, BannerBox& out) {
    const int min_w = w / 4, max_gap = w / 8;     // the icon and text interrupt a row's green
    BannerBox best = {0, 0, 0, 0}, run = {0, 0, 0, 0};
    int run_last = -1000;
    for (int y = 0; y < h; y += IconGridY) {
        const uint8_t* row = px + y * stride;
        int x0 = -1, last = 0, hits = 0, bx0 = 0, bx1 = 0;
        for (int x = 0; x <= w; x += IconGridX) {
            const bool green = x < w && banner_green(row + x * 4);
            if (x0 >= 0 && (x + IconGridX > w || (green && x - last > max_gap))) {
                if (green && x - last <= max_gap) { last = x; ++hits; }
                if (last - x0 >= min_w && hits * IconGridX * 5 >= (last - x0) * 2 && last - x0 > bx1 - bx0) {
                    bx0 = x0;
                    bx1 = last + 1;
                }
                x0 = -1;
            }
            if (!green) continue;
            if (x0 < 0) { x0 = x; hits = 0; }
            last = x;
            ++hits;
        }
        if (bx1 <= bx0) continue;
        const bool joins = y - run_last <= 4 * IconGridY && bx0 < run.x1 && bx1 > run.x0;
        if (!joins) { run.x0 = bx0; run.x1 = bx1; run.y0 = y; }
        if (bx0 < run.x0) run.x0 = bx0;
        if (bx1 > run.x1) run.x1 = bx1;
        run.y1 = y + 1;
        run_last = y;
        if (run.y1 - run.y0 > best.y1 - best.y0) best = run;
    }
    out = best;
    if (best.y1 - best.y0 < h / 8) return false;
    // A stray green pixel beside the card (the edge of a label or a route) widened some row: the card's own columns are
    // green over most of its height.
    const int rows = (best.y1 - best.y0 + IconGridY - 1) / IconGridY;
    int left = -1, right = -1;
    for (int x = best.x0; x < best.x1; x += IconGridX) {
        int hits = 0;
        for (int y = best.y0; y < best.y1; y += IconGridY) hits += banner_green(px + y * stride + x * 4);
        if (hits * 2 < rows) continue;
        if (left < 0) left = x;
        right = x;
    }
    if (left < 0 || right - left < min_w) return false;
    out.x0 = left;
    out.x1 = right + 1;
    return true;
}

inline uint8_t icon_opacity(const uint8_t* bgra) {
    const int low = 40, v = (int(bgra[2]) - low) * 255 / (240 - low);   // the card's red with noise .. white
    return uint8_t(v < 0 ? 0 : v > 255 ? 255 : v);
}

// The icon at the card's left, above the "then" row: the first group of rows, then the first group of columns, with
// anything on them.
inline bool cut_banner_icon(const uint8_t* px, int stride, const BannerBox& box, VideoIcon& out) {
    enum { MaxW = 240, MaxH = 480, Mark = 96, RowGap = 9, ColumnGap = 14 };
    const int x0 = box.x0 + IconInset, y0 = box.y0 + IconInset;
    int w = (box.x1 - box.x0) * 27 / 100 - IconInset, h = box.y1 - box.y0 - 2 * IconInset;   // the text starts at 28 %
    if (w > MaxW) w = MaxW;
    if (h > MaxH) h = MaxH;
    out.w = out.h = 0;
    if (w < IconMinSide || h < IconMinSide) return false;
    int top = -1, bottom = -1;
    for (int y = 0; y < h; ++y) {
        const uint8_t* row = px + (y0 + y) * stride + x0 * 4;
        bool ink = false;
        for (int x = 0; x < w && !ink; ++x) ink = icon_opacity(row + x * 4) >= Mark;
        if (ink) { if (top < 0) top = y; bottom = y; }
        else if (top >= 0 && y - bottom > RowGap) {
            if (bottom - top + 1 >= IconMinSide) break;
            top = -1;                                 // a speck: look further down
        }
    }
    if (top < 0) return false;
    int left = -1, right = -1;
    for (int x = 0; x < w; ++x) {
        bool ink = false;
        for (int y = top; y <= bottom && !ink; ++y) ink = icon_opacity(px + (y0 + y) * stride + (x0 + x) * 4) >= Mark;
        if (ink) { if (left < 0) left = x; right = x; }
        else if (left >= 0 && x - right > ColumnGap) break;
    }
    // One pixel more on each side for the smooth edge.
    left -= 1; top -= 1; right += 1; bottom += 1;
    const int iw = right - left + 1, ih = bottom - top + 1;
    // A cut that runs into the text, or an icon low on the card (the "then" row), is not the next maneuver. A row of
    // lanes above the icon pushes it down a little past the middle.
    if (iw > IconMaxSide || ih > IconMaxSide || ih < IconMinSide || right >= w || top > h * 3 / 5) return false;
    for (int y = 0; y < ih; ++y)
        for (int x = 0; x < iw; ++x)
            out.a[y * iw + x] = icon_opacity(px + (y0 + top + y) * stride + (x0 + left + x) * 4);
    out.w = iw;
    out.h = ih;
    return true;
}

inline bool read_banner_icon(const uint8_t* px, int w, int h, int stride, BannerBox& box, VideoIcon& out) {
    out.w = out.h = 0;
    return find_banner(px, w, h, stride, box) && cut_banner_icon(px, stride, box, out);
}

// The same icon again, up to the video's noise: then the HUD is not drawn again.
inline bool same_icon(const VideoIcon& a, const VideoIcon& b) {
    if (a.w != b.w || a.h != b.h) return false;
    const int n = a.w * a.h;
    int off = 0;
    for (int i = 0; i < n; ++i) {
        const int d = int(a.a[i]) - int(b.a[i]);
        off += d > 48 || d < -48;
    }
    return off * 100 <= n;
}

// The card at the same place, up to the grid it is looked for on.
inline bool same_card(const BannerBox& a, const BannerBox& b) {
    const int d[4] = {a.x0 - b.x0, a.y0 - b.y0, a.x1 - b.x1, a.y1 - b.y1};
    for (int i = 0; i < 4; ++i)
        if (d[i] > IconGridX || d[i] < -IconGridX) return false;
    return true;
}

} // namespace aa_cluster
