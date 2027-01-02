// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// What the player's parts take while it really works (docs/load.md): how often each ran and for how long, once a minute in
// the log and as rows in kLoadPlayer, which the load test puts beside its own. Times are from start to end, so waiting for
// the graphics chip counts too, and the head unit's clock goes in steps of 1 ms: single short runs are rough, a minute's
// average is what counts. The capture thread and the main thread both write. Pure: tests/cluster_video/test_load_test.cpp.
#pragma once
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

namespace aa_cluster {

enum LoadPart { PartDecode = 0, PartIcon, PartDraw, PartPost, PartCount };

class LoadCosts {
public:
    enum { EveryMs = 60000 };
    struct Part { uint32_t runs, us, worst; };
    LoadCosts() : since_(0), started_(false) {
        memset(part_, 0, sizeof(part_));
        memset(before_, 0, sizeof(before_));
        pthread_mutex_init(&lock_, 0);
    }
    ~LoadCosts() { pthread_mutex_destroy(&lock_); }

    void add(LoadPart p, uint64_t us) {
        const uint32_t u = us > 60000000u ? 60000000u : uint32_t(us);
        pthread_mutex_lock(&lock_);
        Part& c = part_[p];
        c.runs += 1;
        c.us += u;                                    // goes round after 71 minutes of work; only differences are used
        if (u > c.worst) c.worst = u;
        pthread_mutex_unlock(&lock_);
    }

    // Once a minute: true with the log line and the rows for kLoadPlayer. cpus: of the head unit.
    bool report(uint32_t now_ms, unsigned cpus, char* line, size_t line_size, char* rows, size_t rows_size) {
        if (!started_) { started_ = true; since_ = now_ms; return false; }
        const uint32_t ms = now_ms - since_;
        if (ms < uint32_t(EveryMs)) return false;
        since_ = now_ms;
        Part all[PartCount];
        pthread_mutex_lock(&lock_);
        memcpy(all, part_, sizeof(all));
        for (int i = 0; i < PartCount; ++i) part_[i].worst = 0;
        pthread_mutex_unlock(&lock_);
        static const char* const kKeys[] = {"decode", "icon", "draw", "post"};
        static const char* const kPl[] = {"Mapa: dekodowanie obrazu", "Mapa: szukanie ikony", "HUD: rysowanie", "HUD: wysylanie obrazu"};
        static const char* const kEn[] = {"Map: decoding", "Map: finding the icon", "HUD: drawing", "HUD: showing the picture"};
        size_t l = size_t(snprintf(line, line_size, "AA_CLUSTER_LOAD seconds=%u", unsigned(ms / 1000))), r = 0;
        rows[0] = 0;
        for (int i = 0; i < PartCount; ++i) {
            const Part now = all[i];
            const uint32_t runs = now.runs - before_[i].runs, us = now.us - before_[i].us;
            before_[i] = now;
            const int pct100 = int(double(us) / (double(ms) * 1000 * (cpus ? cpus : 1)) * 10000 + 0.5);
            if (l < line_size) l += size_t(snprintf(line + l, line_size - l, " %s=%u/%ums/worst%ums/%d.%02d%%", kKeys[i], unsigned(runs), unsigned(us / 1000), unsigned(now.worst / 1000), pct100 / 100, pct100 % 100));
            if (runs && r < rows_size) r += size_t(snprintf(rows + r, rows_size - r, "%d|%s|%s|%s\n", pct100, kKeys[i], kPl[i], kEn[i]));
        }
        return true;
    }

private:
    pthread_mutex_t lock_;                            // part_
    Part part_[PartCount], before_[PartCount];
    uint32_t since_;
    bool started_;
    LoadCosts(const LoadCosts&);
    LoadCosts& operator=(const LoadCosts&);
};
inline LoadCosts& load_costs() {
    static LoadCosts costs;
    return costs;
}

} // namespace aa_cluster
