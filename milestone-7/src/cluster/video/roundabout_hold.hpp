// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Google Maps names the next maneuver as soon as the car ENTERS a roundabout, just when the driver wants to know which
// exit to take. This keeps the roundabout on the HUD until the car has left it.
//
// Left = driven LeaveM and turned LeaveDeg since the change of step, and then straight on for a second. Way and heading
// both come from the car's GPS fixes (one a second, about 2 s late), so what they say together is true, and the delay is
// the 10 m or so the roundabout is meant to stay after its exit. On the drive of 2026-12-25 this found 7 of 8 exits, 31 to
// 84 m after the change; the eighth leaves on a road that keeps bending: MaxM ends that one.
// Sooner, for all but the first exit: the car turned CircleDeg with the roundabout and now OutDeg out of it. "Straight on"
// alone came 2 to 3 s later on most of them, as the road out keeps bending a little (drive of 2026-12-27: 5 s too long).
// Without fixes: BlindM by the car's speed, without that BlindMs.
// The next maneuver goes first when it is close. Pure logic: tests/cluster_video/test_roundabout_hold.cpp.
#pragma once
#include "nav_vector.hpp"

namespace aa_cluster {

class RoundaboutHold {
public:
    enum {
        NearM = 60,         // the roundabout's last distance: farther away the change is a new route, not the entry
        NextM = 50,         // the next maneuver this close goes first
        LeaveM = 20, LeaveDeg = 20, StraightDeg = 4, CircleDeg = 20, OutDeg = 5, MaxM = 90, BlindM = 60,
        BlindMs = 6000, FixGapMs = 3500
    };
    RoundaboutHold() : out_(0), most_(0), least_(0), circles_(false), why_("") { memset(&fix_, 0, sizeof(fix_)); reset(); }

    // One GPS fix: cm/s and the direction of travel in degrees.
    struct Fix { uint32_t at; unsigned cms; float deg; };

    void reset() { have_ = holding_ = false; }

    // f: the step to show, changed to the roundabout while that is held. on: the setting. speed_cms: the car's speed, -1 =
    // not known. fix: the newest one, at = 0 for none. True while held.
    bool next(NavVectorFields& f, bool on, int speed_cms, const Fix& fix, uint32_t now) {
        const Fix last = fix_;
        fix_ = fix;
        if (!on || !f.has(FlagGuidance)) { reset(); return false; }
        if (!holding_) {
            if (!have_ || f.step_seq == ring_.step_seq || !ring_.has(FlagStepMetres) || ring_.step_m > NearM) {
                keep(f);
                return false;
            }
            holding_ = true;
            began_ = seen_ = now;
            way_ = turned_ = blind_ = 0;
            out_ = most_ = least_ = 0;
            circles_ = false;
        } else {
            if (speed_cms > 0) blind_ += speed_cms * 0.01f * uint32_t(now - seen_) * 0.001f;
            seen_ = now;
            if (fix.at && last.at && fix.at != last.at && measure(last, fix)) return end(f, "left it");
        }
        if (!leaves(f.aa_type) && f.has(FlagStepMetres) && f.step_m <= NextM) return end(f, "the next maneuver is close");
        if (way_ >= MaxM) return end(f, "the longest way");
        if (!fix.at || int32_t(now - fix.at) > FixGapMs) {   // signed: the fix can be newer than now
            if (blind_ >= BlindM) return end(f, "the longest way, no GPS");
            if (speed_cms < 0 && uint32_t(now - began_) >= BlindMs) return end(f, "time, no GPS and no speed");
        }
        show(f);
        return true;
    }
    // Why and after how many metres the last one ended.
    const char* why() const { return why_; }
    int metres() const { return int(way_ > blind_ ? way_ : blind_); }

private:
    NavVectorFields ring_;
    bool have_, holding_;
    uint32_t began_, seen_;
    float way_, turned_, blind_;
    float out_, most_, least_;   // the turn away from the roundabout's middle since then, its highest and, circling, its lowest
    bool circles_;
    Fix fix_;
    const char* why_;

    static bool enters(int t) { return (t >= 32 && t <= 35) || t == 30 || t == 43 || t == 45; }
    static bool leaves(int t) { return t == 31 || t == 44 || t == 46; }
    void keep(const NavVectorFields& f) {
        have_ = enters(f.aa_type);
        if (have_) ring_ = f;
    }
    bool end(const NavVectorFields& f, const char* why) {
        holding_ = false;
        why_ = why;
        keep(f);
        return false;
    }
    bool measure(const Fix& a, const Fix& b) {
        const uint32_t ms = uint32_t(b.at - a.at);
        if (ms > FixGapMs) return false;
        const float s = ms * 0.001f;
        float d = b.deg - a.deg;
        while (d > 180) d -= 360;
        while (d < -180) d += 360;
        const int t = ring_.aa_type;                     // as hud_renderer.hpp maneuver_of
        const bool clockwise = t == 32 || t == 33 || t == 43 || (t == 30 && ring_.has(FlagLeftTraffic));
        out_ += clockwise ? -d : d;
        if (out_ > most_) most_ = out_;
        if (!circles_ && most_ - out_ >= CircleDeg) { circles_ = true; least_ = out_; }
        if (out_ < least_) least_ = out_;
        if (d < 0) d = -d;
        way_ += b.cms * 0.01f * s;
        turned_ += d;
        if (way_ >= LeaveM && circles_ && out_ - least_ >= OutDeg) return true;
        return way_ >= LeaveM && turned_ >= LeaveDeg && b.cms >= 100 && s >= 0.5f && d <= StraightDeg * s;
    }
    // The roundabout with nothing left to count down; the rest of the route stays today's.
    void show(NavVectorFields& f) const {
        NavVectorFields r = ring_;
        r.flags = uint8_t((r.flags & ~FlagStepSeconds) | FlagStepMetres);
        r.step_m = r.step_s = 0;
        nav_set_text(r.dist_text, NavDistTextMax, "0");
        r.aa_unit = 1;
        r.lanes = 0;
        r.next_type = r.next_number = 0;
        r.next_angle = 0;
        r.route_flags = uint8_t(f.route_flags | RouteHeld);
        r.flags2 = f.flags2;
        r.dest_m = f.dest_m;
        r.dest_s = f.dest_s;
        r.dest_unit = f.dest_unit;
        memcpy(r.dest_text, f.dest_text, sizeof(r.dest_text));
        memcpy(r.eta, f.eta, sizeof(r.eta));
        memcpy(r.address, f.address, sizeof(r.address));
        f = r;
    }
};

} // namespace aa_cluster
