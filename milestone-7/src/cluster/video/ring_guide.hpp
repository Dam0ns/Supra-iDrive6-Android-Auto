// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// A roundabout's real exits on the HUD, from the OpenStreetMap base (roundabout_db.hpp, tools/osm-roundabouts).
// Google Maps and Waze say which exit, not where the car comes from or where the other exits are. The car's GPS says which
// way in it is on; the exit is counted from there. Whatever is not sure leaves today's picture as it was:
//   - the same way in twice in a row (two GPS fixes)
//   - the exit's angle has to agree with the phone's when it sends one (Google Maps); without one (Waze) no service road
//     or closed road may leave before the exit, for the phone may or may not have counted it
// Afterwards it watches which way the car really went and says so in the log, also when nothing was drawn. The log lines hold
// no position and no names. The cluster video worker only. Pure logic: tests/cluster_video/test_ring_guide.cpp.
#pragma once
#include <stdio.h>
#include <string.h>
#include "nav_vector.hpp"
#include "roundabout_db.hpp"

namespace aa_cluster {

class RingGuide {
public:
    enum Mode { Off = 0, Check, On };
    enum { LateMs = 2000, MaxFixAgeMs = 3500, FromM = 260, AngleDeg = 50, WatchM = 120, WatchMs = 90000, NearM = 80, MaxExits = 16, CloseDeg = 25, Clearer = 40 };
    struct Fix { uint32_t at; double lat, lon; unsigned cms; float deg; unsigned accuracy_m; };   // at 0 = none
    typedef void (*Say)(const char* line);

    RingGuide() : say_(0), us_(0), last_fix_(0), shown_(0), right_(0), other_(0), wrong_(0), kept_(0), kept_right_(0) { reset(); }
    void on_line(Say say) { say_ = say; }
    // A clock in microseconds for the longest search in the log; none = not measured.
    void on_clock(uint32_t (*us)()) { us_ = us; }

    RoundaboutDb& db() { return db_; }
    // A new base: what points into the old one goes. A new route or session: the same.
    void reset() {
        memset(&plan_, 0, sizeof(plan_));
        memset(&watch_, 0, sizeof(watch_));
    }

    // Once a round, with the step as the phone sent it. True when apply() has something to draw.
    bool next(const NavVectorFields& f, const Fix& fix, Mode mode, uint32_t now) {
        const bool ring = f.has(FlagGuidance) && enters(f.aa_type) && db_.size() && mode != Off;
        if (mode == Off || !db_.size()) { reset(); return false; }
        if (plan_.on && (!ring || plan_.seq != f.step_seq)) leave_step(now);
        if (ring && !plan_.on) {
            memset(&plan_, 0, sizeof(plan_));
            plan_.on = true;
            plan_.seq = f.step_seq;
            plan_.why = "the car was never close enough with GPS";
        }
        if (plan_.on) {
            plan_.type = f.aa_type;
            plan_.phone_angle = f.has(FlagExitAngle) && f.exit_angle >= 1 && f.exit_angle <= 360 ? f.exit_angle : 0;
            plan_.phone_number = f.has(FlagExitNumber) ? f.exit_number : 0;
            plan_.shown = plan_.shown || (mode == On && plan_.exit);
            plan_.to_go = f.has(FlagStepMetres) ? int(f.step_m) : -1;
        }
        if (fix.at && fix.at != last_fix_) {
            last_fix_ = fix.at;
            if (int32_t(now - fix.at) <= MaxFixAgeMs) {
                if (plan_.on) look(fix, now);
                follow(fix, now);
            }
        }
        if (watch_.on && uint32_t(now - watch_.since) > WatchMs) finish("not seen leaving a roundabout");
        return mode == On && plan_.on && plan_.exit && plan_.seq == f.step_seq;
    }

    // What apply() draws, for the tests; 0 = nothing.
    const RbArm* drawn_entry() const { return plan_.on && plan_.exit ? plan_.entry : 0; }
    const RbArm* drawn_exit() const { return plan_.on ? plan_.exit : 0; }

    // Puts the real exits into the step: the picture is then drawn from them.
    void apply(NavVectorFields& f) const {
        if (!plan_.exit) return;
        f.flags |= FlagExitAngle;
        f.exit_angle = int16_t(plan_.angle);
        f.style.text = uint8_t((f.style.text & ~TextRingPhone) | TextRingDrawn);
        f.junction = plan_.picture;
        f.junction.step_seq = f.step_seq;
    }

private:
    struct Plan {
        bool by_angle;                         // the phone's number was one off
        bool on, shown, done;                  // done: driven, the phone's step just lasts longer (Waze)
        int to_go;                             // metres, -1 = the phone does not say
        uint32_t seq;
        int type, phone_angle, phone_number;
        const RbRing* ring;
        const RbArm *entry, *exit;             // exit 0 = nothing to draw
        const RbRing* last_ring;               // the search before, to see the same answer twice
        const RbArm* last_entry;
        int angle, from_m, exits, searches, changed;
        uint32_t most_us;
        const char* why;                       // why nothing is drawn
        NavJunction picture;
    };
    struct Watch {
        bool on, frozen, inside;
        uint32_t since;
        Plan plan;
        const RbRing* ring;
        const RbArm* entry;
        bool before;
        double lat, lon;                       // the last place outside
    };
    RoundaboutDb db_;
    Say say_;
    uint32_t (*us_)();
    Plan plan_;
    Watch watch_;
    uint32_t last_fix_;
    unsigned shown_, right_, other_, wrong_, kept_, kept_right_;

    static bool enters(int t) { return (t >= 32 && t <= 35) || t == 30 || t == 43 || t == 45; }
    static float apart(float a, float b) { const float d = RoundaboutDb::turn(a, b); return d < 0 ? -d : d; }

    // Which way in, from one fix.
    void look(const Fix& fix, uint32_t now) {
        const int to_go = plan_.to_go;
        if (plan_.done || to_go > FromM) return;
        // Waze's own step lasts to the exit: from the roundabout on, what was found stays.
        if (plan_.ring) {
            float x, y;
            RoundaboutDb::from_centre(*plan_.ring, fix.lat, fix.lon, x, y);
            if (sqrtf(x * x + y * y) < RoundaboutDb::radius(*plan_.ring) + 25) return;
        }
        if (fix.accuracy_m > 30) { if (!plan_.ring) plan_.why = "GPS too rough"; return; }
        // the fix is about 2 s old: on by the way driven since
        const double ahead = fix.cms * 0.01 * (LateMs + int32_t(now - fix.at)) * 0.001, h = fix.deg * 0.017453292519943295;
        const double lat = fix.lat + ahead * cos(h) / 111195.0, lon = fix.lon + ahead * sin(h) / (111195.0 * cos(fix.lat * 0.017453292519943295));
        RoundaboutDb::Match m;
        memset(&m, 0, sizeof(m));
        const uint32_t t = us_ ? us_() : 0;
        const bool sure = db_.entry(lat, lon, fix.deg, float(to_go), m);
        if (us_) { const uint32_t d = us_() - t; if (d > plan_.most_us) plan_.most_us = d; }
        ++plan_.searches;
        if (!sure) {
            plan_.last_ring = 0;
            plan_.last_entry = 0;
            if (!plan_.ring) plan_.why = "no way in was clear";
            return;
        }
        const bool again = m.ring == plan_.last_ring && m.arm == plan_.last_entry;
        plan_.last_ring = m.ring;
        plan_.last_entry = m.arm;
        if (!again || (m.ring == plan_.ring && m.arm == plan_.entry)) return;
        if (plan_.ring) ++plan_.changed;
        plan_.ring = m.ring;
        plan_.entry = m.arm;
        plan_.from_m = to_go;
        choose();
    }

    // The exit the phone means, seen from the way in.
    void choose() {
        const RbArm *open[MaxExits], *every[MaxExits];
        const unsigned opens = db_.exits(*plan_.ring, *plan_.entry, false, open, MaxExits);
        const unsigned all = db_.exits(*plan_.ring, *plan_.entry, true, every, MaxExits);
        const unsigned n = unsigned(plan_.phone_number);
        plan_.exit = 0;
        plan_.by_angle = false;
        plan_.exits = int(opens);
        const bool clockwise = plan_.type == 32 || plan_.type == 33 || plan_.type == 43;
        if (plan_.type != 30 && clockwise != ((plan_.ring->flags & 1) != 0)) { plan_.why = "the other way round"; return; }
        if (!n) { plan_.why = "no exit number from the phone"; return; }
        const RbArm *a = n <= opens ? open[n - 1] : 0, *b = n <= all ? every[n - 1] : 0;
        if (!a && !b && !plan_.phone_angle) { plan_.why = "fewer exits in the base"; return; }
        if (plan_.phone_angle) {
            if (a && !agrees(*a)) a = 0;
            if (b && !agrees(*b)) b = 0;
            if (a && b && a != b && off(*b) + 5 < off(*a)) a = b;
            // The phone may count one exit more or less than the map has: then the angle decides, when only one exit fits it.
            const RbArm* one = by_angle(open, opens, n);
            if (one && one != a && one != b && (!(a || b) || off(*one) + Clearer < off(a ? *a : *b))) { a = one; plan_.by_angle = true; }
            if (!a && !b) { plan_.why = "the angle does not agree with the phone's"; return; }
        } else if (a != b) {
            plan_.why = "a service road before the exit, and no angle from the phone";
            return;
        }
        plan_.exit = a ? a : b;
        plan_.angle = RoundaboutDb::angle(*plan_.ring, *plan_.entry, *plan_.exit);
        draw(open, opens);
    }
    int off(const RbArm& e) const { return int(apart(float(RoundaboutDb::angle(*plan_.ring, *plan_.entry, e)), float(plan_.phone_angle))); }
    // The exit beside the n-th that has the phone's angle, no other one being near it; 0 = none.
    const RbArm* by_angle(const RbArm* const* open, unsigned opens, unsigned n) const {
        const RbArm* best = 0;
        int least = 360, second = 360;
        unsigned number = 0;
        for (unsigned i = 0; i < opens; ++i) {
            const int d = off(*open[i]);
            if (d < least) { second = least; least = d; best = open[i]; number = i + 1; }
            else if (d < second) second = d;
        }
        return least <= CloseDeg && second >= least + Clearer && number + 1 >= n && number <= n + 1 ? best : 0;
    }
    bool agrees(const RbArm& e) const { return off(e) <= AngleDeg; }

    void draw(const RbArm* const* open, unsigned opens) {
        NavJunction& j = plan_.picture;
        memset(&j, 0, sizeof(j));
        j.present = true;
        j.source = GeometryExternal;
        j.confidence = 90;
        j.kind = JunctionRoundabout;
        const float in = RoundaboutDb::bearing(*plan_.entry), taken = RoundaboutDb::bearing(*plan_.exit);
        for (unsigned i = 0; i < opens && j.arms < NavMaxArms; ++i) {
            const float b = RoundaboutDb::bearing(*open[i]);
            if (open[i] == plan_.exit || apart(b, taken) < 18 || apart(b, in) < 30) continue;   // hidden by the arrow or the way in
            NavArm& a = j.arm[j.arms++];
            a.heading = int16_t(RoundaboutDb::turn(0, b - in + 180));
            a.role = ArmOther;
        }
    }

    // ---- what the car really did ----

    void leave_step(uint32_t now) {
        if (watch_.on && !watch_.frozen) { watch_.plan = plan_; watch_.frozen = true; watch_.since = now; }
        plan_.on = false;
    }
    void follow(const Fix& fix, uint32_t now) {
        if (!watch_.on) {
            if (!plan_.on || plan_.done) return;
            float x, y;
            const bool near = plan_.ring ? (RoundaboutDb::from_centre(*plan_.ring, fix.lat, fix.lon, x, y),
                                            sqrtf(x * x + y * y) < RoundaboutDb::radius(*plan_.ring) + WatchM)
                                         : plan_.to_go >= 0 && plan_.to_go <= NearM && db_.around(fix.lat, fix.lon, 40) != 0;
            if (!near) return;
            memset(&watch_, 0, sizeof(watch_));
            watch_.on = true;
            watch_.since = now;
        }
        if (!watch_.frozen) watch_.plan = plan_;
        if (!watch_.inside) {
            const RbRing* r = watch_.plan.ring;
            float x, y;
            if (r) {
                RoundaboutDb::from_centre(*r, fix.lat, fix.lon, x, y);
                if (sqrtf(x * x + y * y) > RoundaboutDb::radius(*r) + 10) r = 0;
            }
            if (!r) r = db_.around(fix.lat, fix.lon, 10);
            // another one on the way there is not the phone's step yet
            if (r && r != watch_.plan.ring && !watch_.frozen && (watch_.plan.ring || watch_.plan.to_go > NearM)) return;
            if (!r) { watch_.before = true; watch_.lat = fix.lat; watch_.lon = fix.lon; return; }
            watch_.inside = true;
            watch_.ring = r;
            float beside = 0;
            if (watch_.before) {
                RoundaboutDb::from_centre(*r, watch_.lat, watch_.lon, x, y);
                watch_.entry = db_.arm_at(*r, x, y, RoundaboutDb::In, beside);
                if (beside > 15) watch_.entry = 0;
            }
            return;
        }
        float x, y;
        RoundaboutDb::from_centre(*watch_.ring, fix.lat, fix.lon, x, y);
        if (sqrtf(x * x + y * y) < RoundaboutDb::radius(*watch_.ring) + 22) return;
        float beside = 0;
        const RbArm* out = db_.arm_at(*watch_.ring, x, y, RoundaboutDb::Out, beside);
        if (!out || beside > 15) finish("left on no road of the base");
        else left(*out);
    }
    void left(const RbArm& out) {
        const Plan& p = watch_.plan;
        if (!watch_.entry) { finish("the way in was not seen"); return; }
        const RbArm* list[MaxExits];
        unsigned n = db_.exits(*watch_.ring, *watch_.entry, false, list, MaxExits), number = 0;
        for (unsigned i = 0; i < n; ++i)
            if (list[i]->place == out.place) number = i + 1;
        const int angle = RoundaboutDb::angle(*watch_.ring, *watch_.entry, out);
        const bool phone = number == unsigned(p.phone_number) && number;
        char line[200];
        if (p.exit) {
            const bool in = p.ring == watch_.ring && p.entry->place == watch_.entry->place, ex = in && p.exit->place == out.place;
            if (ex) ++right_; else if (in) ++other_; else ++wrong_;   // another exit than the phone said: the driver's choice, or a wrong picture
            if (p.shown) ++shown_;
            snprintf(line, sizeof(line), "driven: exit %u of %u, %d deg; the picture was %s", number, n, angle,
                     ex ? "RIGHT" : p.ring != watch_.ring ? "WRONG: another roundabout" : !in ? "WRONG: another way in"
                                                                                     : "for another exit: the car went another way than told, or the picture was wrong");
        } else {
            ++kept_;
            if (phone) ++kept_right_;
            snprintf(line, sizeof(line), "driven: exit %u of %u, %d deg; %s", number, n, angle, phone ? "the phone's number was right" : "the phone's number was another");
        }
        finish(line);
    }
    void finish(const char* what) {
        const Plan& p = watch_.plan;
        char plan[200], line[480];
        if (p.exit) snprintf(plan, sizeof(plan), "%s exit %d of %d, %d deg, from %d m before%s%s", p.shown ? "drew" : "would draw", p.phone_number, p.exits,
                             p.angle, p.from_m, p.by_angle ? ", by the angle, the number is not the map's" : "", p.changed ? ", changed its mind" : "");
        else snprintf(plan, sizeof(plan), "today's icon: %s", p.why ? p.why : "?");
        char phone[40];
        if (p.phone_angle) snprintf(phone, sizeof(phone), "n%d a%d", p.phone_number, p.phone_angle);
        else snprintf(phone, sizeof(phone), "n%d no angle", p.phone_number);
        snprintf(line, sizeof(line), "[AA rings] step #%u t%d %s: %s (%d searches, %u us at most); %s. So far: right %u, another exit driven %u, wrong %u, on the HUD %u, today's icon %u",
                 unsigned(p.seq), p.type, phone, plan, p.searches, unsigned(p.most_us), what, right_, other_, wrong_, shown_, kept_);
        if (say_) say_(line);
        watch_.on = false;
        if (plan_.on && plan_.seq == p.seq) { plan_.done = true; plan_.exit = 0; }
    }
};

} // namespace aa_cluster
