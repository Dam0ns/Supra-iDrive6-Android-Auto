// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test for cluster/video/roundabout_hold.hpp: a roundabout stays on the HUD until the car has left it.
#include "cluster/video/roundabout_hold.hpp"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do { if (!(x)) { printf("%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)
using namespace aa_cluster;

static NavVectorFields step(uint32_t seq, int type, int metres, const char* road) {
    NavVectorFields f;
    nav_clear(f);
    f.flags = FlagGuidance | FlagStepMetres;
    f.step_seq = seq;
    f.aa_type = uint8_t(type);
    f.step_m = metres;
    snprintf(f.dist_text, sizeof(f.dist_text), "%d", metres);
    f.aa_unit = 1;
    nav_set_text(f.road, NavTextMax, road);
    nav_set_text(f.eta, NavDistTextMax, metres > 1000 ? "15:49" : "15:48");
    if (type == 35) { f.flags |= FlagExitAngle | FlagExitNumber; f.exit_angle = 270; f.exit_number = 2; }
    return f;
}

struct Drive {
    RoundaboutHold h;
    uint32_t now;
    float deg, way;
    bool gps, speed, on;
    NavVectorFields shown;
    explicit Drive(uint32_t t) : now(t), deg(350), way(0), gps(true), speed(true), on(true) {}
    // One second at 7 m/s, turning by d degrees, with f from the phone. True while the roundabout is held at its end.
    bool second(const NavVectorFields& f, float d) {
        bool held = false;
        deg += d;
        if (deg >= 360) deg -= 360;
        if (deg < 0) deg += 360;
        const RoundaboutHold::Fix fix = {gps ? now | 1u : 0, 700, deg};
        for (int i = 0; i < 10; ++i, now += 100) {
            shown = f;
            held = h.next(shown, on, speed ? 700 : -1, fix, now);
        }
        way += 7;
        return held;
    }
    void approach() {
        for (int m = 70; m >= 0; m -= 14) CHECK(!second(step(5, 35, m, "Lipowa"), 0));
        way = 0;
    }
};

int main() {
    const NavVectorFields far = step(6, 7, 2000, "Polna");
    for (int wrap = 0; wrap < 2; ++wrap) {
        const uint32_t t = wrap ? 0u - 9000u : 5000u;
        {   // round to the third quarter and out: held on the way, over as soon as it turns out
            Drive d(t);
            d.approach();
            CHECK(d.second(far, 20));
            CHECK(d.shown.aa_type == 35 && d.shown.exit_number == 2 && d.shown.step_m == 0 && !strcmp(d.shown.dist_text, "0"));
            CHECK(!strcmp(d.shown.road, "Lipowa") && !strcmp(d.shown.eta, "15:49") && (d.shown.route_flags & RouteHeld));
            CHECK(d.shown.step_seq == 5);
            for (int i = 0; i < 4; ++i) CHECK(d.second(far, -45));
            CHECK(!d.second(far, 30) && d.shown.aa_type == 7 && d.shown.step_m == 2000);
            CHECK(!strcmp(d.h.why(), "left it"));
            for (int i = 0; i < 5; ++i) CHECK(!d.second(far, -30));   // over is over
        }
        {   // the session ended at a roundabout, before it and in it: the next one's route shows at once
            for (int in = 0; in < 2; ++in) {
                Drive d(t);
                d.approach();
                if (in) CHECK(d.second(far, 20));
                d.h.reset();
                CHECK(!d.second(far, 20) && d.shown.aa_type == 7 && d.shown.step_m == 2000);
            }
        }
        {   // the way out keeps bending a little (27.12.): it does not wait for a straight second. Left-hand traffic: mirrored
            static const float kTurns[] = {13, 1, -14, -20, -11, 8};
            for (int left = 0; left < 2; ++left) {
                Drive d(t);
                for (int m = 70; m >= 0; m -= 14) CHECK(!d.second(step(5, left ? 33 : 35, m, "Lipowa"), 0));
                for (int i = 0; i < 6; ++i) CHECK(d.second(far, left ? -kTurns[i] : kTurns[i]) == (i < 5));
                CHECK(!strcmp(d.h.why(), "left it"));
            }
        }
        {   // the first exit: only to the right, over once it goes straight
            Drive d(t);
            d.approach();
            for (int i = 0; i < 4; ++i) CHECK(d.second(far, 22));
            CHECK(!d.second(far, 2));
        }
        {   // the phone's own "leave the roundabout" step in between, though it is close
            Drive d(t);
            d.approach();
            CHECK(d.second(step(6, 46, 40, "Lipowa"), -45) && d.shown.aa_type == 35);
            CHECK(d.second(step(6, 46, 0, "Lipowa"), -45) && d.shown.aa_type == 35);
            CHECK(d.second(step(7, 7, 900, "Polna"), -45) && d.shown.step_seq == 5);
        }
        {   // the next maneuver is close, or comes close
            Drive d(t);
            d.approach();
            CHECK(!d.second(step(6, 8, 45, "Polna"), -45) && d.shown.aa_type == 8);
            Drive e(t);
            e.approach();
            CHECK(e.second(step(6, 8, 64, "Polna"), -45));
            CHECK(!e.second(step(6, 8, 50, "Polna"), -45) && e.shown.aa_type == 8);
        }
        {   // another roundabout far on: this one first, then that one is held too
            Drive d(t);
            d.approach();
            NavVectorFields two = step(6, 35, 6000, "Polna");
            CHECK(d.second(two, -45) && d.shown.step_seq == 5);
            for (int i = 0; i < 3; ++i) CHECK(d.second(two, -45));
            CHECK(!d.second(two, 0) && d.shown.step_seq == 6);
            CHECK(!d.second(step(6, 35, 7, "Polna"), 0));
            CHECK(d.second(step(7, 7, 900, "Długa"), 0) && d.shown.step_seq == 6);
        }
        {   // the road bends on: the longest way; without GPS by the car's speed; without both by time
            for (int k = 0; k < 3; ++k) {
                Drive d(t);
                d.gps = k == 0;
                d.speed = k < 2;
                d.approach();
                int s = 0;
                while (d.second(far, -20) && s < 60) ++s;
                CHECK(s == (k == 0 ? 13 : k == 1 ? 8 : 6));
            }
        }
        {   // standing in it: no end by time
            Drive d(t);
            d.approach();
            CHECK(d.second(far, -30));
            const RoundaboutHold::Fix old = {d.now | 1u, 0, d.deg};
            for (int i = 0; i < 600; ++i, d.now += 100) { d.shown = far; CHECK(d.h.next(d.shown, true, 0, old, d.now)); }
        }
        {   // a new route long before the roundabout, the guidance over, the setting off
            Drive d(t);
            CHECK(!d.second(step(5, 35, 400, "Lipowa"), 0) && !d.second(far, 0));
            Drive e(t);
            e.approach();
            CHECK(e.second(far, -45));
            NavVectorFields none;
            nav_clear(none);
            CHECK(!e.second(none, 0) && !e.second(far, 0));
            Drive o(t);
            o.on = false;
            o.approach();
            CHECK(!o.second(far, -45));
        }
    }
    puts("roundabout hold: ok");
    return 0;
}
