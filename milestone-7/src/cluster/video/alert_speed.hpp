// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Road alerts and the car's own speed (docs/road-alerts.md): the alert's colour, and in an average speed section the
// speed that still ends it at the limit. Worked out in nbt-aad (bridge.cpp), drawn by alert_view.hpp.
// Pure: tests/cluster_video/test_alert_speed.cpp.
#pragma once
#include <stdint.h>
#include <string.h>
#include "road_alert.hpp"

namespace aa_cluster {
namespace alert {

struct ColourRules {
    bool on;
    unsigned amber, red;   // km/h above the limit: amber beyond the first, red from the second on
};

// Reports about speed checks; an accident or roadworks keep their colours at any speed.
inline bool speed_check(uint8_t type) {
    return type == AlertPolice || type == AlertUnmarked || type == AlertSpeedCamera || type == AlertRedLight || type == AlertAverageSpeed;
}

// The alert's level: the car's speed against its limit, inside a section the average. Down again only 1 km/h lower, so
// that a speed on the edge does not flicker. Without a limit or a speed: LevelNone, drawn as without this.
class SpeedLevel {
public:
    SpeedLevel() : level_(LevelNone), state_(0) { id_[0] = 0; }
    uint8_t next(const Packet* p, int speed_cms, const ColourRules& r) {   // speed_cms: -1 = not known
        if (!p || !r.on || !p->limit || !speed_check(p->type)) return level_ = LevelNone;
        if (strcmp(p->id, id_) || p->state != state_) {
            memcpy(id_, p->id, sizeof(id_));
            state_ = p->state;
            level_ = LevelNone;
        }
        const int kmh = p->state == AlertSection ? (p->avg ? int(p->avg) : -1) : speed_cms < 0 ? -1 : (speed_cms * 36 + 500) / 1000;
        if (kmh < 0) return level_ = LevelNone;
        const int above = kmh - int(p->limit), amber = int(r.amber) + 1, red = int(r.red);
        level_ = uint8_t(above >= (level_ == LevelFast ? red - 1 : red) ? LevelFast
                       : above >= (level_ >= LevelOver ? amber - 1 : amber) ? LevelOver : LevelCalm);
        return level_;
    }

private:
    uint8_t level_, state_;
    char id_[IdMax + 1];
};

// In an average speed section: the average for the rest that brings the whole section down to the limit. Shown only while
// the average is above the limit, so the hint is always below it. It needs the section's start (its first datagram says so, or
// the alert before it was that close) and the wheel speed all the way: the distance driven is the car's own, the rest is the
// phone's. When the two do not agree on the way or on the average so far, there is no hint.
// On the road (24.12.2026) the phone's distance to the end was about 750 m short at the start and right at the end, so it
// counted down up to a fifth slower than the car drove. That is allowed: too short a rest only makes the hint lower. A silence
// of some seconds in the middle does not end the section, nor does a pause of the caller up to GapMs: sending a picture to the
// player once took 3 s. After a jump of the distance the rest is taken from the new one, once
// it has counted down properly for a while; the way driven stays.
class SectionHint {
public:
    enum { StartM = 150, StartMs = 10000, GapMs = 5000, FreshMs = 5000, MinDrivenM = 300, MinLeftM = 200, MinMs = 10000,
           ApartM = 200, ApartKmh = 6, NewLapM = 500, LowestPercent = 60, PauseMs = 10000, EndM = 500, JumpM = 250 };
    SectionHint() : any_(false), near_(false), known_(false), following_(false), last_(0), near_at_(0), began_(0), heard_(0),
                    ts_(0), base_m_(0), last_m_(0), stage_(0), limit_(0), hint_(0), driven_(0), last_driven_(0), base_driven_(0) { id_[0] = 0; }

    // Call often: the way is added up from the speed. Returns km/h, 0 = nothing to show.
    // gap_ms: a longer time between two calls ends the section, for the way driven is not known.
    unsigned next(const Packet* p, int speed_cms, uint32_t now, uint32_t gap_ms = GapMs) {
        const uint32_t dt = now - last_;
        if (following_) {
            if (!any_ || dt > gap_ms || speed_cms < 0) following_ = false;
            else driven_ += speed_cms * 1e-5 * dt;   // cm/s and ms to metres
        }
        any_ = true;
        last_ = now;
        if (near_ && now - near_at_ > uint32_t(StartMs)) near_ = false;
        if (!p || p->metres < 0) return 0;
        if (p->state == AlertAhead) {
            if (p->type == AlertAverageSpeed && p->metres <= StartM) { near_ = true; near_at_ = now; }
            return 0;
        }
        if (p->state != AlertSection) return 0;
        const bool other = !known_ || is_other(*p, now);
        if (!other && p->ts == ts_) return following_ && now - heard_ <= uint32_t(FreshMs) ? hint_ : 0;
        const double expected = last_m_ - (driven_ - last_driven_);
        ts_ = p->ts;
        heard_ = now;
        last_m_ = p->metres;
        stage_ = p->stage;
        memcpy(id_, p->id, sizeof(id_));
        if (other) {   // a section lost on the way is not taken up again: its start would be the wrong one
            known_ = true;
            following_ = speed_cms >= 0 && p->limit && (p->stage == 1 || near_);
            near_ = false;
            began_ = now;
            base_m_ = p->metres;
            limit_ = p->limit;
            driven_ = base_driven_ = 0;
        } else if (apart(p->metres, expected) > JumpM) {
            base_m_ = p->metres;
            base_driven_ = driven_;
        }
        last_driven_ = driven_;
        if (p->limit != limit_) following_ = false;
        hint_ = following_ ? work_out(*p, now - began_) : 0;
        return hint_;
    }

private:
    bool any_, near_, known_, following_;
    uint32_t last_, near_at_, began_, heard_;
    int64_t ts_;
    int32_t base_m_, last_m_;   // the phone's distance at the start or after its last jump; the last one
    uint8_t stage_;
    unsigned limit_, hint_;
    double driven_, last_driven_, base_driven_;   // metres since the start: now, at the last datagram, at base_m_
    char id_[IdMax + 1];

    static double apart(double a, double b) { return a < b ? b - a : a - b; }
    // Not the section followed so far: another one, or the same one driven again.
    bool is_other(const Packet& p, uint32_t now) const {
        const bool soon = now - heard_ <= uint32_t(PauseMs), start = near_ || (p.stage == 1 && stage_ != 1);
        const bool under_way = following_ && soon && last_m_ - (driven_ - last_driven_) > EndM;   // too far from its end to be over
        if (strcmp(p.id, id_)) return !under_way || start || p.limit != limit_;
        return p.metres > last_m_ + NewLapM && !under_way && (start || !soon);
    }
    unsigned work_out(const Packet& p, uint32_t ms) const {
        if (p.avg < limit_ || ms < uint32_t(MinMs) || p.metres < MinLeftM) return 0;
        const double by_phone = base_m_ - p.metres, by_car = driven_ - base_driven_;
        if (by_car < MinDrivenM || by_phone - by_car > (by_car * 0.1 > ApartM ? by_car * 0.1 : double(ApartM)) ||
            by_car - by_phone > ApartM + by_car * 0.25) return 0;
        const double own = driven_ * 3600 / ms;   // km/h
        if (apart(own, p.avg) > ApartKmh) return 0;
        const double average = own > p.avg ? own : p.avg;   // the worse of the two
        if (average <= limit_) return 0;
        const double left_h = (driven_ + p.metres) / 1000 / limit_ - driven_ / 1000 / average;
        if (left_h <= 0) return 0;
        const double kmh = p.metres / 1000.0 / left_h;
        // Far below the limit it would only make the car an obstacle: the red average has to do.
        if (kmh * 100 < limit_ * double(LowestPercent) || kmh >= limit_) return 0;
        return unsigned(kmh);
    }
};

// After apply(): the level and the hint into the HUD packet.
inline void apply_speed(NavVectorFields& f, uint8_t level, unsigned hint) {
    if (!f.alert_state) return;
    f.alert_flags = uint8_t((f.alert_flags & ~AlertLevelMask) | (level << AlertLevelShift));
    f.alert_hint = uint8_t(f.alert_state == AlertSection && hint < 256 ? hint : 0);
}

} // namespace alert
} // namespace aa_cluster
