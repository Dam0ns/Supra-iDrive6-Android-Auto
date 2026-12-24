// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// The HUD demo as one show: which scenes play, how one becomes the next, and the picture of any moment. The caller gives the
// time, so a slow car skips pictures and never slows the show down.
#pragma once
#include "scenes.hpp"

namespace aa_cluster {
namespace demo {

enum Scene { Spark, Car, Engine, Dash, Grid, Flight, Lidar, Jump, HoleScene, Swarm, Finale, Christmas, SceneCount };
enum Cut { CutWarp, CutWipe, CutTiles, CutIris, CutGlitch, CutFlash, CutLine };

inline float sceneSeconds(int s) {
    static const float d[SceneCount] = {10, 12, 11, 15, 12, 13, 12, 8, 14, 14.5f, 14, 13};
    return d[s];
}
// How a scene begins.
inline Cut sceneCut(int s) {
    static const Cut c[SceneCount] = {CutFlash, CutWarp, CutWarp, CutGlitch, CutLine, CutIris, CutWipe, CutTiles, CutFlash, CutIris, CutGlitch, CutLine};
    return c[s];
}

class Show {
public:
    enum { CutMs = 900 };
    Show() : last_(-1), last_mask_(0) { trail_.clear(); }

    static unsigned length(unsigned mask) {
        unsigned ms = 0;
        for (int i = 0; i < SceneCount; ++i) if (mask >> i & 1) ms += unsigned(sceneSeconds(i) * 1000);
        return ms;
    }
    // The scene at that moment, and when it began.
    static int at(unsigned mask, unsigned ms, unsigned* began) {
        unsigned from = 0;
        for (int i = 0; i < SceneCount; ++i) {
            if (!(mask >> i & 1)) continue;
            const unsigned d = unsigned(sceneSeconds(i) * 1000);
            if (ms < from + d) { *began = from; return i; }
            from += d;
        }
        *began = from;
        return -1;
    }

    // The picture at ms from the start, scenes chosen by mask (bit = Scene). False (and black) once the show is over.
    bool frame(unsigned mask, unsigned ms, uint8_t* bgra, unsigned stride) {
        unsigned began = 0;
        const int now = at(mask, ms, &began);
        a_.clear();
        if (now >= 0) {
            const float t = (ms - began) / 1000.0f;
            int before = now - 1;
            while (before >= 0 && !(mask >> before & 1)) --before;
            const float cut = (ms - began) / float(CutMs);
            draw(now, t, a_);
            if (cut < 1 && before >= 0) {
                b_.clear();
                draw(before, sceneSeconds(before) + t * 0.35f, b_);
                c_.clear();
                blend(sceneCut(now), cut, t);
                memcpy(a_.v, c_.v, sizeof(a_.v));
            }
        }
        // light that lingers, the same at any frame rate
        const int gap = last_ < 0 ? -1 : int(ms) - last_;
        if (gap > 0 && gap < 250 && mask == last_mask_ && now >= 0) {
            const float tau = lingers(now);
            const int keep = int(256 * expf(-gap / tau));
            for (int i = 0; i < W * H * 3; ++i) {
                const uint16_t old = uint16_t((trail_.v[i] * keep) >> 8);
                if (old > a_.v[i]) a_.v[i] = old;
            }
        }
        memcpy(trail_.v, a_.v, sizeof(trail_.v));
        soften(a_);
        last_ = int(ms);
        last_mask_ = mask;
        finish_.run(a_, now == Lidar ? 0.045f : 0.085f, bgra, stride);
        return now >= 0;
    }

private:
    // How long light stays, in ms. Short where digits run.
    static float lingers(int s) {
        switch (s) {
            case Swarm: return 45;
            case Jump: return 80;
            case Christmas: return 60;
            case Spark: return 32;
            default: return 12;
        }
    }

    // The picture's edges fade out: on the windscreen nobody should see a rectangle.
    static void soften(Light& l) {
        enum { Edge = 8 };
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                const int dx = x < W - 1 - x ? x : W - 1 - x, dy = y < H - 1 - y ? y : H - 1 - y;
                if (dx >= Edge && dy >= Edge) { x = W - 1 - Edge; continue; }
                const unsigned k = unsigned(dx < Edge ? dx + 1 : Edge) * unsigned(dy < Edge ? dy + 1 : Edge);
                uint16_t* p = l.v + (y * W + x) * 3;
                for (int ch = 0; ch < 3; ++ch) p[ch] = uint16_t(p[ch] * k / (Edge * Edge));
            }
    }

    void draw(int s, float t, Light& l) {
        switch (s) {
            case Spark: sceneSpark(l, t); break;
            case Car: sceneCar(l, t); break;
            case Engine: sceneEngine(l, t); break;
            case Dash: sceneDash(l, t); break;
            case Grid: sceneGrid(l, t); break;
            case Flight: sceneFlight(l, t); break;
            case Lidar: sceneLidar(l, t); break;
            case Jump: sceneJump(l, t); break;
            case HoleScene: sceneHole(l, t, hole_); break;
            case Swarm: sceneSwarm(l, t); break;
            case Finale: finale(l, t); break;
            case Christmas: sceneChristmas(l, t); break;
        }
    }

    // Everything once more, faster and faster, down to a point; then a wish.
    void finale(Light& l, float t) {
        static const int order[] = {Spark, Car, Grid, Engine, Flight, Lidar, Dash, Swarm, HoleScene, Grid, Car, Flight, Jump, Engine, Swarm, HoleScene, Jump};
        static const float when[] = {5.5f, 6.2f, 6, 6, 6.2f, 5, 5, 12.4f, 8, 9, 5.6f, 9.4f, 5, 7, 1.0f, 11, 6.4f};
        const int n = int(sizeof(order) / sizeof(order[0]));
        float from = 0;
        Pen pen(&l);
        for (int i = 0; i < n; ++i) {
            const float d = i == n - 1 ? 0.7f : 0.62f * powf(0.89f, float(i));
            if (t < from + d) {
                draw(order[i], when[i] + (t - from) * 1.6f, l);
                const float flash = 1 - sat((t - from) / 0.09f);
                if (flash > 0) {
                    for (int k = 0; k < W * H * 3; ++k) { const int v = l.v[k] + int(l.v[k] * flash * 1.5f); l.v[k] = uint16_t(v > 65535 ? 65535 : v); }
                    pen.glow(Cx, Cy, 130, Ice, 0.5f * flash);
                }
                return;
            }
            from += d;
        }
        const float u = t - from;
        // the burst
        if (u < 3.2f) {
            const float k = expf(-u * 1.7f);
            pen.glow(Cx, Cy, 26 + 110 * outCubic(u * 1.5f), White, 5 * expf(-u * 6));
            for (int i = 0; i < 3; ++i) { const float r = (40 + 34 * i) * u * 1.5f; pen.ellipse(Cx, Cy, r * 1.5f, r * 0.62f, 0, Tau, i ? Cyan : Gold, 1.2f * k); }
            for (int i = 0; i < 420; ++i) {
                const float a = rnd(i) * Tau, v = 20 + 210 * rnd(i + 500) * rnd(i + 900), r = v * (1 - expf(-u * 1.5f)), r0 = r - v * 0.07f * k;
                const Color c = i % 5 == 0 ? White : i % 5 == 1 ? Pink : i % 5 == 2 ? Gold : i % 5 == 3 ? Cyan : Violet;
                pen.line(Cx + r0 * cosf(a), Cy + r0 * sinf(a) * 0.8f + 9 * u * u, Cx + r * cosf(a), Cy + r * sinf(a) * 0.8f + 9 * u * u, c, 0, 2.0f * k * (0.6f + 0.4f * sinf(u * 30 + i)), 1.2f);
            }
        }
        const float leave = sceneSeconds(Finale) - t, k = ramp(leave, 0.9f, 1.6f);
        if (u > 1.0f) {
            centered(pen, "DOBREJ", Cx, 40, 24, White, 1.3f * k, ramp(u, 1.0f, 2.8f), 2.4f);
            centered(pen, "DROGI", Cx, 78, 24, Ice, 1.4f * k, ramp(u, 1.9f, 3.6f), 2.4f);
            const float run = ramp(u, 2.6f, 4.2f) * 74 * k;
            pen.line(Cx, 113, Cx - run, 113, Amber, 1.8f, 0, 1.4f); pen.line(Cx, 113, Cx + run, 113, Amber, 1.8f, 0, 1.4f);
        }
        if (leave < 0.9f) {   // like an old screen switched off
            const float x = 120 * ramp(leave, 0.35f, 0.9f);
            pen.line(Cx - x, Cy, Cx + x, Cy, White, 3 * sat(leave * 4), 3 * sat(leave * 4), 1.4f);
            pen.glow(Cx, Cy, 9, White, 3 * sat(leave * 3));
        }
    }

    void row(const Light& from, int y, int shift_r, int shift_b, float k) {
        const int s[3] = {shift_r, (shift_r + shift_b) / 2, shift_b};
        for (int ch = 0; ch < 3; ++ch)
            for (int x = 0; x < W; ++x) {
                const int q = x - s[ch];
                if (q >= 0 && q < W) c_.v[(y * W + x) * 3 + ch] = uint16_t(clampf(from.v[(y * W + q) * 3 + ch] * k, 0, 65535));
            }
    }

    // b_ (the old scene) becomes a_ (the new one) in c_; u 0..1.
    void blend(Cut cut, float u, float t) {
        Pen pen(&c_);
        const float s = smooth(u);
        switch (cut) {
            case CutWarp:   // through the old picture into the new one
                for (int i = 0; i < 3; ++i) if (u < 0.75f) stamp(c_, b_, 1 + inCubic(u * 1.3f) * (3.2f + i * 0.9f), 0.12f * u, Cx, Cy, (1 - ramp(u, 0.2f, 0.75f)) * 0.45f);
                stamp(c_, a_, lerp(0.45f, 1, outCubic(u)), 0.25f * (1 - outCubic(u)), Cx, Cy, ramp(u, 0.15f, 0.8f));
                break;
            case CutWipe: {   // a bright line re-scans the world
                const float x = s * (W + 30) - 15;
                for (int y = 0; y < H; ++y)
                    for (int i = 0; i < W; ++i) memcpy(c_.v + (y * W + i) * 3, (i < x ? a_ : b_).v + (y * W + i) * 3, 6);
                pen.line(x, 0, x, H, White, 3, 3, 2);
                for (int i = 0; i < 90; ++i) { const float q = rnd(i + int(t * 30) * 91); pen.dot(x - 30 * q * q, rnd(i * 3 + int(t * 30)) * H, Cyan, 2 * (1 - q)); }
                break;
            }
            case CutTiles:   // it falls apart into squares
                for (int ty = 0; ty < H; ty += 16)
                    for (int tx = 0; tx < W; tx += 16) {
                        const float dx = tx + 8 - Cx, dy = ty + 8 - Cy, w = sat(u * 2.2f - sqrtf(dx * dx + dy * dy) / 170 - 0.35f * rnd2(tx, ty));
                        const Light& from = w < 0.5f ? b_ : a_;
                        const float half = 8 * fabsf(cosf(w * Pi));
                        for (int y = ty; y < ty + 16 && y < H; ++y)
                            for (int x = tx; x < tx + 16 && x < W; ++x) {
                                const float off = x + 0.5f - tx - 8;
                                if (fabsf(off) > half) continue;
                                const int q = int(tx + 8 + off * 8 / (half + 0.01f));
                                if (q >= 0 && q < W) memcpy(c_.v + (y * W + x) * 3, from.v + (y * W + q) * 3, 6);
                            }
                        if (w > 0.02f && w < 0.98f) { const float k = 0.35f * sinf(w * Pi); pen.line(tx + 8 - half, float(ty), tx + 8 - half, ty + 16.0f, Ice, k); pen.line(tx + 8 + half, float(ty), tx + 8 + half, ty + 16.0f, Ice, k); }
                    }
                break;
            case CutIris: {   // a shock wave
                const float r = 175 * s;
                for (int y = 0; y < H; ++y)
                    for (int x = 0; x < W; ++x) {
                        const float dx = x + 0.5f - Cx, dy = y + 0.5f - Cy, d = sqrtf(dx * dx + dy * dy), w = d - r;
                        const Light& from = w < 0 ? a_ : b_;
                        const float bend = fabsf(w) < 18 ? (1 - fabsf(w) / 18) * 9 / (d + 1) : 0;
                        const int sx = int(x - dx * bend), sy = int(y - dy * bend);
                        if (sx >= 0 && sy >= 0 && sx < W && sy < H) memcpy(c_.v + (y * W + x) * 3, from.v + (sy * W + sx) * 3, 6);
                    }
                pen.ring(Cx, Cy, r, 2.5f, White, 2.4f * (1 - u));
                break;
            }
            case CutGlitch: {   // the signal breaks
                const int tick = int(t * 24);
                const float mess = sinf(u * Pi);
                for (int y = 0; y < H; ++y) {
                    const int band = y / (4 + int(hash(tick) % 9));
                    const float q = rnd2(band, tick);
                    const int shift = q < mess * 0.7f ? int((rnd2(band, tick + 50) - 0.5f) * 90 * mess) : 0, split = int(6 * mess);
                    row(rnd2(band, tick + 9) < s ? a_ : b_, y, shift - split, shift + split, 1 + mess * (q < 0.1f ? 1.5f : 0));
                }
                break;
            }
            case CutFlash: {
                const float k = 1 - ramp(u, 0, 0.12f);
                for (int i = 0; i < W * H * 3; ++i) c_.v[i] = uint16_t(clampf(b_.v[i] * k + a_.v[i] * (1 - k), 0, 65535));
                pen.glow(Cx, Cy, 150, Ice, 1.1f * expf(-u * 6));
                pen.glow(Cx, Cy, 70, White, 3.0f * expf(-u * 9));
                break;
            }
            default: {   // folds into a line and opens again
                const bool closing = u < 0.45f;
                const float h = closing ? 1 - inCubic(u / 0.45f) : outCubic((u - 0.45f) / 0.55f);
                const Light& from = closing ? b_ : a_;
                for (int y = 0; y < H; ++y) {
                    const float q = Cy + (y + 0.5f - Cy) / (h + 0.004f);
                    if (q >= 0 && q < H) row(from, y, 0, 0, 1 + 1.2f * (1 - h));
                    if (q >= 0 && q < H) { const int sy = int(q); for (int x = 0; x < W * 3; ++x) c_.v[y * W * 3 + x] = uint16_t(clampf(from.v[sy * W * 3 + x] * (1 + 1.2f * (1 - h)), 0, 65535)); }
                }
                const float k = 3.5f * (1 - h), w = 138 * (closing ? 1 : 1 - 0.0f);
                pen.line(Cx - w, Cy, Cx + w, Cy, White, k, k, 1.8f);
            }
        }
    }

    Light a_, b_, c_, trail_;
    Finish finish_;
    Hole hole_;
    int last_;
    unsigned last_mask_;
};

}  // namespace demo
}  // namespace aa_cluster
