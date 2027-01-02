// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// cluster/video/ring_guide.hpp and roundabout_db.hpp: made-up roundabouts, driven with late GPS fixes.
#undef NDEBUG
#include <assert.h>
#include <string>
#include <unistd.h>
#include <vector>
#include "cluster/video/ring_guide.hpp"
using namespace aa_cluster;

static const double Lat = 52, Lon = 20, M = 111195, K = M * cos(Lat * M_PI / 180);
static std::vector<std::string> said;
static void say(const char* l) { said.push_back(l); printf("%s\n", l); }
static bool last_has(const char* s) { return !said.empty() && said.back().find(s) != std::string::npos; }

struct Road { int bearing; unsigned flags; };
struct Base {
    std::vector<RbRing> rings;
    std::vector<RbArm> arms;
    void add(double east, double north, float radius, const std::vector<Road>& roads) {   // roads in driving order, from 180 down
        RbRing r = {int32_t(floor((Lat + north / M) * 1e6 + .5)), int32_t(floor((Lon + east / K) * 1e6 + .5)), uint32_t(arms.size()),
                    uint16_t(radius * 62.831853f), uint8_t(roads.size()), 0};
        for (size_t i = 0; i < roads.size(); ++i) {
            const double b = roads[i].bearing * M_PI / 180;
            const RbArm a = {uint16_t(((540 - roads[i].bearing) % 360) * 65536 / 360), uint8_t(roads[i].flags), uint8_t(roads[i].bearing * 256 / 360),
                             int8_t((radius + 25) * sin(b) / 2), int8_t((radius + 25) * cos(b) / 2), int8_t((radius + 80) * sin(b) / 2), int8_t((radius + 80) * cos(b) / 2)};
            arms.push_back(a);
        }
        rings.push_back(r);
    }
    std::string save(const char* name) const {
        const std::string p = std::string("/tmp/ring_guide_") + name + ".bin";
        FILE* f = fopen(p.c_str(), "wb");
        const uint32_t h[4] = {0x3142524e, 20261229, uint32_t(rings.size()), uint32_t(arms.size())};
        fwrite(h, 1, 16, f);
        fwrite(&rings[0], 16, rings.size(), f);
        fwrite(&arms[0], 8, arms.size(), f);
        fclose(f);
        return p;
    }
};
enum { Both = 3 };

static NavVectorFields step(uint32_t seq, int type, int angle, int number, int metres) {
    NavVectorFields f;
    nav_clear(f);
    f.flags = FlagGuidance | FlagStepMetres;
    f.step_seq = f.step_key = seq;
    f.aa_type = uint8_t(type);
    f.step_m = metres;
    if (angle) { f.flags |= FlagExitAngle; f.exit_angle = int16_t(angle); }
    if (number) { f.flags |= FlagExitNumber; f.exit_number = uint8_t(number); }
    f.has_style = true;
    f.style = nav_style_default();
    return f;
}

static int given = 500;      // the phone's step comes this many metres before

// Drives from the south into a ring at the origin and out at bearing `out`, 10 m/s, fixes once a second and 2 s late,
// `off` metres beside the truth. waze: the step lasts to the exit, else to the entry. Returns whether it drew, and where.
struct Drive { bool drew; int angle, arms, from; bool to_the_end; };
static Drive drive(RingGuide& g, uint32_t& now, uint32_t seq, int type, int angle, int number, int out, float radius, bool waze, RingGuide::Mode mode, double off = 0) {
    std::vector<std::pair<double, double> > at;
    for (double d = radius + 500; d > radius; d -= 1) at.push_back(std::make_pair(0., -d));
    const int sweep = (180 - out + 360) % 360 ? (180 - out + 360) % 360 : 360;
    for (double a = 0; a < sweep; a += 57.3 / radius) at.push_back(std::make_pair(radius * sin((180 - a) * M_PI / 180), radius * cos((180 - a) * M_PI / 180)));
    const size_t exit_at = at.size();
    for (double d = radius; d < radius + 200; d += 1) at.push_back(std::make_pair(d * sin(out * M_PI / 180), d * cos(out * M_PI / 180)));
    Drive r = {false, 0, 0, 0, false};
    RingGuide::Fix fix = {0, 0, 0, 0, 0, 5};
    const size_t entry_at = size_t(500);
    for (size_t i = 0; i < at.size(); ++i, now += 100) {
        if (i % 10 == 0 && i >= 20) {
            const size_t j = i - 20, k = j + 1;
            fix.at = now | 1u;
            fix.lat = Lat + (at[j].second + off) / M;
            fix.lon = Lon + (at[j].first + off) / K;
            fix.cms = 1000;
            fix.deg = float(fmod(atan2(at[k].first - at[j].first, at[k].second - at[j].second) * 180 / M_PI + 360, 360));
        }
        const bool on = i < (waze ? exit_at : entry_at) && int(entry_at) - int(i) <= given;
        NavVectorFields f = on ? step(seq, type, angle, number, i < entry_at ? int(entry_at - i) / 10 * 10 : 0) : step(seq + 1, 8, 0, 0, 900);
        const bool draws = g.next(f, fix, mode, now);
        if (i == entry_at - 1) r.to_the_end = draws;
        if (draws) {
            g.apply(f);
            assert(f.junction.present && f.junction.step_seq == f.step_seq && (f.style.text & TextRingDrawn) && on);
            uint8_t p[MaxNavPayload];                      // it goes through the packet
            NavVectorFields back;
            const unsigned n = nav_vector_payload(p, sizeof(p), f);
            assert(n && parse_nav_vector(p, n, back) && back.junction.arms == f.junction.arms);
            if (!r.drew) r.from = f.step_m;
            r.drew = true;
            r.angle = f.exit_angle;
            r.arms = f.junction.arms;
        }
    }
    return r;
}

int main() {
    Base b;
    const Road four[] = {{180, Both}, {100, Both}, {60, Both}, {330, Both}};
    b.add(0, 0, 20, std::vector<Road>(four, four + 4));
    RingGuide g;
    g.on_line(&say);
    uint32_t now = 5000;
    // no base: nothing
    assert(!drive(g, now, 1, 35, 90, 1, 100, 20, false, RingGuide::On).drew && said.empty());
    const std::string file = b.save("four");
    assert(g.db().load(file.c_str()) && g.db().size() == 1 && g.db().date() == 20261229);
    // a damaged file does not take the good one away
    truncate(file.c_str(), 40);
    assert(!g.db().load(file.c_str()) && g.db().size() == 1);

    // Google Maps: exits 1 and 2 close together, drawn at least 100 m before, right afterwards
    Drive d = drive(g, now, 10, 35, 90, 1, 100, 20, false, RingGuide::On);
    assert(d.drew && d.angle >= 78 && d.angle <= 82 && d.arms == 2 && d.from >= 100 && last_has("drew exit 1 of 4") && last_has("RIGHT"));
    d = drive(g, now, 20, 35, 135, 2, 60, 20, false, RingGuide::On);
    assert(d.drew && d.angle >= 118 && d.angle <= 122 && last_has("RIGHT"));
    // Waze: no angle, the step lasts to the exit
    d = drive(g, now, 30, 34, 0, 3, 330, 20, true, RingGuide::On);
    assert(d.drew && d.angle >= 208 && d.angle <= 212 && last_has("RIGHT"));
    // 8 m of error
    d = drive(g, now, 40, 35, 225, 3, 330, 20, false, RingGuide::On, 6);
    assert(d.drew && last_has("RIGHT"));
    // only the log
    d = drive(g, now, 50, 35, 90, 1, 100, 20, false, RingGuide::Check);
    assert(!d.drew && last_has("would draw exit 1") && last_has("RIGHT"));
    // the car goes another way: said, not hidden
    d = drive(g, now, 60, 35, 90, 1, 330, 20, false, RingGuide::On);
    assert(d.drew && last_has("driven: exit 3") && last_has("the car went another way than told") && last_has("another exit driven 1, wrong 0"));
    // the phone's angle does not agree with that exit: today's icon
    d = drive(g, now, 70, 35, 270, 1, 100, 20, false, RingGuide::On);
    assert(!d.drew && last_has("angle does not agree"));
    // more exits than the base has; another roundabout type
    assert(!drive(g, now, 80, 34, 0, 6, 100, 20, true, RingGuide::On).drew && last_has("fewer exits"));
    assert(!drive(g, now, 90, 32, 0, 1, 100, 20, true, RingGuide::On).drew && last_has("other way round"));
    // off: silent
    const size_t lines = said.size();
    assert(!drive(g, now, 100, 35, 90, 1, 100, 20, false, RingGuide::Off).drew && said.size() == lines);

    // a service road first: Google's angle decides, without an angle today's icon stays
    Base s;
    const Road serv[] = {{180, Both}, {120, Both | RoundaboutDb::Service}, {70, Both}, {0, Both}, {270, Both}};
    s.add(0, 0, 20, std::vector<Road>(serv, serv + 5));
    RingGuide h;
    h.on_line(&say);
    assert(h.db().load(s.save("service").c_str()));
    d = drive(h, now, 1, 35, 90, 2, 70, 20, false, RingGuide::On);      // counted by the phone
    assert(d.drew && d.angle > 105 && d.angle < 115 && last_has("RIGHT"));
    d = drive(h, now, 5, 35, 90, 1, 70, 20, false, RingGuide::On);      // not counted
    assert(d.drew && last_has("RIGHT") == (d.angle > 100));
    assert(!drive(h, now, 9, 34, 0, 2, 0, 20, true, RingGuide::On).drew && last_has("service road before the exit"));

    // no GPS at all
    RingGuide::Fix none = {0, 0, 0, 0, 0, 0};
    for (int i = 0; i < 100; ++i, now += 100) assert(!h.next(step(50, 35, 90, 1, 100 - i), none, RingGuide::On, now));
    // two roundabouts 60 m apart: never the other one's picture
    Base t;
    t.add(0, 0, 14, std::vector<Road>(four, four + 4));
    const Road two[] = {{180, Both}, {90, Both}, {0, Both}};
    t.add(0, 75, 14, std::vector<Road>(two, two + 3));
    RingGuide k;
    k.on_line(&say);
    assert(k.db().load(t.save("two").c_str()));
    d = drive(k, now, 1, 35, 90, 1, 100, 14, false, RingGuide::On);
    assert(!d.drew || last_has("RIGHT"));
    // through another roundabout on the way, without a step of its own: the picture stays to the end
    Base w;
    w.add(0, -80, 14, std::vector<Road>(two, two + 3));
    w.add(0, 0, 14, std::vector<Road>(four, four + 4));
    RingGuide v;
    v.on_line(&say);
    assert(v.db().load(w.save("way").c_str()));
    d = drive(v, now, 1, 35, 90, 1, 100, 14, false, RingGuide::On);
    assert(d.drew && d.to_the_end && last_has("RIGHT"));
    // A real pair: two roundabouts 85 m apart, the step for the second one 73 m before; Google counts the car park's
    // way out, and its "90 degrees" would fit that one better than the street it means (139)
    Base q;
    const Road clock[] = {{180, Both}, {90, Both | RoundaboutDb::Service}, {41, Both}, {270, Both}}, may[] = {{180, Both}, {90, Both}, {0, Both}, {270, Both}};
    q.add(0, -85, 14, std::vector<Road>(may, may + 4));
    q.add(0, 0, 14, std::vector<Road>(clock, clock + 4));
    RingGuide z;
    z.on_line(&say);
    assert(z.db().load(q.save("pair").c_str()));
    given = 73;
    d = drive(z, now, 1, 35, 90, 2, 41, 14, false, RingGuide::On);
    given = 500;
    assert(d.drew && d.from >= 40 && d.to_the_end && d.angle >= 136 && d.angle <= 142 && last_has("RIGHT"));

    // from far away: the road leads to it (roundabout-ways.bin); a parallel road leads elsewhere
    {
        Base far;
        far.add(0, 0, 20, std::vector<Road>(four, four + 4));
        const std::string base = far.save("far"), file = "/tmp/ring_guide_ways.bin";
        RingGuide w;
        w.on_line(&say);
        assert(w.db().load(base.c_str()) && w.db().all_arms() == 4 && !w.ways().load(file.c_str() + 5, w.db()));
        struct Cell { uint32_t key, first; };
        std::vector<Cell> cells;
        std::vector<uint8_t> points;
        for (int c = -4; c <= 0; ++c) {                 // 3 km from the south, a point every 150 m, cells of 0.01 deg
            const Cell cell = {uint32_t(5200 + c) << 16 | 1333, uint32_t(points.size() / 6)};
            for (int m = 2925; m > 0; m -= 150) {
                const double north = Lat - (m + 20) / M;
                if (int(floor(north / 0.01)) != 5200 + c) continue;
                const uint8_t p[6] = {uint8_t((Lon / 0.015 - 1333) * 256), uint8_t((north / 0.01 - (5200 + c)) * 256), 0, uint8_t(m / 150), 0, 0};
                points.insert(points.end(), p, p + 6);
            }
            if (points.size() / 6 > cell.first) cells.push_back(cell);
        }
        const Cell end = {0xffffffffu, uint32_t(points.size() / 6)};
        for (int bad = 0; bad < 4; ++bad) {             // of another base; cut short; more points than 32 bits can count in bytes; good
            const Cell last = {end.key, end.first + (bad == 2 ? 1u << 31 : 0)};
            const uint32_t h[8] = {0x3157524e, bad == 0 ? 20260101u : 20261229u, 1, 4, 10000, uint32_t(cells.size()), last.first, 150};
            FILE* f = fopen(file.c_str(), "wb");
            fwrite(h, 1, 32, f);
            fwrite(&cells[0], 8, cells.size(), f);
            fwrite(&last, 8, 1, f);
            fwrite(&points[0], 1, points.size() - (bad == 1 ? 6 : 0), f);
            fclose(f);
            assert(w.ways().load(file.c_str(), w.db()) == (bad == 3));
        }
        RoundaboutWays::Hit hit[4];
        const double at = Lat - 2020 / M;
        assert(w.ways().find(w.db(), at, Lon, 0, 2000, hit, 4) == 1 && hit[0].score < 1);
        assert(!w.ways().find(w.db(), at, Lon, 180, 2000, hit, 4) && !w.ways().find(w.db(), at, Lon + 60 / K, 0, 2000, hit, 4) &&
               !w.ways().find(w.db(), at, Lon, 0, 2200, hit, 4) && !w.ways().find(w.db(), at, Lon, 0, 11000, hit, 4));
        // two fixes, then drawn from 2 km on, and a turn it does not fit is left alone
        for (int angle = 90; angle <= 270; angle += 180) {
            w.reset();
            int drawn = 0;
            for (int i = 0; i < 6; ++i, now += 1000) {
                const RingGuide::Fix x = {now | 1u, at + (i * 10 - 20) / M, Lon, 1000, 0, 5};
                drawn += w.next(step(500 + angle, 35, angle, 1, 2000 - i * 10), x, RingGuide::On, now);
            }
            assert(drawn == (angle == 90 ? 5 : 0));
        }
        // only its lanes changed (step_key stays): the drawing stays, however close
        {
            w.reset();
            for (int i = 0; i < 4; ++i, now += 1000) {
                const RingGuide::Fix x = {now | 1u, Lat - (110 - i * 10) / M, Lon, 1000, 0, 5};
                NavVectorFields f = step(700 + (i == 3), 35, 90, 1, 70 - i * 10);
                f.step_key = 700;
                assert(w.next(f, x, RingGuide::On, now) == (i > 0));
            }
        }
        // a jam of five minutes 60 m before it: still corrected and judged afterwards
        {
            w.reset();
            said.clear();
            for (int i = 0; i < 330; ++i, now += 1000) {
                const int left = i < 5 ? 110 - i * 10 : i < 305 ? 60 : 60 - (i - 305) * 10;     // to the entry, then out at 330 degrees
                const double on_road = left + 20, out = on_road < 0 ? -on_road : 0;
                const RingGuide::Fix x = {now | 1u, Lat + (on_road > 0 ? -on_road : out * cos(30 * M_PI / 180)) / M, Lon - out * sin(30 * M_PI / 180) / K, i < 5 || i >= 305 ? 1000u : 0u, out > 0 ? 330.f : 0.f, 5};
                NavVectorFields f = step(800 + (left < 0), left < 0 ? 8 : 35, 225, 3, left < 0 ? 900 : left);
                const bool on = w.next(f, x, RingGuide::On, now);
                assert(on == (i > 0 && left >= 0));
            }
            assert(last_has("RIGHT"));
        }
        // a new route after reset() knows nothing of the last one
        {
            const RingGuide::Fix here = {now | 1u, at, Lon, 1000, 0, 5}, next = {(now + 1000) | 1u, at + 10 / M, Lon, 1000, 0, 5};
            w.reset();
            w.next(step(900, 35, 90, 1, 2000), here, RingGuide::On, now);
            assert(w.next(step(900, 35, 90, 1, 1990), next, RingGuide::On, now + 1000));
            w.reset();
            assert(!w.next(step(901, 35, 90, 1, 1980), next, RingGuide::On, now + 1200));
            now += 10000;
        }
        // the phone sends the step again: the drawing stays; another road, number or distance is another maneuver
        for (int what = 0; what < 8; ++what) {          // 6, 7: without a distance for a second, then the same or another one
            w.reset();
            for (int i = 0; i < 3; ++i, now += 1000) {
                const RingGuide::Fix x = {now | 1u, at + (i * 10 - 20) / M, Lon, 1000, 0, 5};
                w.next(step(600, 35, 90, 1, 2000 - i * 10), x, RingGuide::On, now);
            }
            assert(w.drawn_exit());
            const RingGuide::Fix same = {(now - 1000) | 1u, at, Lon, 1000, 0, 5};
            NavVectorFields again = step(what == 5 ? 600 : 601, 35, 90, what == 1 ? 2 : 1, what == 2 ? 2300 : what == 3 ? 1500 : what == 5 ? 2300 : 1975);
            if (what == 4) nav_set_text(again.road, NavTextMax, "another");
            if (what >= 6) {
                NavVectorFields bare = again;
                bare.flags &= uint8_t(~FlagStepMetres);
                bare.step_m = 0;
                assert(w.next(bare, same, RingGuide::On, now));
                if (what == 7) again.step_m = 2900;
            }
            const bool on = w.next(again, same, RingGuide::On, now);
            assert(on == (what == 0 || what == 3 || what == 6));
            now += 1000;
        }
    }
    printf("[PASS] ring_guide\n");
    return 0;
}
