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
// Below the card is a white (at night dark) bar: remaining time, distance, arrival clock. They are cut out the same way,
// the time with its colour: green, orange or red for the traffic on the way (cut_banner_bar). The card's "then" row
// gives the maneuver after this one (cut_banner_next).
// No card (Waze, another layout) = false: the HUD draws its own arrow.
// Pure: tests/cluster_video/test_banner_icon.cpp.
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

namespace aa_cluster {

enum {
    IconMaxSide = 120,       // larger than this is not an icon
    IconMinSide = 14,
    IconGridX = 4, IconGridY = 4,   // the card is looked for on every fourth pixel both ways
    IconInset = 12,          // skips the card's rounded corners, where the map shows
    BarMaxH = 36
};
enum Traffic { TrafficNone = 0, TrafficGreen, TrafficOrange, TrafficRed };   // None: the bar's plain text colour

template <int W, int H> struct CutMask {        // opacity, w bytes a row
    enum { MaxW = W, MaxH = H };
    int w, h;                                  // 0 = none
    uint8_t a[W * H];
    CutMask() : w(0), h(0) {}
};
typedef CutMask<240, BarMaxH> TimeMask;        // "1 godz. 25 min"
typedef CutMask<120, BarMaxH> BarMask;         // "20 km", "15:31"
typedef CutMask<48, 40> NextMask;
struct VideoIcon {
    int w, h;                                  // 0 = none
    uint8_t a[IconMaxSide * IconMaxSide];      // opacity, w bytes a row
    int bottom;                                // its last row in the picture
    TimeMask time;                             // the bar under the card
    BarMask distance, clock;
    uint8_t digit_top, digit_h;                // where a digit is on their rows
    uint8_t traffic;                           // the time's colour
    NextMask next;                             // the maneuver after this one
    VideoIcon() : w(0), h(0), bottom(0), digit_top(0), digit_h(0), traffic(TrafficNone) {}
    void clear_bar() { time.w = distance.w = clock.w = time.h = distance.h = clock.h = 0; traffic = TrafficNone; }
    void clear_rest() { clear_bar(); next.w = next.h = 0; }
    void clear() { w = h = 0; clear_rest(); }
};
struct BannerBox { int x0, y0, x1, y1; };      // [x0, x1) x [y0, y1)

// The card's green, with room for the video's colour error, and no more: at night the map's parks are 0,78,102 and
// the edges of the route's cyan around 25,100,120.
inline bool banner_green(const uint8_t* bgra) {
    const int r = bgra[2];
    if (r > 14) return false;   // most of the map: one read, for the picture's memory is slow (CardReader)
    const int b = bgra[0], g = bgra[1], d = g - b;
    return g >= 97 && g <= 121 && b >= 99 && b <= 123 && d >= -14 && d <= 14;
}

// The green card: the tallest stack of rows that are mostly green over one wide stretch.
// Looked for in `in`, whose x0 and y0 are on the grid.
inline bool find_banner_in(const uint8_t* px, int w, int h, int stride, const BannerBox& in, BannerBox& out) {
    const int min_w = w / 4, max_gap = w / 8;     // the icon and text interrupt a row's green
    BannerBox best = {0, 0, 0, 0}, run = {0, 0, 0, 0};
    int run_last = -1000;
    for (int y = in.y0; y < in.y1; y += IconGridY) {
        const uint8_t* row = px + y * stride;
        int x0 = -1, last = 0, hits = 0, bx0 = 0, bx1 = 0;
        for (int x = in.x0; x <= in.x1; x += IconGridX) {
            const bool green = x < in.x1 && banner_green(row + x * 4);
            if (x0 >= 0 && (x + IconGridX > in.x1 || (green && x - last > max_gap))) {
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

// A quick look at every fourth row of the grid: a card is at least h / 8 high, one of them has a wide green stretch.
inline bool banner_likely(const uint8_t* px, int w, int h, int stride) {
    for (int y = 2 * IconGridY; y < h; y += 4 * IconGridY) {
        const uint8_t* row = px + y * stride;
        int x0 = -1, last = 0, hits = 0;
        for (int x = 0; x < w; x += IconGridX) {
            if (!banner_green(row + x * 4)) continue;
            if (x0 < 0 || x - last > w / 8) { x0 = x; hits = 0; }
            last = x;
            ++hits;
            if (last - x0 >= w / 4 && hits * IconGridX * 5 >= (last - x0) * 2) return true;
        }
    }
    return false;
}
inline bool find_banner(const uint8_t* px, int w, int h, int stride, BannerBox& out) {
    const BannerBox all = {0, 0, w, h};
    out.x0 = out.y0 = out.x1 = out.y1 = 0;
    return find_banner_in(px, w, h, stride, all, out);
}
// Near where it was the last time. False: it is not there, or no longer whole within Margin, so look everywhere.
inline bool find_banner_near(const uint8_t* px, int w, int h, int stride, const BannerBox& was, BannerBox& out) {
    enum { Margin = 4 * IconGridX };
    BannerBox in = {(was.x0 - Margin) / IconGridX * IconGridX, (was.y0 - Margin) / IconGridY * IconGridY, was.x1 + Margin, was.y1 + Margin};
    if (in.x0 < 0) in.x0 = 0;
    if (in.y0 < 0) in.y0 = 0;
    if (in.x1 > w) in.x1 = w;
    if (in.y1 > h) in.y1 = h;
    return find_banner_in(px, w, h, stride, in, out) &&
           (out.x0 > in.x0 || !in.x0) && (out.y0 > in.y0 || !in.y0) &&
           (out.x1 + IconGridX <= in.x1 || in.x1 == w) && (out.y1 + IconGridY <= in.y1 || in.y1 == h);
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
    out.bottom = y0 + bottom;
    return true;
}

// The empty middle of a roundabout's ring, for the exit number: the largest circle with the ring's line around it. The
// exit's arrow moves the ring about in the cut, so it is looked for. The unused part of the ring is dimmer. Centre and
// radius in the cut's pixels; false = no closed ring, or no room for a digit.
inline bool find_ring_hole(const VideoIcon& icon, float& cx, float& cy, float& radius) {
    enum { Line = 48, Rays = 16, MinHits = 14, MinRadius = 5 };
    static const float kX[Rays] = {1, .924f, .707f, .383f, 0, -.383f, -.707f, -.924f, -1, -.924f, -.707f, -.383f, 0, .383f, .707f, .924f};
    int best = MinRadius - 1, sum_x = 0, sum_y = 0, n = 0;
    for (int y = 0; y < icon.h; ++y)
        for (int x = 0; x < icon.w; ++x) {
            if (icon.a[y * icon.w + x] >= Line) continue;
            int hits = 0, nearest = IconMaxSide;
            for (int k = 0; k < Rays && nearest >= best && hits + Rays - k >= MinHits; ++k) {
                const float dx = kX[k], dy = kX[(k + 12) % Rays];
                for (int d = 1; d < IconMaxSide; ++d) {
                    const int px = int(x + 0.5f + dx * d + 1) - 1, py = int(y + 0.5f + dy * d + 1) - 1;   // floor
                    if (px < 0 || py < 0 || px >= icon.w || py >= icon.h) break;
                    if (icon.a[py * icon.w + px] < Line) continue;
                    ++hits;
                    if (d < nearest) nearest = d;
                    break;
                }
            }
            if (hits < MinHits || nearest < best || nearest < MinRadius) continue;
            if (nearest > best) { best = nearest; sum_x = sum_y = n = 0; }
            sum_x += x; sum_y += y; ++n;
        }
    if (!n) return false;
    cx = float(sum_x) / n + 0.5f;
    cy = float(sum_y) / n + 0.5f;
    radius = best - 0.5f;
    return true;
}

// find_ring_hole also finds the space between a turn's arrow and the grey other road. A roundabout's line is as far away
// all the way round.
inline bool round_hole(const VideoIcon& icon, float cx, float cy, float radius) {
    enum { Line = 48, Rays = 32 };
    int hits = 0;
    for (int k = 0; k < Rays; ++k) {
        const float a = k * (6.2831853f / Rays), dx = cosf(a), dy = sinf(a), most = radius * 1.3f + 2;
        for (float d = radius - 2; d <= most; d += 0.5f) {
            const int px = int(cx + dx * d), py = int(cy + dy * d);
            if (px < 0 || py < 0 || px >= icon.w || py >= icon.h) break;
            if (icon.a[py * icon.w + px] >= Line) { ++hits; break; }
        }
    }
    return hits >= Rays - 2;
}
inline bool is_ring(const VideoIcon& icon) {
    float x, y, r;
    return icon.w > 0 && find_ring_hole(icon, x, y, r) && round_hole(icon, x, y, r);
}

inline int channel_max(int a, int b, int c) { return a > b ? (a > c ? a : c) : b > c ? b : c; }
inline uint8_t traffic_of(int r, int g, int b) {
    const int high = channel_max(r, g, b), low = 255 - channel_max(255 - r, 255 - g, 255 - b);
    if (high - low < 25) return TrafficNone;
    if (g == high) return TrafficGreen;
    return r != high ? TrafficNone : (g - b) * 10 > (high - low) * 3 ? TrafficOrange : TrafficRed;
}
// The bar under the card: "36 min . 20 km . 15:31", three parts with dots between them (BarTime, BarDistance, BarClock),
// each cut on the same rows, with the first digit's own rows as its size. Another text there ("you have arrived") has no
// dot and gives none.
template <class M> inline bool cut_part(const uint8_t* ink, int columns, int top, int bottom, int left, int right, M& out) {
    const int w = right - left + 3, h = bottom - top + 3;
    out.w = out.h = 0;
    if (w > M::MaxW || h > M::MaxH || left < 1 || right + 1 >= columns) return false;
    int peak = 1;
    for (int y = top; y <= bottom; ++y)
        for (int x = left; x <= right; ++x) if (ink[y * columns + x] > peak) peak = ink[y * columns + x];
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const int v = ink[(top - 1 + y) * columns + left - 1 + x];
            out.a[y * w + x] = uint8_t(v < 12 ? 0 : v >= peak ? 255 : v * 255 / peak);
        }
    out.w = w;
    out.h = h;
    return true;
}
inline bool cut_banner_bar(const uint8_t* px, int w, int h, int stride, const BannerBox& box, VideoIcon& out) {
    enum { Left = 14, Top = 14, Rows = 42, Columns = 400, MinContrast = 90, WordGap = 30 };
    out.clear_bar();
    const int x0 = box.x0 + Left, y0 = box.y1 + Top;
    int columns = box.x1 - Left - x0;
    if (columns > Columns) columns = Columns;
    if (columns < 100 || x0 + columns > w || y0 + Rows > h) return false;
    const uint8_t* const corner = px + y0 * stride + (x0 - 4) * 4;
    const int back[3] = {corner[0], corner[1], corner[2]};
    for (int c = 0; c < 3; ++c)
        if (back[c] - back[(c + 1) % 3] > 12 || back[(c + 1) % 3] - back[c] > 12 || (back[c] > 50 && back[c] < 230))
            return false;                                        // not the bar's plain white or black
    uint8_t ink[Rows * Columns];
    int top = Rows, bottom = -1;                                  // the line's own rows
    for (int y = 0; y < Rows; ++y)
        for (int x = 0; x < columns; ++x) {
            const uint8_t* p = px + (y0 + y) * stride + (x0 + x) * 4;
            int d[3];
            for (int c = 0; c < 3; ++c) { d[c] = p[c] - back[c]; if (d[c] < 0) d[c] = -d[c]; }
            const int v = channel_max(d[0], d[1], d[2]);
            ink[y * columns + x] = uint8_t(v);
            if (v >= MinContrast) { if (y < top) top = y; bottom = y; }
        }
    if (bottom - top < 10 || top == 0 || bottom == Rows - 1) return false;
    int left[3], right[3], digit_top = 0, digit_bottom = 0, part = 0, last = -1;
    bool open = false, dots = false;
    for (int x = 0; x < columns && part < 3;) {                     // letter by letter
        int stop = x, high = Rows, low = -1;
        for (; stop < columns; ++stop) {
            bool any = false;
            for (int y = top; y <= bottom; ++y)
                if (ink[y * columns + stop] >= MinContrast) { any = true; if (y < high) high = y; if (y > low) low = y; }
            if (!any) break;
        }
        if (stop == x) { ++x; continue; }
        if (last >= 0 && x - last > WordGap) break;                 // something else on the bar
        // Twice the distance from the first digit's middle: the full stop of "1 godz. 25 min" is at its foot.
        const int middle = high + low - digit_top - digit_bottom, digit = digit_bottom - digit_top;
        if (open && stop - x <= 7 && low - high <= 6 && middle * 10 < digit * 6 && middle * 10 > -digit * 6) {
            ++part;
            open = false;
            dots = true;
        } else {
            if (!open) { left[part] = x; open = true; }
            right[part] = stop - 1;
            if (last < 0) { digit_top = high; digit_bottom = low; }
        }
        last = stop - 1;
        x = stop;
    }
    if (!dots || digit_bottom - digit_top < 8) return false;
    const int parts = part + int(open);
    if (!cut_part(ink, columns, top, bottom, left[0], right[0], out.time)) return false;
    if (parts > 1) cut_part(ink, columns, top, bottom, left[1], right[1], out.distance);
    if (parts > 2) cut_part(ink, columns, top, bottom, left[2], right[2], out.clock);
    out.digit_top = digit_top - top + 1;
    out.digit_h = digit_bottom - digit_top + 1;
    int peak = 0;
    for (int y = top; y <= bottom; ++y)
        for (int x = left[0]; x <= right[0]; ++x) if (ink[y * columns + x] > peak) peak = ink[y * columns + x];
    long sum[3] = {0, 0, 0}, n = 0;                                 // the strokes' cores have the text's own colour
    for (int y = top; y <= bottom; ++y)
        for (int x = left[0]; x <= right[0]; ++x) {
            if (ink[y * columns + x] * 10 < peak * 9) continue;
            const uint8_t* p = px + (y0 + y) * stride + (x0 + x) * 4;
            for (int c = 0; c < 3; ++c) sum[c] += p[c];
            ++n;
        }
    out.traffic = traffic_of(int(sum[2] / n), int(sum[1] / n), int(sum[0] / n));
    return true;
}

// The "then" row at the card's bottom left: a word, a gap wider than between letters, and the next maneuver's small icon.
// Google Maps shows it only when that maneuver follows soon, and sends nothing about it. icon_bottom: the main icon's.
inline bool cut_banner_next(const uint8_t* px, int stride, const BannerBox& box, int icon_bottom, NextMask& out) {
    enum { Left = 14, Up = 60, Rows = 52, MaxColumns = 190, Mark = 96, Gap = 7 };
    out.w = out.h = 0;
    const int x0 = box.x0 + Left, y0 = box.y1 - Up;
    int columns = (box.x1 - box.x0) * 42 / 100 - Left;
    if (columns > MaxColumns) columns = MaxColumns;
    if (y0 < box.y0 || columns < 60) return false;
    uint8_t ink[Rows * MaxColumns];
    for (int y = 0; y < Rows; ++y)
        for (int x = 0; x < columns; ++x) ink[y * columns + x] = icon_opacity(px + (y0 + y) * stride + (x0 + x) * 4);
    int top = -1, bottom = -1;                                      // the lowest line
    for (int y = Rows - 1; y >= 0; --y) {
        bool any = false;
        for (int x = 0; x < columns && !any; ++x) any = ink[y * columns + x] >= Mark;
        if (any) { if (bottom < 0) bottom = y; top = y; }
        else if (bottom >= 0 && top - y > 3) break;
    }
    if (bottom < 0 || top < 2 || bottom > Rows - 3 || bottom - top < 12 || bottom - top > 34 || y0 + top <= icon_bottom + 3)
        return false;
    int group = 0, left = -1, right = -1, first = -1;               // the word, then the icon
    for (int x = 0; x < columns; ++x) {
        bool any = false;
        for (int y = top; y <= bottom && !any; ++y) any = ink[y * columns + x] >= Mark;
        if (!any) {
            if (right >= 0 && x - right == Gap && ++group == 2) break;
            continue;
        }
        if (right < 0 || x - right >= Gap) left = x;
        if (first < 0) first = x;
        right = x;
    }
    if (group != 2 || first > 24 || left - first < 30 || right - left < 8) return false;
    int high = -1, low = -1;
    for (int y = top; y <= bottom; ++y)
        for (int x = left; x <= right; ++x)
            if (ink[y * columns + x] >= Mark) { if (high < 0) high = y; low = y; break; }
    if (low - high < 8) return false;
    return cut_part(ink, columns, high, low, left, right, out);
}

// False without an icon, but the bar is cut then too: on a long stretch Google Maps' card has no icon to cut, and the time
// keeps its traffic colour (it turned white there, drive of 2026-12-27).
inline bool cut_banner(const uint8_t* px, int w, int h, int stride, const BannerBox& box, VideoIcon& out) {
    const bool icon = cut_banner_icon(px, stride, box, out);
    cut_banner_bar(px, w, h, stride, box, out);
    if (!icon) return false;
    cut_banner_next(px, stride, box, out.bottom, out.next);
    return true;
}
inline bool read_banner_icon(const uint8_t* px, int w, int h, int stride, BannerBox& box, VideoIcon& out) {
    out.clear();
    return find_banner(px, w, h, stride, box) && cut_banner(px, w, h, stride, box, out);
}

// read_banner_icon() for a picture in slow memory. In the car (log 2026-12-24) finding and cutting took 22 ms, four times a
// second, against 0.04 ms on a PC: probably the graphics memory is not cached. So it looks where the card was the last time
// first, and copies the parts the cuts go over, some of them several times, to ordinary memory once.
class CardReader {
public:
    CardReader() : copy_(0), size_(0) { forget(); }
    ~CardReader() { free(copy_); }
    void forget() { was_.x0 = was_.y0 = was_.x1 = was_.y1 = 0; }
    bool read(const uint8_t* px, int w, int h, int stride, BannerBox& box, VideoIcon& out) {
        out.clear();
        if (!(was_.x1 && find_banner_near(px, w, h, stride, was_, box)) &&
            !(banner_likely(px, w, h, stride) && find_banner(px, w, h, stride, box))) {
            forget();
            return false;
        }
        was_ = box;
        const size_t size = size_t(w) * h * 4;
        if (size != size_) {
            free(copy_);
            copy_ = (uint8_t*)malloc(size);
            size_ = copy_ ? size : 0;
        }
        if (!copy_) return cut_banner(px, w, h, stride, box, out);
        // At their own places in the picture, so that the cuts are the same code: the icon's columns, the "then" row, the bar.
        const int wide = box.x1 - box.x0;
        copy(px, w, h, stride, box.x0, box.y0, box.x0 + wide * 27 / 100 + 1, box.y1);
        copy(px, w, h, stride, box.x0, box.y1 - 60, box.x0 + wide * 42 / 100 + 1, box.y1);
        copy(px, w, h, stride, box.x0, box.y1 + 14, box.x1, box.y1 + 56);
        return cut_banner(copy_, w, h, w * 4, box, out);
    }

private:
    BannerBox was_;
    uint8_t* copy_;
    size_t size_;
    CardReader(const CardReader&);
    CardReader& operator=(const CardReader&);
    void copy(const uint8_t* px, int w, int h, int stride, int x0, int y0, int x1, int y1) {
        if (y0 < 0) y0 = 0;
        if (x1 > w) x1 = w;
        if (y1 > h) y1 = h;
        for (int y = y0; y < y1; ++y) memcpy(copy_ + (y * w + x0) * 4, px + y * stride + x0 * 4, size_t(x1 - x0) * 4);
    }
};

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
template <class M> inline bool same_cut(const M& a, const M& b) {
    return a.w == b.w && a.h == b.h && same_mask(a.a, b.a, a.w * a.h);
}
// Everything beside the icon.
inline bool same_rest(const VideoIcon& a, const VideoIcon& b) {
    return same_cut(a.time, b.time) && same_cut(a.distance, b.distance) && same_cut(a.clock, b.clock) &&
           same_cut(a.next, b.next) && (!a.time.w || a.traffic == b.traffic);
}
inline void copy_rest(VideoIcon& to, const VideoIcon& from) {
    to.time = from.time;
    to.distance = from.distance;
    to.clock = from.clock;
    to.next = from.next;
    to.digit_top = from.digit_top;
    to.digit_h = from.digit_h;
    to.traffic = from.traffic;
}

// The card at the same place, up to the grid it is looked for on.
inline bool same_card(const BannerBox& a, const BannerBox& b) {
    const int d[4] = {a.x0 - b.x0, a.y0 - b.y0, a.x1 - b.x1, a.y1 - b.y1};
    for (int i = 0; i < 4; ++i)
        if (d[i] > IconGridX || d[i] < -IconGridX) return false;
    return true;
}

// The icon of the roundabout the car is in, kept while it stays on the HUD (RouteHeld) and the phone's card already shows
// the next maneuver. The card can change a moment before the step does, so the icon counts that was there SettleMs.
class RingIcon {
public:
    enum { SettleMs = 1000 };
    RingIcon() : step_(0), at_(0), have_(false), newer_(false) {}
    // The card's icon was read while step is on the HUD.
    void read(const VideoIcon& icon, uint32_t step, uint32_t now) {
        if (step != step_) { step_ = step; have_ = newer_ = false; }
        settle(now);
        if (!is_ring(icon)) return;
        next_ = icon;
        at_ = now;
        newer_ = true;
        if (!have_) { kept_ = icon; have_ = true; }
    }
    // What to draw while the roundabout is held: its icon, the time and distances of the card now. No icon: w = 0.
    const VideoIcon* held(const VideoIcon& live, uint32_t step, uint32_t now) {
        out_.clear();
        if (have_ && step == step_) {
            settle(now);
            out_ = kept_;
        }
        copy_rest(out_, live);
        out_.next.w = out_.next.h = 0;   // what comes after the next one
        return out_.w || out_.time.w ? &out_ : 0;
    }
    void stop() { newer_ = false; }      // held from now on: what was read last may be the next roundabout

private:
    uint32_t step_, at_;
    bool have_, newer_;
    VideoIcon kept_, next_, out_;
    void settle(uint32_t now) {
        if (!newer_ || uint32_t(now - at_) < SettleMs) return;
        kept_ = next_;
        newer_ = false;
    }
};

} // namespace aa_cluster
