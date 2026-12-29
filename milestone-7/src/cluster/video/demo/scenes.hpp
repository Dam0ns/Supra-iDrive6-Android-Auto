// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// The scenes of the HUD demo. Each is a function of its own time in seconds and draws into a black Light, so any moment can
// be drawn on its own. Texts stay above y 126 (the car covers the bottom of the picture). Everything is made up: no real
// readings of the car are shown.
#pragma once
#include "light.hpp"

namespace aa_cluster {
namespace demo {

static const Color White = {1, 1, 1}, Ice = {0.45f, 0.85f, 1.0f}, Cyan = {0.10f, 0.75f, 1.0f}, Amber = {1.0f, 0.55f, 0.10f},
                   Red = {1.0f, 0.10f, 0.06f}, Green = {0.15f, 1.0f, 0.35f}, Violet = {0.55f, 0.25f, 1.0f}, Pink = {1.0f, 0.15f, 0.55f},
                   Gold = {1.0f, 0.72f, 0.28f};

inline void circle3(Pen& pen, const Camera& cam, Vec c, Vec u, Vec v, int n, Color col, float k, float from, float to) {
    Vec last = c + u * cosf(from) + v * sinf(from);
    for (int i = 1; i <= n; ++i) {
        const float a = lerp(from, to, float(i) / n);
        const Vec p = c + u * cosf(a) + v * sinf(a);
        cam.line(pen, last, p, col, k, k, 1);
        last = p;
    }
}

// ---- 1. A spark becomes a machine that wakes up ----
inline void sceneSpark(Light& l, float t) {
    Pen pen(&l);
    const float leave = inCubic((t - 8.6f) / 1.4f), grow = 1 + leave * 5;
    const float power = ramp(t, 2.2f, 7.4f), beat = 0.8f + 0.2f * sinf(t * 9);
    // the spark
    if (t < 2.4f) {
        const float k = ramp(t, 0, 0.7f) * (1 - ramp(t, 1.6f, 2.4f));
        pen.glow(Cx, Cy, 3 + 9 * k * beat, White, 2.2f * k);
        const float half = 130 * outCubic((t - 0.9f) / 0.6f) * (1 - ramp(t, 1.3f, 2.2f));
        if (half > 1) { pen.line(Cx, Cy, Cx + half, Cy, Ice, 3, 0, 1.6f); pen.line(Cx, Cy, Cx - half, Cy, Ice, 3, 0, 1.6f); }
    }
    // light falls in
    for (int i = 0; i < 150; ++i) {
        const float life = fract(rnd(i) + t * (0.35f + 0.5f * rnd(i + 500))), a = rnd(i + 900) * Tau + life * 1.7f + t * 0.3f;
        const float r = lerp(118, 17, inCubic(life)), k = ramp(t, 1.4f, 2.6f) * sinf(life * Pi) * (1 - leave);
        const float r2 = r + 2 + 7 * life;
        pen.line(Cx + r * cosf(a), Cy + r * sinf(a), Cx + r2 * cosf(a - 0.05f), Cy + r2 * sinf(a - 0.05f), rnd(i + 77) < 0.2f ? Amber : Cyan, 0.9f * k, 0, 1);
    }
    // rings
    for (int i = 0; i < 5; ++i) {
        const float in = outBack((t - 1.5f - i * 0.28f) / 0.8f);
        if (t < 1.5f + i * 0.28f) continue;
        const float r = (18 + i * 9.5f) * in * grow, way = i & 1 ? -1.0f : 1.0f, turn = way * (t * (0.5f + 0.23f * i) + power * power * 9);
        const int parts = 2 + (i * 5) % 4;
        const float k = (0.55f + 0.7f * power) * (1 - leave * 0.8f);
        for (int p = 0; p < parts; ++p) {
            const float a = turn + p * Tau / parts, len = Tau / parts * (0.45f + 0.3f * rnd(i * 9 + p));
            pen.arc(Cx, Cy, r, i == 2 ? 3.4f : 1.3f, a, a + len, i == 2 ? Amber : i & 1 ? Ice : Cyan, k);
        }
    }
    // ticks filling with the power
    const float tr = 63 * grow;
    for (int i = 0; i < 72; ++i) {
        const float a = -Pi / 2 + i * Tau / 72, on = i < power * 72 ? 1.0f : 0.18f, in = sat((t - 2.2f) * 60 - i);
        const float len = i % 6 ? 3.0f : 6.0f, c = cosf(a), s = sinf(a);
        pen.line(Cx + tr * c, Cy + tr * s, Cx + (tr + len) * c, Cy + (tr + len) * s, i % 6 ? Ice : White, on * in * (1 - leave));
    }
    // the core: a turning crystal
    if (t > 1.6f) {
        static const float gold = 0.618f;
        Vec p[12];
        for (int i = 0; i < 12; ++i) {
            const float a = i & 1 ? 1.0f : -1.0f, b = i & 2 ? gold : -gold;
            const Vec v = i < 4 ? vec(0, a, b * 1.0f) : i < 8 ? vec(a, b, 0) : vec(b, 0, a);
            const Vec q = spin(v, t * 1.3f);
            p[i] = vec(q.x, q.y * cosf(t * 0.9f) - q.z * sinf(t * 0.9f), q.y * sinf(t * 0.9f) + q.z * cosf(t * 0.9f));
        }
        const float s = 11 * outBack((t - 1.6f) / 0.7f) * (1 + 0.12f * power * beat) * grow;
        for (int i = 0; i < 12; ++i)
            for (int j = i + 1; j < 12; ++j) {
                const Vec d = p[i] - p[j];
                if (dotp(d, d) > 1.6f) continue;
                const float k = (0.5f + 0.35f * (p[i].z + p[j].z)) * (0.5f + power) * (1 - leave);
                pen.line(Cx + p[i].x * s, Cy + p[i].y * s, Cx + p[j].x * s, Cy + p[j].y * s, White, k);
            }
        pen.glow(Cx, Cy, 16 * grow, Cyan, 1.1f * power * beat * (1 - leave));
    }
    // columns of data at both sides
    for (int side = 0; side < 2; ++side)
        for (int i = 0; i < 9; ++i) {
            const float in = ramp(t, 2.6f + i * 0.1f, 3.0f + i * 0.1f) * (1 - ramp(t, 8.4f, 8.9f)), y = 26 + i * 9.0f;
            const float len = (10 + 32 * noise(i * 3.1f + side * 40, t * 1.6f)) * in, x = side ? W - 14.0f : 14.0f;
            pen.line(x, y, side ? x - len : x + len, y, i == 4 ? Amber : Cyan, 0.9f * in, 0.25f * in, 2);
        }
    if (t > 2.6f && t < 8.8f) {
        const float k = ramp(t, 2.6f, 3.0f) * (1 - ramp(t, 8.4f, 8.8f));
        number(pen, int(power * 100 + 0.5f), 1, 51, 108, 13, White, k, 1.4f);
        text(pen, "%", 55, 113, 8, Ice, k, 1, 1);
        text(pen, power < 1 ? "START" : "GOTOWY", W - 74.0f, 110, 10, power < 1 ? Ice : Amber, k, ramp(t, 2.8f, 3.6f), 1.2f);
    }
}

// ---- 2. A touring car made of light ----
enum { Stations = 14, Rails = 6 };
// from the nose: distance, half width, floor, belt height, half width and height of the upper edge, height of the middle
inline const float* station(int i) {
    static const float s[Stations][7] = {
        {0.00f, 0.66f, 0.28f, 0.60f, 0.52f, 0.68f, 0.70f}, {0.14f, 0.82f, 0.22f, 0.67f, 0.64f, 0.77f, 0.79f},
        {0.45f, 0.91f, 0.18f, 0.76f, 0.71f, 0.86f, 0.89f}, {0.95f, 0.93f, 0.18f, 0.83f, 0.73f, 0.92f, 0.95f},
        {1.60f, 0.92f, 0.18f, 0.89f, 0.74f, 0.98f, 1.02f}, {2.42f, 0.93f, 0.18f, 0.93f, 0.60f, 1.40f, 1.44f},
        {2.95f, 0.93f, 0.18f, 0.95f, 0.61f, 1.45f, 1.49f}, {3.50f, 0.93f, 0.18f, 0.97f, 0.60f, 1.45f, 1.49f},
        {4.05f, 0.94f, 0.18f, 0.98f, 0.59f, 1.42f, 1.46f}, {4.40f, 0.92f, 0.20f, 0.99f, 0.58f, 1.38f, 1.42f},
        {4.62f, 0.90f, 0.22f, 0.99f, 0.59f, 1.24f, 1.27f}, {4.82f, 0.87f, 0.25f, 0.98f, 0.66f, 1.04f, 1.06f},
        {4.93f, 0.82f, 0.30f, 0.80f, 0.64f, 0.88f, 0.89f}, {4.95f, 0.78f, 0.32f, 0.52f, 0.60f, 0.55f, 0.55f}};
    return s[i];
}
inline Vec carPoint(int i, int rail, float side) {
    const float* s = station(i);
    float y, z;
    switch (rail) {
        case 0: y = s[1] * 0.90f; z = s[2]; break;
        case 1: y = s[1]; z = lerp(s[2], s[3], 0.38f); break;
        case 2: y = s[1] * 0.985f; z = lerp(s[2], s[3], 0.74f); break;
        case 3: y = s[1] * 0.95f; z = s[3]; break;
        case 4: y = s[4]; z = s[5]; break;
        default: y = 0; z = s[6];
    }
    return vec(2.47f - s[0], y * side, z);
}

// place: moves and turns the car (angle about z). shown: how much of it, from the nose. solid 0..256: how much shows through.
struct CarLook { Vec place; float turn, shown, k, lamps; int through; Color body, edge; };

inline Vec carWorld(const CarLook& c, Vec p) { return spin(p, c.turn) + c.place; }

inline void drawCar(Pen& pen, const Camera& cam, const CarLook& c) {
    struct Face { float depth; short i, rail; signed char side; };
    Face f[(Stations - 1) * (Rails - 1) * 2];
    int n = 0;
    const float edge_x = 2.47f - c.shown * 4.95f;
    for (int i = 0; i + 1 < Stations; ++i)
        for (int r = 0; r + 1 < Rails; ++r)
            for (int side = -1; side <= 1; side += 2) {
                const Vec a = carWorld(c, carPoint(i, r, float(side))), b = carWorld(c, carPoint(i + 1, r + 1, float(side)));
                Face q = {cam.see((a + b) * 0.5f).z, short(i), short(r), (signed char)side};
                int at = n++;
                for (; at > 0 && f[at - 1].depth < q.depth; --at) f[at] = f[at - 1];
                f[at] = q;
            }
    for (int m = 0; m < n; ++m) {
        const Face& q = f[m];
        const float side = q.side;
        const Vec la = carPoint(q.i, q.rail, side), lb = carPoint(q.i + 1, q.rail, side);
        if (la.x < edge_x) continue;
        const Vec p[4] = {carWorld(c, la), carWorld(c, lb), carWorld(c, carPoint(q.i + 1, q.rail + 1, side)), carWorld(c, carPoint(q.i, q.rail + 1, side))};
        const Vec normal = unit(cross(p[2] - p[0], p[3] - p[1])) * side, eye = unit(cam.at - p[0]);
        const float facing = dotp(normal, eye);
        if (facing < 0 && c.through < 40) continue;
        float s[4][3];
        bool ok = true;
        for (int e = 0; e < 4; ++e) ok = cam.project(p[e], s[e]) && ok;
        if (!ok) continue;
        const bool glass = q.rail == 3 && q.i >= 4 && q.i <= 10;
        const float rim = 1 - fabsf(facing), shine = rim * rim * rim;
        if (facing > 0) pen.quad(s[0], s[1], s[2], s[3], c.through, c.body, c.k * (glass ? 0.02f : 0.05f + 0.45f * shine));
        const float back = facing > 0 ? 1.0f : 0.25f;
        const float along = (q.rail == 3 ? 1.1f : q.rail == 0 ? 0.8f : q.rail == 4 ? 0.9f : 0.28f) * back * c.k;
        const bool pillar = glass && (q.i == 4 || q.i == 6 || q.i == 8 || q.i == 10);
        const float across = (pillar ? 0.8f : q.i == 0 ? 0.9f : 0.16f) * back * c.k;
        const float cut = lb.x < edge_x ? (la.x - edge_x) / (la.x - lb.x) : 1;
        cam.line(pen, p[0], mix(p[0], p[1], cut), c.edge, along, along, 1);
        cam.line(pen, p[0], p[3], c.edge, across, across, 1);
        if (q.i == Stations - 2 && cut >= 1) cam.line(pen, p[1], p[2], c.edge, 0.8f * back * c.k, 0.8f * back * c.k, 1);
    }
    for (int w = 0; w < 4; ++w) {
        const float x = 2.47f - (w & 1 ? 3.82f : 0.85f), side = w & 2 ? 1.0f : -1.0f;
        if (x < edge_x) continue;
        const Vec hub = carWorld(c, vec(x, side * 0.93f, 0.34f)), out = spin(vec(0, side, 0), c.turn);
        if (dotp(out, cam.at - hub) < 0) continue;
        const Vec u = spin(vec(0.35f, 0, 0), c.turn), v = vec(0, 0, 0.35f);
        float o[3], a[3], b[3];
        if (!cam.project(hub, o)) continue;
        for (int i = 0; i < 16; ++i) {
            const float a0 = i * Tau / 16, a1 = (i + 1) * Tau / 16;
            if (cam.project(hub + u * cosf(a0) + v * sinf(a0), a) && cam.project(hub + u * cosf(a1) + v * sinf(a1), b)) pen.tri(o, a, b, c.through, c.body, 0);
        }
        circle3(pen, cam, hub, u, v, 20, c.edge, c.k, 0, Tau);
        circle3(pen, cam, hub, u * 0.72f, v * 0.72f, 16, c.edge, 0.7f * c.k, 0, Tau);
        for (int i = 0; i < 5; ++i) {
            const float a0 = i * Tau / 5 + c.lamps * 3;
            cam.line(pen, hub, hub + u * (0.7f * cosf(a0)) + v * (0.7f * sinf(a0)), c.edge, 0.6f * c.k, 0.6f * c.k, 1);
        }
    }
    const Vec ahead = spin(vec(1, 0, 0), c.turn);
    const bool front = dotp(ahead, cam.at - c.place) > 1.2f, rear = dotp(ahead, cam.at - c.place) < -1.2f;
    for (int s = -1; s <= 1; s += 2) {
        const float side = float(s);
        float g[3];
        if (front) {
            const float y[4] = {0.05f, 0.36f, 0.32f, 0.07f}, z[4] = {0.62f, 0.62f, 0.38f, 0.38f};
            for (int i = 0; i < 4; ++i)
                cam.line(pen, carWorld(c, vec(2.49f, side * y[i], z[i])), carWorld(c, vec(2.49f, side * y[(i + 1) & 3], z[(i + 1) & 3])), White, 0.9f * c.k, 0.9f * c.k, 1);
            const Vec a = carWorld(c, vec(2.42f, side * 0.46f, 0.60f)), b = carWorld(c, vec(2.18f, side * 0.84f, 0.65f));
            cam.line(pen, a, b, White, 2.2f * c.lamps, 2.2f * c.lamps, 1.6f);
            if (cam.project(mix(a, b, 0.4f), g)) pen.glow(g[0], g[1], cam.focal / g[2] * 0.42f, Ice, 1.3f * c.lamps);
        }
        if (rear && c.shown > 0.97f) {
            const Vec a = carWorld(c, vec(-2.40f, side * 0.45f, 0.84f)), b = carWorld(c, vec(-2.28f, side * 0.86f, 0.86f));
            cam.line(pen, a, b, Red, 2.6f * c.lamps, 2.6f * c.lamps, 1.8f);
            if (cam.project(mix(a, b, 0.5f), g)) pen.glow(g[0], g[1], cam.focal / g[2] * 0.36f, Red, 1.1f * c.lamps);
        }
    }
}

inline void sceneCar(Light& l, float t) {
    Pen pen(&l);
    const float dive = smooth((t - 9.4f) / 2.6f), a = -1.94f + 0.72f * (t < 9.4f ? t : 9.4f + 0.8f * (1 - expf((9.4f - t) * 1.2f)));
    Camera cam;
    const float dist = lerp(7.4f - 0.9f * smooth(t / 9), 1.6f, dive);
    const Vec aim = mix(vec(0, 0, 0.72f), vec(1.3f, 0, 0.75f), dive);
    cam.look(aim + vec(dist * cosf(a), dist * sinf(a), lerp(1.5f + 0.7f * sinf(t * 0.4f), 0.7f, dive)), aim, 0.05f * sinf(t * 0.7f), 250);
    const float in = ramp(t, -0.3f, 0.7f), out = 1 - dive * 0.85f;
    // a turntable
    for (int i = 0; i < 3; ++i) circle3(pen, cam, vec(0, 0, 0), vec(2.9f + i * 0.35f, 0, 0), vec(0, 2.9f + i * 0.35f, 0), 48, Cyan, (0.5f - i * 0.14f) * in * out, 0, Tau * in);
    for (int i = 0; i < 48; ++i) {
        const float b = i * Tau / 48 + t * 0.15f, r = i % 4 ? 3.1f : 3.3f;
        cam.line(pen, vec(2.9f * cosf(b), 2.9f * sinf(b), 0), vec(r * cosf(b), r * sinf(b), 0), Ice, 0.6f * in * out, 0.6f * in * out, 1);
    }
    const float scan = ramp(t, 0.35f, 3.1f), xray = ramp(t, 7.6f, 9.0f);
    CarLook c = {vec(0, 0, 0), 0, scan, lerp(1.0f, 0.35f, xray) * out, ramp(t, 3.0f, 3.3f) * (0.75f + 0.25f * (t < 3.7f ? sinf(t * 40) : 1.0f)) * (1 - ramp(t, 8.8f, 9.8f)),
                 int(200 * xray), Cyan, Ice};
    // the engine glows through
    if (xray > 0)
        for (int i = 0; i < 6; ++i) {
            float g[3];
            const Vec p = vec(1.78f - i * 0.16f, 0, 0.66f);
            const float fire = 0.5f + 0.5f * sinf(t * 16 + i * 2.1f);
            cam.line(pen, p + vec(0, 0, -0.2f), p + vec(0, 0, 0.16f), Amber, xray * (0.6f + fire), xray * (0.6f + fire), 2);
            if (cam.project(p, g)) pen.glow(g[0], g[1], cam.focal / g[2] * 0.26f, Amber, xray * (0.35f + 0.8f * fire));
        }
    drawCar(pen, cam, c);
    // the scanner's plane
    if (scan > 0 && scan < 1) {
        const float x = 2.47f - scan * 4.95f;
        const Vec p[4] = {vec(x, -1.25f, 0), vec(x, 1.25f, 0), vec(x, 1.25f, 1.75f), vec(x, -1.25f, 1.75f)};
        float s[4][3];
        bool ok = true;
        for (int i = 0; i < 4; ++i) ok = cam.project(p[i], s[i]) && ok;
        if (ok) pen.quad(s[0], s[1], s[2], s[3], 256, Cyan, 0.10f);
        for (int i = 0; i < 4; ++i) cam.line(pen, p[i], p[(i + 1) & 3], White, 1.3f, 1.3f, 1.2f);
        for (int i = 0; i < 60; ++i) {
            float g[3];
            const float age = fract(rnd(i) + t * 1.4f);
            if (cam.project(vec(x + age * 0.9f, (rnd(i + 60) - 0.5f) * 2, rnd(i + 120) * 1.5f), g)) pen.dot(g[0], g[1], Ice, 1.6f * (1 - age));
        }
    }
    const float k = ramp(t, 3.3f, 3.7f) * (1 - ramp(t, 9.2f, 9.8f));
    if (k > 0) {
        text(pen, "G31", 10, 12, 15, White, 1.2f * k, ramp(t, 3.3f, 4.1f), 1.6f);
        text(pen, "TOURING", 10, 33, 8, Ice, k, ramp(t, 3.7f, 4.7f), 1.1f);
    }
}

// ---- 3. The straight six ----
inline void sceneEngine(Light& l, float t) {
    Pen pen(&l);
    const float gas = ramp(t, 2.5f, 7.5f), speed_angle = t * 5 + (t > 2.5f ? 5.5f * (t - 2.5f) * (t - 2.5f) * 0.5f * (t < 7.5f ? 1 : 1) : 0);
    Camera cam;
    const float a = -1.35f + 0.75f * sinf(t * 0.33f) , in = ramp(t, 0, 1.0f);
    cam.look(vec(7.6f * sinf(a) * 1.05f, 7.6f * -cosf(a), 2.9f + 1.4f * sinf(t * 0.45f)), vec(0, 0, 0.95f), 0.07f * sinf(t * 0.8f), 176);
    cam.cy = 63;
    if (gas > 0.5f) { cam.cx += (rnd(int(t * 60)) - 0.5f) * 1.6f * gas; cam.cy += (rnd(int(t * 60) + 999) - 0.5f) * 1.6f * gas; }
    static const float phase[6] = {0, 4 * Pi / 3, 2 * Pi / 3, 2 * Pi / 3, 4 * Pi / 3, 0};
    static const int order[6] = {0, 4, 2, 5, 1, 3};   // when each cylinder fires, in turns of 120 degrees: 1-5-3-6-2-4
    const float R = 0.52f, L = 1.75f, bore = 0.44f, step = 1.06f;
    const bool from_front = cam.at.x > 0;
    Vec last = vec(-3.4f, 0, 0);
    for (int m = 0; m < 6; ++m) {   // the crankshaft
        const float x = (m - 2.5f) * step, th = speed_angle + phase[m];
        const Vec pin = vec(0, R * sinf(th), R * cosf(th));
        const Vec p[5] = {vec(x - 0.3f, 0, 0), vec(x - 0.3f, pin.y, pin.z), vec(x + 0.3f, pin.y, pin.z), vec(x + 0.3f, 0, 0), vec(x + 0.53f, 0, 0)};
        cam.line(pen, last, p[0], Ice, in, in, 2.4f);
        for (int i = 0; i < 4; ++i) cam.line(pen, p[i], p[i + 1], Ice, in, in, 2.4f);
        for (int s = -1; s <= 1; s += 2)
            circle3(pen, cam, vec(x + 0.3f * s, 0, 0), vec(0, -sinf(th) * 0.55f, -cosf(th) * 0.55f), vec(0, cosf(th) * 0.55f, -sinf(th) * 0.55f), 8, Cyan, 0.5f * in, -1.0f, 1.0f);
        last = p[4];
    }
    for (int q = 0; q < 6; ++q) {
        const int m = from_front ? q : 5 - q;
        const float x = (m - 2.5f) * step, th = speed_angle + phase[m], y = R * sinf(th), z = R * cosf(th) + sqrtf(L * L - y * y);
        const float cycle = fract((speed_angle - order[m] * 2 * Pi / 3) / (2 * Tau));   // 0 = fires
        const float fire = cycle < 0.25f ? expf(-cycle * 13) : 0, top = R + L + 0.38f;
        const Vec u = vec(bore, 0, 0), v = vec(0, bore, 0);
        cam.line(pen, vec(x, y, R * cosf(th)), vec(x, 0, z - 0.1f), Ice, 0.9f * in, 0.9f * in, 2);
        float s[3], a0[3], a1[3];
        if (cam.project(vec(x, 0, z + 0.15f), s))
            for (int i = 0; i < 14; ++i) {
                const float b0 = i * Tau / 14, b1 = (i + 1) * Tau / 14;
                if (cam.project(vec(x + bore * cosf(b0), bore * sinf(b0), z + 0.15f), a0) && cam.project(vec(x + bore * cosf(b1), bore * sinf(b1), z + 0.15f), a1))
                    pen.tri(s, a0, a1, 90, mix(Cyan, Amber, fire), (0.18f + 0.9f * fire) * in);
            }
        circle3(pen, cam, vec(x, 0, z + 0.15f), u, v, 16, White, in, 0, Tau);
        circle3(pen, cam, vec(x, 0, z + 0.03f), u, v, 12, Ice, 0.5f * in, 0, Tau);
        circle3(pen, cam, vec(x, 0, z - 0.2f), u, v, 14, Ice, 0.7f * in, 0, Tau);
        circle3(pen, cam, vec(x, 0, top), u * 1.08f, v * 1.08f, 16, Cyan, 0.75f * in, 0, Tau);
        circle3(pen, cam, vec(x, 0, L - R - 0.25f), u * 1.08f, v * 1.08f, 16, Cyan, 0.35f * in, 0, Tau);
        const Vec side = unit(cross(vec(0, 0, 1), cam.at - vec(x, 0, 1))) * (bore * 1.08f);
        for (int e = -1; e <= 1; e += 2) cam.line(pen, vec(x, 0, L - R - 0.25f) + side * float(e), vec(x, 0, top) + side * float(e), Cyan, 0.2f * in, 0.75f * in, 1);
        for (int e = -1; e <= 1; e += 2) {   // valves
            const float lift = 0.13f * (e < 0 ? sat(sinf((cycle - 0.25f) * 2 * Tau)) * (cycle > 0.25f && cycle < 0.5f) : sat(sinf((cycle - 0.5f) * 2 * Tau)) * (cycle > 0.5f && cycle < 0.75f));
            const Vec h = vec(x, e * 0.2f, top - lift);
            cam.line(pen, h, h + vec(0, e * 0.12f, 0.45f), Ice, 0.7f * in, 0.7f * in, 1);
            cam.line(pen, h - vec(0.13f, 0, 0), h + vec(0.13f, 0, 0), Ice, 0.8f * in, 0.8f * in, 1);
        }
        if (fire > 0.02f && cam.project(vec(x, 0, lerp(z + 0.2f, top, 0.5f)), s)) {
            const float r = cam.focal / s[2];
            pen.glow(s[0], s[1], r * 0.75f, Amber, 2.4f * fire * in);
            pen.glow(s[0], s[1], r * 0.35f, White, 2.0f * fire * in);
        }
    }
    // revs along the bottom edge of what can be seen
    const float revs = lerp(780, 4600, gas), k = ramp(t, 1.2f, 1.8f);
    for (int i = 0; i < 46; ++i) {
        const float on = i * 110 < revs ? 1.0f : 0.14f;
        pen.fillRect(48 + i * 3.4f, 118 - 4 * (i % 9 == 0), 50 + i * 3.4f, 123, i > 38 ? Red : i > 30 ? Amber : Ice, on * k);
    }
    number(pen, int(revs / 50) * 50, 1, 42, 113, 10, White, k, 1.3f);
    text(pen, "R6", 10, 11, 14, White, 1.1f * k, ramp(t, 1.2f, 1.8f), 1.5f);
    text(pen, "1-5-3-6-2-4", 196, 12, 6, Ice, 0.9f * k, ramp(t, 1.5f, 2.6f), 1);
}

// ---- 4. Instruments of other times ----
inline void segments(Pen& pen, int n, int digits, float x, float y, float w, float h, Color c, float k) {
    static const uint8_t on[10] = {0x77, 0x24, 0x5D, 0x6D, 0x2E, 0x6B, 0x7B, 0x25, 0x7F, 0x6F};
    for (int d = digits - 1; d >= 0; --d, n /= 10) {
        const float px = x + d * (w + 6);
        const bool blank = !n && d < digits - 1;
        const uint8_t m = blank ? 0 : on[n % 10];
        for (int s = 0; s < 7; ++s) {
            const float b = m >> s & 1 ? k : 0.045f * k, q = 2.6f, hh = h / 2;
            const float slant = 0.09f;
            float x0, y0, x1, y1;
            switch (s) {
                case 0: x0 = 2; x1 = w - 2; y0 = y1 = 0; break;
                case 1: x0 = x1 = 0; y0 = 2; y1 = hh - 2; break;
                case 2: x0 = x1 = w; y0 = 2; y1 = hh - 2; break;
                case 3: x0 = 2; x1 = w - 2; y0 = y1 = hh; break;
                case 4: x0 = x1 = 0; y0 = hh + 2; y1 = h - 2; break;
                case 5: x0 = x1 = w; y0 = hh + 2; y1 = h - 2; break;
                default: x0 = 2; x1 = w - 2; y0 = y1 = h;
            }
            pen.line(px + x0 + (h - y0) * slant, y + y0, px + x1 + (h - y1) * slant, y + y1, c, b, b, q);
        }
    }
}

inline void dash1985(Pen& pen, float t, float k) {
    const float boot = ramp(t, 0, 0.9f), v = t < 0.9f ? boot * 199 : 88 + 74 * ramp(t, 1.4f, 3.8f);
    const float revs = t < 0.9f ? boot : 0.35f + 0.6f * fract(0.25f + t * 0.42f);
    for (int i = 0; i < 40; ++i) {   // the rising curve of bars
        const float x = 12 + i * 6.3f, top = 62 - 44 * powf(i / 39.0f, 1.7f), on = i < revs * 40 ? 1.0f : 0.1f;
        pen.fillRect(x, top, x + 4, top + 12, i > 33 ? Red : i > 26 ? Amber : Green, on * k);
        pen.fillRect(x, top + 14, x + 4, top + 15.4f, Green, 0.35f * k);
    }
    segments(pen, int(v), 3, 92, 72, 21, 38, Amber, 1.2f * k);
    text(pen, "KM/H", 182, 101, 9, Amber, 0.9f * k, 1, 1.2f);
    for (int c = 0; c < 3; ++c) {   // a voice
        const float level = (c == 1 ? 1.0f : 0.68f) * (0.25f + 0.75f * noise(t * 9, c == 1 ? 0 : 5)) * ramp(t, 0.8f, 1.2f);
        for (int i = -5; i <= 5; ++i) pen.fillRect(18 + c * 17.0f, 91 + i * 4.0f, 31 + c * 17.0f, 93.6f + i * 4.0f, Red, (fabsf(float(i)) <= level * 5.6f ? 1.3f : 0.08f) * k);
    }
    const float eye = 0.5f - 0.5f * cosf(t * 3.4f);   // a light that runs to and fro
    for (int i = 0; i < 22; ++i) pen.fillRect(212 + i * 2.4f, 76, 214 + i * 2.4f, 80, Red, 2.2f * k * sat(1 - fabsf(i / 21.0f - eye) * 6) + 0.05f * k);
}

inline void dashNeedle(Pen& pen, float t, float k) {
    const float a0 = 2.3f, a1 = 7.1f, sweep = ramp(t, 0.2f, 0.9f), saw = fract(t * 0.62f);
    const float revs = t < 0.9f ? sweep * 0.98f : 0.42f + 0.52f * powf(saw, 0.75f), a = lerp(a0, a1, revs);
    const int gear = 2 + int(t * 0.62f);
    const float r = 56, x = Cx, y = 69, hot = ramp(revs, 0.82f, 0.95f);
    pen.arc(x, y, r, 1.2f, a0, a1, White, 0.7f * k);
    pen.arc(x, y, r - 5, 7, a0, a, mix(Cyan, Red, hot), 0.75f * k);
    pen.arc(x, y, r - 5, 7, lerp(a0, a1, 0.86f), a1, Red, 0.4f * k);
    for (int i = 0; i <= 45; ++i) {
        const float b = lerp(a0, a1, i / 45.0f), c = cosf(b), s = sinf(b), in = i % 5 ? 3.5f : 8.0f;
        pen.line(x + (r + 1) * c, y + (r + 1) * s, x + (r + 1 + in) * c, y + (r + 1 + in) * s, White, i % 5 ? 0.5f : 1.1f);
        if (i % 5 == 0) { const char d[2] = {char('0' + i / 5), 0}; centered(pen, d, x + (r - 17) * c, y + (r - 17) * s - 3.5f, 7, White, 0.9f * k, 1, 1.1f); }
    }
    for (int i = 0; i < 5; ++i) {   // the needle and where it has just been
        const float b = a - i * 0.045f;
        pen.line(x + 24 * cosf(b), y + 24 * sinf(b), x + (r + 5) * cosf(b), y + (r + 5) * sinf(b), White, 0.4f * k / (1 + i), 2.6f * k / (1 + i * 2), i ? 1.0f : 1.8f);
    }
    pen.ring(x, y, 24, 1, Ice, 0.6f * k);
    const char g[2] = {char('0' + (gear > 8 ? 8 : gear)), 0};
    const float punch = 1 + 0.5f * (1 - ramp(saw, 0, 0.18f));
    centered(pen, g, x, y - 13 * punch, 26 * punch, White, 1.3f * k * punch, 1, 2.6f);
    if (hot > 0.6f) { pen.glow(x, y, 75, Red, 0.3f * hot * k); }
    number(pen, int(90 + t * 27), 1, 60, 60, 17, White, k, 1.8f);
    text(pen, "KM/H", 32, 83, 7, Ice, 0.8f * k, 1, 1);
    text(pen, "SPORT", 220, 64, 9, Red, k, ramp(t, 0.5f, 1.2f), 1.3f);
}

inline void dashRace(Pen& pen, float t, float k) {
    const float saw = fract(t * 0.9f), revs = 0.35f + 0.65f * saw;
    const bool shift = saw > 0.88f;
    for (int i = 0; i < 15; ++i) {
        const bool on = shift ? (int(t * 24) & 1) : i < revs * 15;
        const Color c = shift ? Violet : i < 5 ? Green : i < 10 ? Red : Violet;
        const float x = 33 + i * 15.0f;
        if (on) pen.glow(x, 15, 9, c, 1.8f * k);
        pen.ring(x, 15, 4.5f, 1, c, (on ? 1.4f : 0.25f) * k);
    }
    const int gear = 3 + int(t * 0.9f);
    const char g[2] = {char('0' + (gear > 8 ? 8 : gear)), 0};
    const float jump = 1 - ramp(saw, 0, 0.16f);
    centered(pen, g, Cx, 34 - 12 * jump, 52, mix(White, Amber, jump), (1.2f + jump) * k, 1, 4.2f);
    const float lap = 83.412f + t;
    char s[12] = "1:00.000";
    const int ms = int((lap - 60) * 1000);
    s[2] = char('0' + ms / 10000 % 10); s[3] = char('0' + ms / 1000 % 10); s[5] = char('0' + ms / 100 % 10); s[6] = char('0' + ms / 10 % 10); s[7] = char('0' + ms % 10);
    text(pen, s, 12, 40, 11, White, k, 1, 1.4f);
    text(pen, "-0.217", 12, 62, 11, Green, 1.2f * k, ramp(t, 0.4f, 1.0f), 1.4f);
    number(pen, int(188 + 88 * ramp(t, 0, 3.6f)), 1, 62, 84, 17, Amber, k, 1.9f);
    // the G ball
    const float gx = 222, gy = 72, ax = 16 * sinf(t * 2.3f), ay = 13 * sinf(t * 3.1f + 1);
    for (int i = 1; i <= 3; ++i) pen.ring(gx, gy, i * 9.0f, 1, White, (i == 3 ? 0.8f : 0.3f) * k);
    pen.line(gx - 27, gy, gx + 27, gy, White, 0.25f * k); pen.line(gx, gy - 27, gx, gy + 27, White, 0.25f * k);
    for (int i = 0; i < 10; ++i) { const float q = t - i * 0.035f; pen.glow(gx + 16 * sinf(q * 2.3f), gy + 13 * sinf(q * 3.1f + 1), 4, Amber, 1.4f * k / (1 + i)); }
    pen.glow(gx + ax, gy + ay, 5, White, 2 * k);
    text(pen, "G", gx - 4, 104, 8, Ice, k, 1, 1.1f);
}

// arrows laid on the road, leading into a bend
inline void dashRoad(Pen& pen, float t, float k) {
    Camera cam;
    const float go = t * 11;
    cam.look(vec(go, 0, 1.75f), vec(go + 20, 1.0f * sinf(t * 0.5f), 0.6f), -0.06f * ramp(t, 0.6f, 2.5f), 190);
    cam.cy = 50;
    #define NBT_BEND(x) (0.018f * ((x) - 8) * ((x) - 8) * ((x) > 8) * ramp(t, 0.2f, 1.8f))
    for (int side = -1; side <= 1; side += 2)
        for (int i = 0; i < 24; ++i) {
            const float x = 3 + i * 2.0f, x2 = x + 2;
            cam.line(pen, vec(go + x, side * 2.1f - NBT_BEND(x), 0), vec(go + x2, side * 2.1f - NBT_BEND(x2), 0), Ice, 0.9f * k * (1 - i / 24.0f), 0.9f * k * (1 - (i + 1) / 24.0f), 1.3f);
        }
    for (int i = 11; i >= 0; --i) {
        const float x = 4 + (i + 1 - fract(go / 3.4f)) * 3.4f, y = -NBT_BEND(x), slope = -0.036f * (x - 8) * (x > 8);
        const float a = atanf(slope * ramp(t, 0.2f, 1.8f)), f = (0.5f + 0.5f * sinf(t * 7 - i * 0.8f)) * ramp(t, 0.2f + i * 0.06f, 0.6f + i * 0.06f) * (1 - x / 46);
        if (f <= 0) continue;
        static const float shape[6][2] = {{0.9f, 0}, {-0.3f, 1.15f}, {-1.1f, 1.15f}, {0.1f, 0}, {-1.1f, -1.15f}, {-0.3f, -1.15f}};
        float s[6][3];
        bool ok = true;
        for (int j = 0; j < 6; ++j) ok = cam.project(vec(go + x, y, 0.06f) + spin(vec(shape[j][0], shape[j][1], 0), a), s[j]) && ok;
        if (!ok) continue;
        const Color c = mix(Cyan, White, f * 0.5f);
        pen.quad(s[0], s[1], s[2], s[3], 256, c, (0.35f + 0.9f * f) * k);
        pen.quad(s[0], s[3], s[4], s[5], 256, c, (0.35f + 0.9f * f) * k);
    }
    #undef NBT_BEND
    number(pen, int(180 - t * 32), 1, 52, 26, 17, White, k, 1.9f);
    text(pen, "M", 57, 35, 8, Ice, k, 1, 1.1f);
}

inline void sceneDash(Light& l, float t) {
    const float each = 3.75f;
    for (int i = 0; i < 4; ++i) {
        const float u = t - i * each;
        if (u < 0 || u >= each) continue;
        Pen pen(&l);
        const float k = ramp(u, 0, 0.18f) * (i == 3 ? 1 : 1 - ramp(u, each - 0.12f, each));
        if (i == 0) dash1985(pen, u, k);
        if (i == 1) dashNeedle(pen, u, k);
        if (i == 2) dashRace(pen, u, k);
        if (i == 3) dashRoad(pen, u, k);
        if (u < 0.35f) {   // a line sweeps the old one away
            const float y = u / 0.35f * 132;
            pen.line(0, y, W, y, White, 2.5f * (1 - u / 0.35f), 2.5f * (1 - u / 0.35f), 2);
        }
    }
}

// ---- 5. Light on a grid ----
struct Rider {
    int seed;
    float lane(int n) const { return (rnd(n * 13 + seed) - 0.5f) * 9; }
    static float x(float s) { const float n = down(s / 10), f = (s - n * 10) / 7.5f; return n * 10 + 10 * (f < 1 ? f : 1); }
    float y(float s) const { const int n = int(down(s / 10)); return lerp(lane(n), lane(n + 1), sat((s - n * 10 - 7.5f) / 2.5f)); }
};

inline void sceneGrid(Light& l, float t) {
    Pen pen(&l);
    const float go = 30 + t * 13 + 14 * ramp(t, 4, 9) * (t - 4) * (t > 4), in = ramp(t, 0, 1.6f);
    Camera cam;
    const float bank = 0.16f * sinf(t * 0.9f) + 0.1f * sinf(t * 1.7f), high = 1.7f + 3.4f * (0.5f - 0.5f * cosf(t * 0.75f));
    cam.look(vec(go, 2.4f * sinf(t * 0.6f), high), vec(go + 15, 1.5f * sinf(t * 0.6f + 0.6f), 1.5f), bank, 165);
    // the sun, cut by the dark
    float s[3];
    if (cam.project(vec(go + 400, 0, 34), s)) {
        const float r = 44 * outBack((t - 0.4f) / 1.4f) * (t > 0.4f), c = cosf(bank), n = sinf(bank);
        for (int y = int(clampf(s[1] - r, 0, H)); y < s[1] + r && y < H; ++y)
            for (int x = int(clampf(s[0] - r, 0, W)); x < s[0] + r && x < W; ++x) {
                const float dx = x + 0.5f - s[0], dy = y + 0.5f - s[1], up = dy * c - dx * n, d = r - sqrtf(dx * dx + dy * dy);
                if (d <= 0) continue;
                const float v = (up / r + 1) * 0.5f, gap = v < 0.35f ? 1 : sat((fract(v * 9 - t * 0.35f) - (v - 0.3f) * 0.95f) * 9);
                pen.add(x, y, mix(Gold, Pink, v * 1.25f), 0.9f * sat(d) * gap);
            }
    }
    // the floor
    const float x0 = down(go / 2) * 2;
    for (int i = 0; i < 34; ++i) {
        const float x = x0 + i * 2.0f, k = 0.75f * in * (1 - i / 34.0f) * (1 - i / 34.0f);
        cam.line(pen, vec(x, -26, 0), vec(x, 26, 0), Violet, k, k, 1);
    }
    for (int i = -13; i <= 13; ++i) cam.line(pen, vec(go - 1, i * 2.0f, 0), vec(go + 66 * in, i * 2.0f, 0), Violet, 0.7f, 0, 1);
    // towers, far ones first
    for (int i = 11; i >= 0; --i) {
        const float cell = down(go / 6) + i, x = cell * 6, k = sat((1 - (x - go) / 70)) * in;
        for (int side = -1; side <= 1; side += 2) {
            const float h = 2.5f + 11 * rnd2(int(cell), side) * rnd2(int(cell), side + 5), y0 = side * (7.5f + 3 * rnd2(int(cell), side + 9)), y1 = y0 + side * 3.6f, x1 = x + 3.8f;
            if (x < go + 0.5f) continue;
            const Vec b[4] = {vec(x, y0, 0), vec(x, y1, 0), vec(x1, y0, 0), vec(x1, y1, 0)};
            const Vec up = vec(0, 0, h * outBack((t - 0.6f - i * 0.08f) / 0.7f) * (t > 0.6f + i * 0.08f));
            float p[4][3];
            const Color c = rnd2(int(cell), side + 3) < 0.35f ? Pink : Cyan;
            for (int f = 0; f < 2; ++f) {
                const Vec a = f ? b[0] : b[2], d = f ? b[1] : b[0];
                if (!cam.project(a, p[0]) || !cam.project(d, p[1]) || !cam.project(d + up, p[2]) || !cam.project(a + up, p[3])) continue;
                pen.quad(p[0], p[1], p[2], p[3], 14, c, (f ? 0.05f : 0.02f) * k);
                cam.line(pen, a + up, d + up, c, 1.2f * k, 1.2f * k, 1);
                cam.line(pen, d, d + up, c, 0.25f * k, k, 1);
                if (!f) cam.line(pen, a, a + up, c, 0.25f * k, k, 1);
                for (int w = 1; w < 5; ++w) if (rnd2(int(cell) * 5 + w, side + f * 3) < 0.55f)
                    cam.line(pen, mix(a, d, 0.15f) + up * (w / 5.0f), mix(a, d, 0.35f + 0.5f * rnd2(int(cell) + w, side)) + up * (w / 5.0f), c, 0.45f * k, 0.45f * k, 1);
            }
        }
    }
    // two riders and the walls of light behind them
    for (int r = 0; r < 2; ++r) {
        const Rider who = {r ? 71 : 5};
        const Color c = r ? Amber : Ice;
        const float at = go + (r ? 13 + 5 * sinf(t * 0.8f) : 19 + 6 * sinf(t * 0.6f + 2)) - 12 * (1 - in);
        float s0 = go - 2;
        Vec last = vec(Rider::x(s0), who.y(s0), 0);
        const float high_ = 0.85f;
        while (s0 < at) {
            const float n = down(s0 / 10) * 10, corner = s0 < n + 7.5f - 0.001f ? n + 7.5f : n + 10, s1 = corner < at ? corner : at;
            const Vec next = vec(Rider::x(s1), who.y(s1), 0), up = vec(0, 0, high_);
            for (int part = 0; part < 4; ++part) {
                const Vec a = mix(last, next, part / 4.0f), b = mix(last, next, (part + 1) / 4.0f);
                float p[4][3];
                if (cam.project(a, p[0]) && cam.project(b, p[1]) && cam.project(b + up, p[2]) && cam.project(a + up, p[3])) pen.quad(p[0], p[1], p[2], p[3], 110, c, 0.30f);
            }
            cam.line(pen, last + up, next + up, c, 1.8f, 1.8f, 1.4f);
            cam.line(pen, last, next, c, 0.5f, 0.5f, 1);
            last = next;
            s0 = s1 + 0.0005f;
        }
        float g[3];
        if (cam.project(last + vec(0, 0, 0.5f), g)) {
            const float z = cam.focal / g[2];
            pen.glow(g[0], g[1], z * 0.9f, c, 1.6f);
            pen.glow(g[0], g[1], z * 0.4f, White, 2.5f);
        }
    }
}

// ---- 6. Low through a canyon ----
inline float valley(float x) { return 9 * sinf(x * 0.045f) + 5 * sinf(x * 0.021f + 1); }
inline float ground(float x, float y) {
    const float d = fabsf(y - valley(x)), wall = sat((d - 3.5f) / 11);
    return 11 * wall * wall * (3 - 2 * wall) * (0.45f + 0.9f * noise(x * 0.16f, y * 0.16f)) + 0.9f * noise(x * 0.4f, y * 0.4f);
}

inline void sceneFlight(Light& l, float t) {
    Pen pen(&l);
    const float go = 40 + t * 15, in = ramp(t, 0, 1.2f), rollover = Tau * smooth((t - 8.6f) / 1.9f);
    const float y = valley(go + 2), turn = (valley(go + 16) - 2 * valley(go + 6) + valley(go - 4)) * 0.18f;
    const float pitch = 0.09f * sinf(t * 0.7f) + 0.14f * sinf(Pi * sat((t - 8.4f) / 2.2f));
    Camera cam;
    const float roll = -turn * 0.8f + rollover, high = 4.2f + 1.3f * sinf(t * 0.6f) + 4 * sinf(Pi * sat((t - 8.2f) / 2.6f));
    const Vec from = vec(go, y, high), aim = vec(go + 14, valley(go + 14), high + 14 * pitch - 0.7f);
    cam.look(from, aim, roll, 150);
    enum { Across = 25, Deep = 26 };
    const float cell = 2.3f, bx = down(go / cell) * cell;
    static float px[Across + 1][3], qx[Across + 1][3];
    static bool pk[Across + 1], qk[Across + 1];
    for (int i = Deep; i >= 0; --i) {
        const float x = bx + i * cell, mid = down(valley(x) / cell) * cell, mid0 = down(valley(bx + 10 * cell) / cell) * cell;
        (void)mid;
        for (int j = 0; j <= Across; ++j) {
            const float gy = mid0 + (j - Across / 2) * cell * 1.15f;
            qk[j] = cam.project(vec(x, gy, ground(x, gy)), qx[j]) && qx[j][2] > 0.7f;
        }
        const float k = in * sat(1.25f - i / 25.0f) * ramp(t, 0.02f * i, 0.3f + 0.04f * i);
        for (int j = 0; i < Deep && j < Across; ++j) {
            if (!pk[j] || !pk[j + 1] || !qk[j] || !qk[j + 1]) continue;
            const Color c = mix(rgb(0.05f, 0.85f, 0.55f), rgb(0.65f, 1, 0.8f), sat(ground(x, mid0 + (j - Across / 2) * cell * 1.15f) / 10));
            pen.quad(px[j], px[j + 1], qx[j + 1], qx[j], 0, c, 0.012f * k);
            pen.line(px[j][0], px[j][1], px[j + 1][0], px[j + 1][1], c, 0.42f * k);
            pen.line(qx[j][0], qx[j][1], px[j][0], px[j][1], c, 0.32f * k);
        }
        memcpy(px, qx, sizeof(px));
        memcpy(pk, qk, sizeof(pk));
    }
    // the symbols: the ladder keeps to the horizon
    const Color c = rgb(0.35f, 1.0f, 0.45f);
    const float k = 1.15f * ramp(t, 0.9f, 1.5f), cr = cosf(roll), sr = sinf(roll), view = asinf(clampf(cam.fwd.z, -1, 1));
    for (int d = -2; d <= 3; ++d) {
        const float off = -tanf(d * 0.13f - view) * 150;   // up the picture is minus
        if (fabsf(off) > 52) continue;
        #define NBT_AT(u, v) Cx + (u) * cr + (v) * sr, Cy - (u) * sr + (v) * cr
        const float w = d ? 34.0f : 62.0f, end = d > 0 ? 4.0f : -4.0f;
        for (int s = -1; s <= 1; s += 2) {
            if (d >= 0) pen.line(NBT_AT(s * 15.0f, off), NBT_AT(s * w, off), c, k, k, 1.2f);
            else for (int q = 0; q < 3; ++q) pen.line(NBT_AT(s * (15.0f + q * 7), off), NBT_AT(s * (19.0f + q * 7), off), c, k, k, 1.2f);
            if (d) pen.line(NBT_AT(s * w, off), NBT_AT(s * w, off + end), c, k, k, 1.2f);
        }
        #undef NBT_AT
    }
    const float fx = Cx + turn * 5, fy = Cy + 7;   // where we are going
    pen.ring(fx, fy, 4, 1.2f, c, 1.3f * k);
    pen.line(fx - 11, fy, fx - 4, fy, c, 1.3f * k); pen.line(fx + 4, fy, fx + 11, fy, c, 1.3f * k); pen.line(fx, fy - 9, fx, fy - 4, c, 1.3f * k);
    const float heading = 120 + 60 * atan2f(cam.fwd.y, cam.fwd.x);   // the tape above
    for (int i = int(heading / 5) - 6; i <= int(heading / 5) + 7; ++i) {
        const float x = Cx + (i * 5 - heading) * 3;
        if (fabsf(x - Cx) > 68) continue;
        pen.line(x, 17, x, i % 2 ? 14.0f : 11.0f, c, 0.8f * k);
        if (i % 2 == 0) { char s[4] = {char('0' + i * 5 / 100 % 10), char('0' + i * 5 / 10 % 10), char('0' + i * 5 % 10), 0}; centered(pen, s, x, 3, 5.5f, c, 0.75f * k, 1, 1); }
    }
    pen.line(Cx, 19, Cx - 3, 23, c, k); pen.line(Cx, 19, Cx + 3, 23, c, k);
    for (int side = 0; side < 2; ++side) {   // speed and height
        const float x = side ? 236.0f : 41.0f, value = side ? down(high * 12) * 5 : down((780 + 40 * sinf(t * 0.8f) + t * 6) / 5) * 5;
        pen.box(side ? x - 4 : x - 32, 59, side ? x + 32 : x + 4, 76, c, 0.9f * k);
        number(pen, int(value), 1, side ? x + 27 : x, 63, 9, c, k, 1.3f);
        for (int i = -4; i <= 4; ++i) {
            const float q = (i - fract(value / 20)) * 9;
            if (fabsf(q) > 11 && fabsf(q) < 38) pen.line(x, 67.5f - q, side ? x + 5 : x - 5, 67.5f - q, c, 0.6f * k);
        }
    }
    // something to follow
    float s[3];
    const float tx = go + 24 + 4 * sinf(t);
    const Vec target = vec(tx, valley(tx) + 3 * sinf(t * 1.3f), high + 1.2f + 1.4f * sinf(t * 1.1f + 1));
    if (t > 2.4f && t < 11.8f && cam.project(target, s)) {
        const float find = ramp(t, 2.4f, 3.6f), lock = ramp(t, 5.0f, 5.5f), size = lerp(46, 9, outCubic(find));
        const Color b = mix(c, Red, lock);
        pen.glow(s[0], s[1], 4.5f, White, 1.6f);
        pen.line(s[0] - 6, s[1] + 1, s[0] + 6, s[1] + 1, White, 1.2f);
        pen.corners(s[0] - size, s[1] - size, s[0] + size, s[1] + size, size * 0.6f, b, (lock > 0 && lock < 1 ? (int(t * 20) & 1) * 2.0f : 1.4f), 1.4f);
        if (lock > 0) {
            const float r = lerp(30, 14, outCubic(lock)), q = t * 1.8f;
            for (int i = 0; i < 4; ++i) pen.line(s[0] + r * cosf(q + i * Pi / 2), s[1] + r * sinf(q + i * Pi / 2), s[0] + r * cosf(q + (i + 1) * Pi / 2), s[1] + r * sinf(q + (i + 1) * Pi / 2), b, 1.4f, 1.4f, 1.3f);
        }
    }
}

// ---- 7. How a machine sees a street ----
inline void sceneLidar(Light& l, float t) {
    Pen pen(&l);
    const float go = 100 + t * 6.5f, in = ramp(t, 0, 0.8f);
    Camera cam;
    const float lift = 3.2f * smooth((t - 6.5f) / 3);
    cam.look(vec(go - lift, 0.5f + 0.6f * sinf(t * 0.5f), 1.7f + lift), vec(go + 14, 0, 1.6f - lift * 0.1f), 0.03f * sinf(t * 0.6f), 165);
    cam.cy = 62;
    const float wave = fract(t * 0.55f) * 58;   // the pulse that runs out
    float s[3];
    #define NBT_POINT(p, base) if (cam.project(p, s)) { \
        const Vec d_ = (p) - vec(go, 0, 0); const float r_ = sqrtf(d_.x * d_.x + d_.y * d_.y), h_ = sat(d_.z / 6), \
        near__ = sat(1.2f - r_ / 48), hit_ = sat(1 - fabsf(r_ - wave) * 0.5f); \
        pen.dot(s[0], s[1], mix(h_ < 0.5f ? mix(rgb(0.1f, 0.35f, 1), rgb(0.1f, 1, 0.75f), h_ * 2) : mix(rgb(0.1f, 1, 0.75f), rgb(1, 0.6f, 0.15f), h_ * 2 - 1), White, hit_ * 0.6f), (base) * near__ * in * (0.75f + 2.6f * hit_)); }
    for (int ring = 0; ring < 13; ++ring) {   // the road
        const float r = 3.6f * powf(1.24f, float(ring));
        for (int i = -34; i <= 34; ++i) {
            const float a = i * 0.036f + 0.01f * (ring & 1), jitter = 0.05f * rnd2(i, ring);
            const Vec p = vec(go + r * cosf(a), r * sinf(a), jitter);
            if (fabsf(p.y) < 6) { NBT_POINT(p, 0.55f) }
        }
    }
    const int first = int(down(go / 5));
    for (int c = first; c < first + 11; ++c)
        for (int side = -1; side <= 1; side += 2) {
            const int seed = c * 31 + side * 7;
            const float x = c * 5.0f, kind = rnd(seed);
            const float house = 5 + 6 * rnd(seed / 3);
            for (int i = 0; i < 95; ++i) {   // facades, in rows as a scanner sees them, with dark windows
                const float u = rnd(seed * 101 + i), z = (0.4f + int(rnd(seed * 57 + i) * 13)) * house / 13;
                if (fract(u * 2) > 0.3f && fract(u * 2) < 0.72f && fract(z / 2.6f) > 0.35f && fract(z / 2.6f) < 0.85f) continue;
                const Vec p = vec(x + u * 5, side * (8.8f + 0.5f * (seed & 1)), z);
                NBT_POINT(p, 0.75f)
            }
            if (kind < 0.42f) {   // a tree
                for (int i = 0; i < 70; ++i) {
                    const float a = rnd(seed * 11 + i) * Tau, b = acosf(2 * rnd(seed * 23 + i) - 1), r = 1.5f * (0.75f + 0.35f * rnd(i + seed));
                    const Vec p = i < 12 ? vec(x + 2, side * 6.6f, i * 0.2f) : vec(x + 2 + r * sinf(b) * cosf(a), side * 6.6f + r * sinf(b) * sinf(a), 3.6f + r * cosf(b));
                    NBT_POINT(p, 0.9f)
                }
            } else if (kind < 0.85f) {   // a parked car
                for (int i = 0; i < 90; ++i) {
                    const int st = int(rnd(seed * 3 + i) * (Stations - 1)), rail = int(rnd(seed * 5 + i) * Rails);
                    const Vec q = mix(carPoint(st, rail, i & 1 ? 1.0f : -1.0f), carPoint(st + 1, rail, i & 1 ? 1.0f : -1.0f), rnd(seed + i * 3));
                    NBT_POINT(q + vec(x + 2.5f, side * 4.9f, 0), 1.0f)
                }
            }
        }
    // a car coming towards us and somebody crossing
    struct Found { Vec lo, hi; Color c; const char* name; float from; };
    const float cx = 100 + 74 - t * 4.2f, wx = 100 + 6.5f * 8.4f + 9, wy = -3.4f + (t - 3) * 0.85f;
    for (int i = 0; i < 260; ++i) {
        const int st = int(rnd(i * 3 + 1) * (Stations - 1)), rail = int(rnd(i * 5 + 2) * Rails);
        const Vec q = mix(carPoint(st, rail, i & 1 ? 1.0f : -1.0f), carPoint(st + 1, rail, i & 1 ? 1.0f : -1.0f), rnd(i * 7));
        NBT_POINT(vec(cx - q.x, 2.4f - q.y, q.z), 1.3f)
    }
    for (int i = 0; i < 130; ++i) {
        const float h = rnd(i * 3 + 7), step = sinf(t * 6);
        Vec p;
        if (h < 0.45f) { const float leg = i & 1 ? 1.0f : -1.0f, q = h / 0.45f; p = vec(0, leg * step * 0.36f * (1 - q), 0.9f * q); }
        else if (h < 0.8f) p = vec((rnd(i) - 0.5f) * 0.3f, (rnd(i + 9) - 0.5f) * 0.42f, 0.9f + (h - 0.45f) * 1.7f);
        else { const float a = rnd(i + 5) * Tau; p = vec(0.13f * cosf(a), 0.13f * sinf(a) * (0.4f + rnd(i)), 1.68f + 0.14f * sinf(a * 2)); }
        NBT_POINT(p + vec(wx, wy, 0), 1.6f)
    }
    #undef NBT_POINT
    const Found found[2] = {{vec(cx - 2.6f, 1.35f, 0), vec(cx + 2.6f, 3.45f, 1.55f), Ice, "AUTO", 2.0f}, {vec(wx - 0.4f, wy - 0.5f, 0), vec(wx + 0.4f, wy + 0.5f, 1.95f), Amber, "PIESZY", 3.4f}};
    for (int f = 0; f < 2; ++f) {
        const Found& o = found[f];
        const float k = ramp(t, o.from, o.from + 0.5f) * (o.lo.x - go > 2.5f);
        if (k <= 0) continue;
        const float grow = 1 + 0.8f * (1 - k);
        const Vec m = (o.lo + o.hi) * 0.5f, h = (o.hi - o.lo) * (0.5f * grow);
        for (int e = 0; e < 4; ++e) {
            const float a = e & 1 ? 1.0f : -1.0f, b = e & 2 ? 1.0f : -1.0f;
            cam.line(pen, m + vec(-h.x, a * h.y, b * h.z), m + vec(h.x, a * h.y, b * h.z), o.c, k, k, 1);
            cam.line(pen, m + vec(a * h.x, -h.y, b * h.z), m + vec(a * h.x, h.y, b * h.z), o.c, k, k, 1);
            cam.line(pen, m + vec(a * h.x, b * h.y, -h.z), m + vec(a * h.x, b * h.y, h.z), o.c, k, k, 1);
        }
        if (cam.project(m + vec(0, 0, h.z), s)) {
            const float lx = s[0] + (f ? 16 : -46), ly = clampf(s[1] - 24, 6, 90);
            pen.line(s[0], s[1], lx + (f ? 0 : 26), ly + 10, o.c, 0.9f * k);
            text(pen, o.name, lx, ly, 7, o.c, 1.2f * k, ramp(t, o.from + 0.3f, o.from + 1), 1.2f);
            number(pen, int(m.x - go), 1, lx + 14, ly + 12, 6, White, k, 1);
            text(pen, "M", lx + 17, ly + 12, 6, White, 0.8f * k, 1, 1);
        }
    }
}

// ---- 8. The jump ----
// Noise that closes on itself: n cells in a full turn.
inline float around(float angle, int n, float y) {
    const float q = fract(angle / Tau) * n;
    const int i = int(q) % n, j = (i + 1) % n, iy = int(down(y));
    const float fx = smooth(q - int(q)), fy = smooth(y - iy);
    return lerp(lerp(rnd2(i, iy), rnd2(j, iy), fx), lerp(rnd2(i, iy + 1), rnd2(j, iy + 1), fx), fy);
}

inline void sceneJump(Light& l, float t) {
    Pen pen(&l);
    const float rush = inCubic((t - 1.2f) / 2.0f), travel = t * 0.10f + (t > 1.2f ? 0.75f * (t - 1.2f) * (t - 1.2f) * 0.5f : 0), tunnel = ramp(t, 3.4f, 4.6f);
    const float x0 = Cx + 7 * sinf(t * 1.1f), y0 = Cy + 4 * sinf(t * 1.6f);
    for (int i = 0; i < 330; ++i) {
        const float z = 1 - fract(rnd(i) + travel * (0.7f + 0.6f * rnd(i + 31))), a = rnd(i + 1000) * Tau + tunnel * t * 0.25f, far_ = 9 + 60 * rnd(i + 2000);
        const float z1 = z + 0.012f + 0.42f * rush, r = far_ / (z * 2 + 0.03f), r1 = far_ / (z1 * 2 + 0.03f), c = cosf(a), s = sinf(a);
        const float k = sat(1.15f - z) * ramp(t, 0, 0.8f) * (0.4f + 1.1f * rnd(i + 3000));
        const Color col = mix(White, rnd(i + 5) < 0.5f ? Cyan : Violet, 0.25f + 0.6f * rush);
        if (rush < 0.02f) pen.dot(x0 + r * c, y0 + r * s, col, 1.6f * k);
        pen.line(x0 + r1 * c, y0 + r1 * s, x0 + r * c, y0 + r * s, col, 0, 1.5f * k, 1 + rush * 0.6f);
    }
    if (tunnel > 0)   // walls of moving light
    {
        // soft, so every other pixel is enough: worked out at half size and stretched
        enum { Hw = W / 2 + 2, Hh = H / 2 + 2 };
        static uint8_t half[Hh][Hw];
        for (int y = 0; y < Hh; ++y)
            for (int x = 0; x < Hw; ++x) {
                const float dx = x * 2 - x0, dy = (y * 2 - y0) * 1.15f, r = sqrtf(dx * dx + dy * dy);
                half[y][x] = 0;
                if (r < 5) continue;
                const float a = atan2f(dy, dx), depth = 120 / r, turn = a + depth * 0.35f + t * 0.9f;
                const float n = around(turn, 26, depth * 0.55f + t * 6) * around(turn + 1, 9, depth * 0.4f + t * 4 + 90);
                const float v = sat(n * 3.0f - 0.60f) * sat(r / 42 - 0.12f) * tunnel;
                half[y][x] = uint8_t(v * 255);
            }
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                const uint8_t* p = half[y / 2] + x / 2;
                const int sum = y & 1 ? (x & 1 ? p[0] + p[1] + p[Hw] + p[Hw + 1] : 2 * (p[0] + p[Hw])) : (x & 1 ? 2 * (p[0] + p[1]) : 4 * p[0]);
                if (sum < 12) continue;
                const float v = sum / 1020.0f;
                pen.add(x, y, mix(rgb(0.10f, 0.28f, 1.0f), rgb(0.45f, 0.8f, 1.0f), v), 1.25f * v * v);
            }
    }
    pen.glow(x0, y0, 10 + 32 * tunnel + 160 * inCubic((t - 6.6f) / 1.2f), White, (0.3f + 0.9f * rush) * (0.9f + 0.1f * sinf(t * 31)) + 4 * inCubic((t - 6.7f) / 1.1f));
}

// ---- 9. A black hole: its middle is the road itself ----
// The paths of light around it are worked out once (a non-turning black hole, the disc from 6 to 17 times its mass) for the
// left half of the picture; every frame then only asks what the disc looks like where the light came from.
struct Hole {
    enum { TW = 208, TH = 240 };
    struct Hit { float r, a; };
    Hit hit[TH][TW][2];
    int done;
    Hole() : done(0) {}
    bool ready() const { return done >= TH; }
    void row() {
        if (ready()) return;
        const int y = done++;
        const float tilt = 0.155f, dist = 34, ct = cosf(tilt), st = sinf(tilt);
        const Vec from = vec(0, -dist * ct, dist * st), fwd = vec(0, ct, -st), up = vec(0, st, ct);
        for (int x = 0; x < TW; ++x) {
            const float u = (x + 0.5f - TW) / 208 * 0.62f, v = -(y + 0.5f - TH * 0.44f) / 208 * 0.62f;
            Vec p = from, d = unit(fwd + vec(u, 0, 0) + up * v);
            const Vec h = cross(p, d);
            const float h2 = dotp(h, h);
            Hit* out = hit[y][x];
            out[0].r = out[1].r = 0;
            int n = 0;
            for (int i = 0; i < 420; ++i) {
                const float r2 = dotp(p, p), r = sqrtf(r2);
                if (r < 2.02f) break;
                if (r > dist + 3) break;
                const float step = clampf(0.09f * (r - 1.4f), 0.03f, 1.6f);
                Vec dm = d + p * (-1.5f * h2 / (r2 * r2 * r) * step);
                const Vec q = p + dm * step;
                const float q2 = dotp(q, q);
                d = dm + q * (-1.5f * h2 / (q2 * q2 * sqrtf(q2)) * step);
                if ((p.z > 0) != (q.z > 0) && n < 2) {
                    const float f = p.z / (p.z - q.z), cx = lerp(p.x, q.x, f), cy = lerp(p.y, q.y, f), rr = sqrtf(cx * cx + cy * cy);
                    if (rr > 5.6f && rr < 18) { out[n].r = rr; out[n].a = atan2f(cy, cx); ++n; }
                }
                p = q;
            }
        }
        if (ready()) tidy();
    }
    // Light that went right round the hole hits the disc in single stray pixels: a ring is drawn for it instead.
    void tidy() {
        for (int y = 1; y + 1 < TH; ++y)
            for (int x = 1; x + 1 < TW; ++x)
                for (int i = 0; i < 2; ++i) {
                    Hit& h = hit[y][x][i];
                    if (h.r <= 0) continue;
                    int same = 0;
                    for (int d = 0; d < 9; ++d) { const float o = hit[y + d / 3 - 1][x + d % 3 - 1][i].r; same += o > 0 && fabsf(o - h.r) < 2; }
                    if (same < 5) h.r = -h.r;
                }
        for (int y = 0; y < TH; ++y) for (int x = 0; x < TW; ++x) for (int i = 0; i < 2; ++i) if (hit[y][x][i].r < 0) hit[y][x][i].r = 0;
    }
    // The hit at a place between four paths, when they belong together; the nearest one otherwise.
    Hit between(float x, float y, int i) const {
        const int ix = int(x), iy = int(y), nx = int(x + 0.5f), ny = int(y + 0.5f);
        const Hit& a = hit[iy][ix][i], &b = hit[iy][ix + 1][i], &c = hit[iy + 1][ix][i], &d = hit[iy + 1][ix + 1][i];
        const float fx = x - ix, fy = y - iy;
        if (a.r > 0 && b.r > 0 && c.r > 0 && d.r > 0 && fabsf(a.r - d.r) < 2 && fabsf(b.r - c.r) < 2 && fabsf(a.a - d.a) < 1 && fabsf(b.a - c.a) < 1 && fabsf(a.a - b.a) < 1) {
            const Hit h = {lerp(lerp(a.r, b.r, fx), lerp(c.r, d.r, fx), fy), lerp(lerp(a.a, b.a, fx), lerp(c.a, d.a, fx), fy)};
            return h;
        }
        return hit[ny][nx][i];
    }
    static Color disc(float r, float a, float t) {
        const float edge = sat((r - 5.8f) * 1.3f) * sat((17.5f - r) / 7), w = 5.2f / (r * sqrtf(r));
        float n = 0;
        for (int i = 0; i < 2; ++i) {   // two copies half a period apart, so that the winding never grows too tight
            const float ph = fract(t * 0.16f + i * 0.5f), b = fract((a - w * (ph * 6.2f) * 1.6f) / Tau + i * 0.37f), k = 1 - fabsf(2 * ph - 1);
            n += k * around(b * Tau, 14, r * 1.9f + i * 50);
        }
        const float v = 1 / sqrtf(r), g = sqrtf(1 - 3 / r) / (1 + v * cosf(a) * 0.95f), g3 = g * g * g;
        const float hot = sat((12 - r) / 6.5f), k = edge * (0.22f + 1.5f * n * n) * g3 * (0.5f + 2.6f * hot);
        return mix(rgb(1.0f, 0.36f, 0.07f), rgb(1.0f, 0.80f, 0.50f), sat(hot * g)) * k;
    }
    // The disc's light at this moment, over distance and angle; every pixel then only looks it up.
    enum { Rings = 56, Around = 168 };
    uint16_t light[Rings + 1][Around + 1][3];
    static float ringRadius(int i) { return 5.6f + i * (12.5f / Rings); }
    void shine(float t, float k) {
        for (int i = 0; i <= Rings; ++i)
            for (int j = 0; j <= Around; ++j) {
                if (j == Around) { memcpy(light[i][j], light[i][0], sizeof(light[i][j])); continue; }
                const Color q = disc(ringRadius(i), j * Tau / Around, t) * (k * One);
                light[i][j][0] = uint16_t(clampf(q.r, 0, 30000));
                light[i][j][1] = uint16_t(clampf(q.g, 0, 30000));
                light[i][j][2] = uint16_t(clampf(q.b, 0, 30000));
            }
    }
    void draw(Light& l, float t, float zoom, float turn, float k) {
        shine(t, k);
        const float c = cosf(turn) * 1.5f / zoom, s = sinf(turn) * 1.5f / zoom;
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                const float dx = x + 0.5f - Cx, dy = y + 0.5f - Cy, u = dx * c + dy * s, v = TH * 0.44f - dx * s + dy * c;
                const bool left = u < 0;
                const float tx = clampf(TW - fabsf(u) - 0.5f, -1, TW - 1.01f), ty = v - 0.5f;
                if (tx < 0 || ty < 0 || ty >= TH - 1.01f) continue;
                const Hit h[2] = {between(tx, ty, 0), between(tx, ty, 1)};
                uint16_t* p = l.v + (y * W + x) * 3;
                for (int i = 0; i < 2 && h[i].r > 0; ++i) {
                    const float a = left ? h[i].a : Pi - h[i].a, at = (a < 0 ? a + Tau : a) * (Around / Tau), ring = clampf((h[i].r - 5.6f) * (Rings / 12.5f), 0, Rings - 0.01f);
                    const int ai = at >= Around ? 0 : int(at), ri = int(ring), fa = int((at - int(at)) * 32), fr = int((ring - ri) * 32);
                    const uint16_t *u0 = light[ri][ai], *u1 = light[ri + 1][ai];
                    for (int ch = 0; ch < 3; ++ch) {
                        const int v = (u0[ch] * (32 - fa) + u0[ch + 3] * fa) * (32 - fr) / 1024 + (u1[ch] * (32 - fa) + u1[ch + 3] * fa) * fr / 1024;
                        p[ch] = uint16_t(p[ch] + v > 65535 ? 65535 : p[ch] + v);
                    }
                }
            }
    }
};

inline void sceneHole(Light& l, float t, Hole& hole) {
    Pen pen(&l);
    while (!hole.ready()) hole.row();
    const float in = ramp(t, 0, 2.2f), near_ = smooth((t - 1) / 11), zoom = lerp(0.98f, 1.75f, near_) * (1 + 2.5f * inCubic((t - 12.2f) / 1.8f));
    for (int i = 0; i < 90; ++i) {   // stars, pushed away from the hole
        const float a = rnd(i + 300) * Tau + t * 0.012f, r = 20 + 150 * rnd(i + 600), r1 = r * zoom * 0.7f + 900 / (r + 6);
        pen.dot(Cx + r1 * cosf(a), Cy + r1 * sinf(a) * 0.8f, mix(White, Ice, rnd(i)), 0.7f * in * rnd(i + 9) * (0.7f + 0.3f * sinf(t * 3 + i)));
    }
    const float turn = lerp(-0.34f, 0.16f, smooth(t / 13));
    hole.draw(l, t, zoom, turn, 1.15f * in);
    const float ring = 33.6f * zoom;
    for (int i = 0; i < 64; ++i) {   // light caught in a circle, brighter where the disc comes towards us
        const float a0 = i * Tau / 64, a1 = (i + 1) * Tau / 64, k = in * (0.62f - 0.42f * cosf(a0 - turn));
        pen.line(Cx + ring * cosf(a0), Cy + ring * sinf(a0), Cx + ring * cosf(a1), Cy + ring * sinf(a1), Gold, k, k, 1.1f);
    }
}

// ---- 10. A swarm that remembers shapes ----
enum { SwarmSize = 2300 };
inline Vec swarmShape(int which, int i, float t, float* k) {
    const float f = (i + 0.5f) / SwarmSize, a = i * 2.399963f;
    *k = 1;
    if (which == 0) {   // a ball that speaks
        const float z = 1 - 2 * f, r = sqrtf(1 - z * z);
        const Vec n = vec(r * cosf(a), r * sinf(a), z);
        const float wave = 0.16f * sinf(n.x * 5 + t * 5) * sinf(n.z * 6 - t * 3.6f) + 0.09f * sinf(n.y * 11 + t * 8);
        *k = 0.7f + 5 * sat(wave);
        return n * (1.35f * (1 + wave));
    }
    if (which == 1) {   // the thread of life
        const int part = i % 10;
        const float h = (f - 0.5f) * 5.6f, w = h * 1.9f;
        if (part < 7) { const float s = part & 1 ? Pi : 0.0f; return vec(h, 0.95f * cosf(w + s), 0.95f * sinf(w + s)); }
        const float q = down(h * 3.2f) / 3.2f, m = rnd(i) * 2 - 1;
        *k = 0.6f;
        return vec(q, 0.95f * m * cosf(q * 1.9f), 0.95f * m * sinf(q * 1.9f));
    }
    if (which == 2) {   // a knot without an end
        const float s = f * Tau, q = 1.15f + 0.5f * cosf(3 * s), rr = 0.17f, b = a * 3;
        return vec(q * cosf(2 * s) * 1.15f + rr * cosf(b), q * sinf(2 * s) * 1.15f + rr * sinf(b), 0.75f * sinf(3 * s));
    }
    // a bird of fire
    const float flap = sinf(t * 4.2f);
    if (i % 100 < 74) {
        const float side = i & 1 ? 1.0f : -1.0f, u = sqrtf(rnd(i + 40)), v = rnd(i + 4000), chord = 1.2f * (1 - u * u * 0.9f);
        const float lift = flap * (0.35f * u + 0.95f * u * u) + 0.35f * sinf(t * 4.2f - 1.1f) * u * u * u, feather = u > 0.6f ? 0.16f * sinf(v * 26) * (u - 0.6f) * 2 : 0;
        *k = 0.45f + 1.3f * (v < 0.12f) + 0.5f * u;
        return vec(0.55f - v * chord - 0.75f * u * u + feather, side * 2.15f * u * (1 - 0.13f * fabsf(flap) * u), lift - 0.1f * flap);
    }
    if (i % 100 < 88) {
        const float u = rnd(i + 70), b = a, r = 0.22f * sinf(Pi * powf(u, 0.7f)) + 0.02f;
        *k = 1.2f;
        return vec(1.15f - 2.0f * u, r * cosf(b), r * sinf(b) - 0.1f * flap);
    }
    const float u = rnd(i + 170), sway = 0.18f * sinf(t * 3 - u * 3);
    *k = 1.1f * (1 - u) + 0.2f;
    return vec(-0.85f - 1.5f * u, (rnd(i + 270) - 0.5f) * (0.2f + 1.0f * u), sway * u - 0.1f * flap);
}

inline void sceneSwarm(Light& l, float t) {
    Pen pen(&l);
    static const Color colors[4] = {{0.25f, 0.75f, 1.0f}, {0.2f, 1.0f, 0.55f}, {0.75f, 0.35f, 1.0f}, {1.0f, 0.42f, 0.08f}};
    const float each = 3.5f, at = clampf(t / each, 0, 3.999f);
    const int which = int(at);
    const float u = (at - which) * each, turn = t * 0.75f;
    Camera cam;
    const float bird = ramp(t, 10.3f, 11.6f);
    cam.look(vec(0, -5.4f, lerp(1.0f + 0.9f * sinf(t * 0.5f), 2.5f, bird)), vec(0, 0, 0), 0.12f * sinf(t * 0.6f), lerp(200, 262, bird));
    const float burst = inCubic((t - 13.4f) / 1.2f);
    for (int i = 0; i < SwarmSize; ++i) {
        float k0, k1 = 0;
        const float late = 0.55f * rnd(i + 7), go = which ? smooth((u - late) / 0.9f) : 1;
        Vec p = swarmShape(which, i, t, &k1);
        const float yaw1 = which == 3 ? -Pi / 2 - 0.65f + 0.42f * (t - 10.5f) : which == 1 ? 0.35f * sinf(t) : turn;
        if (which == 1) { const float c = cosf(t * 1.5f), s = sinf(t * 1.5f); p = vec(p.x, p.y * c - p.z * s, p.y * s + p.z * c); }
        p = spin(p, yaw1);
        if (which && go < 1) {
            Vec q = swarmShape(which - 1, i, t, &k0);
            if (which - 1 == 1) { const float c = cosf(t * 1.5f), s = sinf(t * 1.5f); q = vec(q.x, q.y * c - q.z * s, q.y * s + q.z * c); }
            q = spin(q, which - 1 == 1 ? 0.35f * sinf(t) : turn);
            p = mix(q, p, go);
            const float swing = sinf(go * Pi) * 1.1f;
            p = p + vec((rnd(i) - 0.5f) * swing, (rnd(i + 11) - 0.5f) * swing, (rnd(i + 22) - 0.5f) * swing);
            p = spin(p, swing * 0.7f);
            k1 = lerp(k0, k1, go) + swing * 0.5f;
        }
        if (t < 1.4f) {   // it gathers from everywhere
            const float g = outCubic((t - 0.4f * rnd(i + 5)) / 1.0f);
            p = p + unit(vec(rnd(i + 1) - 0.5f, rnd(i + 2) - 0.5f, rnd(i + 3) - 0.5f)) * (7 * (1 - g));
        }
        if (burst > 0) p = p + unit(p + vec(rnd(i) - 0.5f, rnd(i + 1) - 0.5f, rnd(i + 2) - 0.5f)) * (burst * 5);
        float s[3];
        if (!cam.project(p, s)) continue;
        const Color c = which ? mix(colors[which - 1], colors[which], go) : colors[0];
        const float depth = sat(1.35f - (s[2] - 3.9f) * 0.32f);
        pen.dot(s[0], s[1], mix(c, White, 0.45f * depth * depth), 1.05f * k1 * depth * ramp(t, 0, 0.5f) * (1 - burst * 0.6f));
    }
}

// ---- Christmas Eve ----
inline void sceneChristmas(Light& l, float t) {
    Pen pen(&l);
    Camera cam;
    cam.look(vec(0, -7, 1.9f), vec(0, 0, 1.55f), 0, 205);
    cam.cx = 200; cam.cy = 70;
    const float grow = outCubic((t - 0.5f) / 3.2f);
    for (int s = 0; s < 3; ++s) {   // garlands wind up the tree
        const int n = 190;
        Vec last = vec(0, 0, 0);
        for (int i = 0; i <= n * grow; ++i) {
            const float h = float(i) / n, a = h * Tau * 5 + s * Tau / 3 + t * 0.8f, r = 1.12f * (1 - h) * (0.86f + 0.14f * fabsf(sinf(h * 17)));
            const Vec p = vec(r * cosf(a), r * sinf(a), h * 2.75f);
            if (i) { const float k = (p.y < 0 ? 0.85f : 0.2f) * (0.6f + 0.4f * sinf(i * 0.35f - t * 6)); cam.line(pen, last, p, s ? rgb(0.1f, 0.9f, 0.4f) : Gold, k, k, 1); }
            last = p;
        }
    }
    float g[3];
    for (int i = 0; i < 64; ++i) {   // lights
        const float h = 0.03f + 0.9f * i / 64, a = i * 2.4f + t * 0.8f, r = 1.14f * (1 - h);
        if (h > grow || !cam.project(vec(r * cosf(a), r * sinf(a), h * 2.75f), g)) continue;
        const Color c = i % 4 == 0 ? Red : i % 4 == 1 ? Gold : i % 4 == 2 ? Ice : Pink;
        pen.glow(g[0], g[1], 3.2f, c, (sinf(a) < 0 ? 1.6f : 0.5f) * (0.45f + 0.55f * sinf(t * 3 + i * 1.7f)));
    }
    const float star = ramp(t, 3.4f, 4.0f);
    if (star > 0 && cam.project(vec(0, 0, 2.9f), g)) {
        const float r = 9 * outBack((t - 3.4f) / 0.6f), flare = 1 + 0.25f * sinf(t * 4);
        for (int i = 0; i < 5; ++i)
            for (int e = -1; e <= 1; e += 2) {
                const float a = -Pi / 2 + i * Tau / 5 + 0.2f * sinf(t), b = a + e * Pi / 5;
                pen.line(g[0] + r * cosf(a), g[1] + r * sinf(a), g[0] + r * 0.42f * cosf(b), g[1] + r * 0.42f * sinf(b), Gold, 1.6f, 1.6f, 1.2f);
            }
        pen.glow(g[0], g[1], 15 * flare, Gold, 1.0f * star);
        for (int i = 0; i < 4; ++i) pen.line(g[0], g[1], g[0] + (i & 1 ? 0 : 1) * (i & 2 ? -26 : 26) * flare, g[1] + (i & 1) * (i & 2 ? -20 : 20) * flare, White, 0.9f * star, 0, 1);
    }
    for (int i = 0; i < 230; ++i) {   // snow
        const float deep = rnd(i), v = 9 + 25 * deep, y = fract(rnd(i + 400) + t * v / 170) * 170 - 5;
        const float x = fract(rnd(i + 800) + (t * 3 * deep + 5 * sinf(t * 0.8f + i)) / 300) * 300 - 10;
        const float snow = 124 + 5 * sinf(x * 0.021f + 1);
        if (y > snow) continue;
        if (deep > 0.85f) pen.glow(x, y, 2.4f, White, 1.0f); else pen.dot(x, y, mix(Ice, White, deep), 0.25f + 0.9f * deep);
    }
    for (int x = 0; x < W; ++x) {
        const float y = 124 + 5 * sinf(x * 0.021f + 1);
        pen.dot(x + 0.5f, y, White, 0.9f * ramp(t, 0, 1));
        for (int d = 1; d < 14; ++d) pen.add(x, int(y) + d, Ice, 0.2f * (1 - d / 14.0f) * ramp(t, 0, 1));
    }
    text(pen, "WESOŁYCH", 14, 46, 17, White, 1.25f, ramp(t, 2.6f, 5.2f), 1.8f);
    text(pen, "ŚWIĄT", 14, 82, 17, Gold, 1.35f, ramp(t, 4.6f, 6.4f), 1.8f);
}

}  // namespace demo
}  // namespace aa_cluster
