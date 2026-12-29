// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Road alerts from the phone (cluster/video/road_alert.hpp): the datagrams of docs/road-alerts.md, which alert is
// shown for how long, and the texts.
#undef NDEBUG
#include <assert.h>
#include <string>
#include "cluster/video/road_alert.hpp"

using namespace aa_cluster;
using namespace aa_cluster::alert;

static const char kAlert[] =
    "{\"v\":1,\"src\":\"yanosik\",\"id\":\"12345678\",\"state\":\"alert\",\"type\":\"POLICE\",\"raw_type\":\"DynamicPolice\","
    "\"dist_m\":600,\"limit\":70,\"avg_kmh\":0,\"ttl_ms\":4000,\"ts\":1734950000000}";
static const char kOpp[] =
    "{\"v\":1,\"src\":\"yanosik\",\"id\":\"87654321\",\"state\":\"opp\",\"type\":\"OPP\",\"raw_type\":\"SectionSpeedCamera\","
    "\"opp_stage\":2,\"dist_m\":3400,\"limit\":120,\"avg_kmh\":117,\"ttl_ms\":4000,\"ts\":1734950000000}";
static const char kClear[] =
    "{\"v\":1,\"src\":\"yanosik\",\"id\":\"12345678\",\"state\":\"clear\",\"type\":\"NONE\",\"dist_m\":0,\"limit\":0,"
    "\"avg_kmh\":0,\"ttl_ms\":0,\"ts\":1734950005000}";

static bool read(const std::string& s, Packet& p) { return parse(s.data(), s.size(), p); }
static std::string with(const char* base, const char* from, const char* to) {
    std::string s = base;
    const size_t at = s.find(from);
    assert(at != std::string::npos);
    return s.replace(at, strlen(from), to);
}

static void test_parse() {
    Packet p;
    assert(read(kAlert, p) && p.action == Show && p.state == AlertAhead && p.type == AlertPolice && !strcmp(p.id, "12345678"));
    assert(!strcmp(p.raw, "DynamicPolice") && p.metres == 600 && p.limit == 70 && !p.avg && !p.stage && p.ttl_ms == 4000);
    assert(p.ts == 1734950000000LL);
    assert(read(kOpp, p) && p.state == AlertSection && p.type == AlertAverageSpeed && p.stage == 2 && p.avg == 117);
    assert(read(kClear, p) && p.action == Clear && !strcmp(p.id, "12345678"));
    assert(read(with(kClear, "12345678", ""), p) && !p.id[0]);
    // another order, spaces, keys and types of a later sender
    assert(read(" { \"ts\" : 5 , \"new\" : true, \"note\":\"a\\\"b\", \"state\":\"alert\",\"type\":\"METEOR\",\"id\":\"x\",\"v\":1 }\n", p));
    assert(p.type == AlertOther && p.metres == -1 && p.ttl_ms == TtlMinMs);
    // whatever else a later sender adds, of any kind, is skipped
    assert(read(with(kAlert, "\"v\":1,", "\"v\":1,\"pos\":{\"lat\":52.1,\"n\":[1,{\"t\":\"]}\"}]},\"conf\":0.97,\"e\":-1.5E+3,\"l\":[],\"big\":99999999999999999999,"), p));
    assert(p.metres == 600 && p.limit == 70 && p.type == AlertPolice);
    assert(read(with(kAlert, "600", "600.9"), p) && p.metres == 600);
    assert(read(with(kAlert, "600", "[1]"), p) && p.metres == -1);
    // where it lies
    assert(read(kAlert, p) && p.dir_deg == -1 && !p.dir);
    static const struct { const char* deg; int dir; } kDir[] = {
        {"0", 0}, {"22", 0}, {"23", 1}, {"90", 2}, {"180", 4}, {"270", 6}, {"315", 7}, {"337", 7}, {"338", 0}, {"359", 0},
        {"360", 0}, {"-90", 0}, {"\"left\"", 0}, {"null", 0}};
    for (size_t i = 0; i < sizeof(kDir) / sizeof(kDir[0]); ++i)
        assert(read(with(kAlert, "\"v\":1,", (std::string("\"v\":1,\"dir_deg\":") + kDir[i].deg + ",").c_str()), p) && p.dir == kDir[i].dir);
    // out of range: not shown rather than wrong
    assert(read(with(kAlert, "\"limit\":70", "\"limit\":900"), p) && !p.limit);
    assert(read(with(kAlert, "\"dist_m\":600", "\"dist_m\":-7"), p) && p.metres == -1);
    assert(read(with(kAlert, "4000", "99999999"), p) && p.ttl_ms == TtlMaxMs);
    static const char* const kBad[][2] = {
        {"\"v\":1", "\"v\":2"}, {"\"v\":1,", ""}, {"\"id\":\"12345678\",", ""}, {"\"state\":\"alert\"", "\"state\":\"wait\""},
        {"\"type\":\"POLICE\",", ""}, {"600", "600."}, {"600", "6e"}, {"600", "{"}, {"600", "[\"]"}, {"600", "-"},
        {"1734950000000", "null"}, {"600", ""}, {"}", ""}, {"}", "}x"}, {"{", ""}, {"12345678", "12345678901234567890123456789012"}, {"\"v\":1,", "\"v\":1,,"}};
    for (size_t i = 0; i < sizeof(kBad) / sizeof(kBad[0]); ++i) assert(!read(with(kAlert, kBad[i][0], kBad[i][1]), p));
    // cut anywhere: refused, nothing read past the end (run with a sanitizer to see it)
    for (size_t n = 0; n + 1 < sizeof(kAlert); ++n) {
        const std::string cut(kAlert, n);
        char* exact = new char[n + 1];
        memcpy(exact, cut.data(), n);
        assert(!parse(exact, n, p));
        delete[] exact;
    }
    // any one byte changed: whatever it says, no crash and texts that end
    for (size_t i = 0; i + 1 < sizeof(kOpp); ++i)
        for (int c = 0; c < 256; ++c) {
            std::string s = kOpp;
            s[i] = char(c);
            if (read(s, p)) assert(strlen(p.id) <= IdMax && strlen(p.raw) <= RawMax && p.type < AlertTypes);
        }
    assert(!read(std::string(DatagramMax + 1, ' '), p));
}

static Packet made(const char* id, uint8_t state, int metres, int64_t ts) {
    Packet p;
    assert(read(state == AlertSection ? kOpp : kAlert, p));
    snprintf(p.id, sizeof(p.id), "%s", id);
    p.metres = metres;
    p.ts = ts;
    return p;
}

static void test_direction() {
    static const struct { int deg, dir; } kWay[] = {{10, 0}, {25, 0}, {29, 0}, {31, 1}, {20, 1}, {14, 0}, {340, 0}, {329, 7}, {-1, 0}, {180, 4}, {90, 2}};
    Slot s;
    NavVectorFields f;
    nav_clear(f);
    for (int i = 0; i < int(sizeof(kWay) / sizeof(kWay[0])); ++i) {
        Packet p = made("a", AlertAhead, 600, 1734950000000LL + i);
        p.dir_deg = int16_t(kWay[i].deg);
        p.dir = eighth(p.dir_deg);
        s.accept(p, 1000 + i);
        assert(s.current(1000 + i)->dir == kWay[i].dir);
        apply(s.current(1000 + i), f, i % 2 != 0);
        assert(f.alert_flags >> AlertDirShift == kWay[i].dir && (f.alert_flags & AlertFolded) == i % 2);
    }
    Packet p = made("a", AlertSection, 600, 1);   // in a section the distance is to its end: no arrow
    p.dir = 3;
    apply(&p, f);
    assert(!f.alert_flags);
    p.state = AlertAhead;   // nor on the way to one
    apply(&p, f);
    assert(!f.alert_flags);
    // the phone app's own packets: a patrol to the right, then the car slows down and the direction is gone
    static const char kRight[] = "{\"v\":1,\"src\":\"yanosik\",\"id\":\"7001\",\"state\":\"alert\",\"type\":\"UNMARKED\",\"raw_type\":\"UndercoverBmw\","
        "\"dist_m\":420,\"limit\":0,\"avg_kmh\":0,\"dir_deg\":90,\"ttl_ms\":4000,\"ts\":1798062473820}";
    Slot phone;
    assert(read(kRight, p) && phone.accept(p, 1000) == Slot::Started);
    apply(phone.current(1000), f);
    assert(f.alert_flags == 2 << AlertDirShift && f.alert_m == 420 && !strcmp(f.alert_text, "Unmarked BMW"));
    assert(read(with(kRight, "\"dir_deg\":90,", ""), p) && phone.accept(p, 2000) == Slot::Updated);
    apply(phone.current(2000), f);
    assert(!f.alert_flags);
}

static void test_reach() {
    Reach r;
    Packet far = made("a", AlertAhead, 6994, 1), near = made("a", AlertAhead, 2000, 1), section = made("s", AlertSection, 7531, 1);
    assert(!r.next(0, 2000) && !r.next(&far, 2000) && r.next(&far, 0));
    r.next(0, 2000);
    assert(!r.next(&far, 2000) && r.next(&near, 2000));
    near.metres = 2100;
    assert(r.next(&near, 2000));   // it stays
    Packet other = made("b", AlertAhead, 2100, 1);
    assert(!r.next(&other, 2000) && !r.next(&near, 2000));
    assert(r.next(&section, 2000));
    other.metres = -1;
    assert(r.next(&other, 2000));
    r.next(0, 2000);
    assert(!r.next(&far, 2000));
}

// A section the phone loses on the way: 24.12.2026, cleared with some 1770 m left, back 2 s later with 2694 m.
static void test_section_gap() {
    for (int wrap = 0; wrap < 2; ++wrap) {
        const uint32_t t = wrap ? 0u - 1500u : 1000u;
        const int64_t ts = 1734950000000LL;
        Slot s;
        Packet c;
        assert(read(kClear, c));
        snprintf(c.id, sizeof(c.id), "a");
        assert(s.accept(made("a", AlertSection, 1770, ts), t) == Slot::Started);
        c.ts = ts + 100;
        assert(s.accept(c, t + 100) == Slot::Held && s.current(t + 100)->metres == 1770);
        c.ts = ts + 300;
        assert(s.accept(c, t + 300) == Slot::Ignored);   // the repeated clear neither ends it nor keeps it longer
        assert(s.current(t + 2100));
        assert(s.accept(made("a", AlertSection, 2694, ts + 2100), t + 2100) == Slot::Updated && s.current(t + 2100)->metres == 2694);
        assert(s.current(t + 6000));
        // lost for good: gone after three seconds
        c.ts = ts + 2200;
        assert(s.accept(c, t + 2200) == Slot::Held && s.current(t + 5199) && !s.current(t + 5200));
        c.ts = ts + 5300;
        assert(s.accept(c, t + 5300) == Slot::Ignored);
        // the phone's own time limit is not made longer
        Packet brief = made("a", AlertSection, 1770, ts + 6000);
        brief.ttl_ms = 1000;
        assert(s.accept(brief, t + 6000) == Slot::Started);
        c.ts = ts + 6100;
        assert(s.accept(c, t + 6100) == Slot::Held && !s.current(t + 7000));
        // another alert takes over at once
        assert(s.accept(made("a", AlertSection, 900, ts + 8000), t + 8000) == Slot::Started);
        c.ts = ts + 8100;
        assert(s.accept(c, t + 8100) == Slot::Held);
        assert(s.accept(made("b", AlertAhead, 500, ts + 8200), t + 8200) == Slot::Started);
        snprintf(c.id, sizeof(c.id), "b");
        c.ts = ts + 8300;
        assert(s.accept(c, t + 8300) == Slot::Cleared && !s.current(t + 8300));   // an ordinary alert ends at once
        // and so does a section at its end
        snprintf(c.id, sizeof(c.id), "a");
        assert(s.accept(made("a", AlertSection, 300, ts + 9000), t + 9000) == Slot::Started);
        c.ts = ts + 9100;
        assert(s.accept(c, t + 9100) == Slot::Cleared);
    }
}

static void test_slot() {
    for (int wrap = 0; wrap < 2; ++wrap) {   // also across the wrap of the millisecond clock
        const uint32_t t = wrap ? 0u - 2000u : 1000u;
        const int64_t ts = 1734950000000LL;
        Slot s;
        assert(!s.current(t));
        assert(s.accept(made("a", AlertAhead, 600, ts), t) == Slot::Started && s.current(t)->metres == 600);
        assert(s.accept(made("a", AlertAhead, 550, ts + 500), t + 500) == Slot::Updated && s.current(t + 500)->metres == 550);
        // overtaken on the way: dropped, also a late alert after its own clear
        assert(s.accept(made("a", AlertAhead, 590, ts + 100), t + 600) == Slot::Late && s.current(t + 600)->metres == 550);
        // nobody renews it: gone after its time, and new again after that
        assert(s.current(t + 4499) && !s.current(t + 4500));
        assert(s.accept(made("a", AlertAhead, 300, ts + 5000), t + 5000) == Slot::Started);
        // the same section, now inside it: another mode
        assert(s.accept(made("a", AlertSection, 5000, ts + 6000), t + 6000) == Slot::Started);
        assert(s.accept(made("b", AlertAhead, 900, ts + 7000), t + 7000) == Slot::Started);
        // clear: another alert's does nothing, its own or an empty one ends it, twice is harmless
        Packet c;
        assert(read(kClear, c));
        c.ts = ts + 7100;
        strcpy(c.id, "a");
        assert(s.accept(c, t + 7100) == Slot::Ignored && s.current(t + 7100));
        strcpy(c.id, "b");
        assert(s.accept(c, t + 7200) == Slot::Cleared && !s.current(t + 7200));
        assert(s.accept(c, t + 7400) == Slot::Ignored);
        assert(s.accept(made("b", AlertAhead, 880, ts + 7050), t + 7500) == Slot::Late && !s.current(t + 7500));
        assert(s.accept(made("c", AlertAhead, 800, ts + 8000), t + 8000) == Slot::Started);
        c.id[0] = 0; c.ts = ts + 8100;
        assert(s.accept(c, t + 8100) == Slot::Cleared);
        // the phone's clock set back by more than 30 s: a new start, not a late datagram
        assert(s.accept(made("d", AlertAhead, 700, ts - 100000), t + 9000) == Slot::Started);
        s.forget();
        assert(!s.current(t + 9000));
    }
}

static void test_fold() {
    const FoldRules r = {4000, 3000, 300, 150};
    for (int wrap = 0; wrap < 2; ++wrap) {
        const uint32_t t = wrap ? 0u - 9000u : 1000u;
        Fold f;
        Packet p = made("a", AlertAhead, 900, 0);
        assert(!f.next(0, true, 400, r, t));
        // near the maneuver: the line for 4 s, then folded; an update does not open it again
        assert(!f.next(&p, true, 400, r, t) && !f.next(&p, true, 380, r, t + 3999) && f.next(&p, true, 380, r, t + 4000));
        p.metres = 600;
        assert(f.next(&p, true, 350, r, t + 6000));
        // lost for a moment: still the same alert. A new step without its distance yet: still folded, but not for long
        assert(!f.next(0, true, 350, r, t + 7000) && f.next(&p, true, 350, r, t + 8000));
        assert(f.next(&p, false, -1, r, t + 9000) && !f.next(&p, false, -1, r, t + 11000));
        // far from a maneuver it keeps the line
        assert(!f.next(&p, false, 2000, r, t + 12000) && f.next(&p, true, 450, r, t + 13000));
        // 300 m before it: back once, for 3 s
        p.metres = 300;
        assert(!f.next(&p, true, 200, r, t + 14000) && !f.next(&p, true, 180, r, t + 16999) && f.next(&p, true, 170, r, t + 17000));
        p.metres = 200;
        assert(f.next(&p, true, 160, r, t + 18000));
        // into the section: a new event; a long one too fast stays folded
        p = made("a", AlertSection, 5000, 0);
        assert(!f.next(&p, true, 400, r, t + 20000) && f.next(&p, true, 400, r, t + 24000));
        p.metres = 250; p.avg = 150;
        assert(f.next(&p, true, 400, r, t + 25000));
        // a reminder due with the maneuver close is left out, not made up for later
        p = made("b", AlertAhead, 500, 0);
        assert(!f.next(&p, true, 300, r, t + 30000) && f.next(&p, true, 200, r, t + 34000));
        p.metres = 290;
        assert(f.next(&p, true, 149, r, t + 35000) && f.next(&p, true, 450, r, t + 36000));
        // roadworks are not reminded of; an alert that starts within 300 m neither
        p = made("c", AlertAhead, 500, 0);
        p.type = AlertRoadwork;
        assert(!f.next(&p, true, 400, r, t + 40000));
        p.metres = 250;
        assert(f.next(&p, true, 400, r, t + 45000));
        p = made("d", AlertAhead, 280, 0);
        assert(!f.next(&p, true, 400, r, t + 50000));
        p.metres = 250;
        assert(f.next(&p, true, 400, r, t + 54000));
    }
}

static const char* text(const char* raw, uint8_t type, bool polish) {
    static char out[64];
    Packet p;
    memset(&p, 0, sizeof(p));
    snprintf(p.raw, sizeof(p.raw), "%s", raw);
    p.type = type;
    describe(p, polish, out, sizeof(out));
    return out;
}

static void test_texts() {
    assert(!strcmp(text("DynamicPolice", AlertPolice, true), "Policja"));
    assert(!strcmp(text("DynamicUndercover", AlertUnmarked, true), "Nieoznakowany"));
    assert(!strcmp(text("UndercoverSkoda", AlertUnmarked, true), "Nieozn. Skoda"));
    assert(!strcmp(text("UndercoverBmw", AlertUnmarked, false), "Unmarked BMW"));
    assert(!strcmp(text("UndercoverOther", AlertUnmarked, true), "Nieoznakowany"));
    assert(!strcmp(text("DynamicTrafficJam", AlertHazard, true), "Korek"));
    assert(!strcmp(text("", AlertAccident, true), "Wypadek"));
    assert(!strcmp(text("", 200, false), "Warning"));
    Packet p;
    NavVectorFields f;
    nav_clear(f);
    f.has_style = true;
    f.style = nav_style_default();
    f.style.text |= TextPolish;
    assert(read(kAlert, p));
    apply(&p, f);
    assert(f.alert_state == AlertAhead && f.alert_type == AlertPolice && f.alert_m == 600 && f.alert_limit == 70 && !strcmp(f.alert_text, "Policja"));
    apply(0, f);
    assert(!f.alert_state && f.alert_m == -1 && !f.alert_text[0]);
}

// A plate, an age, a rating: what is read, shown and for how long.
static void test_details() {
    Packet p;
    assert(read("{\"v\":1,\"id\":\"u\",\"state\":\"alert\",\"type\":\"UNMARKED\",\"raw_type\":\"UndercoverSkoda\",\"dist_m\":6984,"
                "\"model\":\"Superb\",\"color\":\"czarny\",\"plate\":\"WZ 12345\",\"ts\":1}", p));
    assert(!strcmp(p.model, "Superb") && !strcmp(p.colour, "czarny") && !strcmp(p.plate, "WZ 12345") && p.age_s == -1 && p.rating == -1);
    const DetailRules on = {true, true, true, 7000, 60, 3}, off = {false, false, false, 7000, 60, 3};
    NavVectorFields f;
    nav_clear(f);
    f.has_style = true;
    f.style = nav_style_default();
    f.style.text |= TextPolish;
    apply(&p, f); apply_details(&p, f, on, true);
    assert(!strcmp(f.alert_text, "Superb") && !strcmp(f.alert_car, "czarny") && !strcmp(f.alert_plate, "WZ 12345") && !f.alert_age[0] && !(f.alert_flags & AlertDim));
    apply(&p, f); apply_details(&p, f, on, false);      // the plate had its turn: the model beside the distance
    assert(!strcmp(f.alert_text, "Superb") && !f.alert_car[0] && !f.alert_plate[0]);
    apply(&p, f); apply_details(&p, f, off, true);
    assert(!strcmp(f.alert_text, "Nieozn. Skoda") && !f.alert_car[0] && !f.alert_plate[0]);
    p.plate[0] = 0;
    apply(&p, f); apply_details(&p, f, on, false);
    assert(!strcmp(f.alert_car, "czarny") && !f.alert_plate[0]);
    // the make alone (what Yanosik has): the words as without it, and the distance from the start
    static const struct { const char *raw, *model, *text; } kMake[] = {{"UndercoverSkoda", "Skoda", "Nieozn. Skoda"},
        {"UndercoverDrone", "Dron", "Dron policji"}, {"UndercoverMotocycle", "Motocykl", "Nieozn. motocykl"},
        {"UndercoverOther", "Cupra", "Nieozn. Cupra"}, {"UndercoverOther", "", "Nieoznakowany"}};
    for (size_t i = 0; i < sizeof(kMake) / sizeof(kMake[0]); ++i) {
        Packet m = p;
        m.colour[0] = 0;
        strcpy(m.raw, kMake[i].raw); strcpy(m.model, kMake[i].model);
        apply(&m, f); apply_details(&m, f, on, true);
        assert(!strcmp(f.alert_text, kMake[i].text) && !f.alert_plate[0] && !f.alert_car[0]);
    }
    // a plate too long is left out, not cut; a model is cut at a character
    assert(read("{\"v\":1,\"id\":\"u\",\"state\":\"alert\",\"type\":\"UNMARKED\",\"model\":\"1234567890123456789012345678901\xC5\x82\","
                "\"plate\":\"WZ 1234567890123\",\"color\":null,\"age_s\":null,\"rating\":11,\"ts\":1}", p));
    assert(strlen(p.model) == 31 && !p.plate[0] && !p.colour[0] && p.age_s == -1 && p.rating == -1);

    assert(read("{\"v\":1,\"id\":\"r\",\"state\":\"alert\",\"type\":\"ROADWORK\",\"dist_m\":900,\"age_s\":2700,\"rating\":7.5,\"ts\":1}", p));
    assert(p.age_s == 2700 && p.rating == 7 && !doubtful(p, on));
    apply(&p, f); apply_details(&p, f, on, true);
    assert(!strcmp(f.alert_text, "Roboty") && !strcmp(f.alert_age, "45 min") && !(f.alert_flags & AlertDim));
    apply(&p, f); apply_details(&p, f, off, true);
    assert(!strcmp(f.alert_text, "Roboty drogowe") && !f.alert_age[0]);
    p.age_s = 3599; assert(!doubtful(p, on));
    p.age_s = 3600; assert(doubtful(p, on) && !doubtful(p, off));
    p.age_s = -1; p.rating = 3; assert(doubtful(p, on));
    apply(&p, f); apply_details(&p, f, on, true);
    apply_details(0, f, on, true);
    assert((f.alert_flags & AlertDim) && !f.alert_age[0]);
    p.rating = 4; assert(!doubtful(p, on));
    p.rating = 0; p.state = AlertSection; assert(!doubtful(p, on));

    static const struct { int s; const char* text; } kAge[] = {{-1, ""}, {0, "1 min"}, {180, "3 min"}, {3569, "59 min"}, {3570, "1 h"},
        {5399, "2 h"}, {5300, "1 h"}, {14400, "4 h"}, {999999, ">99 h"}};
    for (size_t i = 0; i < sizeof(kAge) / sizeof(kAge[0]); ++i) {
        char out[16];
        age_text(kAge[i].s, out, sizeof(out));
        assert(!strcmp(out, kAge[i].text) && strlen(out) <= NavAlertAgeMax);
    }
    for (int wrap = 0; wrap < 2; ++wrap) {
        const uint32_t t = wrap ? 0u - 8000u : 1000u;
        Fresh fresh;
        Packet a = made("a", AlertAhead, 900, 0), b = made("b", AlertAhead, 900, 0);
        assert(!fresh.next(0, 7000, t) && fresh.next(&a, 7000, t) && fresh.next(&a, 7000, t + 6999) && !fresh.next(&a, 7000, t + 7000));
        assert(!fresh.next(0, 7000, t + 9000) && !fresh.next(&a, 7000, t + 12000));       // lost for a moment
        assert(fresh.next(&b, 7000, t + 13000) && !fresh.next(&b, 0, t + 13001));
        const FoldRules r = {4000, 3000, 300, 150};                                      // a doubtful one is not reminded of
        Fold f1, f2;
        f1.next(&a, true, 400, r, t); f2.next(&a, true, 400, r, t, true);
        a.metres = 300;
        assert(!f1.next(&a, true, 400, r, t + 5000) && f2.next(&a, true, 400, r, t + 5000, true));
    }
}

static Packet lies(const char* id, int dir, int metres) {
    Packet p = made(id, AlertAhead, metres, 0);
    p.dir_deg = int16_t(dir);
    p.dir = eighth(dir);
    return p;
}
// Drives metres at 20 m/s, looked at every 50 ms; how many of them the alert was shown.
static int drive(Passed& g, const Packet& p, int metres, uint32_t& t, int speed_cms = 2000) {
    int shown = 0;
    for (int m = 0; m < metres; ++m) { t += 50; shown += g.next(&p, speed_cms, 50, t); }
    return shown;
}

// Past a camera: 50 m more, then nothing.
static void test_passed() {
    for (int wrap = 0; wrap < 2; ++wrap) {
        uint32_t t = wrap ? 0u - 20000u : 1000u;
        Passed g;
        assert(!g.next(0, 2000, 50, t));
        assert(drive(g, lies("a", 0, 300), 300, t) == 300 && drive(g, lies("a", 90, 10), 100, t) == 100);
        int n = drive(g, lies("a", 180, 10), 200, t);
        assert(n >= 49 && n <= 51);
        // the direction unknown, to the side, or ahead but not nearer: still hidden; another alert is shown, this one stays gone
        assert(!drive(g, lies("a", -1, 200), 20, t) && !drive(g, lies("a", 90, 200), 20, t) && !drive(g, lies("a", 45, 210), 20, t));
        assert(drive(g, lies("b", 0, 900), 20, t) == 20 && !drive(g, lies("a", 180, 260), 20, t));
        assert(!g.next(0, 2000, 50, t += 60000) && !drive(g, lies("a", 180, 300), 20, t));
        // turned round: ahead and nearer
        assert(drive(g, lies("a", 0, 260), 20, t) == 20);
        n = drive(g, lies("a", 135, 10), 100, t);
        assert(n >= 49 && n <= 51);
        // standing just past it: it stays; the bend in between does not start the 50 m again
        assert(drive(g, lies("c", 180, 10), 30, t) == 30 && drive(g, lies("c", 180, 10), 400, t, 0) == 400);
        n = drive(g, lies("c", 90, 30), 60, t);
        assert(n >= 18 && n <= 21);
        // without the car's speed the phone's distance tells
        assert(drive(g, lies("d", 180, 20), 20, t, -1) == 20 && drive(g, lies("d", 180, 69), 1, t, -1) == 1 && !drive(g, lies("d", 180, 70), 5, t, -1));
        // never: a section, before one, no direction, or switched off
        Packet s = lies("e", 180, 3000);
        s.state = AlertSection; s.type = AlertAverageSpeed;
        assert(drive(g, s, 300, t) == 300);
        s.state = AlertAhead;
        assert(drive(g, s, 300, t) == 300 && drive(g, lies("f", -1, 100), 300, t) == 300);
        // nor an unmarked car: it may be driving behind
        Packet u = lies("u", 180, 40);
        u.type = AlertUnmarked;
        assert(drive(g, u, 300, t) == 300);
        const Packet b = lies("h", 180, 10);
        for (int i = 0; i < 300; ++i) assert(g.next(&b, 2000, 0, t += 50));
    }
}

int main() {
    test_parse();
    test_slot();
    test_direction();
    test_section_gap();
    test_reach();
    test_fold();
    test_texts();
    test_details();
    test_passed();
    printf("road_alert: all tests passed\n");
    return 0;
}
