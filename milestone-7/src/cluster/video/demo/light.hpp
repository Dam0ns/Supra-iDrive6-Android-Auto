// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// The HUD demo's drawing: light added on black, at the HUD's own 277 x 160. Black is transparent on the windscreen, so
// everything is a glow that adds up (16 bits per channel, 4096 = full brightness), and becomes BGRA once at the end.
// No allocation and no library beyond libm; builds with the head unit's GCC 4.4 (no lambdas, no range-for).
// The scenes are in scenes.hpp, their order and the transitions in show.hpp.
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>

namespace aa_cluster {
namespace demo {

enum { W = 277, H = 160, One = 4096, GlowW = W / 4 + 2, GlowH = H / 4 + 2 };
static const float Pi = 3.14159265f, Tau = 6.28318531f;
// The middle of what the driver sees: the car covers the bottom of the picture.
static const float Cx = 138.5f, Cy = 68.0f;

struct Color { float r, g, b; };
inline Color rgb(float r, float g, float b) { Color c = {r, g, b}; return c; }
inline Color mix(Color a, Color b, float t) { return rgb(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t); }
inline Color operator*(Color a, float k) { return rgb(a.r * k, a.g * k, a.b * k); }

inline float lerp(float a, float b, float t) { return a + (b - a) * t; }
// floorf and ceilf are library calls on both compilers, and these run for every pixel.
inline float down(float v) { const int i = int(v); return float(i - (v < float(i))); }
inline float roundUp(float v) { const int i = int(v); return float(i + (v > float(i))); }
inline float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
inline float sat(float v) { return clampf(v, 0, 1); }
inline float smooth(float t) { t = sat(t); return t * t * (3 - 2 * t); }
// 0 before a, 1 after b, smooth between.
inline float ramp(float t, float a, float b) { return smooth((t - a) / (b - a)); }
inline float outCubic(float t) { t = 1 - sat(t); return 1 - t * t * t; }
inline float inCubic(float t) { t = sat(t); return t * t * t; }
inline float outBack(float t) { t = sat(t) - 1; return 1 + 2.4f * t * t * t + 1.4f * t * t; }
inline float fract(float v) { return v - down(v); }
inline float wrapPi(float a) { return a - Tau * down((a + Pi) / Tau); }

inline uint32_t hash(uint32_t n) { n = (n ^ 61) ^ (n >> 16); n *= 9; n ^= n >> 4; n *= 0x27d4eb2d; return n ^ (n >> 15); }
inline float rnd(int n) { return float(hash(uint32_t(n)) & 0xffffff) / 16777216.0f; }
inline float rnd2(int x, int y) { return rnd(x * 7919 + y * 104729 + 17); }
inline float noise(float x, float y) {
    const int ix = int(down(x)), iy = int(down(y));
    const float fx = smooth(x - ix), fy = smooth(y - iy);
    return lerp(lerp(rnd2(ix, iy), rnd2(ix + 1, iy), fx), lerp(rnd2(ix, iy + 1), rnd2(ix + 1, iy + 1), fx), fy);
}

struct Light {
    uint16_t v[W * H * 3];
    void clear() { memset(v, 0, sizeof(v)); }
};

// Draws into one Light.
struct Pen {
    Light* to;
    explicit Pen(Light* l) : to(l) {}

    void add(int x, int y, Color c, float k) {
        if (x < 0 || y < 0 || x >= W || y >= H || k <= 0) return;
        uint16_t* p = to->v + (y * W + x) * 3;
        const float s = k * One;
        const int r = p[0] + int(c.r * s), g = p[1] + int(c.g * s), b = p[2] + int(c.b * s);
        p[0] = uint16_t(r > 65535 ? 65535 : r);
        p[1] = uint16_t(g > 65535 ? 65535 : g);
        p[2] = uint16_t(b > 65535 ? 65535 : b);
    }
    // A point that moves smoothly between pixels.
    void dot(float x, float y, Color c, float k) {
        if (!(x > -2 && y > -2 && x < W + 1 && y < H + 1)) return;
        x -= 0.5f; y -= 0.5f;
        const int ix = int(down(x)), iy = int(down(y));
        const float fx = x - ix, fy = y - iy;
        add(ix, iy, c, k * (1 - fx) * (1 - fy));
        add(ix + 1, iy, c, k * fx * (1 - fy));
        add(ix, iy + 1, c, k * (1 - fx) * fy);
        add(ix + 1, iy + 1, c, k * fx * fy);
    }
    // An anti-aliased line, w pixels wide, brightness from k0 to k1. Steps along the longer axis and owns the pixels
    // of half-open ends, so the joints of a polyline are not added twice.
    void line(float x0, float y0, float x1, float y1, Color c, float k0, float k1, float w) {
        if (!clip(x0, y0, x1, y1, k0, k1)) return;
        const bool steep = fabsf(y1 - y0) > fabsf(x1 - x0);
        if (steep) { swap(x0, y0); swap(x1, y1); }
        if (x0 > x1) { swap(x0, x1); swap(y0, y1); swap(k0, k1); }
        const float dx = x1 - x0;
        if (dx < 0.001f) return;
        const float slope = (y1 - y0) / dx, dk = (k1 - k0) / dx;
        const float half = 0.5f * w * sqrtf(1 + slope * slope);
        const int a = int(roundUp(x0 - 0.5f)), b = int(roundUp(x1 - 0.5f));
        if (a >= b) {   // shorter than a pixel
            const float k = 0.5f * (k0 + k1) * dx * w;
            if (steep) dot(0.5f * (y0 + y1), 0.5f * (x0 + x1), c, k); else dot(0.5f * (x0 + x1), 0.5f * (y0 + y1), c, k);
            return;
        }
        for (int i = a; i < b; ++i) {
            const float at = i + 0.5f - x0, y = y0 + slope * at, k = k0 + dk * at, lo = y - half, hi = y + half;
            for (int j = int(down(lo)); j < hi; ++j) {
                const float cover = (hi < j + 1 ? hi : j + 1) - (lo > j ? lo : j);
                if (steep) add(j, i, c, k * cover); else add(i, j, c, k * cover);
            }
        }
    }
    void line(float x0, float y0, float x1, float y1, Color c, float k) { line(x0, y0, x1, y1, c, k, k, 1.0f); }
    void box(float x0, float y0, float x1, float y1, Color c, float k) {
        line(x0, y0, x1, y0, c, k); line(x1, y0, x1, y1, c, k); line(x1, y1, x0, y1, c, k); line(x0, y1, x0, y0, c, k);
    }
    // Four corners of a box, len long.
    void corners(float x0, float y0, float x1, float y1, float len, Color c, float k, float w) {
        for (int i = 0; i < 4; ++i) {
            const float x = i & 1 ? x1 : x0, y = i & 2 ? y1 : y0, sx = i & 1 ? -len : len, sy = i & 2 ? -len : len;
            line(x, y, x + sx, y, c, k, k, w);
            line(x, y, x, y + sy, c, k, k, w);
        }
    }
    void fillRect(float x0, float y0, float x1, float y1, Color c, float k) {
        for (int y = int(down(y0)); y < y1; ++y) {
            if (y < 0 || y >= H) continue;
            const float cy = (y1 < y + 1 ? y1 : y + 1) - (y0 > y ? y0 : y);
            for (int x = int(down(x0)); x < x1; ++x) add(x, y, c, k * cy * ((x1 < x + 1 ? x1 : x + 1) - (x0 > x ? x0 : x)));
        }
    }
    // A soft round light.
    void glow(float cx, float cy, float r, Color c, float k) {
        const int x0 = int(clampf(down(cx - r), 0, W)), x1 = int(clampf(roundUp(cx + r), 0, W));
        const int y0 = int(clampf(down(cy - r), 0, H)), y1 = int(clampf(roundUp(cy + r), 0, H));
        const float inv = 1 / (r * r);
        for (int y = y0; y < y1; ++y)
            for (int x = x0; x < x1; ++x) {
                const float dx = x + 0.5f - cx, dy = y + 0.5f - cy, q = 1 - (dx * dx + dy * dy) * inv;
                if (q > 0) add(x, y, c, k * q * q * q);
            }
    }
    // An arc of radius r, w wide, clockwise from a0 to a1 (radians, 0 = right, may be any size).
    void arc(float cx, float cy, float r, float w, float a0, float a1, Color c, float k) {
        if (r <= 0.3f || a1 <= a0) return;
        const bool full = a1 - a0 >= Tau - 0.001f;
        const float mid = 0.5f * (a0 + a1), span = 0.5f * (a1 - a0), ro = r + 0.5f * w + 0.5f, ri = r - 0.5f * w - 0.5f;
        const int y0 = int(clampf(down(cy - ro), 0, H)), y1 = int(clampf(roundUp(cy + ro), 0, H));
        for (int y = y0; y < y1; ++y) {
            const float dy = y + 0.5f - cy, o2 = ro * ro - dy * dy;
            if (o2 <= 0) continue;
            const float xo = sqrtf(o2), i2 = ri > 0 ? ri * ri - dy * dy : -1, xi = i2 > 0 ? sqrtf(i2) : 0;
            for (int side = 0; side < 2; ++side) {
                float from = side ? cx + xi : cx - xo, to_ = side ? cx + xo : cx - xi;
                int xa = int(clampf(down(from), 0, W)), xb = int(clampf(roundUp(to_), 0, W));
                if (side) { if (xa + 0.5f < cx) xa = int(clampf(roundUp(cx - 0.5f), 0, W)); }
                else if (xb - 0.5f >= cx) xb = int(clampf(roundUp(cx - 0.5f), 0, W));
                for (int x = xa; x < xb; ++x) {
                    const float dx = x + 0.5f - cx, d = sqrtf(dx * dx + dy * dy);
                    float cover = sat(0.5f * w + 0.5f - fabsf(d - r));
                    if (cover <= 0) continue;
                    if (!full) cover *= sat((span - fabsf(wrapPi(atan2f(dy, dx) - mid))) * r + 0.5f);
                    add(x, y, c, k * cover);
                }
            }
        }
    }
    void ring(float cx, float cy, float r, float w, Color c, float k) { arc(cx, cy, r, w, 0, Tau, c, k); }
    void ellipse(float cx, float cy, float rx, float ry, float a0, float a1, Color c, float k) {
        const int n = 8 + int((a1 - a0) * (rx > ry ? rx : ry) / 5);
        float px = cx + rx * cosf(a0), py = cy + ry * sinf(a0);
        for (int i = 1; i <= n; ++i) {
            const float a = a0 + (a1 - a0) * i / n, x = cx + rx * cosf(a), y = cy + ry * sinf(a);
            line(px, py, x, y, c, k);
            px = x; py = y;
        }
    }
    // Multiplies what is behind a triangle by keep / 256 (0 hides it) and adds light. No anti-aliasing: its edges get lines.
    void tri(const float* a, const float* b, const float* c, int keep, Color tint, float k) {
        if (a[1] > b[1]) { const float* t = a; a = b; b = t; }
        if (b[1] > c[1]) { const float* t = b; b = c; c = t; }
        if (a[1] > b[1]) { const float* t = a; a = b; b = t; }
        const int y0 = int(clampf(roundUp(a[1] - 0.5f), 0, H)), y1 = int(clampf(roundUp(c[1] - 0.5f), 0, H));
        const int lr = int(tint.r * k * One), lg = int(tint.g * k * One), lb = int(tint.b * k * One);
        for (int y = y0; y < y1; ++y) {
            const float yy = y + 0.5f;
            float l = a[0] + (c[0] - a[0]) * (yy - a[1]) / (c[1] - a[1]);
            float r = yy < b[1] ? a[0] + (b[0] - a[0]) * (yy - a[1]) / (b[1] - a[1])
                                : b[0] + (c[0] - b[0]) * (yy - b[1]) / (c[1] - b[1] > 1e-6f ? c[1] - b[1] : 1e-6f);
            if (l > r) swap(l, r);
            const int x0 = int(clampf(roundUp(l - 0.5f), 0, W)), x1 = int(clampf(roundUp(r - 0.5f), 0, W));
            uint16_t* p = to->v + (y * W + x0) * 3;
            for (int x = x0; x < x1; ++x, p += 3) {
                p[0] = uint16_t(((p[0] * keep) >> 8) + lr);
                p[1] = uint16_t(((p[1] * keep) >> 8) + lg);
                p[2] = uint16_t(((p[2] * keep) >> 8) + lb);
            }
        }
    }
    void quad(const float* a, const float* b, const float* c, const float* d, int keep, Color tint, float k) {
        tri(a, b, c, keep, tint, k);
        tri(a, c, d, keep, tint, k);
    }

private:
    static void swap(float& a, float& b) { const float t = a; a = b; b = t; }
    static bool side(float p, float q, float& t0, float& t1) {
        if (p == 0) return q >= 0;
        const float r = q / p;
        if (p < 0) { if (r > t1) return false; if (r > t0) t0 = r; }
        else { if (r < t0) return false; if (r < t1) t1 = r; }
        return true;
    }
    static bool clip(float& x0, float& y0, float& x1, float& y1, float& k0, float& k1) {
        const float dx = x1 - x0, dy = y1 - y0;
        float t0 = 0, t1 = 1;
        if (!(dx == dx && dy == dy)) return false;
        if (!side(-dx, x0 + 3, t0, t1) || !side(dx, W + 3 - x0, t0, t1) || !side(-dy, y0 + 3, t0, t1) || !side(dy, H + 3 - y0, t0, t1))
            return false;
        const float dk = k1 - k0;
        x1 = x0 + t1 * dx; y1 = y0 + t1 * dy; k1 = k0 + t1 * dk;
        x0 += t0 * dx; y0 += t0 * dy; k0 += t0 * dk;
        return true;
    }
};

// Letters drawn with strokes, so they can write themselves. Points are pairs of digits on a 4 x 6 grid; a space lifts the pen.
inline const char* strokes(unsigned c) {
    static const char* const letters[26] = {
        "0602204246 0444", "00063645443303 3342413000", "4130100105163645", "00062644422000", "40000646 0333", "400006 0333",
        "413010010516364543 4323", "0006 4046 0343", "2026", "4045361605", "0006 400346", "000646", "0600234046", "06004640",
        "103041453616050110", "06003041423303", "103041453616050110 2446", "06003041423303 2346", "41301001021333444536" "1605",
        "0040 2026", "000516364540", "002640", "0016233640", "0046 4006", "002340 2326", "00400646"};
    static const char* const digits[10] = {"103041453616050110", "112026", "0110304142" "0646", "004023334445361605", "36300444",
        "400003334445361605", "30100105163645443303", "004016", "130201103041423313040516364544" "33", "43130201103041453616"};
    if (c >= 'A' && c <= 'Z') return letters[c - 'A'];
    if (c >= '0' && c <= '9') return digits[c - '0'];
    switch (c) {
        case '-': return "0343";
        case '+': return "0343 2125";
        case '/': return "4006";
        case ':': return "2222 2525";
        case '.': case ',': return "2626";
        case '%': return "4006 0101 4545";
        default: return "";
    }
}

inline unsigned nextChar(const char*& s) {
    unsigned c = uint8_t(*s++);
    if (c < 0x80) return c;
    if (*s) c = ((c & 31) << 6) | (uint8_t(*s++) & 63);
    return c;
}

// What a Polish capital is made of: its base letter and its mark (1 acute, 2 dot, 3 ogonek, 4 stroke).
inline unsigned baseLetter(unsigned c, int& mark) {
    mark = 0;
    switch (c) {
        case 0x104: mark = 3; return 'A';
        case 0x106: mark = 1; return 'C';
        case 0x118: mark = 3; return 'E';
        case 0x141: mark = 4; return 'L';
        case 0x143: mark = 1; return 'N';
        case 0xD3: mark = 1; return 'O';
        case 0x15A: mark = 1; return 'S';
        case 0x179: mark = 1; return 'Z';
        case 0x17B: mark = 2; return 'Z';
        default: return c;
    }
}

inline float advance(unsigned c) { return c == 'I' || c == '1' || c == ':' || c == '.' || c == ',' ? 4.0f : 6.0f; }

inline float textWidth(const char* s, float size) {
    float w = 0;
    while (*s) { int m; w += advance(baseLetter(nextChar(s), m)); }
    return (w - 2) * size / 6;
}

// Text of capital height `size` with its top left at x, y. shown 0..1 writes it letter by letter. Capitals only.
inline float text(Pen& pen, const char* s, float x, float y, float size, Color c, float k, float shown, float w) {
    const float u = size / 6;
    int count = 0, at = 0;
    for (const char* q = s; *q; ++count) nextChar(q);
    while (*s) {
        int mark;
        const unsigned ch = baseLetter(nextChar(s), mark);
        const float part = sat(shown * (count + 2) - at) , left = advance(ch) < 5 ? -u : 0;
        ++at;
        if (part > 0) {
            const char* g = strokes(ch);
            int total = 0;
            for (const char* q = g; q[0] && q[1]; q += *q == ' ' ? 1 : 2) if (*q != ' ') ++total;
            float px = 0, py = 0, budget = part * total;
            bool down = false;
            const float bright = k * (1 + 1.5f * (part < 1));
            for (const char* q = g; q[0] && budget > 0;) {
                if (*q == ' ') { down = false; ++q; continue; }
                const float nx = x + left + (q[0] - '0') * u, ny = y + (q[1] - '0') * u;
                if (down) {
                    if (nx == px && ny == py) pen.fillRect(px - 0.7f, py - 0.7f, px + 0.7f, py + 0.7f, c, bright);
                    else pen.line(px, py, lerp(px, nx, sat(budget)), lerp(py, ny, sat(budget)), c, bright, bright, w);
                }
                px = nx; py = ny; down = true;
                budget -= 1;
                q += 2;
            }
            if (part >= 1 && mark) {
                if (mark == 1) pen.line(x + 1.8f * u, y - 0.9f * u, x + 3.0f * u, y - 2.1f * u, c, k, k, w);
                if (mark == 2) pen.dot(x + 2 * u, y - 1.4f * u, c, k * 1.6f);
                if (mark == 3) { pen.line(x + 4 * u, y + 6 * u, x + 3.4f * u, y + 7.2f * u, c, k); pen.line(x + 3.4f * u, y + 7.2f * u, x + 4.4f * u, y + 7.7f * u, c, k); }
                if (mark == 4) pen.line(x - 0.9f * u, y + 3.9f * u, x + 1.8f * u, y + 2.2f * u, c, k, k, w);
            }
        }
        x += advance(ch) * u;
    }
    return x;
}
inline void centered(Pen& pen, const char* s, float x, float y, float size, Color c, float k, float shown, float w) {
    text(pen, s, x - textWidth(s, size) / 2, y, size, c, k, shown, w);
}

// digits right-aligned at x; n is written with at least `min` digits
inline void number(Pen& pen, int n, int min, float right, float y, float size, Color c, float k, float w) {
    char b[12];
    int i = 11;
    b[i] = 0;
    if (n < 0) n = 0;
    do { b[--i] = char('0' + n % 10); n /= 10; --min; } while ((n || min > 0) && i > 0);
    text(pen, b + i, right - textWidth(b + i, size), y, size, c, k, 1, w);
}

struct Vec { float x, y, z; };
inline Vec vec(float x, float y, float z) { Vec v = {x, y, z}; return v; }
inline Vec operator+(Vec a, Vec b) { return vec(a.x + b.x, a.y + b.y, a.z + b.z); }
inline Vec operator-(Vec a, Vec b) { return vec(a.x - b.x, a.y - b.y, a.z - b.z); }
inline Vec operator*(Vec a, float k) { return vec(a.x * k, a.y * k, a.z * k); }
inline float dotp(Vec a, Vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec cross(Vec a, Vec b) { return vec(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
inline Vec unit(Vec a) { const float l = sqrtf(dotp(a, a)); return l > 0 ? a * (1 / l) : a; }
inline Vec mix(Vec a, Vec b, float t) { return a + (b - a) * t; }
inline Vec spin(Vec v, float a) { const float c = cosf(a), s = sinf(a); return vec(v.x * c - v.y * s, v.x * s + v.y * c, v.z); }

// A pinhole camera, z up. focal is in pixels.
struct Camera {
    Vec at, right, up, fwd;
    float focal, cx, cy;
    void look(Vec from, Vec to, float roll, float focal_) {
        at = from; focal = focal_; cx = Cx; cy = Cy;
        fwd = unit(to - from);
        right = unit(cross(fwd, vec(0, 0, 1)));
        up = cross(right, fwd);
        const float c = cosf(roll), s = sinf(roll);
        const Vec r = right * c + up * s;
        up = up * c - right * s;
        right = r;
    }
    Vec see(Vec p) const { p = p - at; return vec(dotp(p, right), dotp(p, up), dotp(p, fwd)); }
    // out: x, y on the picture and the depth. False behind the camera.
    bool project(Vec p, float* out) const {
        const Vec v = see(p);
        out[2] = v.z;
        if (v.z < 0.05f) return false;
        const float k = focal / v.z;
        out[0] = cx + v.x * k; out[1] = cy - v.y * k;
        return true;
    }
    void line(Pen& pen, Vec a, Vec b, Color c, float k0, float k1, float w) const {
        Vec p = see(a), q = see(b);
        const float near_ = 0.06f;
        if (p.z < near_ && q.z < near_) return;
        if (p.z < near_) { const float t = (near_ - p.z) / (q.z - p.z); p = mix(p, q, t); k0 = lerp(k0, k1, t); }
        if (q.z < near_) { const float t = (near_ - q.z) / (p.z - q.z); q = mix(q, p, t); k1 = lerp(k1, k0, t); }
        const float a_ = focal / p.z, b_ = focal / q.z;
        pen.line(cx + p.x * a_, cy - p.y * a_, cx + q.x * b_, cy - q.y * b_, c, k0, k1, w);
    }
};

inline float bilinear(const uint16_t* v, int w, int h, float x, float y, int ch) {
    if (x < 0 || y < 0 || x >= w - 1 || y >= h - 1) return 0;
    const int ix = int(x), iy = int(y);
    const float fx = x - ix, fy = y - iy;
    const uint16_t* p = v + (iy * w + ix) * 3 + ch;
    return (p[0] * (1 - fx) + p[3] * fx) * (1 - fy) + (p[w * 3] * (1 - fx) + p[w * 3 + 3] * fx) * fy;
}

// Adds `from`, turned and scaled about cx, cy, to `to`.
inline void stamp(Light& to, const Light& from, float scale, float turn, float cx, float cy, float k) {
    const float c = cosf(turn) / scale, s = sinf(turn) / scale;
    for (int y = 0; y < H; ++y) {
        float sx = cx + (0 - cx) * c + (y - cy) * s, sy = cy - (0 - cx) * s + (y - cy) * c;
        uint16_t* p = to.v + y * W * 3;
        for (int x = 0; x < W; ++x, p += 3, sx += c, sy -= s) {
            if (sx < 0 || sy < 0 || sx >= W - 1 || sy >= H - 1) continue;
            const int ix = int(sx), iy = int(sy), fx = int((sx - ix) * 64), fy = int((sy - iy) * 64);
            const uint16_t* q = from.v + (iy * W + ix) * 3;
            for (int ch = 0; ch < 3; ++ch, ++q) {
                const unsigned v = ((q[0] * unsigned(64 - fx) + q[3] * unsigned(fx)) >> 6) * unsigned(64 - fy) +
                                   ((q[W * 3] * unsigned(64 - fx) + q[W * 3 + 3] * unsigned(fx)) >> 6) * unsigned(fy);
                const int sum = p[ch] + int((v >> 6) * k);
                p[ch] = uint16_t(sum > 65535 ? 65535 : sum);
            }
        }
    }
}

// The bloom (a wide glow made at quarter size) and the step from light to BGRA.
struct Finish {
    uint16_t a[GlowW * GlowH * 3], b[GlowW * GlowH * 3];
    uint8_t curve[4096];   // light / 8 -> 0..255: bright light runs into white
    Finish() { for (int i = 0; i < 4096; ++i) curve[i] = uint8_t(255.0f * (1 - expf(-i * 8.0f / One * 1.35f)) + 0.5f); }
    void blur(uint16_t* p, int count, int step, int lines, int line_step, uint16_t* out) {
        for (int l = 0; l < lines; ++l)
            for (int ch = 0; ch < 3; ++ch) {
                const uint16_t* q = p + l * line_step + ch;
                uint16_t* o = out + l * line_step + ch;
                for (int i = 0; i < count; ++i) {
                    const int m2 = i > 1 ? i - 2 : 0, m1 = i > 0 ? i - 1 : 0, p1 = i + 1 < count ? i + 1 : count - 1, p2 = i + 2 < count ? i + 2 : count - 1;
                    o[i * step] = uint16_t((q[m2 * step] + 4u * q[m1 * step] + 6u * q[i * step] + 4u * q[p1 * step] + q[p2 * step]) >> 4);
                }
            }
    }
    void run(const Light& l, float bloom, uint8_t* bgra, unsigned stride) {
        memset(a, 0, sizeof(a));
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                const uint16_t* p = l.v + (y * W + x) * 3;
                uint16_t* q = a + ((y / 4 + 1) * GlowW + x / 4 + 1) * 3;
                for (int ch = 0; ch < 3; ++ch) q[ch] = uint16_t(q[ch] + ((p[ch] > 32767 ? 32767 : p[ch]) >> 4) / 1);
            }
        for (int pass = 0; pass < 2; ++pass) {
            blur(a, GlowW, 3, GlowH, GlowW * 3, b);
            blur(b, GlowH, GlowW * 3, GlowW, 3, a);
        }
        const int k = int(bloom * 256);
        for (int y = 0; y < H; ++y) {
            const int gy = (y * 4 + 10) >> 4, fy = (y * 4 + 10) & 15;
            uint8_t* o = bgra + y * stride;
            for (int x = 0; x < W; ++x, o += 4) {
                const int gx = (x * 4 + 10) >> 4, fx = (x * 4 + 10) & 15;
                const uint16_t* p = l.v + (y * W + x) * 3;
                const uint16_t* q = a + (gy * GlowW + gx) * 3;
                for (int ch = 0; ch < 3; ++ch) {
                    const int below = gy + 1 < GlowH ? GlowW * 3 : 0;
                    const int g = ((q[ch] * (16 - fx) + q[ch + 3] * fx) * (16 - fy) + (q[below + ch] * (16 - fx) + q[below + ch + 3] * fx) * fy) >> 8;
                    int v = (p[ch] + ((g * k) >> 8)) >> 3;
                    o[2 - ch] = curve[v > 4095 ? 4095 : v];
                }
                o[3] = 255;
            }
        }
    }
};

}  // namespace demo
}  // namespace aa_cluster
