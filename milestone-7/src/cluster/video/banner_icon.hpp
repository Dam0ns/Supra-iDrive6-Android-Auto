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
// Below the card is a white (at night dark) bar: remaining time, distance, arrival clock. The time is cut out the same
// way, with its colour: Google Maps writes it in green, orange or red for the traffic on the way (cut_banner_eta).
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
    IconInset = 12,          // skips the card's rounded corners, where the map shows
    EtaMaxW = 200, EtaMaxH = 36
};
enum Traffic { TrafficNone = 0, TrafficGreen, TrafficOrange, TrafficRed };   // None: the bar's plain text colour

struct VideoIcon {
    int w, h;                                  // 0 = none
    uint8_t a[IconMaxSide * IconMaxSide];      // opacity, w bytes a row
    int eta_w, eta_h;                          // the remaining time ("12 min"), 0 = none
    uint8_t traffic;
    uint8_t eta[EtaMaxW * EtaMaxH];
    VideoIcon() : w(0), h(0), eta_w(0), eta_h(0), traffic(TrafficNone) {}
    void clear() { w = h = eta_w = eta_h = 0; }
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

inline int channel_max(int a, int b, int c) { return a > b ? (a > c ? a : c) : b > c ? b : c; }
inline uint8_t traffic_of(int r, int g, int b) {
    const int high = channel_max(r, g, b), low = 255 - channel_max(255 - r, 255 - g, 255 - b);
    if (high - low < 25) return TrafficNone;
    if (g == high) return TrafficGreen;
    return r != high ? TrafficNone : (g - b) * 10 > (high - low) * 3 ? TrafficOrange : TrafficRed;
}
// The remaining time at the left of the bar under the card, up to the dot between it and the distance. Another text
// there ("you have arrived") has no such dot and is left out.
inline bool cut_banner_eta(const uint8_t* px, int w, int h, int stride, const BannerBox& box, VideoIcon& out) {
    enum { Left = 14, Top = 14, Rows = 42, Columns = EtaMaxW + 24, MinContrast = 90 };
    out.eta_w = out.eta_h = 0;
    out.traffic = TrafficNone;
    const int x0 = box.x0 + Left, y0 = box.y1 + Top;
    if (x0 + Columns > w || y0 + Rows > h) return false;
    const uint8_t* const corner = px + y0 * stride + (x0 - 4) * 4;
    const int back[3] = {corner[0], corner[1], corner[2]};
    for (int c = 0; c < 3; ++c)
        if (back[c] - back[(c + 1) % 3] > 12 || back[(c + 1) % 3] - back[c] > 12 || (back[c] > 50 && back[c] < 230))
            return false;                                        // not the bar's plain white or black
    uint8_t ink[Rows][Columns];
    for (int y = 0; y < Rows; ++y)
        for (int x = 0; x < Columns; ++x) {
            const uint8_t* p = px + (y0 + y) * stride + (x0 + x) * 4;
            int d[3];
            for (int c = 0; c < 3; ++c) { d[c] = p[c] - back[c]; if (d[c] < 0) d[c] = -d[c]; }
            ink[y][x] = uint8_t(channel_max(d[0], d[1], d[2]));
        }
    // The line's own rows, from everything on it; then letter by letter until the dot.
    int top = Rows, bottom = -1;
    for (int y = 0; y < Rows; ++y)
        for (int x = 0; x < Columns; ++x)
            if (ink[y][x] >= MinContrast) { if (y < top) top = y; bottom = y; break; }
    if (bottom - top < 10 || top == 0 || bottom == Rows - 1) return false;
    int left = -1, right = -1, end = -1;
    for (int x = 0; x < Columns && end < 0;) {
        int stop = x, high = Rows, low = -1;
        for (; stop < Columns; ++stop) {
            bool any = false;
            for (int y = top; y <= bottom; ++y)
                if (ink[y][stop] >= MinContrast) { any = true; if (y < high) high = y; if (y > low) low = y; }
            if (!any) break;
        }
        if (stop == x) { ++x; continue; }
        const int middle = high + low - top - bottom, line = bottom - top;   // twice the distance from the line's middle
        const bool dot = stop - x <= 7 && low - high <= 6 && middle * 3 < line * 2 && middle * 3 > -line * 2;
        if (dot && left >= 0) end = x;
        else { if (left < 0) left = x; right = stop - 1; }
        x = stop;
    }
    if (end < 0 || left < 0) return false;
    if (left > 0) --left;
    ++right;
    --top;
    ++bottom;
    const int ew = right - left + 1, eh = bottom - top + 1;
    if (ew > EtaMaxW || eh > EtaMaxH || ew < 12) return false;
    int peak = 0;
    for (int y = top; y <= bottom; ++y)
        for (int x = left; x <= right; ++x) if (ink[y][x] > peak) peak = ink[y][x];
    long sum[3] = {0, 0, 0}, n = 0;
    for (int y = 0; y < eh; ++y)
        for (int x = 0; x < ew; ++x) {
            const int v = ink[top + y][left + x];
            out.eta[y * ew + x] = uint8_t(v < 12 ? 0 : v * 255 / peak);
            if (v * 10 < peak * 9) continue;                     // the strokes' cores have the text's own colour
            const uint8_t* p = px + (y0 + top + y) * stride + (x0 + left + x) * 4;
            for (int c = 0; c < 3; ++c) sum[c] += p[c];
            ++n;
        }
    out.traffic = traffic_of(int(sum[2] / n), int(sum[1] / n), int(sum[0] / n));
    out.eta_w = ew;
    out.eta_h = eh;
    return true;
}

inline bool read_banner_icon(const uint8_t* px, int w, int h, int stride, BannerBox& box, VideoIcon& out) {
    out.clear();
    if (!find_banner(px, w, h, stride, box) || !cut_banner_icon(px, stride, box, out)) return false;
    cut_banner_eta(px, w, h, stride, box, out);
    return true;
}

// The same icon again, up to the video's noise: then the HUD is not drawn again.
inline bool same_mask(const uint8_t* a, const uint8_t* b, int n) {
    int off = 0;
    for (int i = 0; i < n; ++i) {
        const int d = int(a[i]) - int(b[i]);
        off += d > 48 || d < -48;
    }
    return off * 100 <= n;
}
inline bool same_icon(const VideoIcon& a, const VideoIcon& b) {
    return a.w == b.w && a.h == b.h && same_mask(a.a, b.a, a.w * a.h);
}
inline bool same_eta(const VideoIcon& a, const VideoIcon& b) {
    return a.eta_w == b.eta_w && a.eta_h == b.eta_h && (!a.eta_w || a.traffic == b.traffic) &&
           same_mask(a.eta, b.eta, a.eta_w * a.eta_h);
}
inline void copy_eta(VideoIcon& to, const VideoIcon& from) {
    to.eta_w = from.eta_w;
    to.eta_h = from.eta_h;
    to.traffic = from.traffic;
    memcpy(to.eta, from.eta, sizeof(to.eta));
}

// The card at the same place, up to the grid it is looked for on.
inline bool same_card(const BannerBox& a, const BannerBox& b) {
    const int d[4] = {a.x0 - b.x0, a.y0 - b.y0, a.x1 - b.x1, a.y1 - b.y1};
    for (int i = 0; i < 4; ++i)
        if (d[i] > IconGridX || d[i] < -IconGridX) return false;
    return true;
}

} // namespace aa_cluster
