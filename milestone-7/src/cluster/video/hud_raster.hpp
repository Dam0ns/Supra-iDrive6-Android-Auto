// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// The vector HUD's rasteriser (hud_renderer.hpp): anti-aliased strokes, arcs, discs and convex polygons over BGRA
// rows of any size, with no library beyond libm. Shapes of one colour are first gathered into a coverage mask (each
// pixel keeps the highest coverage any shape gave it), then painted at once: overlapping strokes of a polyline join
// without darker seams or double-blended corners, and a joint is round.
//
// Coverage is the distance to the shape's edge, clamped to one pixel: inside by half a pixel or more = 255, outside
// by half a pixel = 0. Each shape only visits its own bounding box.
// Drawing only: tests/cluster_video/test_hud_renderer.cpp.
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>

namespace aa_cluster {
namespace hud {

struct Rgb { uint8_t r, g, b; };

// BGRA rows: px, w x h pixels, stride bytes per row.
struct Canvas {
    uint8_t* px;
    int w, h;
    unsigned stride;
    bool dim;   // what is drawn now gets half the brightness
    void clear(uint8_t alpha) {
        for (int y = 0; y < h; ++y) {
            uint8_t* row = px + y * stride;
            for (int x = 0; x < w; ++x) { row[x * 4] = row[x * 4 + 1] = row[x * 4 + 2] = 0; row[x * 4 + 3] = alpha; }
        }
    }
    // Source-over with a = 0..255. The alpha channel only rises (a transparent background keeps what is drawn).
    void blend(int x, int y, unsigned a, Rgb c) {
        if (x < 0 || y < 0 || x >= w || y >= h || !a) return;
        if (dim) { c.r >>= 1; c.g >>= 1; c.b >>= 1; }
        uint8_t* p = px + y * stride + x * 4;
        if (a >= 255) { p[0] = c.b; p[1] = c.g; p[2] = c.r; p[3] = 255; return; }
        p[0] = uint8_t((p[0] * (255 - a) + c.b * a + 127) / 255);
        p[1] = uint8_t((p[1] * (255 - a) + c.g * a + 127) / 255);
        p[2] = uint8_t((p[2] * (255 - a) + c.r * a + 127) / 255);
        p[3] = uint8_t(p[3] + ((255 - p[3]) * a + 127) / 255);
    }
};

enum { MaskMaxWidth = 800, MaskMaxHeight = 480 };

// One colour's coverage. Sized for the largest picture; bounds are those of the canvas it is painted on.
struct Mask {
    uint8_t m[MaskMaxWidth * MaskMaxHeight];
    int w, h;
    int x0, y0, x1, y1;   // the touched area, [x0, x1) x [y0, y1)
    void begin(int width, int height) {
        w = width > MaskMaxWidth ? MaskMaxWidth : width;
        h = height > MaskMaxHeight ? MaskMaxHeight : height;
        memset(m, 0, size_t(w) * size_t(h));   // rows are w wide, the rest is never read; all of it was most of a small picture's time
        x0 = w; y0 = h; x1 = y1 = 0;
    }
    // Clamps a box to the mask and widens the touched area. False when nothing of it is on the mask.
    bool box(float bx0, float by0, float bx1, float by1, int& ix0, int& iy0, int& ix1, int& iy1) {
        ix0 = int(floorf(bx0)) - 1; iy0 = int(floorf(by0)) - 1;
        ix1 = int(ceilf(bx1)) + 2; iy1 = int(ceilf(by1)) + 2;
        if (ix0 < 0) ix0 = 0;
        if (iy0 < 0) iy0 = 0;
        if (ix1 > w) ix1 = w;
        if (iy1 > h) iy1 = h;
        if (ix0 >= ix1 || iy0 >= iy1) return false;
        if (ix0 < x0) x0 = ix0;
        if (iy0 < y0) y0 = iy0;
        if (ix1 > x1) x1 = ix1;
        if (iy1 > y1) y1 = iy1;
        return true;
    }
    void put(int x, int y, float coverage) {
        if (coverage <= 0) return;
        const unsigned v = coverage >= 1 ? 255u : unsigned(coverage * 255.0f + 0.5f);
        uint8_t& c = m[y * w + x];
        if (v > c) c = uint8_t(v);
    }
};

// Paints the mask in one colour and clears it for the next.
inline void paint(Canvas& cv, Mask& mk, Rgb c) {
    for (int y = mk.y0; y < mk.y1 && y < cv.h; ++y)
        for (int x = mk.x0; x < mk.x1 && x < cv.w; ++x) {
            uint8_t& v = mk.m[y * mk.w + x];
            if (v) { cv.blend(x, y, v, c); v = 0; }
        }
    mk.x0 = mk.w; mk.y0 = mk.h; mk.x1 = mk.y1 = 0;
}

inline float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

// A stroke from a to b, radius r (half its width), round ends.
inline void capsule(Mask& mk, float ax, float ay, float bx, float by, float r) {
    int ix0, iy0, ix1, iy1;
    if (!mk.box((ax < bx ? ax : bx) - r, (ay < by ? ay : by) - r, (ax > bx ? ax : bx) + r, (ay > by ? ay : by) + r,
                ix0, iy0, ix1, iy1))
        return;
    const float dx = bx - ax, dy = by - ay, len2 = dx * dx + dy * dy;
    for (int y = iy0; y < iy1; ++y)
        for (int x = ix0; x < ix1; ++x) {
            const float px = x + 0.5f - ax, py = y + 0.5f - ay;
            float t = len2 > 0 ? (px * dx + py * dy) / len2 : 0;
            t = clamp01(t);
            const float ex = px - t * dx, ey = py - t * dy;
            mk.put(x, y, r + 0.5f - sqrtf(ex * ex + ey * ey));
        }
}

// n points (x, y pairs): one stroke along them.
inline void polyline(Mask& mk, const float* pts, int n, float r) {
    if (n == 1) capsule(mk, pts[0], pts[1], pts[0], pts[1], r);
    for (int i = 0; i + 1 < n; ++i) capsule(mk, pts[2 * i], pts[2 * i + 1], pts[2 * i + 2], pts[2 * i + 3], r);
}

inline void disc(Mask& mk, float cx, float cy, float r) { capsule(mk, cx, cy, cx, cy, r); }

// A convex polygon, n points in either winding.
inline void convex(Mask& mk, const float* pts, int n) {
    if (n < 3) return;
    float bx0 = pts[0], by0 = pts[1], bx1 = pts[0], by1 = pts[1];
    float area = 0;
    for (int i = 0; i < n; ++i) {
        const float x = pts[2 * i], y = pts[2 * i + 1];
        if (x < bx0) bx0 = x;
        if (x > bx1) bx1 = x;
        if (y < by0) by0 = y;
        if (y > by1) by1 = y;
        const int j = (i + 1) % n;
        area += x * pts[2 * j + 1] - pts[2 * j] * y;
    }
    if (area == 0) return;
    const float sign = area > 0 ? 1.0f : -1.0f;
    int ix0, iy0, ix1, iy1;
    if (!mk.box(bx0, by0, bx1, by1, ix0, iy0, ix1, iy1)) return;
    for (int y = iy0; y < iy1; ++y)
        for (int x = ix0; x < ix1; ++x) {
            const float px = x + 0.5f, py = y + 0.5f;
            float inside = 1e9f;   // the smallest distance to an edge, positive inside
            for (int i = 0; i < n; ++i) {
                const int j = (i + 1) % n;
                const float ex = pts[2 * j] - pts[2 * i], ey = pts[2 * j + 1] - pts[2 * i + 1];
                const float len = sqrtf(ex * ex + ey * ey);
                if (len <= 0) continue;
                const float d = sign * (ex * (py - pts[2 * i + 1]) - ey * (px - pts[2 * i])) / len;
                if (d < inside) inside = d;
            }
            mk.put(x, y, inside + 0.5f);
        }
}

// Headings: degrees, 0 = up, clockwise on screen (the HUD drawings' convention, cluster/hudterm_shapes.hpp).
inline float hx(float heading) { return sinf(heading * 0.0174532925f); }
inline float hy(float heading) { return -cosf(heading * 0.0174532925f); }
inline float heading_of(float dx, float dy) {
    float h = atan2f(dx, -dy) * 57.2957795f;
    return h < 0 ? h + 360.0f : h;
}
inline float wrap360(float a) {
    while (a < 0) a += 360.0f;
    while (a >= 360.0f) a -= 360.0f;
    return a;
}

// A band of radius rm (centre line) and half width hw round (cx, cy) from heading a0, sweeping `sweep` degrees
// (negative = anticlockwise on screen), with round ends. A sweep of 360 or more is the whole ring.
inline void arc(Mask& mk, float cx, float cy, float rm, float hw, float a0, float sweep) {
    int ix0, iy0, ix1, iy1;
    const float ro = rm + hw;
    if (!mk.box(cx - ro, cy - ro, cx + ro, cy + ro, ix0, iy0, ix1, iy1)) return;
    const bool full = sweep >= 360.0f || sweep <= -360.0f;
    const float span = sweep < 0 ? -sweep : sweep;
    const float a1 = a0 + sweep;
    const float ex0 = cx + rm * hx(a0), ey0 = cy + rm * hy(a0), ex1 = cx + rm * hx(a1), ey1 = cy + rm * hy(a1);
    for (int y = iy0; y < iy1; ++y)
        for (int x = ix0; x < ix1; ++x) {
            const float px = x + 0.5f - cx, py = y + 0.5f - cy;
            const float d = sqrtf(px * px + py * py);
            float cov;
            const float rel = sweep >= 0 ? wrap360(heading_of(px, py) - a0) : wrap360(a0 - heading_of(px, py));
            if (full || rel <= span) {
                cov = hw + 0.5f - fabsf(d - rm);
            } else {   // past an end: the round cap
                const float d0 = sqrtf((x + 0.5f - ex0) * (x + 0.5f - ex0) + (y + 0.5f - ey0) * (y + 0.5f - ey0));
                const float d1 = sqrtf((x + 0.5f - ex1) * (x + 0.5f - ex1) + (y + 0.5f - ey1) * (y + 0.5f - ey1));
                cov = hw + 0.5f - (d0 < d1 ? d0 : d1);
            }
            mk.put(x, y, cov);
        }
}

// An arrow head: a triangle with its tip at (tx, ty) pointing along heading, `length` long and `width` across.
inline void head(Mask& mk, float tx, float ty, float heading, float length, float width) {
    const float ux = hx(heading), uy = hy(heading), vx = -uy, vy = ux;
    const float bx = tx - ux * length, by = ty - uy * length;
    const float pts[6] = {tx, ty, bx + vx * width * 0.5f, by + vy * width * 0.5f, bx - vx * width * 0.5f,
                          by - vy * width * 0.5f};
    convex(mk, pts, 3);
}

} // namespace hud
} // namespace aa_cluster
