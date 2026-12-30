// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef CAR_CAR_DATA_SCHEDULE_HPP
#define CAR_CAR_DATA_SCHEDULE_HPP

// When the car's ECUs are asked (car_data.hpp has the what). Two parts, each in its own process, both pure:
//   DriveGate   in nbt-aad, which knows the gear and the speed: may anything be asked now?
//   CarData     in the reader: which question is next, and what a refusal, a silence or "busy" means for the ones after it.
// tests/test_car_data.cpp drives both through whole trips against a made-up car.

#include "car/car_data.hpp"
#include "car/regeneration.hpp"

#include <stdio.h>

namespace nbt {
namespace car {

// Asking is allowed from a minute after the car first moved until the gear has been in P for a minute. A stop at a
// traffic light, also with the engine off by Start-Stop, stays in D (the car reports P only for P), so it changes nothing.
class DriveGate {
public:
    enum { kAfterMoveMs = 60000, kAfterParkMs = 60000 };
    DriveGate() : gear_(kUnknown), moving_(false), driving_(false), settled_(false), parkedAt_(0), movedAt_(0), drive_(0) {}
    enum Gear { kUnknown, kPark, kOther };
    void gear(Gear g, uint32_t now) {
        if (g == kPark && gear_ != kPark) parkedAt_ = now;
        gear_ = g;
        if (g == kPark) moving_ = false;
    }
    void speed(bool moving) { moving_ = moving; }

    struct Permit {
        bool ask, park;      // park: in P and standing, for the one-shot probe
        uint32_t drive;      // counts the trips: a new one forgives what went wrong in the last
    };
    // linkUp: the gear can be believed (it is only sent when it changes).
    Permit next(bool linkUp, uint32_t now) {
        if (gear_ == kPark && driving_ && uint32_t(now - parkedAt_) >= kAfterParkMs) driving_ = false;
        if (gear_ == kOther && moving_ && !driving_) {
            driving_ = true;
            movedAt_ = now;
            settled_ = false;
            ++drive_;
        }
        if (driving_ && uint32_t(now - movedAt_) >= kAfterMoveMs) settled_ = true;
        Permit p;
        p.ask = linkUp && gear_ != kUnknown && driving_ && settled_;
        p.park = linkUp && gear_ == kPark;
        p.drive = drive_;
        return p;
    }

private:
    Gear gear_;
    bool moving_, driving_, settled_;
    uint32_t parkedAt_, movedAt_, drive_;
};

// How one question ended.
enum Outcome {
    kAnswered,       // Answer has the ECU's bytes, positive or 7F
    kStillPending,   // it said "wait" until our patience was over
    kSilence,        // nothing came
    kOccupied,       // 21, busy
    kNotPassedOn,    // the tunnel refused (Answer::code)
    kNoLink,         // the head unit's MOST server is gone
    kForbidden       // not on the list; nothing was sent
};
struct Answer {
    size_t n;
    int code;
    uint8_t data[kAnswerMax];
    Answer() : n(0), code(0) {}
};
class Asker {
public:
    virtual ~Asker() {}
    virtual Outcome ask(int ecu, const uint8_t* q, size_t n, Answer& a) = 0;
};

enum Rate { kRateSlow = 60000, kRateNormal = 30000, kRateFast = 10000 };
const uint32_t kRegenMs = 10000;                // the engine's period while the filter burns
const uint32_t kGapMs = 2000, kLearnGapMs = 5000;
const uint32_t kBusyPauseMs = 5 * 60000, kLinkPauseMs = 60000;
enum { kMaxMisses = 3 };
// A value is shown no longer than this after the car said it.
const uint32_t kDoneToldMs = 60000;             // how long the file says that a regeneration has finished
const uint32_t kValueTtlMs = 90000, kRegenTtlMs = 35000;

struct CarDataIn {
    bool ask;                // the permit, and it is fresh
    uint32_t drive;
    bool cable;              // a diagnostic cable is plugged in
    bool gearbox;            // the gearbox may be asked at all
    int gearboxWarm;         // C; not asked any more this trip once it is 2 above
    uint32_t period;         // a Rate
};

class CarData {
public:
    explicit CarData(Asker& asker)
        : asker_(asker), variant_(0), wrongType_(false), seen0Mode_(false), seen0State_(false), drive_(0), requests_(0),
          lastAt_(0), any_(false), state_("waiting"), toldAny_(false), toldStage_(0), toldLoad_(0), toldFlags_(0), toldAt_(0),
          toldFor_(0) { forgive(); clearValues(); }

    // Asks at most one question. Call it about twice a second.
    void step(const CarDataIn& in, uint32_t now) {
        if (in.drive != drive_) {
            drive_ = in.drive;
            requests_ = 0;
            forgive();
            burn_.reset();
            if (regen_ == 1) regen_ = 0;
        }
        expire(now);
        if (!in.ask) { state_ = "waiting"; return; }
        if (in.cable) { state_ = "cable"; return; }
        if (paused_) {
            if (int32_t(now - pauseUntil_) < 0) { state_ = pauseState_; return; }
            paused_ = false;
        }
        const bool box = in.gearbox && !box_.off && !boxWarm_;
        if (engine_.off && !box) {
            state_ = wrongType_ ? "unsupported" : boxWarm_ && !engineFailed_ ? "waiting" : "silent";
            return;
        }
        state_ = "asking";
        if (any_ && uint32_t(now - lastAt_) < kGapMs) return;
        if (!engine_.off && due(engine_, now)) askEngine(in, now);
        else if (box && due(box_, now)) askGearbox(in, now);
    }

    const char* state() const { return state_; }
    uint32_t requests() const { return requests_; }
    int regen() const { return regen_; }                            // 1, 0, -1 not known (regeneration.hpp)
    int16_t egt() const { return egt_; }
    int16_t gearbox() const { return gearbox_; }
    uint32_t variant() const { return variant_; }

    // The text of /tmp/aa-car-status (car_status.hpp).
    int print(char* out, size_t size, uint32_t seq, uint32_t now) const {
        size_t at = size_t(snprintf(out, size, "v=1\nseq=%u\n", unsigned(seq)));
        if (haveEngine_) {
            at += size_t(snprintf(out + at, size - at, "engine_age=%u\n", unsigned((now - engineAt_) / 1000)));
            if (regen_ >= 0) at += size_t(snprintf(out + at, size - at, "regen=%d\nregen_flag=%d\n", regen_, flag_));
            if (egt_ != kTempNone) at += size_t(snprintf(out + at, size - at, "egt=%d\n", egt_ / 10));
            if (raw_.has[kDidSoot]) at += size_t(snprintf(out + at, size - at, "soot=%.1f\n", sootGrams(raw_.raw[kDidSoot])));
            if (raw_.has[kDidLoad]) at += size_t(snprintf(out + at, size - at, "load=%.0f\n", loadPercent(raw_.raw[kDidLoad])));
            if (raw_.has[kDidSince]) at += size_t(snprintf(out + at, size - at, "since_km=%.0f\n", sinceKm(raw_.raw[kDidSince])));
        }
        if (burn_.done() && burn_.doneFor(now) < kDoneToldMs)
            at += size_t(snprintf(out + at, size - at, "regen_done=%u\n", unsigned(burn_.doneFor(now) / 1000)));
        if (gearbox_ != kTempNone)
            at += size_t(snprintf(out + at, size - at, "gearbox_age=%u\ngearbox=%d\n", unsigned((now - boxAt_) / 1000), gearbox_ / 10));
        return int(at);
    }

    // For the log: the filter in one line, when its load has moved by a point, a flag has changed, a regeneration has
    // begun, ended or finished, and every 30 s of one. false = nothing new.
    bool news(char* out, size_t size, uint32_t now) {
        if (!haveEngine_ || engineAt_ == toldFor_) return false;
        const double load = raw_.has[kDidLoad] ? loadPercent(raw_.raw[kDidLoad]) : -1;
        const uint32_t flags = (raw_.has[kDidMode] ? raw_.raw[kDidMode] : 0) << 8 | (raw_.has[kDidState] ? raw_.raw[kDidState] : 0);
        const int stage = burn_.done() ? 2 : burn_.burning() ? 1 : 0;
        const bool moved = load - toldLoad_ >= 1 || toldLoad_ - load >= 1;
        if (toldAny_ && !moved && flags == toldFlags_ && stage == toldStage_ && !(stage == 1 && uint32_t(now - toldAt_) >= 30000)) return false;
        toldAny_ = true;
        toldFor_ = engineAt_;
        toldAt_ = now;
        toldLoad_ = load;
        toldFlags_ = flags;
        toldStage_ = stage;
        static const char* const kStage[] = {"not burning", "BURNING", "FINISHED"};
        snprintf(out, size, "filter: load %.1f %%, soot %.1f g, %.0f km since, exhaust %d C, %s, engine's flags %s (467E %08X, 5372 %02X)",
                 load, raw_.has[kDidSoot] ? sootGrams(raw_.raw[kDidSoot]) : -1.0, raw_.has[kDidSince] ? sinceKm(raw_.raw[kDidSince]) : -1.0,
                 egt_ == kTempNone ? -99 : egt_ / 10, kStage[stage], flag_ < 0 ? "not known" : flag_ ? "on" : "off",
                 unsigned(raw_.raw[kDidMode]), unsigned(raw_.raw[kDidState]));
        return true;
    }

private:
    struct Unit {
        bool off, asked;
        int misses;
        uint32_t at, wait;
    };
    enum DidState { kUntried, kWorks, kOff };

    static bool due(const Unit& u, uint32_t now) { return !u.asked || uint32_t(now - u.at) >= u.wait; }
    static bool unknownHere(int code) { return code == 0x11 || code == 0x12 || code == 0x31; }

    void forgive() {
        memset(&engine_, 0, sizeof(engine_));
        memset(&box_, 0, sizeof(box_));
        for (int i = 0; i < kEngineDids; ++i) did_[i] = kUntried;
        learning_ = paused_ = boxWarm_ = engineFailed_ = false;
        linkMisses_ = 0;
        pauseUntil_ = 0;
        pauseState_ = "busy";
        if (wrongType_) engine_.off = true;                         // the engine does not change between two trips
    }
    void clearValues() {
        haveEngine_ = false;
        regen_ = flag_ = -1;
        egt_ = gearbox_ = kTempNone;
        engineAt_ = boxAt_ = 0;
        raw_ = EngineRaw();
    }
    void expire(uint32_t now) {
        if (haveEngine_ && uint32_t(now - engineAt_) >= (regen_ == 1 ? kRegenTtlMs : kValueTtlMs)) {
            haveEngine_ = false;
            regen_ = flag_ = -1;
            egt_ = kTempNone;
        }
        if (gearbox_ != kTempNone && uint32_t(now - boxAt_) >= kValueTtlMs) gearbox_ = kTempNone;
    }

    Outcome ask(Unit& u, int ecu, const uint8_t* q, size_t n, uint32_t now, uint32_t wait, Answer& a) {
        u.asked = any_ = true;
        u.at = lastAt_ = now;
        u.wait = wait;
        ++requests_;
        const Outcome o = asker_.ask(ecu, q, n, a);
        if (o == kOccupied) pause("busy", kBusyPauseMs, now);        // nobody's fault, so no miss
        else if (o == kNoLink) {
            if (++linkMisses_ >= kMaxMisses) engine_.off = box_.off = engineFailed_ = true;
            else pause("silent", kLinkPauseMs, now);
        } else if (o == kSilence || o == kNotPassedOn) miss(u);
        else if (o == kAnswered) linkMisses_ = 0;
        return o;                                                    // kStillPending: the ECU is there, only slow
    }
    void pause(const char* why, uint32_t ms, uint32_t now) {
        paused_ = true;
        pauseState_ = why;
        pauseUntil_ = now + ms;
        state_ = why;
    }
    void miss(Unit& u) {
        if (++u.misses < kMaxMisses) return;
        u.off = true;
        if (&u == &engine_) engineFailed_ = true;
    }

    void askEngine(const CarDataIn& in, uint32_t now) {
        Answer a;
        const uint32_t period = burn_.soon() && kRegenMs < in.period ? kRegenMs : in.period;
        if (!variant_) {
            const uint8_t q[3] = {0x22, kDidVariant >> 8, kDidVariant & 0xFF};
            if (ask(engine_, kEcuEngine, q, 3, now, kLearnGapMs, a) != kAnswered) { engine_.wait = period; return; }
            const uint32_t v = readVariant(a.data, a.n);
            if (v) {
                engine_.misses = 0;
                variant_ = v;
            }
            if ((v && !knownDde(v)) || (!v && unknownHere(a.code))) wrongType_ = engine_.off = true;
            else if (!v) miss(engine_);
            return;
        }
        // Everything in one question. If the engine turns that down, each value is tried once on its own, and from then
        // on the question holds those that exist.
        uint8_t q[1 + 2 * kEngineDids];
        size_t n = 0;
        int only = -1, count = 0;
        q[n++] = 0x22;
        for (int i = 0; i < kEngineDids; ++i) {
            if (did_[i] == kOff || (learning_ && (did_[i] == kWorks || only >= 0))) continue;
            if (learning_) only = i;
            q[n++] = uint8_t(engineDid(i).did >> 8);
            q[n++] = uint8_t(engineDid(i).did & 0xFF);
            ++count;
        }
        if (!count) {
            if (!learning_) { engine_.off = engineFailed_ = true; return; }
            learning_ = false;
            return;                                                  // the next step asks for what was found
        }
        if (ask(engine_, kEcuEngine, q, n, now, learning_ ? kLearnGapMs : period, a) != kAnswered) return;
        EngineRaw r;
        if (readEngine(a.data, a.n, r)) {
            engine_.misses = 0;
            if (learning_) did_[only] = kWorks;
            else take(r, now);
            if (!learning_ && kRegenMs < in.period) engine_.wait = burn_.soon() ? uint32_t(kRegenMs) : in.period;
            return;
        }
        if (learning_ && unknownHere(a.code)) did_[only] = kOff;
        else if (!learning_ && count > 1 && (unknownHere(a.code) || a.code == 0x13 || a.code == 0x14) && !learned()) {
            learning_ = true;
            engine_.wait = kLearnGapMs;
        } else miss(engine_);
    }
    bool learned() const {
        for (int i = 0; i < kEngineDids; ++i)
            if (did_[i] != kUntried) return true;
        return false;
    }
    void take(const EngineRaw& r, uint32_t now) {
        raw_ = r;
        haveEngine_ = true;
        engineAt_ = now;
        egt_ = r.has[kDidEgt] ? egtTenths(r.raw[kDidEgt]) : kTempNone;
        // A flag counts once it has been seen at 0 as well, or when the exhaust is as hot as only a regeneration makes it:
        // one that is stuck at 1 must not keep "DPF" on the HUD.
        const bool hot = egt_ != kTempNone && egt_ >= 4500;
        const bool mode = r.has[kDidMode] && (r.raw[kDidMode] >> 1 & 1), state = r.has[kDidState] && (r.raw[kDidState] & 1);
        if (r.has[kDidMode] && !mode) seen0Mode_ = true;
        if (r.has[kDidState] && !state) seen0State_ = true;
        flag_ = !r.has[kDidMode] && !r.has[kDidState] ? -1 : (mode && (seen0Mode_ || hot)) || (state && (seen0State_ || hot)) ? 1 : 0;
        burn_.take(flag_, egt_ == kTempNone ? int(Regeneration::kNone) : egt_,
                   r.has[kDidSoot] ? int(sootGrams(r.raw[kDidSoot]) * 100 + 0.5) : int(Regeneration::kNone),
                   r.has[kDidSince] && r.raw[kDidSince] < 0x7FFFFFFFu ? int32_t(r.raw[kDidSince]) : int32_t(Regeneration::kNone), now);
        regen_ = burn_.burning() ? 1 : flag_;
    }

    void askGearbox(const CarDataIn& in, uint32_t now) {
        const uint8_t q[3] = {0x22, kDidGearboxOil >> 8, kDidGearboxOil & 0xFF};
        Answer a;
        if (ask(box_, kEcuGearbox, q, 3, now, in.period, a) != kAnswered) return;
        const int16_t t = gearboxTenths(a.data, a.n);
        if (t != kTempNone) {
            box_.misses = 0;
            gearbox_ = t;
            boxAt_ = now;
            if (t >= in.gearboxWarm * 10 + 20) boxWarm_ = true;
        } else if (unknownHere(a.code)) box_.off = true;             // the engine goes on being asked
        else miss(box_);
    }

    Asker& asker_;
    uint32_t variant_;
    bool wrongType_, seen0Mode_, seen0State_;
    uint32_t drive_, requests_, lastAt_;
    bool any_;
    const char* state_;
    bool toldAny_;                                                   // news()
    int toldStage_;
    double toldLoad_;
    uint32_t toldFlags_, toldAt_, toldFor_;
    Unit engine_, box_;
    DidState did_[kEngineDids];
    bool learning_, paused_, boxWarm_, engineFailed_;
    int linkMisses_;
    uint32_t pauseUntil_;
    const char* pauseState_;
    bool haveEngine_;
    int regen_, flag_;                                               // still burning; the engine's flags alone
    Regeneration burn_;
    int16_t egt_, gearbox_;
    uint32_t engineAt_, boxAt_;
    EngineRaw raw_;
    CarData(const CarData&);
    CarData& operator=(const CarData&);
};

} // namespace car
} // namespace nbt

#endif
