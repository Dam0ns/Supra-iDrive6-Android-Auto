// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// How a road alert looks on the HUD (road_alert.hpp, docs/road-alerts.md): its icon, the speed limit sign and the texts.
// Part of hud_renderer.hpp, which places them: in the road name's line while there is a route, else on the whole picture.
// Drawing only: tests/cluster_video/test_hud_renderer.cpp.
#pragma once
#include <stdio.h>
#include "hud_raster.hpp"
#include "nav_vector.hpp"

namespace aa_cluster {
namespace hud {

// Shapes in a 100 x 100 box at (x, y).
struct AlertPen {
    Canvas& cv;
    Mask& mk;
    float x, y, s;
    AlertPen(Canvas& canvas, Mask& mask, float left, float top, float size) : cv(canvas), mk(mask), x(left), y(top), s(size / 100.0f) {}
    float X(float u) const { return x + u * s; }
    float Y(float v) const { return y + v * s; }
    void dot(float cx, float cy, float r) { disc(mk, X(cx), Y(cy), r * s); }
    void line(float ax, float ay, float bx, float by, float r) { capsule(mk, X(ax), Y(ay), X(bx), Y(by), r * s); }
    void box(float ax, float ay, float bx, float by) {
        const float p[] = {ax, ay, bx, ay, bx, by, ax, by};
        shape(p, 4);
    }
    void shape(const float* design, int n) {
        float p[24];
        for (int i = 0; i < n && i < 12; ++i) { p[2 * i] = X(design[2 * i]); p[2 * i + 1] = Y(design[2 * i + 1]); }
        convex(mk, p, n < 12 ? n : 12);
    }
    void fill(Rgb c) { paint(cv, mk, c); }
    void mark(float cx, float top, float bottom) {   // "!"
        line(cx, top, cx, bottom - 17, 5);
        dot(cx, bottom, 6);
    }
};

// tint: the whole icon in this colour instead of its own ones.
inline void draw_alert_icon(Canvas& cv, Mask& mk, uint8_t type, float x, float y, float size, const Rgb* tint = 0) {
    // Black is see-through on the HUD: it cuts a shape out.
    const Rgb black = {0, 0, 0}, dim = {110, 110, 110};
    Rgb white = {255, 255, 255}, blue = {70, 150, 255}, amber = {255, 180, 0}, orange = {255, 130, 0}, red = {255, 64, 48};
    if (tint) white = blue = amber = orange = red = *tint;
    AlertPen p(cv, mk, x, y, size);
    switch (type) {
        case AlertPolice: {   // a beacon with its rays
            float dome[24];
            for (int i = 0; i < 11; ++i) {
                const float a = -90.0f + 18.0f * i;
                dome[2 * i] = 50 + 25 * hx(a);
                dome[2 * i + 1] = 60 + 25 * hy(a);
            }
            p.shape(dome, 11);
            p.line(50, 22, 50, 8, 4.5f);
            p.line(24, 33, 13, 22, 4.5f);
            p.line(76, 33, 87, 22, 4.5f);
            p.fill(blue);
            p.box(17, 68, 83, 84);
            p.fill(white);
            break;
        }
        case AlertUnmarked: {   // a plain car with a small beacon
            const float cabin[] = {32, 30, 68, 30, 82, 56, 18, 56}, glass[] = {37, 37, 63, 37, 70, 53, 30, 53};
            p.shape(cabin, 4);
            p.box(10, 53, 90, 76);
            p.box(15, 74, 31, 88);
            p.box(69, 74, 85, 88);
            p.fill(amber);
            p.shape(glass, 4);
            p.dot(24, 65, 5);
            p.dot(76, 65, 5);
            p.fill(black);
            p.dot(50, 19, 9);
            p.fill(blue);
            break;
        }
        case AlertSpeedCamera:   // a camera on its post
            p.box(12, 16, 88, 62);
            p.box(44, 62, 56, 94);
            p.fill(white);
            p.dot(42, 39, 17);
            p.box(68, 23, 81, 33);
            p.fill(black);
            p.dot(42, 39, 9);
            p.fill(white);
            break;
        case AlertRedLight:   // traffic lights, red
            p.box(30, 4, 70, 82);
            p.box(45, 82, 55, 97);
            p.fill(dim);
            p.dot(50, 43, 10);
            p.dot(50, 67, 10);
            p.fill(black);
            p.dot(50, 19, 12);
            p.fill(red);
            break;
        case AlertAverageSpeed: {   // from one gate to the other
            const float tip[] = {58, 34, 78, 50, 58, 66};
            p.line(10, 18, 10, 82, 5);
            p.line(90, 18, 90, 82, 5);
            p.fill(white);
            p.line(26, 50, 58, 50, 5);
            p.shape(tip, 3);
            p.fill(amber);
            break;
        }
        case AlertAccident:   // a burst
            for (int k = 0; k < 3; ++k) {
                float square[8];
                for (int i = 0; i < 4; ++i) {
                    square[2 * i] = 50 + 47 * hx(30.0f * k + 90.0f * i);
                    square[2 * i + 1] = 50 + 47 * hy(30.0f * k + 90.0f * i);
                }
                p.shape(square, 4);
            }
            p.fill(red);
            p.mark(50, 28, 71);
            p.fill(black);
            break;
        case AlertRoadwork: {   // a cone
            const float cone[] = {43, 10, 57, 10, 77, 78, 23, 78}, high[] = {38, 27, 62, 27, 66, 40, 34, 40},
                        low[] = {30, 53, 70, 53, 74, 66, 26, 66};
            p.shape(cone, 4);
            p.box(10, 76, 90, 90);
            p.fill(orange);
            p.shape(high, 4);
            p.shape(low, 4);
            p.fill(white);
            break;
        }
        case AlertHazard: {   // a warning triangle
            const float sign[] = {50, 8, 96, 90, 4, 90};
            p.shape(sign, 3);
            p.fill(amber);
            p.mark(50, 38, 79);
            p.fill(black);
            break;
        }
        default:
            p.dot(50, 50, 43);
            p.fill(amber);
            p.mark(50, 24, 74);
            p.fill(black);
            break;
    }
}

// "600" + "m", "3.4" + "km"; both empty when the distance is not known.
inline void alert_distance(int32_t metres, bool comma, char* figures, size_t fsize, const char*& unit) {
    figures[0] = 0;
    unit = "";
    const int32_t m = nav_alert_metres(metres);
    if (m < 0) return;
    unit = m < 1000 ? "m" : "km";
    if (m < 1000) snprintf(figures, fsize, "%d", int(m));
    else snprintf(figures, fsize, "%d%c%d", int(m / 1000), comma ? ',' : '.', int(m % 1000 / 100));
}

inline Rgb alert_red() { const Rgb c = {255, 64, 48}; return c; }

inline bool alert_too_fast(const NavVectorFields& f) {
    return f.alert_state == AlertSection && f.alert_limit && f.alert_avg > f.alert_limit;
}
// The figures' colour, and the icon's: by the speed (AlertLevel). Without a level the icon keeps its own colours and only
// too high an average is red.
inline int alert_level(const NavVectorFields& f) { return (f.alert_flags & AlertLevelMask) >> AlertLevelShift; }
inline Rgb alert_colour(const NavVectorFields& f, Rgb usual) {
    const Rgb amber = {255, 150, 0};
    switch (alert_level(f)) {
        case LevelNone: return alert_too_fast(f) ? alert_red() : usual;
        case LevelOver: return amber;
        case LevelFast: return alert_red();
    }
    return usual;
}
inline void draw_alert_icon(Canvas& cv, Mask& mk, const NavVectorFields& f, float x, float y, float size) {
    const Rgb calm = {205, 205, 205}, c = alert_colour(f, calm);
    draw_alert_icon(cv, mk, f.alert_type, x, y, size, alert_level(f) ? &c : 0);
}

} // namespace hud
} // namespace aa_cluster
