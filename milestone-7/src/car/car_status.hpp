// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef CAR_CAR_STATUS_HPP
#define CAR_CAR_STATUS_HPP

// The car's state for the HUD's small status place (cluster/video/hud_renderer.hpp HudStatusOverlay): the warm-up dot,
// an engine that runs too hot and the particulate filter's regeneration. docs/hud-vector.md "Car status".
//
// Oil and coolant come from the head unit's own MOST traffic (car/engine_temps.hpp). What that does not carry (gearbox
// oil, regeneration, exhaust temperature) can come from a collector, a process of its own, through a small text file:
//   v=1
//   seq=1234        counts up with every write
//   oil=85.5        degrees C, all optional; a line left out = not known
//   gearbox=41
//   regen=1         1 the filter is being burned clean, 0 not
//   regen_done=3    seconds since it finished; left out = nothing finished lately
//   load=92         how full the filter is, %; the engine starts a regeneration at 100 or so
//   egt=610         exhaust temperature at the filter
//   engine_age=12   seconds since the engine said regen and egt; gearbox_age likewise. Left out = just now
// written to a temporary name and renamed, at least every 5 s. The reader never waits for the collector: the file is
// believed once seq has been seen to change, and until it stands still for kCarStatusStaleMs. A collector that hangs,
// dies or never ran only makes its values disappear. The ages do the same for a collector that runs but gets no answer
// any more: a value counts for 90 s, 35 s while the filter burns (then the car is asked every 10 s).
//
// Pure but for readCarStatusFile(): tests/test_car_status.cpp.

#include "car/engine_temps.hpp"

#include <fcntl.h>
#include <unistd.h>

namespace nbt {
namespace car {

const char* const kCarStatusFile = "/tmp/aa-car-status";
const uint32_t kCarStatusStaleMs = 10000;
const uint32_t kCarDoneMs = 15000, kCarDoneNone = 0xFFFFFFFFu;   // "finished" is shown this long
const uint32_t kCarValueTtlMs = 90000, kCarRegenTtlMs = 35000;

struct CarStatus {
    int16_t oil, gearbox, egt;   // tenths of a degree C, kTempNone = not known
    int8_t regen;                // 1 yes, 0 no, -1 not known
    uint32_t engineAge, gearboxAge;   // s
    uint32_t regenDone;          // s, kCarDoneNone
    int16_t load;                // %, -1 = not known
    CarStatus() : oil(kTempNone), gearbox(kTempNone), egt(kTempNone), regen(-1), engineAge(0), gearboxAge(0), regenDone(kCarDoneNone), load(-1) {}
    // Without what is older than its time; waited: ms since the text was new.
    CarStatus current(uint32_t waited) const {
        CarStatus s = *this;
        if (tooOld(engineAge, waited, regen == 1 ? kCarRegenTtlMs : kCarValueTtlMs)) { s.regen = -1; s.egt = kTempNone; s.load = -1; }
        if (s.regen == 1 || tooOld(regenDone, waited, kCarDoneMs)) s.regenDone = kCarDoneNone;
        if (tooOld(gearboxAge, waited, kCarValueTtlMs)) s.gearbox = kTempNone;
        return s;
    }
    static bool tooOld(uint32_t age, uint32_t waited, uint32_t ttl) { return age >= ttl / 1000 || age * 1000 + waited >= ttl; }
};

// "85.5" -> 855. False unless the whole of [p, e) is a number within low..high degrees.
inline bool parseTenths(const char* p, const char* e, int low, int high, int16_t& out) {
    const bool minus = p < e && *p == '-';
    if (minus) ++p;
    if (p == e || e - p > 6) return false;
    int v = 0, digits = 0;
    for (; p < e && *p >= '0' && *p <= '9'; ++p, ++digits) v = v * 10 + (*p - '0');
    if (!digits) return false;
    v *= 10;
    if (p < e) {
        if (*p != '.' || e - p != 2 || p[1] < '0' || p[1] > '9') return false;
        v += p[1] - '0';
    }
    if (minus) v = -v;
    if (v < low * 10 || v > high * 10) return false;
    out = (int16_t)v;
    return true;
}

// Digits only, up to 10 of them.
inline bool parseCount(const char* v, size_t n, uint32_t& out) {
    if (!n || n > 10) return false;
    uint32_t c = 0;
    for (size_t i = 0; i < n; ++i) {
        if (v[i] < '0' || v[i] > '9') return false;
        c = c * 10 + (uint32_t)(v[i] - '0');
    }
    out = c;
    return true;
}

// The file's text. False: not a version this knows, no seq, or a value that is not one (then nothing of it counts).
inline bool parseCarStatus(const char* text, size_t len, CarStatus& out, uint32_t& seq) {
    CarStatus s;
    bool version = false, counted = false;
    const char* p = text;
    const char* const end = text + len;
    while (p < end) {
        const char* nl = (const char*)memchr(p, '\n', (size_t)(end - p));
        const char* e = nl ? nl : end;
        const char* const next = nl ? nl + 1 : end;
        if (e > p && e[-1] == '\r') --e;
        const char* const eq = (const char*)memchr(p, '=', (size_t)(e - p));
        if (eq) {
            const size_t k = (size_t)(eq - p), n = (size_t)(e - eq - 1);
            const char* const v = eq + 1;
            if (k == 1 && *p == 'v') {
                if (n != 1 || *v != '1') return false;
                version = true;
            } else if (k == 3 && !memcmp(p, "seq", 3)) {
                if (!parseCount(v, n, seq)) return false;
                counted = true;
            } else if (k == 10 && !memcmp(p, "engine_age", 10)) {
                if (!parseCount(v, n, s.engineAge)) return false;
            } else if (k == 11 && !memcmp(p, "gearbox_age", 11)) {
                if (!parseCount(v, n, s.gearboxAge)) return false;
            } else if (k == 10 && !memcmp(p, "regen_done", 10)) {
                if (!parseCount(v, n, s.regenDone)) return false;
            } else if (k == 4 && !memcmp(p, "load", 4)) {
                uint32_t load = 0;                          // the car's scale may go below 0: then it is just not known
                s.load = parseCount(v, n, load) && load <= 150 ? int16_t(load) : int16_t(-1);
            } else if (k == 3 && !memcmp(p, "oil", 3)) {
                if (!parseTenths(v, e, -48, 200, s.oil)) return false;
            } else if (k == 7 && !memcmp(p, "gearbox", 7)) {
                if (!parseTenths(v, e, -48, 200, s.gearbox)) return false;
            } else if (k == 3 && !memcmp(p, "egt", 3)) {
                if (!parseTenths(v, e, -48, 1200, s.egt)) return false;
            } else if (k == 5 && !memcmp(p, "regen", 5)) {
                if (n != 1 || (*v != '0' && *v != '1')) return false;
                s.regen = (int8_t)(*v - '0');
            }                                               // another key: a later version's
        }
        p = next;
    }
    if (!version || !counted) return false;
    out = s;
    return true;
}

// Whether the collector is alive, by its seq. No clock is shared with it.
class CarStatusFeed {
public:
    CarStatusFeed() : seen_(false), alive_(false), seq_(0), at_(0) {}
    // text 0 = no file. Returns what counts now.
    CarStatus update(const char* text, size_t len, uint32_t now) {
        CarStatus s;
        uint32_t seq = 0;
        if (!text || !parseCarStatus(text, len, s, seq)) { seen_ = alive_ = false; return CarStatus(); }
        if (seen_ && seq != seq_) { alive_ = true; at_ = now; }
        seen_ = true;
        seq_ = seq;
        if (alive_ && (uint32_t)(now - at_) >= kCarStatusStaleMs) alive_ = false;
        return alive_ ? s.current(now - at_) : CarStatus();
    }

private:
    bool seen_, alive_;
    uint32_t seq_, at_;
};

// Reads up to size bytes of the file; -1 = none. A FIFO or the like in its place does not block.
inline int readCarStatusFile(const char* path, char* out, size_t size) {
    const int fd = open(path, O_RDONLY | O_NONBLOCK);
    if (fd < 0) return -1;
    const int n = (int)read(fd, out, size);
    close(fd);
    return n;
}

// The warm-up dot: cold below 60 C oil, yellow until the oil has warmOil and the gearbox (when known) warmGearbox, then green
// for 10 s, then nothing until the engine is cold again (below 50 C). Each step back needs 4 degrees more: a value that
// wobbles at a threshold neither flickers nor starts the 10 s over and over. An engine that is warm at the first reading shows nothing.
enum WarmDot { kDotNone = 0, kDotCold = 1, kDotYellow = 2, kDotGreen = 3 };
const int kWarmColdBelow = 600, kWarmColdAgain = 500, kWarmMargin = 40;   // tenths of C
const uint32_t kWarmGreenMs = 10000;

class WarmUp {
public:
    WarmUp() : phase_(Unknown), greenAt_(0) {}
    // Tenths of C, kTempNone = not known; warmOil and warmGearbox in whole degrees. Without oil: no dot, and nothing is forgotten.
    WarmDot next(int oil, int gearbox, int warmOil, int warmGearbox, uint32_t now) {
        if (oil == kTempNone) return kDotNone;
        const bool warm = oil >= warmOil * 10 && (gearbox == kTempNone || gearbox >= warmGearbox * 10);
        switch (phase_) {
        case Unknown: phase_ = warm ? Done : oil < kWarmColdBelow ? Cold : Warming; break;
        case Cold:
        case Warming:
            if (warm) { phase_ = Green; greenAt_ = now; }
            else if (oil >= kWarmColdBelow) phase_ = Warming;
            else if (oil < kWarmColdBelow - kWarmMargin) phase_ = Cold;
            break;
        case Green:
            if (oil < warmOil * 10 - kWarmMargin) phase_ = Warming;
            else if ((uint32_t)(now - greenAt_) >= kWarmGreenMs) phase_ = Done;
            break;
        case Done:
            if (oil < kWarmColdAgain) phase_ = Cold;
            break;
        }
        return phase_ == Cold ? kDotCold : phase_ == Warming ? kDotYellow : phase_ == Green ? kDotGreen : kDotNone;
    }

private:
    enum Phase { Unknown, Cold, Warming, Green, Done };
    Phase phase_;
    uint32_t greenAt_;
};

// A regeneration is near: the filter's load from 90 % on, until it is below 88 or a regeneration runs or has just
// finished. The 90 is a guess until a G31 has been seen filling up.
class LoadNotice {
public:
    enum { kFrom = 90, kUntil = 88 };
    LoadNotice() : on_(false) {}
    // busy: a regeneration runs or has just finished. Returns the load to show, -1 = nothing.
    int next(int load, bool busy) {
        on_ = load >= (on_ ? int(kUntil) : int(kFrom));
        return on_ && !busy ? load : -1;
    }

private:
    bool on_;
};

// Too hot: from limit (whole degrees) on, for longer than the reader repeats its last value when the car misses an answer
// (15 s), so that one bad reading is no alarm; until 4 degrees below it.
class TooHot {
public:
    TooHot() : on_(false), over_(false), since_(0) {}
    bool next(int tenths, int limit, uint32_t now) {
        if (tenths == kTempNone) { on_ = over_ = false; return false; }
        const bool over = tenths >= limit * 10;
        if (over && !over_) since_ = now;
        if (over && uint32_t(now - since_) >= 16000u) on_ = true;
        else if (tenths < limit * 10 - kWarmMargin) on_ = false;
        over_ = over;
        return on_;
    }

private:
    bool on_, over_;
    uint32_t since_;
};

} // namespace car
} // namespace nbt

#endif
