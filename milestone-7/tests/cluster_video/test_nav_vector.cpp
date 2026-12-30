// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// The NavVector packet (src/cluster/video/nav_vector.hpp): round trips, the header's kind and length bounds, every
// malformed payload refused whole, UTF-8 never cut inside a character, the Stage 5 extensions and unknown ones.
#include "cluster/video/protocol.hpp"
#include "cluster/video/nav_vector_view.hpp"

#include <assert.h>
#include <stdio.h>
#include <string.h>

using namespace aa_cluster;

static NavVectorFields sample() {
    NavVectorFields f;
    nav_clear(f);
    f.flags = FlagGuidance | FlagStepMetres | FlagStepSeconds | FlagExitAngle | FlagExitNumber;
    f.flags2 = Flag2DestMetres;
    f.step_seq = 0x01020304;
    f.aa_type = 35;
    f.aa_unit = 1;
    f.exit_number = 3;
    f.exit_angle = 270;
    f.step_m = 180;
    f.step_s = 21;
    f.dest_m = 12345;
    f.oil = 925; f.coolant = -12; f.outside = NavTempNone;
    strcpy(f.road, "Aleja Marszałka Józefa Piłsudskiego");
    strcpy(f.dist_text, "180");
    strcpy(f.title, "Ząbkowska");
    f.lanes = 2;
    f.lane[0].count = 1; f.lane[0].shape[0] = 1; f.lane[0].highlighted[0] = false;
    f.lane[1].count = 2; f.lane[1].shape[0] = 1; f.lane[1].highlighted[0] = true;
    f.lane[1].shape[1] = 5; f.lane[1].highlighted[1] = true;
    return f;
}

static bool same(const NavVectorFields& a, const NavVectorFields& b) {
    return nav_same_picture(a, b) && a.step_seq == b.step_seq && a.step_s == b.step_s && a.dest_m == b.dest_m &&
           a.flags2 == b.flags2;
}

static void test_round_trip() {
    uint8_t buf[MaxNavPayload];
    NavVectorFields f = sample(), g;
    const unsigned n = nav_vector_payload(buf, sizeof(buf), f);
    assert(n > NavFixedSize);
    assert(parse_nav_vector(buf, n, g) && same(f, g));
    assert(!strcmp(g.road, "Aleja Marszałka Józefa Piłsudskiego") && g.oil == 925 && g.coolant == -12 &&
           g.outside == NavTempNone && g.lane[1].shape[1] == 5 && g.lane[1].highlighted[1]);
    // The header accepts the kind and its length bounds only.
    uint8_t h[HeaderSize];
    header(h, NavVector, 1, n, 0);
    assert(valid_header(h));
    header(h, NavVector, 1, NavFixedSize - 1, 0);
    assert(!valid_header(h));
    header(h, NavVector, 1, MaxNavPayload + 1, 0);
    assert(!valid_header(h));
    header(h, 7, 1, NavFixedSize, 0);
    assert(!valid_header(h));
}

static void test_extensions() {
    uint8_t buf[MaxNavPayload];
    NavVectorFields f = sample(), g;
    f.junction.present = true;
    f.junction.source = GeometryExternal;
    f.junction.confidence = 90;
    f.junction.kind = JunctionRoundabout;
    f.junction.step_seq = f.step_seq;
    f.junction.age_ms = 250;
    f.junction.arms = 2;
    f.junction.arm[0].heading = 180; f.junction.arm[0].role = ArmEntry; f.junction.arm[0].points = 2;
    f.junction.arm[0].x[0] = 0; f.junction.arm[0].y[0] = 20; f.junction.arm[0].x[1] = 0; f.junction.arm[0].y[1] = 127;
    f.junction.arm[1].heading = 40; f.junction.arm[1].role = ArmExit; f.junction.arm[1].points = 0;
    f.shields = 2;
    strcpy(f.shield[0], "S8");
    strcpy(f.shield[1], "625");
    const unsigned n = nav_vector_payload(buf, sizeof(buf), f);
    assert(n && parse_nav_vector(buf, n, g) && same(f, g));
    assert(g.junction.present && g.junction.age_ms == 250 && g.junction.arm[0].y[1] == 127 && !strcmp(g.shield[1], "625"));

    // An unknown extension is skipped by its length; the known ones still parse.
    uint8_t longer[MaxNavPayload];
    memcpy(longer, buf, n);
    const uint8_t unknown[] = {99, 0, 0, 3, 1, 2, 3};
    memcpy(longer + n, unknown, sizeof(unknown));
    nav_put16(longer + 38, nav_be16(buf + 38) + sizeof(unknown));
    assert(parse_nav_vector(longer, n + sizeof(unknown), g) && g.junction.present && g.shields == 2);

    // A longer fixed header from a later version: the extra fixed bytes are skipped.
    NavVectorFields plain = sample();
    const unsigned m = nav_vector_payload(buf, sizeof(buf), plain);
    uint8_t wide[MaxNavPayload];
    memcpy(wide, buf, NavFixedSize);
    memset(wide + NavFixedSize, 0xEE, 4);
    memcpy(wide + NavFixedSize + 4, buf + NavFixedSize, m - NavFixedSize);
    nav_put16(wide + 2, NavFixedSize + 4);
    assert(parse_nav_vector(wide, m + 4, g) && same(plain, g));
}

static void test_malformed() {
    uint8_t buf[MaxNavPayload], bad[MaxNavPayload];
    NavVectorFields f = sample(), g;
    f.shields = 1;
    strcpy(f.shield[0], "S8");
    const unsigned n = nav_vector_payload(buf, sizeof(buf), f);
    assert(n);
    // every truncation, and one byte too many
    for (unsigned k = 0; k < n; ++k) assert(!parse_nav_vector(buf, k, g));
    memcpy(bad, buf, n);
    bad[n] = 0;
    assert(!parse_nav_vector(bad, n + 1, g));
    assert(!parse_nav_vector(0, n, g));
    assert(!parse_nav_vector(buf, MaxNavPayload + 1, g));
#define MUTATE(offset, value)                    \
    do {                                         \
        memcpy(bad, buf, n);                     \
        bad[offset] = uint8_t(value);            \
        assert(!parse_nav_vector(bad, n, g));    \
        assert(!g.road[0] && !g.lanes);          \
    } while (0)
    MUTATE(0, 2);                  // version
    MUTATE(3, NavFixedSize - 1);   // fixed header too short
    MUTATE(2, 0x10);               // fixed header beyond the payload
    MUTATE(11, NavMaxLanes + 1);   // lane count
    MUTATE(34, NavTextMax + 1);    // road length
    MUTATE(35, NavDistTextMax + 1);
    MUTATE(36, 200);               // title length runs past the payload
    MUTATE(39, nav_be16(buf + 38) + 1);   // extension bytes
    const unsigned lanes_at = NavFixedSize + strlen(f.road) + strlen(f.dist_text) + strlen(f.title);
    MUTATE(lanes_at, NavMaxDirections + 1);   // directions in a lane
    const unsigned ext_at = n - nav_be16(buf + 38);
    MUTATE(ext_at + 3, 200);       // extension length past the end
    MUTATE(ext_at + 4, NavMaxShields + 1);
    MUTATE(ext_at + 5, NavShieldMax + 1);

    // A junction with too many arms, a bad confidence, too many points, a duplicate extension.
    NavVectorFields j = sample();
    j.junction.present = true;
    j.junction.source = GeometryExternal;
    j.junction.kind = JunctionRoundabout;
    j.junction.arms = 1;
    j.junction.arm[0].points = 1;
    const unsigned jn = nav_vector_payload(buf, sizeof(buf), j);
    const unsigned jat = jn - nav_be16(buf + 38) + 4;   // the junction's value
    memcpy(bad, buf, jn); bad[jat + 1] = 101; assert(!parse_nav_vector(bad, jn, g));
    memcpy(bad, buf, jn); bad[jat + 3] = NavMaxArms + 1; assert(!parse_nav_vector(bad, jn, g));
    memcpy(bad, buf, jn); bad[jat + 15] = NavMaxArmPoints + 1; assert(!parse_nav_vector(bad, jn, g));
    memcpy(bad, buf, jn); bad[jat + 16] = 0x80; assert(!parse_nav_vector(bad, jn, g));   // -128 is not a point
    uint8_t twice[MaxNavPayload];
    const unsigned ext = nav_be16(buf + 38);
    memcpy(twice, buf, jn);
    memcpy(twice + jn, buf + jn - ext, ext);
    nav_put16(twice + 38, 2 * ext);
    assert(!parse_nav_vector(twice, jn + ext, g));
}

static void test_bounds_on_encode() {
    uint8_t buf[MaxNavPayload];
    NavVectorFields f = sample(), g;
    // 200 two-byte letters cut to the 159-byte field: 79 whole letters, never half an "ł".
    char long_name[401];
    for (int i = 0; i < 200; ++i) memcpy(long_name + 2 * i, "\xC5\x82", 2);
    long_name[400] = 0;
    nav_set_text(f.road, NavTextMax, long_name);
    assert(strlen(f.road) == 158);
    const unsigned n = nav_vector_payload(buf, sizeof(buf), f);
    assert(n && parse_nav_vector(buf, n, g) && !strcmp(g.road, f.road));
    // too many lanes and directions are dropped, not sent
    f = sample();
    f.lanes = NavMaxLanes + 5;
    for (int i = 0; i < NavMaxLanes + 5 && i < NavMaxLanes; ++i) { f.lane[i].count = 7; f.lane[i].shape[0] = 1; }
    assert(nav_vector_payload(buf, sizeof(buf), f) && parse_nav_vector(buf, nav_vector_payload(buf, sizeof(buf), f), g));
    assert(g.lanes == NavMaxLanes && g.lane[0].count == NavMaxDirections);
    // too small an output buffer
    f = sample();
    assert(nav_vector_payload(buf, NavFixedSize, f) == 0);
}

static void test_route() {
    NavVectorFields a = sample(), g;
    uint8_t buf[MaxNavPayload];
    const unsigned without = nav_vector_payload(buf, sizeof(buf), a);
    a.route_flags = RouteSpeed; a.speed = 1530; a.next_type = 35; a.next_angle = 270; a.next_number = 3;
    a.dest_s = 2190; a.dest_unit = 3;
    strcpy(a.dest_text, "20"); strcpy(a.eta, "15:31"); strcpy(a.address, "Fabryczna 82, Łomianki");
    const unsigned n = nav_vector_payload(buf, sizeof(buf), a);
    assert(n > without && parse_nav_vector(buf, n, g) && nav_same_picture(a, g));
    assert(g.speed == 1530 && g.route_flags == RouteSpeed && g.next_type == 35 && g.next_angle == 270 && g.next_number == 3 &&
           g.dest_s == 2190 && g.dest_unit == 3 && !strcmp(g.dest_text, "20") && !strcmp(g.eta, "15:31") &&
           !strcmp(g.address, "Fabryczna 82, Łomianki"));
    for (unsigned cut = 1; cut < n; ++cut) assert(!parse_nav_vector(buf, n - cut, g));
    // a string past its limit, or past the extension's end
    uint8_t bad[MaxNavPayload];
    memcpy(bad, buf, n);
    bad[without + 4 + RouteSize] = NavDistTextMax + 1;
    assert(!parse_nav_vector(bad, n, g) && !g.dest_s);
    // seconds count by the minute, the speed by the urgency it gives
    NavVectorFields b = a;
    b.dest_s = 2205; b.speed = 1600;
    assert(nav_same_picture(a, b));
    b.dest_s = 2250;
    assert(!nav_same_picture(a, b));
    b = a; b.speed = 5000;                         // 180 m at 180 km/h: 3.6 s
    assert(nav_urgency(a, 500) == UrgencyPrepare && nav_urgency(b, 500) == UrgencyNow && !nav_same_picture(a, b));
    assert(nav_urgency(a, 100) == UrgencyFar);
    b = a; b.step_s = 4;
    assert(nav_urgency(b, 500) == UrgencyNow);
    b.step_m = 900;                                // an estimate that cannot be right
    assert(nav_urgency(b, 500) == UrgencyFar);
    b = a; b.step_m = 39;
    assert(nav_urgency(b, 500) == UrgencyNow);
    b.flags &= uint8_t(~FlagStepMetres);
    assert(nav_urgency(b, 500) == UrgencyFar);
}

static void test_status() {
    static uint8_t b[MaxNavPayload];
    static NavVectorFields f, g;
    nav_clear(f);
    f.status_egt = 6100;   // without a regeneration nothing to say: not sent
    const unsigned bare = nav_vector_payload(b, sizeof(b), f);
    assert(bare == NavFixedSize && parse_nav_vector(b, bare, g) && !nav_has_status(g) && g.status_egt == NavTempNone);
    {   // a road alert: there and back, refused when broken, a new picture only for what is seen
        NavVectorFields a = f, b;
        static uint8_t buf[4096];
        const unsigned plain = nav_vector_payload(buf, sizeof(buf), a);
        a.alert_state = AlertSection; a.alert_type = AlertAverageSpeed; a.alert_stage = 2; a.alert_flags = AlertFolded;
        a.alert_m = 3412; a.alert_limit = 120; a.alert_avg = 117; a.alert_hint = 112;
        strcpy(a.alert_text, "Odcinkowy pomiar");
        const unsigned n = nav_vector_payload(buf, sizeof(buf), a);
        assert(n == plain + 4 + AlertSize + 2 + 16 && parse_nav_vector(buf, n, b));
        assert(b.alert_state == AlertSection && b.alert_type == AlertAverageSpeed && b.alert_stage == 2 && b.alert_flags == AlertFolded && b.alert_m == 3412);
        assert(b.alert_limit == 120 && b.alert_avg == 117 && b.alert_hint == 112 && !strcmp(b.alert_text, "Odcinkowy pomiar") && nav_same_picture(a, b));
        b.alert_m = 3440;
        assert(nav_same_picture(a, b));
        b.alert_m = 3460;
        assert(!nav_same_picture(a, b));
        b = a; b.alert_avg = 118;
        assert(!nav_same_picture(a, b) && !nav_same_picture(a, f));
        b = a; b.alert_hint = 111;
        assert(!nav_same_picture(a, b));
        {   // the details: there and back, a new picture for each, every cut place refused or without them
            NavVectorFields c = a;
            strcpy(c.alert_car, "czarny"); strcpy(c.alert_plate, "WZ 12345"); strcpy(c.alert_age, "3 min");
            static uint8_t more[4096];
            const unsigned m = nav_vector_payload(more, sizeof(more), c);
            assert(m == n + 3 + 6 + 8 + 5 && parse_nav_vector(more, m, b) && nav_same_picture(b, c) && !nav_same_picture(b, a));
            assert(!strcmp(b.alert_car, "czarny") && !strcmp(b.alert_plate, "WZ 12345") && !strcmp(b.alert_age, "3 min") && b.alert_hint == 112);
            b = c; b.alert_plate[0] = 0; assert(!nav_same_picture(b, c));
            b = c; b.alert_age[0] = '4'; assert(!nav_same_picture(b, c));
            more[m - 6] = 6;     // the last text longer than the extension
            assert(!parse_nav_vector(more, m, b));
        }
        buf[n - 18] = 18;   // a text longer than the extension
        assert(!parse_nav_vector(buf, n, b));
    }
    f.status_dot = DotYellow;
    f.status_flags = StatusRegen;
    const unsigned n = nav_vector_payload(b, sizeof(b), f);
    assert(n == bare + 4 + StatusSize && parse_nav_vector(b, n, g));
    assert(g.status_dot == DotYellow && g.status_flags == StatusRegen && g.status_egt == 6100 && nav_same_picture(f, g));
    g.status_egt = 6190;                       // shown to 10 degrees
    assert(nav_same_picture(f, g));
    g.status_egt = 6200;
    assert(!nav_same_picture(f, g));
    g = f; g.status_dot = DotGreen;
    assert(!nav_same_picture(f, g));
    g = f; g.status_flags = 0;
    assert(!nav_same_picture(f, g));
    g = f; f.status_flags = g.status_flags = StatusHotOil; g.status_hot = 1210; f.status_hot = 1219;
    assert(nav_same_picture(f, g));
    g.status_hot = 1220;
    assert(!nav_same_picture(f, g));
    f.status_flags = StatusRegenSoon; f.status_load = 92;
    assert(nav_vector_payload(b, sizeof(b), f) == n && parse_nav_vector(b, n, g) && g.status_load == 92 && nav_same_picture(f, g));
    g.status_load = 95;
    assert(!nav_same_picture(f, g));
    f.has_style = true;
    f.style.cold.g = 7; f.style.warm_oil = 90; f.style.hot_oil = 130; f.style.hot_coolant = 110;
    const unsigned m = nav_vector_payload(b, sizeof(b), f);
    assert(parse_nav_vector(b, m, g) && g.status_hot == 1219 && nav_same_style(f.style, g.style) && nav_same_picture(f, g));
    f.has_style = false;
    f.status_flags = StatusRegen;
    assert(nav_vector_payload(b, sizeof(b), f) == n);
    b[n - StatusSize] = DotGreen + 1;
    assert(!parse_nav_vector(b, n, g) && !nav_has_status(g));
}

static void test_same_picture() {
    NavVectorFields a = sample(), b = sample();
    assert(nav_same_picture(a, b));
    b.step_s = 99;   // not drawn
    assert(nav_same_picture(a, b));
    b.step_m = 170;
    assert(!nav_same_picture(a, b));
    b = a; b.lane[1].highlighted[0] = false;
    assert(!nav_same_picture(a, b));
    b = a; strcpy(b.road, "Ząbkowska");
    assert(!nav_same_picture(a, b));
}

// nbt-aad's side: Android Auto's view (cluster/nav_msg.hpp) into the packet fields, bounds kept.
static void test_from_view() {
    nbt::kombinav::NavView v;
    v.aa_type = 33;
    v.road = "Aleja Marszałka Józefa Piłsudskiego";
    v.dist_text = "0,3";
    v.aa_unit = 2;
    v.has_step_m = true; v.step_m = 312;
    v.has_step_s = true; v.step_s = 40;
    v.has_dest_m = true; v.dest_m = 5000000000LL;   // clamped, not wrapped
    v.has_exit_angle = true; v.exit_angle = 270;
    v.has_exit_number = true; v.exit_number = 3;
    v.step_seq = 42;
    for (int i = 0; i < 20; ++i) {
        nbt::kombinav::AaLane lane;
        for (int d = 0; d < 6; ++d) lane.push_back(nbt::kombinav::LaneDirection(d + 1, d == 1));
        v.lanes.push_back(lane);
    }
    NavVectorFields f;
    nav_vector_from_view(v, f);
    assert(f.has(FlagGuidance) && f.has(FlagStepMetres) && f.has(FlagStepSeconds) && f.has(FlagExitAngle) &&
           f.has(FlagExitNumber) && (f.flags2 & Flag2DestMetres));
    assert(f.aa_type == 33 && f.step_m == 312 && f.step_s == 40 && f.dest_m == 0x7FFFFFFF && f.exit_angle == 270 &&
           f.exit_number == 3 && f.step_seq == 42 && !strcmp(f.road, v.road.c_str()) && !strcmp(f.dist_text, "0,3"));
    assert(f.lanes == NavMaxLanes && f.lane[0].count == NavMaxDirections && f.lane[0].shape[1] == 2 &&
           f.lane[0].highlighted[1] && !f.lane[0].highlighted[0]);
    uint8_t buf[MaxNavPayload];
    NavVectorFields g;
    assert(parse_nav_vector(buf, nav_vector_payload(buf, sizeof(buf), f), g) && nav_same_picture(f, g));
    // what the phone did not say is not sent
    v.has_exit_angle = false;
    v.has_exit_number = true; v.exit_number = 0;
    v.has_step_m = false;
    nav_vector_from_view(v, f);
    assert(!f.has(FlagExitAngle) && !f.has(FlagExitNumber) && !f.has(FlagStepMetres));
    v.has_exit_angle = true; v.exit_angle = 400;   // out of range
    nav_vector_from_view(v, f);
    assert(!f.has(FlagExitAngle));
    // a new step before its first position (the car logs show "0 m" then): no distance, the step itself is kept
    v.has_step_m = true; v.step_m = 0;
    v.pos_seq = v.step_pos_seq = 9;
    nav_vector_from_view(v, f);
    assert(!f.has(FlagStepMetres) && !f.has(FlagStepSeconds) && !f.dist_text[0] && f.aa_type == 33);
    v.pos_seq = 10;   // its position came
    nav_vector_from_view(v, f);
    assert(f.has(FlagStepMetres) && !strcmp(f.dist_text, "0,3"));
    v.dest_s = 400; v.eta = "15:31"; v.dest_text = "3,1"; v.dest_unit = 3; v.address = "Fabryczna 82"; v.next_type = 8;
    v.next_angle = 999;
    nav_vector_from_view(v, f);
    assert(f.dest_s == 400 && !strcmp(f.eta, "15:31") && !strcmp(f.dest_text, "3,1") && f.dest_unit == 3 &&
           !strcmp(f.address, "Fabryczna 82") && f.next_type == 8 && !f.next_angle);
    // the step's message family, for the debug line
    v.api = 1;
    nav_vector_from_view(v, f);
    assert(f.aa_api == NavApiState);
}

static void test_idle() {
    uint8_t buf[MaxNavPayload];
    NavVectorFields f, back;
    nav_clear(f);
    unsigned n = nav_vector_payload(buf, sizeof(buf), f);
    assert(n && parse_nav_vector(buf, n, back) && back.idle_view == IdleNone);
    f.idle_view = IdleTrack;
    strcpy(f.title, "Nights");
    strcpy(f.idle_artist, "Frank Ocean");
    n = nav_vector_payload(buf, sizeof(buf), f);
    assert(n && parse_nav_vector(buf, n, back) && back.idle_view == IdleTrack && !strcmp(back.idle_artist, "Frank Ocean"));
    assert(nav_same_picture(f, back));
    back.idle_view = IdleQuiet;
    assert(!nav_same_picture(f, back));
    for (unsigned cut = 1; cut < n; ++cut) assert(!parse_nav_vector(buf, cut, back));
    buf[n - 13] = IdleViews;                             // the view, before the length and the 11 bytes of the artist
    assert(!parse_nav_vector(buf, n, back));
}

int main() {
    test_idle();
    test_status();
    test_from_view();
    test_round_trip();
    test_extensions();
    test_malformed();
    test_bounds_on_encode();
    test_same_picture();
    test_route();
    printf("nav_vector: all tests passed\n");
    return 0;
}
