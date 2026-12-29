// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// The roundabout base (build.py) as the car would read it: one block of memory, no parsing, no allocation per search.
// The search must answer as nrb.py entry_for() does: tests/run_bench.sh compares them. C++98, little endian, 32 bit.
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace aa_cluster {

struct RbRing { int32_t lat_e6, lon_e6; uint32_t first; uint16_t length_dm; uint8_t arms, flags; };                    // 16 bytes
struct RbArm { uint16_t place; uint8_t flags, bearing; int8_t near_x, near_y, far_x, far_y; };                         // 8 bytes
typedef char RbRingSize[sizeof(RbRing) == 16 ? 1 : -1];
typedef char RbArmSize[sizeof(RbArm) == 8 ? 1 : -1];

class RoundaboutDb {
public:
    enum { In = 1, Out = 2, Service = 4, Private = 8, MaxBytes = 8 * 1024 * 1024 };
    struct Match { const RbRing* ring; const RbArm* arm; };

    RoundaboutDb() : block_(0), ring_(0), arm_(0), rings_(0), date_(0), all_arms_(0), looked_(0) {}
    ~RoundaboutDb() { free(block_); }

    // False: no usable file, and what was loaded before stays.
    bool load(const char* path) {
        FILE* f = fopen(path, "rb");
        if (!f) return false;
        uint32_t h[4];
        bool ok = fread(h, 1, 16, f) == 16 && !memcmp(h, "NRB1", 4) && h[2] <= MaxBytes / 16 && h[3] <= MaxBytes / 8;
        const size_t size = ok ? size_t(h[2]) * 16 + size_t(h[3]) * 8 : 0;
        void* block = 0;
        if (ok) ok = size && size <= MaxBytes && (block = malloc(size)) != 0 && fread(block, 1, size, f) == size && fread(h, 1, 1, f) == 0;   // and nothing after it
        fclose(f);
        if (ok) {
            const RbRing* r = static_cast<const RbRing*>(block);
            for (uint32_t i = 0; ok && i < h[2]; ++i)
                ok = r[i].first <= h[3] && r[i].arms <= h[3] - r[i].first && (!i || r[i - 1].lat_e6 <= r[i].lat_e6);
        }
        if (!ok) { free(block); return false; }
        free(block_);
        block_ = block;
        ring_ = static_cast<const RbRing*>(block_);
        arm_ = reinterpret_cast<const RbArm*>(ring_ + h[2]);
        rings_ = h[2];
        date_ = h[1];
        all_arms_ = h[3];
        return true;
    }
    uint32_t all_arms() const { return all_arms_; }
    // The n-th arm of the file and its roundabout.
    bool by_number(uint32_t n, const RbRing*& ring, const RbArm*& arm) const {
        if (n >= all_arms_) return false;
        uint32_t lo = 0, hi = rings_;                     // the last roundabout that starts at or before it
        while (lo + 1 < hi) { const uint32_t m = (lo + hi) / 2; if (ring_[m].first <= n) lo = m; else hi = m; }
        ring = ring_ + lo;
        arm = arm_ + n;
        return n - ring->first < ring->arms;
    }
    bool same_ring(const RbArm& a, const RbArm& b) const {
        const RbRing *r, *q;
        const RbArm* x;
        return by_number(uint32_t(&a - arm_), r, x) && by_number(uint32_t(&b - arm_), q, x) && r == q;
    }
    uint32_t size() const { return rings_; }
    uint32_t date() const { return date_; }
    unsigned looked() const { return looked_; }           // roundabouts read by the last search
    const RbArm* arms(const RbRing& r) const { return arm_ + r.first; }

    // The way in the car is on. heading: degrees clockwise from north. to_go: metres to the maneuver, < 0 = not known.
    // False when not sure: then today's icon stays.
    bool entry(double lat, double lon, float heading, float to_go, Match& out) const {
        const float reach = 250, sure = 3, worst = 12, lat_m = 111195;
        const float k = lat_m * float(cos(lat * 0.017453292519943295));
        const int32_t band = int32_t(reach / lat_m * 1e6f) + 1, at = int32_t(floor(lat * 1e6));
        uint32_t lo = 0, hi = rings_;
        while (lo < hi) { const uint32_t m = (lo + hi) / 2; if (ring_[m].lat_e6 < at - band) lo = m + 1; else hi = m; }
        float best = 1e9f, second = 1e9f;
        looked_ = 0;
        for (; lo < rings_ && ring_[lo].lat_e6 <= at + band; ++lo) {
            const RbRing& r = ring_[lo];
            ++looked_;
            const float px = float(lon - r.lon_e6 * 1e-6) * k, py = float(lat - r.lat_e6 * 1e-6) * lat_m;
            const float d = sqrtf(px * px + py * py), radius = r.length_dm * 0.1f / 6.2831853f;
            if (d > reach || (d > radius + 15 && fabsf(turn(heading, deg(-px, -py))) > 80)) continue;
            const RbArm* a = arms(r);
            for (unsigned i = 0; i < r.arms; ++i, ++a) {
                if (!(a->flags & In)) continue;
                const float nx = a->near_x * 2.f, ny = a->near_y * 2.f, fx = a->far_x * 2.f, fy = a->far_y * 2.f;
                const float ux = nx - fx, uy = ny - fy;
                const float inside = away(px, py, nx, ny, nx * 0.35f, ny * 0.35f);
                float off = away(px, py, fx - 2 * ux, fy - 2 * uy, fx, fy);
                const float mid = away(px, py, fx, fy, nx, ny);
                if (mid < off) off = mid;
                const bool in = inside <= off;
                if (in) off = inside;
                const float t = turn(heading, in ? deg(-nx, -ny) : deg(ux, uy)) / 20;
                float s = off * off / 144 + t * t;
                if (to_go >= 0) { const float g = (d - radius - to_go) / 40; s += g * g; }
                if (a->flags & (Service | Private)) s += 2;
                if (s < best) { second = best; best = s; out.ring = &r; out.arm = a; }
                else if (s < second) second = s;
            }
        }
        return best <= worst && second - best >= sure;
    }

    // Where the car is from r's centre, metres east and north.
    static void from_centre(const RbRing& r, double lat, double lon, float& x, float& y) {
        x = float(lon - r.lon_e6 * 1e-6) * 111195.f * float(cos(lat * 0.017453292519943295));
        y = float(lat - r.lat_e6 * 1e-6) * 111195.f;
    }
    static float radius(const RbRing& r) { return r.length_dm * 0.1f / 6.2831853f; }

    // The roundabout whose ring is at most margin metres from the car, the nearest one; 0 = none.
    const RbRing* around(double lat, double lon, float margin) const {
        const int32_t band = int32_t(300 / 111195.f * 1e6f), at = int32_t(floor(lat * 1e6));
        uint32_t lo = 0, hi = rings_;
        while (lo < hi) { const uint32_t m = (lo + hi) / 2; if (ring_[m].lat_e6 < at - band) lo = m + 1; else hi = m; }
        const RbRing* best = 0;
        float least = margin;
        for (; lo < rings_ && ring_[lo].lat_e6 <= at + band; ++lo) {
            float x, y;
            from_centre(ring_[lo], lat, lon, x, y);
            const float d = sqrtf(x * x + y * y) - radius(ring_[lo]);
            if (d <= least) { least = d; best = ring_ + lo; }
        }
        return best;
    }
    // The arm (In or Out) whose road the point is on; off = metres beside it.
    const RbArm* arm_at(const RbRing& r, float x, float y, unsigned way, float& off) const {
        const RbArm* best = 0;
        off = 1e9f;
        const RbArm* a = arms(r);
        for (unsigned i = 0; i < r.arms; ++i, ++a) {
            if (!(a->flags & way)) continue;
            const float nx = a->near_x * 2.f, ny = a->near_y * 2.f;
            const float p = away(x, y, nx * 0.35f, ny * 0.35f, nx, ny), q = away(x, y, nx, ny, a->far_x * 2.f, a->far_y * 2.f);
            const float d = p < q ? p : q;
            if (d < off) { off = d; best = a; }
        }
        return best;
    }
    // The exits in the order they are passed from entry; roads leaving at one place are one exit. all: service roads and
    // closed ones too. Returns how many, at most max.
    unsigned exits(const RbRing& r, const RbArm& entry, bool all, const RbArm** out, unsigned max) const {
        unsigned n = 0;
        unsigned last = 0;                                // places passed so far, 1..65536 from the entry
        while (n < max) {
            const RbArm* next = 0;
            unsigned least = 65537;
            const RbArm* a = arms(r);
            for (unsigned i = 0; i < r.arms; ++i, ++a) {
                if (!(a->flags & Out) || (!all && (a->flags & (Service | Private)))) continue;
                const unsigned d = uint16_t(a->place - entry.place) ? uint16_t(a->place - entry.place) : 65536u;
                if (d > last && d < least) { least = d; next = a; }
            }
            if (!next) break;
            out[n++] = next;
            last = least;
        }
        return n;
    }
    static float bearing(const RbArm& a) { return a.bearing * 360.f / 256; }
    // Degrees driven round as Android Auto counts them: 90 right, 180 straight on, 270 left (anticlockwise traffic).
    static int angle(const RbRing& r, const RbArm& entry, const RbArm& exit) {
        float d = turn(0, bearing(exit) - bearing(entry));
        if (!(r.flags & 1)) d = -d;
        const int n = int(d < 0 ? d + 360.5f : d + 0.5f);
        return n < 1 ? 360 : n;
    }

    static float turn(float a, float b) {
        float d = fmodf(b - a + 180, 360);
        return (d < 0 ? d + 360 : d) - 180;
    }

private:
    void* block_;
    const RbRing* ring_;
    const RbArm* arm_;
    uint32_t rings_, date_, all_arms_;
    mutable unsigned looked_;
    RoundaboutDb(const RoundaboutDb&);
    RoundaboutDb& operator=(const RoundaboutDb&);

    static float deg(float x, float y) { return atan2f(x, y) * 57.29578f; }
    static float away(float px, float py, float ax, float ay, float bx, float by) {
        const float vx = bx - ax, vy = by - ay, l = vx * vx + vy * vy;
        float t = l > 0 ? ((px - ax) * vx + (py - ay) * vy) / l : 0;
        t = t < 0 ? 0 : t > 1 ? 1 : t;
        const float x = px - ax - t * vx, y = py - ay - t * vy;
        return sqrtf(x * x + y * y);
    }
};

} // namespace aa_cluster
