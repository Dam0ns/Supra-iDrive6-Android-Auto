// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// The alert's colour from the car's speed, and the speed that still ends an average speed section at the limit
// (alert_speed.hpp): made-up drives through a section, a datagram a second, the speed looked at every 50 ms.
#include "cluster/video/alert_speed.hpp"
#include <math.h>
#include <stdlib.h>
using namespace aa_cluster;
using namespace aa_cluster::alert;
#define CHECK(x) do { if (!(x)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)

static Packet made(const char* id, uint8_t state, uint8_t type, int limit, int metres) {
    Packet p;
    memset(&p, 0, sizeof(p));
    snprintf(p.id, sizeof(p.id), "%s", id);
    p.state = state; p.type = type; p.limit = uint16_t(limit); p.metres = metres;
    return p;
}
static int cms(double kmh) { return int(kmh / 0.036 + 0.5); }

static void test_colour() {
    const ColourRules r = {true, 0, 10}, later = {true, 5, 15}, off = {false, 0, 10};
    SpeedLevel l;
    Packet p = made("a", AlertAhead, AlertSpeedCamera, 70, 600);
    CHECK(l.next(&p, cms(50), r) == LevelCalm && l.next(&p, cms(70), r) == LevelCalm);
    CHECK(l.next(&p, cms(71), r) == LevelOver && l.next(&p, cms(70), r) == LevelOver && l.next(&p, cms(69), r) == LevelCalm);
    CHECK(l.next(&p, cms(79), r) == LevelOver && l.next(&p, cms(80), r) == LevelFast && l.next(&p, cms(79), r) == LevelFast);
    CHECK(l.next(&p, cms(78), r) == LevelOver && l.next(&p, 0, r) == LevelCalm);
    CHECK(l.next(&p, cms(75), later) == LevelCalm && l.next(&p, cms(76), later) == LevelOver && l.next(&p, cms(85), later) == LevelFast);
    CHECK(l.next(&p, -1, r) == LevelNone && l.next(&p, cms(120), off) == LevelNone && l.next(0, cms(120), r) == LevelNone);
    // another alert starts afresh, not from the last one's level
    CHECK(l.next(&p, cms(80), r) == LevelFast);
    p = made("b", AlertAhead, AlertPolice, 70, 600);
    CHECK(l.next(&p, cms(79), r) == LevelOver);
    p.limit = 0;
    CHECK(l.next(&p, cms(120), r) == LevelNone);
    p = made("c", AlertAhead, AlertAccident, 70, 600);      // not a speed check
    CHECK(l.next(&p, cms(120), r) == LevelNone);
    p = made("d", AlertSection, AlertAverageSpeed, 120, 3000);   // the average, not the speed
    CHECK(l.next(&p, cms(150), r) == LevelNone);
    p.avg = 117; CHECK(l.next(&p, cms(150), r) == LevelCalm);
    p.avg = 124; CHECK(l.next(&p, cms(90), r) == LevelOver);
    p.avg = 131; CHECK(l.next(&p, cms(90), r) == LevelFast);
}

struct Drive {
    SectionHint h;
    uint32_t now;
    int64_t ts;
    double way, total, seconds;
    int limit, phone_avg_off, phone_way_off;
    unsigned hint;
    Drive(double metres, int lim, uint32_t start) : now(start), ts(1), way(0), total(metres), seconds(0), limit(lim), phone_avg_off(0), phone_way_off(0), hint(0) {}
    double average() const { return seconds > 0 ? way / seconds * 3.6 : 0; }
    Packet section(const char* id) const {
        Packet p = made(id, AlertSection, AlertAverageSpeed, limit, int(total - way) + phone_way_off);
        p.stage = uint8_t(way < 500 ? 1 : 2);
        p.avg = uint16_t(seconds > 5 ? average() + 0.5 + phone_avg_off : 0);
        return p;
    }
    // s seconds at kmh; what: 0 nothing heard, 1 the section, 2 another alert meanwhile, 3 speed not known
    void go(int s, double kmh, int what = 1, const char* id = "s", bool stages = true) {
        Packet p;
        for (int i = 0; i < s * 20; ++i) {
            if (i % 20 == 0) {
                p = what == 2 ? made("police", AlertAhead, AlertPolice, limit, 500) : section(id);
                if (!stages) p.stage = 0;
                p.ts = ts++;
            }
            hint = h.next(what ? &p : 0, what == 3 ? -1 : cms(kmh), now);
            now += 50; way += kmh / 72; seconds += 0.05;
        }
    }
};

static void test_section() {
    for (int wrap = 0; wrap < 2; ++wrap) {
        const uint32_t t = wrap ? 0u - 60000u : 5000u;
        {   // 10 km, half of it at 124: the rest at the hint ends at the limit, never above
            Drive d(10000, 120, t);
            d.go(5, 124); CHECK(!d.hint);
            d.go(140, 124);
            CHECK(d.hint >= 114 && d.hint <= 116);
            for (int i = 0; i < 400 && d.total - d.way > 400; ++i) { const unsigned v = d.hint ? d.hint : 120; CHECK(v <= 120); d.go(1, v); }
            CHECK(d.average() <= 120.3 && d.average() > 118);
        }
        {   // within the limit: nothing to say
            Drive d(10000, 120, t);
            d.go(150, 118); CHECK(!d.hint);
        }
        {   // the start was not seen
            Drive d(10000, 120, t);
            d.way = 3000; d.seconds = 3000 / 124.0 * 3.6;
            d.go(60, 124); CHECK(!d.hint);
        }
        {   // no stages, but the alert before it came close to the start
            Drive d(10000, 120, t);
            Packet a = made("x", AlertAhead, AlertAverageSpeed, 120, 100);
            d.h.next(&a, cms(124), d.now); d.now += 1000;
            d.go(100, 124, 1, "s", false); CHECK(d.hint > 100);
            Drive e(10000, 120, t);                              // that was too long ago
            e.h.next(&a, cms(124), e.now); e.now += 1900;
            for (int i = 0; i < 10; ++i) { e.h.next(0, cms(124), e.now); e.now += 1500; }
            e.go(100, 124, 1, "s", false); CHECK(!e.hint);
        }
        {   // a patrol in between hides it, the way still counts
            Drive d(10000, 120, t);
            d.go(60, 126); d.go(15, 126, 2); CHECK(!d.hint);
            d.go(20, 126); CHECK(d.hint > 100 && d.hint < 118);
            // the speed is lost for a while: no hint for the rest of this section
            d.go(5, 126, 3); CHECK(!d.hint);
            d.go(60, 126); CHECK(!d.hint);
            // the next one, seen from its start, has one again
            Drive n(8000, 120, d.now);
            n.h = d.h; n.ts = d.ts; n.go(90, 126, 1, "n"); CHECK(n.hint > 90);
        }
        {   // the caller stood still for 3 s while a picture was sent: the hint is back; with the old limit, or longer, it ends
            Drive d(10000, 120, t);
            d.go(60, 126); CHECK(d.hint);
            const double way = 126 / 3.6;
            for (int k = 0; k < 3; ++k) {
                Drive e = d;
                const int pause = k == 2 ? 6 : 3;
                e.now += pause * 1000; e.way += way * pause; e.seconds += pause;
                if (k == 1) e.h.next(0, cms(126), e.now, 2000);
                e.go(20, 126);
                CHECK((e.hint > 0) == (k == 0));
            }
        }
        {   // the phone and the car do not agree: on the average, on the way
            Drive d(10000, 120, t);
            d.phone_avg_off = 9; d.go(100, 124); CHECK(!d.hint);
            d.phone_avg_off = 0; d.go(2, 124); CHECK(d.hint);
            d.phone_way_off = -900; d.go(2, 124); CHECK(!d.hint);
            for (int i = 0; i < 40; ++i) { d.phone_way_off += 15; d.go(1, 124); }   // it counts too slowly, no jump
            CHECK(!d.hint);
        }
        // From the drive of 24.12.2026 (the distances; the speeds are made up, above the limit).
        {   // 7531 m to the end by the phone, 8297 m driven: the hint is on the low side, never too high
            Drive d(8297, 120, t);
            d.phone_way_off = 7531 - 8297;
            bool shown = false;
            d.go(60, 126); CHECK(d.hint);
            while (d.total - d.way > 5) {
                const unsigned v = d.hint ? d.hint : 120;
                shown = shown || d.hint;
                CHECK(v <= 120);
                d.go(1, v);
            }
            CHECK(shown); CHECK(d.average() <= 120.3);
        }
        for (int id = 0; id < 2; ++id) {   // 6075 m; cleared after 2 min 17 s, back 2 s later with 2694 m instead of about 1770
            Drive d(6850, 110, t);
            d.phone_way_off = 6075 - 6850;
            const double kmh = (6075 - 1770) / 137.0 * 3.6;   // 113
            d.go(137, kmh); CHECK(d.hint > 90 && d.hint < 110);
            d.go(2, kmh, 0); CHECK(!d.hint);
            d.phone_way_off = int(2694 - (d.total - d.way));
            const char* back = id ? "again" : "s";
            d.go(5, kmh, 1, back); CHECK(!d.hint);   // not yet: is the new distance any better?
            d.go(7, kmh, 1, back); CHECK(d.hint > 95 && d.hint < 110);
            while (d.total - d.way > 5) { const unsigned v = d.hint ? d.hint : 110; d.go(1, v, 1, back); }
            CHECK(d.average() <= 110.5);             // the new distance was 150 m too long
        }
        for (int id = 0; id < 2; ++id) {   // the same through Slot, as in bridge.cpp: it keeps the old packet meanwhile
            const double speed = 113 / 3.6;
            SectionHint h;
            Slot slot;
            unsigned before = 0, first = 0;
            for (int i = 0; i < 160 * 20; ++i) {
                const uint32_t now = t + i * 50;
                const double way = i * 0.05 * speed;
                if (i % 20 == 0 && i != 138 * 20) {
                    Packet p = made(id && i > 138 * 20 ? "again" : "s", AlertSection, AlertAverageSpeed, 110, int((i > 138 * 20 ? 7000 : 6075) - way));
                    p.stage = uint8_t(way < 500 ? 1 : 2);
                    p.avg = uint16_t(i > 100 ? 113 : 0);
                    p.ts = i + 1;
                    p.ttl_ms = 10000;
                    if (i == 137 * 20) p.action = Clear;
                    CHECK((slot.accept(p, now) == Slot::Held) == (i == 137 * 20));
                }
                const unsigned hint = h.next(slot.current(now), cms(113), now);
                CHECK(slot.current(now));
                if (i == 136 * 20) before = hint;
                if (i == 142 * 20) CHECK(!hint);   // the distance has just jumped
                if (i > 142 * 20 && hint && !first) first = hint;
            }
            CHECK(before > 90 && before < 110 && first > before && first < 110);
        }
        {   // the same section without a jump: the phone counts too slowly from the start, is quiet for 3 s, then 2694 and 2569 m
            Drive d(6850, 110, t);
            const double off[] = {-775, 149, 24, 0};
            bool steady = true;
            for (int i = 0; i < 137; ++i) {
                d.phone_way_off = int(off[0] + (off[1] - off[0]) * i / 137);
                d.go(1, 113);
                if (i > 15 && !d.hint) steady = false;
            }
            CHECK(steady && d.hint < 110);
            d.go(3, 113, 0);
            d.phone_way_off = int(off[1]); d.go(1, 113); CHECK(d.hint);
            d.phone_way_off = int(off[2]); d.go(1, 113); CHECK(d.hint);
            while (d.total - d.way > 5) { const unsigned v = d.hint ? d.hint : 110; d.go(1, v); }
            CHECK(d.average() <= 110.3);
        }
        {   // back after a clear with another limit, or after a long silence: not the same any more
            Drive d(6850, 110, t);
            d.go(100, 113); CHECK(d.hint);
            d.limit = 90; d.go(60, 113); CHECK(!d.hint);
            Drive e(6850, 110, t);
            e.go(100, 113); CHECK(e.hint);
            e.go(12, 113, 0); e.go(30, 113, 1, "other"); CHECK(!e.hint);
        }
        {   // the datagrams stop but the alert is kept: the hint goes
            Drive d(10000, 120, t);
            d.go(100, 124); CHECK(d.hint);
            const Packet p = d.section("s");
            Packet q = p; q.ts = d.ts;
            CHECK(d.h.next(&q, cms(124), d.now));
            for (int i = 0; i < 6; ++i) { d.now += 900; d.hint = d.h.next(&q, cms(124), d.now); }
            CHECK(!d.hint);
        }
        {   // much too fast, little left: no crawling
            Drive d(3000, 120, t);
            d.go(55, 170); CHECK(!d.hint);
        }
        {   // the same section driven a second time
            Drive d(4000, 90, t);
            d.go(100, 100); CHECK(d.hint);
            d.go(42, 100);
            Drive n(4000, 90, d.now);
            n.h = d.h; n.ts = d.ts; n.go(5, 100); CHECK(!n.hint);
            n.go(60, 100); CHECK(n.hint > 60 && n.hint < 90);
        }
    }
}

static void test_packet() {
    NavVectorFields f, g;
    static uint8_t out[MaxNavPayload];
    nav_clear(f);
    Packet p = made("s", AlertSection, AlertAverageSpeed, 120, 3400);
    p.avg = 124;
    apply(&p, f, true);
    apply_speed(f, LevelOver, 112);
    const unsigned n = nav_vector_payload(out, sizeof(out), f);
    CHECK(n && parse_nav_vector(out, n, g) && g.alert_hint == 112 && (g.alert_flags & AlertFolded));
    CHECK((g.alert_flags & AlertLevelMask) >> AlertLevelShift == LevelOver && nav_same_picture(f, g));
    g.alert_hint = 111; CHECK(!nav_same_picture(f, g));
    p.state = AlertAhead; p.type = AlertPolice; p.dir = 7;
    apply(&p, f);
    apply_speed(f, LevelFast, 112);
    CHECK(!f.alert_hint && f.alert_flags >> AlertDirShift == 7 && !(f.alert_flags & AlertFolded));
    apply(0, f);
    apply_speed(f, LevelFast, 112);
    CHECK(!f.alert_flags && !f.alert_hint);
}

int main() {
    test_colour();
    test_section();
    test_packet();
    puts("PASS alert colour by speed, speed hint in an average speed section");
    return 0;
}
