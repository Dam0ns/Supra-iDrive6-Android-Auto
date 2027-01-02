// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// How busy the head unit is and how much of that is ours: what to say about two readings of the CPU counters
// (load_probe.hpp reads them, load_host.cpp calls both). Percents are of the whole head unit: all its cores busy = 100 %.
// Pure: tests/test_load.cpp.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>
#include <vector>

namespace nbt {
namespace load {

struct Usage { int id; uint64_t ns; };          // a process or a thread, and the CPU time it has had
struct Reading {
    uint64_t at_ns;                             // a clock that only goes on
    unsigned cpus;                              // 0 = the reading failed
    bool idle_known;
    uint64_t idle_ns;                           // of all cores together
    int free_mb, total_mb;                      // -1 = not known
    int free_error;                             // why free_mb is not known: an errno, 0 = it is
    std::vector<Usage> process, thread;         // empty between the full readings; thread: nbt-aad's own
    Reading() : at_ns(0), cpus(0), idle_known(false), idle_ns(0), free_mb(-1), total_mb(-1), free_error(0) {}
};

// Of the whole head unit, -1 = not known.
inline double percentOf(uint64_t spent_ns, uint64_t wall_ns, unsigned cpus) {
    return wall_ns && cpus ? 100.0 * double(spent_ns) / (double(wall_ns) * cpus) : -1;
}
inline double busyBetween(const Reading& a, const Reading& b) {
    if (!a.idle_known || !b.idle_known || b.at_ns <= a.at_ns || b.idle_ns < a.idle_ns) return -1;
    const double idle = percentOf(b.idle_ns - a.idle_ns, b.at_ns - a.at_ns, b.cpus);
    return idle < 0 ? -1 : idle > 100 ? 0 : 100 - idle;
}

struct Share { int id; double pct; };
inline bool more(const Share& a, const Share& b) { return a.pct != b.pct ? a.pct > b.pct : a.id < b.id; }
// Who had how much between two readings, the most first. One that started in between counts from 0; one whose counter went
// back is a new one with an old number.
inline std::vector<Share> sharesBetween(const std::vector<Usage>& a, const std::vector<Usage>& b, uint64_t wall_ns, unsigned cpus) {
    std::vector<Share> out;
    for (size_t i = 0; i < b.size(); ++i) {
        uint64_t before = 0;
        for (size_t k = 0; k < a.size(); ++k) if (a[k].id == b[i].id) { before = a[k].ns; break; }
        if (before > b[i].ns) before = 0;
        const Share s = {b[i].id, percentOf(b[i].ns - before, wall_ns, cpus)};
        out.push_back(s);
    }
    std::sort(out.begin(), out.end(), &more);
    return out;
}

// The short readings between two full ones: the busiest and the least free memory.
class Minute {
public:
    Minute() { clear(); }
    void clear() { most_ = -1; least_mb_ = -1; }
    void add(double busy, int free_mb) {
        if (busy > most_) most_ = busy;
        if (free_mb >= 0 && (least_mb_ < 0 || free_mb < least_mb_)) least_mb_ = free_mb;
    }
    double most() const { return most_; }
    int least_mb() const { return least_mb_; }
private:
    double most_;
    int least_mb_;
};

// "name 1.2 %, name 0.8 %" of the first `most` that have at least 0.05 %. name(id) gives the name.
template <class Name>
void sharesText(const std::vector<Share>& s, Name& name, unsigned most, char* out, size_t size) {
    size_t n = 0;
    unsigned shown = 0;
    out[0] = 0;
    for (size_t i = 0; i < s.size() && shown < most && s[i].pct >= 0.05; ++i) {
        char who[48];
        if (!name(s[i].id, who, sizeof(who))) continue;
        const int k = snprintf(out + n, size - n, "%s%s %.1f %%", shown ? ", " : "", who, s[i].pct);
        if (k < 0 || size_t(k) >= size - n) { out[n] = 0; return; }
        n += size_t(k);
        ++shown;
    }
    if (!shown) snprintf(out, size, "none");
}

// The program's name of a path: "/opt/aa/kombi-player\n" -> "kombi-player".
inline void baseName(const char* path, char* out, size_t size) {
    size_t n = strcspn(path, "\r\n");
    size_t from = n;
    while (from && path[from - 1] != '/') --from;
    n -= from;
    if (n >= size) n = size - 1;
    memcpy(out, path + from, n);
    out[n] = 0;
}

} // namespace load
} // namespace nbt
