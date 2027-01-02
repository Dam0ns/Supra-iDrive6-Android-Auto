// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// The car's own code (ring_guide.hpp) on made-up drives over every roundabout of the real base:
//   g++ -O2 -I milestone-7/src tools/osm-roundabouts/tests/sim_drives.cpp -o sim_drives && ./sim_drives roundabouts.bin [drives each]
// Late, wrong and lost GPS, both ways of counting service roads, roundabouts close together, an exit the map does not know.
// Judged on what is on the HUD 100, 50 and 0 m before the roundabout.
#include <stdlib.h>
#include <vector>
#include <algorithm>
#include "cluster/video/ring_guide.hpp"
#include "cluster/video/roundabout_hold.hpp"
using namespace aa_cluster;
typedef RoundaboutDb Db;

static uint32_t seed = 1;
static double rnd() { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed / 4294967296.0; }
static double gauss() { return sqrt(-2 * log(rnd() + 1e-12)) * cos(6.283185307 * rnd()); }
struct P { double x, y; };

struct Case {
    const char* name;
    double metres, late, degrees;      // GPS: standing error (sigma), seconds late, heading error
    double count_all;                  // how often the phone counts service roads and closed ones
    bool waze;                         // no angle, the step lasts to the exit
    double lost;                       // how often a fix is missing
    double unknown;                    // how often there is one more exit before ours that the base does not have
    double phone_m;                    // error of the phone's distance (sigma)
    double given;                      // the phone's step comes this many metres before
};
struct Sum { unsigned n, right, wrong, bad, none; };
static void put(Sum& s, int what, bool bad) { ++s.n; if (what > 0) ++s.right; else if (what < 0) { ++s.wrong; s.bad += bad; } else ++s.none; }
static void show(const char* name, const Sum& s) {
    const double p = s.n ? 100. / s.n : 0;
    printf("  %-22s %7u drives: right %5.1f %%, today's icon %5.1f %%, wrong %5.2f %% (clearly another direction %5.2f %%)\n", name, s.n, s.right * p, s.none * p, s.wrong * p, s.bad * p);
}

static void line(std::vector<P>& out, P a, P b) {
    const double d = hypot(b.x - a.x, b.y - a.y);
    for (double t = 0; t < d; t += 1) { const P p = {a.x + (b.x - a.x) * t / d, a.y + (b.y - a.y) * t / d}; out.push_back(p); }
}
static std::vector<P> road(const RbArm& a) {          // from the ring outwards, 450 m, bending
    std::vector<P> r;
    const P n = {a.near_x * 2., a.near_y * 2.}, f = {a.far_x * 2., a.far_y * 2.};
    line(r, n, f);
    double h = atan2(f.x - n.x, f.y - n.y), bend = 0;
    P p = f;
    for (int i = 0; i < 380; ++i) {
        if (i % 80 == 0) bend = gauss() / 350;
        h += bend;
        p.x += sin(h); p.y += cos(h);
        r.push_back(p);
    }
    return r;
}

int main(int argc, char** argv) {
    Db db;
    static RingGuide g;
    if (argc < 2 || !db.load(argv[1]) || !g.db().load(argv[1])) { puts("usage: sim_drives roundabouts.bin [drives each]"); return 2; }
    const int each = argc > 2 ? atoi(argv[2]) : 1;
    static const Case cases[] = {
        {"Google, usual GPS", 3, 2, 3, 0, false, 0, 0, 10, 1000},
        {"Google, service roads counted", 3, 2, 3, 1, false, 0, 0, 10, 1000},
        {"Google, poor GPS (10 m)", 10, 2, 6, .2, false, .1, 0, 20, 1000},
        {"Google, GPS 4 s late", 3, 4, 3, .2, false, 0, 0, 10, 1000},
        {"Google, half the fixes lost", 3, 2, 3, .2, false, .5, 0, 10, 1000},
        {"Google, an exit the map lacks", 3, 2, 3, 0, false, 0, 1, 10, 1000},
        {"Google, the step only 70 m before", 3, 2, 3, .2, false, 0, 0, 10, 70},
        {"Waze, the step only 70 m before", 3, 2, 3, .2, true, 0, 0, 10, 70},
        {"Waze, usual GPS", 3, 2, 3, 0, true, 0, 0, 10, 1000},
        {"Waze, service roads counted", 3, 2, 3, 1, true, 0, 0, 10, 1000},
        {"Waze, poor GPS (10 m)", 10, 2, 6, .2, true, .1, 0, 20, 1000},
        {"Waze, an exit the map lacks", 3, 2, 3, 0, true, 0, 1, 10, 1000},
    };
    // the rings again, to walk through them: around() finds each by its own centre
    FILE* f = fopen(argv[1], "rb");
    uint32_t h[4];
    if (!f || fread(h, 1, 16, f) != 16) return 2;
    std::vector<RbRing> rings(h[2]);
    if (fread(&rings[0], 16, h[2], f) != h[2]) return 2;
    fclose(f);
    uint32_t now = 100000, seq = 1;
    for (size_t c = 0; c < sizeof(cases) / sizeof(cases[0]); ++c) {
        const Case& k = cases[c];
        Sum at[3] = {{0, 0, 0, 0, 0}}, close = {0, 0, 0, 0, 0}, flip = {0, 0, 0, 0, 0};
        std::vector<int> from_m;
        unsigned again = 0, away_early = 0, before = 0;
        seed = 12345 + unsigned(c);
        for (size_t ri = 0; ri < rings.size(); ++ri) for (int e = 0; e < each; ++e) {
            const RbRing& r = rings[ri];
            const RbArm *in[64], *out[RingGuide::MaxExits], *every[RingGuide::MaxExits];
            unsigned ins = 0;
            const RbArm* a = db.arms(r);
            for (unsigned i = 0; i < r.arms && ins < 64; ++i) if ((a[i].flags & 1) && !(a[i].flags & 12)) in[ins++] = a + i;
            if (!ins) continue;
            const RbArm& from = *in[unsigned(rnd() * ins)];
            const unsigned outs = db.exits(r, from, false, out, RingGuide::MaxExits), all = db.exits(r, from, true, every, RingGuide::MaxExits);
            if (!outs) continue;
            unsigned pick = unsigned(rnd() * outs);
            const RbArm* to = out[pick];
            int truth = Db::angle(r, from, *to);
            if ((truth > 335 || truth < 25) && rnd() > .05) { pick = pick ? pick - 1 : 0; to = out[pick]; truth = Db::angle(r, from, *to); }   // few turn back
            unsigned number = pick + 1;
            if (rnd() < k.count_all) for (unsigned i = 0; i < all; ++i) if (every[i] == to) number = i + 1;
            if (rnd() < k.unknown) ++number;
            int said = 0;
            if (!k.waze) { // Google's angle is a rough one: 49 degrees off seen
                said = int((truth + gauss() * (rnd() < .15 ? 30 : 10)) / 45 + .5) * 45; if (said < 45) said = 45; if (said > 360) said = 360; }

            // the way driven, a metre a point
            std::vector<P> way = road(from);
            for (size_t i = 0; i < way.size() / 2; ++i) std::swap(way[i], way[way.size() - 1 - i]);
            const double q = Db::radius(r) > 3 ? Db::radius(r) : 3, s = (r.flags & 1) ? -1 : 1;
            const double a0 = atan2(double(from.near_y), double(from.near_x)), a1 = atan2(double(to->near_y), double(to->near_x)), pi = 3.14159265358979;
            double sweep = fmod(s * (a1 - a0) + 4 * pi, 2 * pi);
            const uint16_t gone = uint16_t(to->place - from.place);
            const double want = (gone ? gone / 65536. : 1) * 2 * pi;
            if (fabs(sweep - want) > pi) sweep += want > sweep ? 2 * pi : -2 * pi;
            if (sweep < .3) sweep = .3;
            const P first = {q * cos(a0), q * sin(a0)};
            const P near = way.back();
            line(way, near, first);
            const size_t entry = way.size();
            for (double t = 0; t < sweep; t += 1 / q) { const P p = {q * cos(a0 + s * t), q * sin(a0 + s * t)}; way.push_back(p); }
            const size_t leave = way.size();
            const std::vector<P> away = road(*to);
            line(way, way.back(), away[0]);
            way.insert(way.end(), away.begin(), away.begin() + 100);

            const double ex = gauss() * k.metres, ey = gauss() * k.metres, dm = gauss() * k.phone_m, fast = 9 + rnd() * 8, ck = 111195 * cos(r.lat_e6 * 1e-6 * pi / 180);
            std::vector<double> been;                 // where on the way, every 0.2 s
            for (double d = 0; d < way.size() - 2; ) {
                been.push_back(d);
                const double gap = double(entry) - d, v = gap > 0 ? (gap < 80 ? 7 + (fast - 7) * gap / 80 : fast) : d < leave ? 6 : 10;
                d += v * .2;
            }
            RingGuide::Fix fix = {0, 0, 0, 0, 0, 5};
            seq += 2; now += 200000;
            g.reset();
            RoundaboutHold hold;                      // as in bridge.cpp: the roundabout stays until the car has left it
            int came = -1, gone_at = -9999, shown = 0;
            int seen[3] = {9, 9, 9}, last = 0, flips = 0;
            bool bad[3] = {false, false, false};
            for (size_t i = 0; i < been.size(); ++i, now += 200) {
                const double d = been[i];
                if (i % 5 == 0 && i > size_t(k.late * 5) + 1 && rnd() >= k.lost) {
                    const size_t b = i - size_t(k.late * 5);
                    const size_t j = size_t(been[b]);
                    const double hd = atan2(way[j + 1].x - way[j].x, way[j + 1].y - way[j].y) * 180 / pi + gauss() * k.degrees;
                    fix.at = now | 1u;
                    fix.lat = r.lat_e6 * 1e-6 + (way[j].y + ey + gauss()) / 111195;
                    fix.lon = r.lon_e6 * 1e-6 + (way[j].x + ex + gauss()) / ck;
                    fix.cms = unsigned((been[b] - been[b - 1]) * 500);
                    fix.deg = float(fmod(hd + 720, 360));
                }
                const bool on = d < double(k.waze ? leave : entry) && double(entry) - d <= k.given;
                NavVectorFields n;
                nav_clear(n);
                n.flags = FlagGuidance | FlagStepMetres;
                n.step_seq = on ? seq : seq + 1;
                n.aa_type = uint8_t(!on ? 8 : (r.flags & 1) ? 32 : 34);
                const double left = double(entry) - d + (d < entry - 60. ? dm : dm * .3);
                n.step_m = on ? (left > 0 ? int(left) / 10 * 10 : 0) : 900;
                if (on && said) { n.flags |= FlagExitAngle; n.exit_angle = int16_t(said); }
                if (on) { n.flags |= FlagExitNumber; n.exit_number = uint8_t(number); }
                const RoundaboutHold::Fix hf = {fix.at, fix.cms, fix.deg};
                const bool held = hold.next(n, true, int((i ? been[i] - been[i - 1] : 0) * 500), hf, now);
                g.next(n, fix, RingGuide::On, now);
                if (on || held) {                     // the roundabout is on the HUD
                    if (g.drawn_exit()) { if (came < 0) came = int(entry) - int(d); if (gone_at > -9999) ++shown; gone_at = -9999; }
                    else if (came >= 0 && gone_at == -9999) gone_at = int(d) - int(entry);
                }
                int what = 0;
                bool other = false;
                if (g.drawn_exit()) {
                    const RbArm *gi = g.drawn_entry(), *go = g.drawn_exit();
                    // arms from g's own copy of the base: compared by what they hold
                    what = gi->place == from.place && gi->near_x == from.near_x && go->place == to->place && go->near_x == to->near_x ? 1 : -1;
                    if (what < 0) {
                        NavVectorFields drawn = n;
                        g.apply(drawn);
                        other = fabs(double(Db::turn(float(drawn.exit_angle), float(truth)))) > 40;
                    }
                }
                if (what && last && what != last) ++flips;
                if (what) last = what;
                const double marks[3] = {100, 50, 3};
                for (int m = 0; m < 3; ++m) if (seen[m] == 9 && double(entry) - d <= marks[m]) { seen[m] = what; bad[m] = other; }
            }
            for (int m = 0; m < 3; ++m) put(at[m], seen[m], bad[m]);
            if (came >= 0) { from_m.push_back(came); again += shown > 0; away_early += gone_at > -9999; before += gone_at > -9999 && gone_at < int(leave - entry); }
            put(flip, flips ? -1 : 1, false);
            bool pair = false;
            for (size_t o = ri; o-- > 0 && r.lat_e6 - rings[o].lat_e6 < 1400; ) pair = pair || fabs((r.lon_e6 - rings[o].lon_e6) * 1e-6 * ck) < 150;
            for (size_t o = ri + 1; o < rings.size() && rings[o].lat_e6 - r.lat_e6 < 1400; ++o) pair = pair || fabs((r.lon_e6 - rings[o].lon_e6) * 1e-6 * ck) < 150;
            if (pair) put(close, seen[2], bad[2]);
        }
        printf("%s\n", k.name);
        show("100 m before", at[0]);
        show("50 m before", at[1]);
        show("at the roundabout", at[2]);
        show("... another within 150 m", close);
        printf("  changed between right and wrong on the way: %.2f %%\n", flip.n ? 100. * flip.wrong / flip.n : 0);
        std::sort(from_m.begin(), from_m.end());
        if (const size_t t = from_m.size())
            printf("  the drawing comes %d m before (10 %% later than %d m); goes away while the roundabout is still shown: %.1f %%, in the ring %.1f %%; twice: %.2f %%\n",
                   from_m[t / 2], from_m[t / 10], 100. * away_early / t, 100. * before / t, 100. * again / t);
        fflush(stdout);
    }
    return 0;
}
