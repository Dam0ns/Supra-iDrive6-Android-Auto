// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// The car's own code on the long way to a roundabout: roundabouts.bin roundabout-ways.bin routes.txt
//   g++ -O2 -I milestone-7/src tools/osm-roundabouts/tests/far_drives.cpp -o far_drives
// routes.txt: "S entry-arm exit-arm phone's-angle exit-number points", then a point every 5 m up to the way in ("lat lon").
#include <vector>
#include "cluster/video/ring_guide.hpp"
using namespace aa_cluster;
static uint32_t seed = 7;
static double rnd() { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed / 4294967296.0; }
static double gauss() { return sqrt(-2 * log(rnd() + 1e-12)) * cos(6.283185307 * rnd()); }
struct Case { const char* name; double gps, percent, metres; bool waze; };
int main(int argc, char** argv) {
    static RingGuide g;
    if (argc != 4 || !g.db().load(argv[1]) || !g.ways().load(argv[2], g.db())) { puts("no base"); return 2; }
    static const Case cases[] = {{"Google, usual", 4, .4, 10, false}, {"Google, GPS 12 m", 12, .4, 10, false}, {"Google, distance 1 % off", 4, 1, 15, false},
                                 {"Google, distance 2 % off", 4, 2, 30, false}, {"Waze", 4, .4, 10, true}};
    static const int marks[] = {10000, 5000, 3000, 2000, 1000, 500, 300, 100, 10};
    for (size_t c = 0; c < sizeof(cases) / sizeof(cases[0]); ++c) {
        const Case& k = cases[c];
        FILE* f = fopen(argv[3], "r");
        unsigned all[9] = {0}, right[9] = {0}, wrong[9] = {0}, drives = 0, changes = 0, lost = 0, early = 0;
        int in, out, angle, number, n;
        uint32_t now = 100000, seq = 1;
        while (f && fscanf(f, " S %d %d %d %d %d", &in, &out, &angle, &number, &n) == 5) {
            std::vector<double> lat(n), lon(n);
            for (int i = 0; i < n; ++i) if (fscanf(f, "%lf %lf", &lat[i], &lon[i]) != 2) return 2;
            if (n < 30) continue;
            const RbRing* ring; const RbArm *entry, *leave;
            g.db().by_number(in, ring, entry);
            g.db().by_number(out, ring, leave);
            ++drives;
            now += 200000;
            g.reset();
            const double scale = 1 + gauss() * k.percent / 100, shift = gauss() * k.metres, ex = gauss() * k.gps, ey = gauss() * k.gps, ck = 111195 * cos(lat[0] * .01745329252);
            const RbArm* was = 0;
            unsigned moved = 0, first = 0, sec = 0;
            size_t m = 0;
            RingGuide::Fix x = {0, 0, 0, 0, 0, 5};
            while (m < 9 && marks[m] > n * 5) ++m;
            const double total = n * 5.;
            for (double d = 0; d < total - 5; ++sec, now += 1000) {
                const double left = total - d, v = left < 100 ? 8 : left < 400 ? 13 : 20;
                const double late = d - 2 * v;                 // 2 s behind
                if (late > 5) {
                    const size_t i = size_t(late / 5), j = i + 1 < size_t(n) ? i + 1 : i;
                    x.at = now | 1u;
                    x.lat = lat[i] + (ey + gauss()) / 111195;
                    x.lon = lon[i] + (ex + gauss()) / ck;
                    x.cms = unsigned(v * 100);
                    x.deg = float(fmod(atan2((lon[j] - lon[j - 1]) * ck, (lat[j] - lat[j - 1]) * 111195) * 57.29578 + gauss() * 3 + 360, 360));
                }
                NavVectorFields s;
                nav_clear(s);
                s.flags = FlagGuidance | FlagStepMetres | FlagExitNumber;
                if (!k.waze) { s.flags |= FlagExitAngle; s.exit_angle = int16_t(angle); }
                s.aa_type = 34;
                s.step_seq = seq + (left < 4890);               // Google Maps sends the step again there
                s.exit_number = uint8_t(number);
                s.step_m = int(left * scale + shift * (left > 200 ? 1 : left / 200));
                if (s.step_m < 0) s.step_m = 0;
                g.next(s, x, RingGuide::On, now);
                const RbArm* e = g.drawn_exit();
                if (e && !first) { first = 1; early += sec <= 6; }
                if (was && e != was) ++moved;
                if (was && !e) ++lost;
                was = e;
                const bool good = e && g.drawn_entry()->place == entry->place && e->place == leave->place && g.db().same_ring(*g.drawn_entry(), *entry);
                if (d >= 200)                                  // 10 s after the last maneuver
                    for (; m < 9 && left <= marks[m]; ++m) { ++all[m]; if (good) ++right[m]; else if (e) ++wrong[m]; }
                d += v;
            }
            changes += moved > 0;
            seq += 2;
        }
        if (f) fclose(f);
        printf("%s: %u drives, drawn within 6 s of the step: %.1f %%, the drawing changed later: %.2f %%, went away: %u\n", k.name, drives, 100. * early / drives, 100. * changes / drives, lost);
        for (int m = 0; m < 9; ++m)
            if (all[m]) printf("  %5d m before: %4u drives, right %5.1f %%, wrong %.2f %%, phone's icon %.1f %%\n", marks[m], all[m], 100. * right[m] / all[m], 100. * wrong[m] / all[m],
                               100. * (all[m] - right[m] - wrong[m]) / all[m]);
    }
    return 0;
}
