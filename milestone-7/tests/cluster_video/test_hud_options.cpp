// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// hud-vector.conf (src/cluster/video/hud_options.hpp): defaults, every key, profiles on top of the default lines,
// the chosen profile and the cycle, comments and colours, bad lines counted and skipped, and the Style extension
// carrying it all to the player (nav_vector.hpp).
#include "cluster/video/hud_idle.hpp"
#include "cluster/video/hud_menu.hpp"
#include "cluster/video/hud_options.hpp"
#include "cluster/video/hud_simulation.hpp"

#include <assert.h>
#include <stdio.h>
#include <string.h>

using namespace aa_cluster;
using namespace aa_cluster::hud;

static HudOptions o;

static void parse(const char* text) {
    hud_options_reset(o, 0, 255);
    hud_options_parse(o, text, strlen(text));
}

static void test_defaults() {
    parse("");
    assert(o.vector == -1 && o.errors == 0 && o.count == 0 && o.cycles == 0);
    const HudProfile p = hud_active(o, 0);
    NavStyle expected = nav_style_default();
    snprintf(expected.label, sizeof(expected.label), "default");
    expected.parts = PartsFramed;   // this line's default look
    assert(!strcmp(p.name, "default") && nav_same_style(p.style, expected));
    assert(!(p.style.show & ShowLabel) && !(p.style.show & ShowDebug));
    assert(!hud_vector_on(o, false) && hud_vector_on(o, true));
    hud_options_reset(o, 20000, 128);   // nbt-aad.env's distance and alpha are the defaults
    assert(o.base.cruise_m == 20000 && o.base.style.alpha == 128);
}

static void test_frames() {   // raw map pictures to USB: off unless asked for, not a profile's key
    parse("");
    assert(!o.frames);
    parse("frames = on\n[big]\nline = 140\n");
    assert(o.frames && !o.errors);
    assert(!o.alerts);
    parse("alerts = on\n");   // the phone's road alerts: the same
    assert(o.alerts && !o.errors && hud_option_on(o, "alerts", false));
    assert(o.alert_show_s == 4 && o.alert_remind_m == 300 && o.alert_remind_s == 3 && o.alert_quiet_m == 150);
    assert(!o.alert_from_m);
    parse("alert_from_m = 2000\n");
    assert(!o.errors && o.alert_from_m == 2000 && o.alert_hint_gap == 5 && (o.base.style.text & TextFastCard));
    parse("fast_card = off\nalert_hint_gap = 2\n");
    assert(!o.errors && o.alert_hint_gap == 2 && !(o.base.style.text & TextFastCard));
    assert(o.roundabout_hold && !(o.base.style.text & (TextRingPhone | TextRingDrawn)));
    parse("roundabout = drawn\nroundabout_hold = off\n[a]\nroundabout = phone\n[b]\nroundabout = color\n");
    assert(!o.errors && !o.roundabout_hold && (o.base.style.text & TextRingDrawn));
    assert((o.profiles[0].style.text & (TextRingPhone | TextRingDrawn)) == TextRingPhone);
    assert(!(o.profiles[1].style.text & (TextRingPhone | TextRingDrawn)));
    parse("roundabout = red\n");
    assert(o.errors == 1);
    parse("");
    assert(o.alert_passed_m == 50);
    parse("alert_passed_m = 0\n");
    assert(!o.errors && !o.alert_passed_m);
    parse("");
    assert(o.alert_car && o.alert_age && o.alert_dim && o.alert_car_s == 7 && o.alert_dim_min == 60 && o.alert_dim_rating == 3);
    parse("alert_car = off\nalert_age = off\nalert_dim = off\nalert_car_s = 0\nalert_dim_min = 90\nalert_dim_rating = 0\n");
    assert(!o.errors && !o.alert_car && !o.alert_age && !o.alert_dim && !o.alert_car_s && o.alert_dim_min == 90 && !o.alert_dim_rating);
    parse("alert_show_s = 0\nalert_remind_m = 500\nalert_remind_s = 5\nalert_quiet_m = 0\n");
    assert(!o.errors && !o.alert_show_s && o.alert_remind_m == 500 && o.alert_remind_s == 5 && !o.alert_quiet_m);
    parse("alert_show_s = 601\nalert_remind_s = 0\nalert_x = 1\n[big]\nalert_show_s = 2\n");
    assert(o.errors == 4 && o.alert_show_s == 4 && o.alert_remind_s == 3);
    parse("[big]\nalerts = on\n");
    assert(!o.alerts && o.errors == 1);
    parse("[big]\nframes = on\n");
    assert(!o.frames && o.errors == 1);
}

static void test_keys() {
    parse("vector = on\n"
          "cruise_km = 20\n"
          "alpha=0\n"
          "line = 140   # thicker\n"
          "text = 80\n"
          "entry = 0\n"
          "bar_m = 1000\n"
          "lanes = off\nbar = no\nroad = 0\nexit_number = false\nother_exits = off\nunit = off\n"
          "debug = on\nlabel = yes\n"
          "cruise_maneuver = off\ncruise_temps = off\ncruise_title = off\ncruise_road = on\n"
          "primary = #00ff00\naccent = FF0000\nmuted=101010\n");
    assert(o.errors == 0);
    assert(o.vector == 1 && hud_vector_on(o, false));
    const NavStyle& s = o.base.style;
    assert(o.base.cruise_m == 20000 && s.alpha == 0 && s.line_pct == 140 && s.text_pct == 80 && s.entry == 0 &&
           s.bar_m == 1000);
    assert(s.show == (ShowDebug | ShowLabel) && s.cruise == (CruiseRoad | PageRoute | PageNext | PageShields | CruiseAuto));
    assert(s.primary.r == 0 && s.primary.g == 255 && s.primary.b == 0 && s.accent.r == 255 && s.accent.g == 0 &&
           s.muted.b == 16);
    assert(nav_style_valid(s));
    // a far cruise card without temperatures needs no temperature reader; the car's status and the idle pages do
    assert(hud_wants_temps(o, false));
    o.base.status = false;
    o.base.idle = HudIdleMap;
    for (unsigned i = 0; i < o.count; ++i) { o.profiles[i].status = false; o.profiles[i].idle = HudIdleMap; }
    assert(!hud_wants_temps(o, false));
    parse("vector = on\ncruise_temps = off\n");
    assert(o.base.status && o.base.style.warm_oil == 80 && hud_wants_temps(o, false));   // the warm-up dot needs it too
    parse("vector = on\ncruise_temps = off\nstatus = off\nidle = map\nwarm_oil = 90\n");
    assert(!o.errors && !o.base.status && o.base.style.warm_oil == 90 && !hud_wants_temps(o, false));
    parse("hot_oil = 125\nhot_coolant = 110\ncold = ff4030\ncruise_when = always\ncruise_ice = off\n");
    assert(!o.errors && o.base.style.hot_oil == 125 && o.base.style.hot_coolant == 110 && o.base.style.cold.r == 255 &&
           !(o.base.style.cruise & CruiseAuto) && !o.base.cruise_ice);
    parse("hot_oil = 110\nhot_coolant = 90\ncold = red\ncruise_when = never\n");
    assert(o.errors == 4 && (o.base.style.cruise & CruiseAuto) && o.base.cruise_ice);
    parse("warm_gearbox = 55\n");
    assert(!o.errors && o.base.style.warm_gearbox == 55);
    parse("warm_gearbox = 80\nwarm_gearbox = 10\n");
    assert(o.errors == 2 && o.base.style.warm_gearbox == 40);
    parse("warm_oil = 60\nstatus = 2\n");
    assert(o.errors == 2 && o.base.status && o.base.style.warm_oil == 80);
    parse("vector = on\ncruise_m = 5000\n");
    assert(hud_wants_temps(o, false));
    parse("vector = off\ncruise_m = 5000\n");
    assert(!hud_wants_temps(o, true));
    parse("cruise_m = 5000\n");
    assert(hud_wants_temps(o, true) && !hud_wants_temps(o, false));
}

static void test_bad_lines() {
    parse("line = 20\n"          // out of range
          "text = big\n"         // not a number
          "accent = #ffa6\n"     // short colour
          "nonsense = 1\n"
          "no equals sign\n"
          "[]\n"
          "entry = 26\n"
          "lanes = maybe\n"
          "line = 120\n");       // still read after the bad ones
    assert(o.errors == 8 && o.base.style.line_pct == 120);
    assert(!strncmp(o.first_error, "line 1:", 7));
    // global keys only above the first profile
    parse("[a]\nvector = on\nprofile = a\n");
    assert(o.errors == 2 && o.vector == -1 && !o.profile[0]);
    // more than 8 profiles: the rest is skipped, not mixed into the last one
    parse("[a]\n[b]\n[c]\n[d]\n[e]\n[f]\n[g]\n[h]\n[i]\nline = 150\n");
    assert(o.count == 8 && o.errors == 1 && o.profiles[7].style.line_pct == 100);
    // a file without a newline at the end, Windows line ends
    parse("line = 60\r\ntext = 60");
    assert(o.errors == 0 && o.base.style.line_pct == 60 && o.base.style.text_pct == 60);
}

static void test_profiles() {
    parse("line = 120\n"
          "accent = 00aaff\n"
          "[big]\n"
          "line = 160\n"
          "[debug]\n"
          "debug = on\n"
          "label = off\n");
    assert(o.count == 2 && o.errors == 0);
    // a profile starts from the default lines
    assert(o.profiles[0].style.line_pct == 160 && o.profiles[0].style.accent.b == 255);
    assert(o.profiles[1].style.line_pct == 120 && (o.profiles[1].style.show & ShowDebug));
    // none chosen: the default lines, no label
    HudProfile p = hud_active(o, 0);
    assert(!strcmp(p.name, "default") && p.style.line_pct == 120 && !(p.style.show & ShowLabel));
    // chosen by name; an unknown name counts as the default
    strcpy(o.profile, "big");
    p = hud_active(o, 0);
    assert(!strcmp(p.style.label, "big") && p.style.line_pct == 160 && !(p.style.show & ShowLabel));
    strcpy(o.profile, "nope");
    assert(hud_active(o, 0).style.line_pct == 120);
}

static void test_cycle() {
    parse("cycle = default, big ,debug\n"
          "cycle_s = 5\n"
          "[big]\nline = 160\n"
          "[debug]\ndebug = on\nlabel = off\n");
    assert(o.errors == 0 && o.cycles == 3 && o.cycle_s == 5);
    HudProfile p = hud_active(o, 0);
    assert(!strcmp(p.style.label, "default") && (p.style.show & ShowLabel));   // the label on while cycling
    p = hud_active(o, 5000);
    assert(!strcmp(p.style.label, "big") && p.style.line_pct == 160 && (p.style.show & ShowLabel));
    p = hud_active(o, 10000);
    assert(!strcmp(p.style.label, "debug") && !(p.style.show & ShowLabel));    // unless the profile says off
    p = hud_active(o, 15000);
    assert(!strcmp(p.style.label, "default"));
    parse("cycle_s = 1\n");   // too short
    assert(o.errors == 1 && o.cycle_s == HudCycleDefaultS);
}

static void test_style_packet() {
    parse("[x]\nline = 150\ntext = 70\nentry = 9\nicon = 80\nroad_y = 110\nbar_m = 2000\nalpha = 40\naccent = 112233\ndebug = on\n");
    NavVectorFields f, g;
    nav_clear(f);
    f.flags = FlagGuidance;
    f.aa_api = NavApiState;
    f.has_style = true;
    strcpy(o.profile, "x");
    f.style = hud_active(o, 0).style;
    static uint8_t buf[MaxNavPayload];
    const unsigned n = nav_vector_payload(buf, sizeof(buf), f);
    assert(n > NavFixedSize && parse_nav_vector(buf, n, g));
    assert(g.has_style && nav_same_style(f.style, g.style) && g.aa_api == NavApiState && nav_same_picture(f, g));
    assert(g.style.line_pct == 150 && g.style.accent.g == 0x22 && !strcmp(g.style.label, "x"));
    // a different style is a different picture
    g.style.line_pct = 151;
    assert(!nav_same_picture(f, g));
    // no style: the default look; a style out of bounds is refused whole
    f.has_style = false;
    const unsigned plain = nav_vector_payload(buf, sizeof(buf), f);
    assert(parse_nav_vector(buf, plain, g) && !g.has_style && nav_same_style(nav_style_of(g), nav_style_default()));
    f.has_style = true;
    f.style.line_pct = 10;
    const unsigned bad = nav_vector_payload(buf, sizeof(buf), f);
    assert(!parse_nav_vector(buf, bad, g));
}

// Place and size of each element: every name both ways, in the packet only when something is set.
static void test_places() {
    parse("");
    static NavVectorFields f, g;
    nav_clear(f);
    f.has_style = true;
    f.style = hud_active(o, 0).style;
    static uint8_t buf[MaxNavPayload];
    const unsigned plain = nav_vector_payload(buf, sizeof(buf), f);
    for (unsigned i = 0; i < PlaceCount; ++i) {
        char text[80];
        snprintf(text, sizeof(text), "%s.x = -%u\n%s.y = %u\n%s.size = %u\n", place_name(i), i, place_name(i), i + 1, place_name(i), 50 + i);
        parse(text);
        f.style = hud_active(o, 0).style;
        assert(!o.errors && f.style.place[i].x == -int(i) && f.style.place[i].y == int(i) + 1 && f.style.place[i].size == 50 + i);
        const unsigned n = nav_vector_payload(buf, sizeof(buf), f);
        assert(n > plain && parse_nav_vector(buf, n, g) && nav_same_style(f.style, g.style));
        g.style.place[i].x = 100;
        assert(!nav_same_picture(f, g));
    }
    parse("mark = 7\n");
    f.style = hud_active(o, 0).style;
    assert(!o.errors && parse_nav_vector(buf, nav_vector_payload(buf, sizeof(buf), f), g) && g.style.mark == 7 && !g.style.grid);
    parse("mark = 99\ngrid = on\n");
    f.style = hud_active(o, 0).style;
    assert(parse_nav_vector(buf, nav_vector_payload(buf, sizeof(buf), f), g) && g.style.mark == 99 && g.style.grid && nav_same_style(f.style, g.style));
    parse("layout = 2\nicon.y = 0\n");
    const NavPlace* const at = o.base.style.place;
    assert(!o.errors && at[PlaceAll].y == 20 && at[PlaceDist].size == 130 && at[PlaceIcon].size == 117 && at[PlaceIcon].y == 0);
    parse("layout = 3\nlayout = 0\n");
    NavStyle designed = nav_style_default();
    designed.parts = PartsFramed;   // this line's default look
    assert(!o.errors && nav_same_style(o.base.style, designed));
    parse("mark = 100\n");
    assert(o.errors == 1);
    parse("grid = on\nremote = on\nicon.y = 278\nicon.size = 10\nicon.z = 1\nnobody.x = 1\n");
    assert(o.errors == 4 && o.remote && hud_active(o, 0).style.grid);
}

static void test_page_parts() {
    static HudOptions o;
    hud_options_reset(o, 0, 255);
    const HudProfile d = hud_active(o, 0);
    assert(d.bar_speed && (d.style.cruise & PageRoute) && (d.style.cruise & PageNext) && (d.style.cruise & PageShields));
    static const char kText[] = "bar_speed = off\nroute = off\nnext = off\nshields = off\njam = ff4530\n";
    hud_options_parse(o, kText, sizeof(kText) - 1);
    const HudProfile p = hud_active(o, 0);
    assert(d.style.jam.g == 80 && p.style.jam.r == 255 && p.style.jam.g == 0x45 && p.style.jam.b == 0x30);
    assert(!o.errors && !p.bar_speed && !(p.style.cruise & (PageRoute | PageNext | PageShields)) && (p.style.cruise & CruiseTemps));
}

static void parse_menu(const char* file, const char* menu) {
    hud_options_reset(o, 20000, 255);
    hud_options_parse(o, file, strlen(file), menu, strlen(menu));
}

static void test_menu() {   // the iDrive menu's file: over the default lines, under a profile's own
    parse_menu("cruise_km = 5\nicon = 90\nlang = pl\n[m]\ncruise_km = 10\n[n]\nline = 140\n",
               "cruise_km = 40\nlanes = off\nframes = on\n");
    assert(!o.errors && o.count == 2 && o.frames);
    assert(o.base.cruise_m == 40000 && o.base.style.icon_pct == 90 && (o.base.style.text & TextPolish));
    assert(o.profiles[0].cruise_m == 10000 && !(o.profiles[0].style.show & ShowLanes));
    assert(o.profiles[1].cruise_m == 40000 && o.profiles[1].style.line_pct == 140);
    parse_menu("icon = 90\n", "icon = 80\n");              // no profile at all
    assert(o.base.style.icon_pct == 80);
    parse_menu("", "icon = 80");
    assert(o.base.style.icon_pct == 80 && o.base.cruise_m == 20000);

    char text[HudMaxMenu + 1] = "";
    assert(hud_menu_put(text, sizeof(text), "icon", "80") && hud_menu_put(text, sizeof(text), "cruise_km", "5"));
    assert(hud_menu_put(text, sizeof(text), "icon", "85") && !strcmp(text, "cruise_km = 5\nicon = 85\n"));
    assert(hud_menu_put(text, sizeof(text), "cruise", 0) && !strcmp(text, "cruise_km = 5\nicon = 85\n"));   // whole keys only
    assert(hud_menu_put(text, sizeof(text), "cruise_km", 0) && !strcmp(text, "icon = 85\n"));
    char small[14] = "icon = 85\n";
    assert(!hud_menu_put(small, sizeof(small), "lanes", "off") && !strcmp(small, "icon = 85\n"));

    static const char* const kKeys[] = {"route", "eta", "next", "lanes", "shields", "exit_number", "bar", "comma",
                                        "warmup", "dpf", "dpf_soon", "cruise_when", "cruise_ice", "frames", "debug", "vector", "grid", "remote", "lanes_bmw", "osm_rings",
                                        "time_near", "arrival", "rest", "bar_colour", "lane_lines", "alert_word", "alert_frame", "large_dist"};
    for (size_t i = 0; i < sizeof(kKeys) / sizeof(kKeys[0]); ++i)   // what the menu writes is what it reads back
        for (int on = 0; on < 2; ++on) {
            text[0] = 0;
            assert(hud_menu_put(text, sizeof(text), kKeys[i], hud_option_word(kKeys[i], on != 0)));
            parse_menu("", text);
            assert(!o.errors && hud_option_on(o, kKeys[i]) == (on != 0));
        }
    parse_menu("", "icon = 80\nroad_y = 110\n");
    assert(hud_option_number(o, "icon") == 80 && hud_option_number(o, "road_y") == 110 && hud_option_number(o, "text") == 100);
    char line[480];   // as in bridge.cpp
    hud_options_summary(o, false, line, sizeof(line));
    assert(strstr(line, "cruise_km 20, icon 80") && strstr(line, "cruise_when auto") && strstr(line, "debug off"));
}

static void test_osm_rings() {
    parse("");
    assert(o.osm_rings == 2);
    parse("osm_rings = check\n");
    assert(o.osm_rings == 1 && !o.errors);
    char line[480];
    hud_options_summary(o, false, line, sizeof(line));
    assert(strstr(line, "osm_rings check") && strstr(line, "grid off"));
    parse("osm_rings = off\n");
    assert(o.osm_rings == 0 && !o.errors);
    hud_options_summary(o, false, line, sizeof(line));
    assert(strstr(line, "osm_rings off"));
    parse("osm_rings = maybe\n");
    assert(o.osm_rings == 2 && o.errors);
}

static void test_status_parts() {
    parse("status = off\n");
    assert(!o.base.status && !o.base.warmup && !o.base.dpf && !o.base.dpf_soon);
    parse_menu("status = off\n", "warmup = on\n");
    assert(o.base.status && o.base.warmup && !o.base.dpf && !o.errors);
    parse_menu("", "warmup = off\ndpf = off\n");           // too hot stays
    assert(o.base.status && !o.base.warmup && !o.base.dpf && o.base.dpf_soon);
}

static void test_simulation() {
    assert(simulation_parse("dpf\n") == SimDpf && simulation_parse("off") == SimNone && simulation_parse("dp") == SimNone &&
           simulation_parse("") == SimNone && simulation_parse(0) == SimNone);
    Simulation s;
    static NavVectorFields f;
    nav_clear(f);
    f.style = nav_style_default();
    f.style.show |= ShowDebug;
    int oil = 900, coolant = 900, outside = 100;
    assert(s.look(SimNone, 1000));
    s.apply(1000, f, oil, coolant, outside);
    s.mark(f);
    assert(oil == 900 && !f.road[0] && (f.style.show & ShowDebug));
    assert(s.look(SimCold, 1000));
    static const struct { unsigned at; int dot; } kWarm[] = {{0, DotCold}, {13000, DotYellow}, {25000, DotGreen}, {35000, DotNone}, {41000, DotCold}};
    for (size_t i = 0; i < 5; ++i) {
        s.apply(1000 + kWarm[i].at, f, oil, coolant, outside);
        assert(f.status_dot == kWarm[i].dot && !f.status_flags);
    }
    s.mark(f);
    assert(!strcmp(f.road, "TEST") && !strcmp(f.title, "TEST") && !(f.style.show & ShowDebug) && !(f.style.cruise & CruiseAuto));
    assert(s.look(SimHot, 50000));                         // another one: its own 5 minutes
    s.apply(50000, f, oil, coolant, outside);
    assert(f.status_flags == StatusHotOil && f.status_hot == 1320 && !f.status_dot && !s.wants_card());
    assert(s.look(SimHot, 50000 + SimulationMs - 1) && s.kind() == SimHot);
    assert(!s.look(SimHot, 50000 + SimulationMs) && s.kind() == SimNone);
    assert(s.look(SimIce, 0xffffff00u) && s.look(SimIce, 100) && s.wants_card());   // over the clock's wrap
    s.apply(100, f, oil, coolant, outside);
    assert(outside == -20 && !f.status_flags);
}

// The pages without a destination (hud_idle.hpp).
static void test_idle() {
    HudOptions o;
    hud_options_reset(o, 20000, 255);
    assert(o.base.idle == HudIdleQuiet && o.base.idle_track && o.base.idle_ice);
    const char text[] = "idle = info\nidle_ice = off\n[a]\nidle = map\n[b]\nidle = loud\n";
    hud_options_parse(o, text, strlen(text));
    assert(o.base.idle == HudIdleInfo && !o.base.idle_ice && o.profiles[0].idle == HudIdleMap && o.errors == 1);
    o.count = 0;
    o.base.status = false;
    o.base.cruise_m = 0;
    assert(hud_wants_temps(o, true));                    // the pages show temperatures
    o.base.idle = HudIdleMap;
    assert(!hud_wants_temps(o, true));

    IdlePages p;
    NavVectorFields f;
    struct Page {
        static int view(IdlePages& p, uint32_t now, NavVectorFields& f, int outside, const char* title, bool info = false,
                        bool ice = true, bool track = true) {
            const uint8_t dot = f.status_dot, flags = f.status_flags;
            nav_clear(f);
            f.status_dot = dot; f.status_flags = flags;
            p.look(now, outside, title);
            p.page(now, info, ice, track, 540, 700, outside, title, "Artist", f);
            return f.idle_view;
        }
    };
    nav_clear(f);
    // nothing to say: nothing sent
    assert(Page::view(p, 1000, f, 80, "") == IdleQuiet && f.oil == NavTempNone && f.outside == NavTempNone && !f.title[0]);
    f.status_dot = DotCold;                              // warming up: the oil goes with the dot
    assert(Page::view(p, 1500, f, 80, "") == IdleQuiet && f.oil == 540 && f.coolant == NavTempNone);
    f.status_dot = 0;
    // a track for 5 s, once
    assert(Page::view(p, 2000, f, 80, "One") == IdleTrack && !strcmp(f.title, "One") && !strcmp(f.idle_artist, "Artist"));
    assert(Page::view(p, 6999, f, 80, "One") == IdleTrack && Page::view(p, 7000, f, 80, "One") == IdleQuiet && !f.title[0]);
    assert(Page::view(p, 8000, f, 80, "") == IdleQuiet && Page::view(p, 9000, f, 80, "One") == IdleQuiet);   // a pause
    assert(Page::view(p, 9500, f, 80, "Two", false, true, false) == IdleQuiet);
    // ice: large for 5 s, then the small sign; above 4 C over; no value for a moment changes nothing
    assert(Page::view(p, 20000, f, 31, "Two") == IdleQuiet && f.outside == NavTempNone);
    assert(Page::view(p, 21000, f, 30, "Two") == IdleIce && f.outside == 30);
    assert(Page::view(p, 26100, f, 38, "Two") == IdleQuiet && f.outside == 38);
    assert(Page::view(p, 27000, f, NavTempNone, "Two") == IdleQuiet && Page::view(p, 28000, f, 20, "Two") == IdleQuiet);
    assert(Page::view(p, 29000, f, 20, "Two", false, false) == IdleQuiet && f.outside == NavTempNone);
    assert(Page::view(p, 30000, f, 41, "Two") == IdleQuiet && f.outside == NavTempNone);
    // it got cold during a route: large once the page is there
    p.look(31000, 10, "Three");
    p.look(60000, 10, "Three");
    assert(Page::view(p, 90000, f, 10, "Three") == IdleIce && Page::view(p, 96000, f, 10, "Three") == IdleQuiet);
    // constant information
    assert(Page::view(p, 97000, f, 80, "Three", true) == IdleInfo && f.oil == 540 && f.coolant == 700 && f.outside == 80 &&
           !strcmp(f.title, "Three"));
    assert(Page::view(p, 98000, f, 80, "Three", true, true, false) == IdleInfo && !f.title[0]);
}

static void test_night() {   // the night colours: only at night, only while on, over a profile's own
    parse("[a]\nprimary = 00ff00\n");
    assert(o.night == HudNightAuto && !o.errors);
    HudProfile p = hud_active(o, 0);
    const NavStyle day = p.style;
    hud_night_look(p, o, false);
    assert(nav_same_style(p.style, day));
    hud_night_look(p, o, true);
    assert(p.style.primary.r == 255 && p.style.primary.g == 196 && p.style.primary.b == 128 && p.style.accent.g == 122 && p.style.muted.b == 48);
    assert(!memcmp(&p.style.jam, &day.jam, sizeof(NavRgb)) && !memcmp(&p.style.cold, &day.cold, sizeof(NavRgb)));
    p = o.profiles[0];
    hud_night_look(p, o, true);
    assert(p.style.primary.r == 255);
    parse("night = day\nnight_accent = #102030\n[a]\nnight = on\n");   // not a profile's key
    assert(o.night == HudNightDay && o.errors == 1 && o.night_accent.b == 0x30);
    p = hud_active(o, 0);
    hud_night_look(p, o, true);
    assert(nav_same_style(p.style, day));
    parse("night = night\n");   // always, whatever the car says
    assert(!o.errors && hud_night_on(o, false) && hud_night_on(o, true));
    parse("night = off\n");
    assert(!o.errors && o.night == HudNightDay && !hud_night_on(o, true));
    parse("night = on\n");
    assert(!o.errors && !hud_night_on(o, false) && hud_night_on(o, true));
    parse("night = dusk\n");
    assert(o.errors == 1 && o.night == HudNightAuto);
}

int main() {
    test_night();
    test_idle();
    test_menu();
    test_osm_rings();
    test_status_parts();
    test_simulation();
    test_page_parts();
    test_places();
    test_defaults();
    test_frames();
    test_keys();
    test_bad_lines();
    test_profiles();
    test_cycle();
    test_style_packet();
    printf("hud_options: all tests passed\n");
    return 0;
}
