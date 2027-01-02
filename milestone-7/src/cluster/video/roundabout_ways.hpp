// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Which roundabout the road under the car leads to, from kilometres away: roundabout-ways.bin (tools/osm-roundabouts/ways.py,
// where the file is described) beside roundabouts.bin. Only the index is kept in memory (8 bytes a cell of about 1 km); a
// search reads the one to four cells round the car, a few kB. C++98, no allocation in a search.
#pragma once
#include <fcntl.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "roundabout_db.hpp"

namespace aa_cluster {

class RoundaboutWays {
public:
    enum { MaxHits = 8, MaxCells = 400000, MaxPoints = 50000000, Block = 256 };   // all of Poland: 0.7 million points
    struct Hit { const RbRing* ring; const RbArm* arm; float score; };   // 0 = exactly here, 1 = 30 m or a lane beside

    RoundaboutWays() : file_(0), cell_(0), cells_(0), reach_(0), step_(0) {}
    ~RoundaboutWays() { clear(); }
    void clear() {
        if (file_) fclose(file_);
        free(cell_);
        file_ = 0;
        cell_ = 0;
        cells_ = reach_ = 0;
    }
    uint32_t cells() const { return cells_; }
    int reach() const { return int(reach_); }

    // db: the base the file was made for; another one's is refused. False: none.
    bool load(const char* path, const RoundaboutDb& db) {
        clear();
        FILE* f = fopen(path, "rb");
        if (!f) return false;
        fcntl(fileno(f), F_SETFD, FD_CLOEXEC);
        setvbuf(f, 0, _IONBF, 0);
        uint32_t h[8];
        bool ok = fread(h, 1, sizeof(h), f) == sizeof(h) && !memcmp(h, "NRW1", 4) && h[1] == db.date() && h[2] == db.size() &&
                  h[3] == db.all_arms() && h[4] <= 60000 && h[7] >= 50 && h[7] <= 400 && h[5] && h[5] <= MaxCells &&
                  h[6] <= MaxPoints;                           // with more the size below would not fit 32 bits
        Cell* cell = ok ? static_cast<Cell*>(malloc((h[5] + 1) * sizeof(Cell))) : 0;
        ok = cell && fread(cell, sizeof(Cell), h[5] + 1, f) == h[5] + 1 && cell[h[5]].first == h[6];
        for (uint32_t i = 0; ok && i < h[5]; ++i) ok = cell[i].key < cell[i + 1].key && cell[i].first <= cell[i + 1].first;
        ok = ok && fseek(f, 0, SEEK_END) == 0 && ftell(f) == long(sizeof(h) + (h[5] + 1) * sizeof(Cell) + h[6] * sizeof(Point));
        if (!ok) { free(cell); fclose(f); return false; }
        file_ = f;
        cell_ = cell;
        cells_ = h[5];
        reach_ = h[4];
        step_ = h[7];
        return true;
    }

    // The ways in that a car here, driving that way, comes to after to_go metres. Returns how many.
    unsigned find(const RoundaboutDb& db, double lat, double lon, float heading, int to_go, Hit* out, unsigned max) const {
        if (!file_ || to_go > int(reach_)) return 0;
        unsigned n = 0;
        const double y = lat / 0.01, x = lon / 0.015;
        const float my = 1111.95f, mx = 111195.f * 0.015f * float(cos(lat * 0.017453292519943295));   // a cell in metres
        const float allowed = to_go > 4000 ? to_go * 0.015f : 60;
        const float Near = step_ * 0.5f + 40;                  // half the way between two points and the errors
        const int y0 = int(floor(y - Near / my)), y1 = int(floor(y + Near / my)), x0 = int(floor(x - Near / mx)), x1 = int(floor(x + Near / mx));
        for (int cy = y0; cy <= y1; ++cy)
            for (int cx = x0; cx <= x1; ++cx) {
                const uint32_t key = uint32_t(cy) << 16 | uint32_t(cx & 0xffff);
                uint32_t lo = 0, hi = cells_;
                while (lo < hi) { const uint32_t m = (lo + hi) / 2; if (cell_[m].key < key) lo = m + 1; else hi = m; }
                if (lo == cells_ || cell_[lo].key != key) continue;
                uint32_t i = cell_[lo].first;
                const uint32_t end = cell_[lo + 1].first;
                if (fseek(file_, long(32 + (cells_ + 1) * sizeof(Cell) + i * sizeof(Point)), SEEK_SET)) return 0;
                while (i < end) {
                    Point p[Block];
                    const uint32_t want = end - i < Block ? end - i : uint32_t(Block);
                    if (fread(p, sizeof(Point), want, file_) != want) return 0;
                    i += want;
                    for (uint32_t k = 0; k < want; ++k) {
                        const float dir = p[k].dir * 360.f / 256;
                        const float bend = fabsf(RoundaboutDb::turn(dir, heading));
                        if (bend > 40) continue;
                        const float dx = float(x - cx - (p[k].x + 0.5f) / 256) * mx, dy = float(y - cy - (p[k].y + 0.5f) / 256) * my;
                        if (dx * dx + dy * dy > Near * Near) continue;
                        const float s = sinf(dir * 0.017453293f), c = cosf(dir * 0.017453293f);
                        const float on = dx * s + dy * c, beside = fabsf(dx * c - dy * s);
                        const float wrong = fabsf(((p[k].far & 127) + 0.5f) * step_ - on - float(to_go));
                        if (beside > 30 || wrong > allowed) continue;
                        Hit h;
                        h.score = wrong / 30 + beside / 10;
                        if (!db.by_number(uint32_t(p[k].far >> 7) << 16 | p[k].arm, h.ring, h.arm)) continue;
                        unsigned j = 0;
                        while (j < n && out[j].arm != h.arm) ++j;
                        if (j < n) { if (h.score < out[j].score) out[j] = h; }
                        else if (n < max) out[n++] = h;
                        else {                          // full: instead of the worst
                            unsigned w = 0;
                            for (j = 1; j < n; ++j) if (out[j].score > out[w].score) w = j;
                            if (h.score < out[w].score) out[w] = h;
                        }
                    }
                }
            }
        return n;
    }

private:
    struct Cell { uint32_t key, first; };
    struct Point { uint8_t x, y, dir, far; uint16_t arm; };
    typedef char CellSize[sizeof(Cell) == 8 ? 1 : -1];      // as in the file
    typedef char PointSize[sizeof(Point) == 6 ? 1 : -1];
    FILE* file_;
    Cell* cell_;
    uint32_t cells_, reach_, step_;
    RoundaboutWays(const RoundaboutWays&);
    RoundaboutWays& operator=(const RoundaboutWays&);
};

} // namespace aa_cluster
