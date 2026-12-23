// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// hud-vector.conf (src/cluster/video/hud_options.hpp): defaults, every key, profiles on top of the default lines,
// the chosen profile and the cycle, comments and colours, bad lines counted and skipped, and the Style extension
// carrying it all to the player (nav_vector.hpp).
#include "cluster/video/hud_options.hpp"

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
    // a far cruise card without temperatures needs no temperature reader, the car's status does
    assert(hud_wants_temps(o, false));
    o.base.status = false;
    for (unsigned i = 0; i < o.count; ++i) o.profiles[i].status = false;
    assert(!hud_wants_temps(o, false));
    parse("vector = on\ncruise_temps = off\n");
    assert(o.base.status && o.base.style.warm_oil == 80 && hud_wants_temps(o, false));   // the warm-up dot needs it too
    parse("vector = on\ncruise_temps = off\nstatus = off\nwarm_oil = 90\n");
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

int main() {
    test_page_parts();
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
