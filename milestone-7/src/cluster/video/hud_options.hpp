// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// The vector HUD's test options (docs/hud-vector.md): hud-vector.conf in the data dir (or the app dir), read again by
// nbt-aad whenever it changes (hud_options_file.hpp), so a look can be tried in the car without a restart. The most used
// ones are in iDrive too (Settings > HUD): the menu's own file goes on top of this one (hud_menu.hpp).
//
//   # comment                       key = value, one per line; on/off also as 1/0, yes/no, true/false;
//                                   '#' starts a comment at the start of a line or after a space
//   vector = on                     the vector HUD on or off (wins over NBT_KOMBI_HUD_VECTOR)
//   frames = off                    save raw pictures of the phone's map to the USB stick (raw_frame_saver.hpp)
//   alerts = off                    road alerts from an app on the phone (road_alert.hpp, docs/road-alerts.md)
//   demo_fps = 30                   the HUD demo's most pictures a second (5..60); the head unit may draw fewer
//   alert_show_s = 4                near a maneuver a new alert has the road name's line this long, then it is folded (0..600)
//   alert_remind_m = 300            a camera or patrol comes back once at this distance (0 = never .. 5000) for
//   alert_remind_s = 3              this long (1..60), not when the maneuver is
//   alert_quiet_m = 150             nearer than this (0..1000)
//   alert_colour = on               a speed check's colour from the car's speed (alert_speed.hpp): white up to the limit,
//   alert_amber = 0                 amber when more than this above it (0..30), red from
//   alert_red = 10                  this much above it (1..60), km/h; in a section the average counts
//   alert_hint = on                 in an average speed section above the limit: the speed that still ends it at the limit
//   alert_hint_gap = 5              ... it survives a pause of the picture's thread this long, s (2..5; 2 = as before 25.12.2026)
//   alert_car = on                  an unmarked car: its model, colour and plate, when the phone knows them
//   alert_car_s = 7                 on a route the plate has the distance's place this long (0 = never .. 60)
//   alert_age = on                  how old the report is ("Policja 3 min")
//   alert_dim = on                  a report is dimmed and not reminded of
//   alert_dim_min = 60              from this age on, minutes (1..1440), or
//   alert_dim_rating = 3            at this rating or below (0..10)
//   alert_passed_m = 50             an alert behind the car is hidden after this many metres more (0 = never .. 5000; an unmarked car stays)
//   alert_from_m = 0                an alert farther ahead waits until it is this near (0..20000), 0 = never waits
//   cruise_m = 20000                the cruise card beyond this distance to the next maneuver (0 = never;
//                                   cruise_km = 20 is the same); default NBT_KOMBI_HUD_IDLE_DIST_M
//   alpha = 255                     the background's alpha (default NBT_KOMBI_HUD_ALPHA, else 255)
//   line = 100                      line width, % (50..200)
//   text = 100                      the road name's size, % (50..150)
//   roundabout = color              a roundabout: the phone's icon with the way round in the accent colour; phone = as it
//                                   is, white; drawn = ours
//   osm_rings = on                  a roundabout's real exits from roundabouts.bin when sure (ring_guide.hpp); check = only
//                                   in the log, the picture as without it; off
//   roundabout_hold = on            it stays until the car has left it (roundabout_hold.hpp)
//   entry = 17                      a roundabout's entry below the ring, in the icon's 100-unit box (0..25)
//   icon = 100                      the maneuver's size, % (50..120)
//   road_y = 118                    the bottom line's height, 90 (high) .. 152 (low): the car covers the lowest part
//   bar_m = 500                     the approach bar shrinks over the last bar_m metres (50..5000)
//   bar_speed = on                  ... or the last 300 m below 60 km/h, 600 m to 90, 1000 m above, when the car's speed
//                                   is known
//   route = on                      far from the maneuver: arrival, remaining distance and time instead of the bar
//   next = on                       the maneuver after this one ("Then"), when it follows soon
//   shields = on                    road numbers as shields: A2, S8, DK7 red, 631 yellow
//   lanes / bar / road / exit_number / other_exits / unit = on       parts of the maneuver page
//   status = on                     the car's state: the warm-up dot, the particulate filter's regeneration, too hot
//   warmup / dpf = on               the dot and the filter each on their own; too hot stays with both off
//   dpf_soon = on                   how full the filter is, from 90 % on: a regeneration is near
//   warm_oil = 80                   the dot goes green at this oil temperature, C (65..110)
//   warm_gearbox = 40               ... and this gearbox oil temperature, when the car tells it, C (20..70)
//   hot_oil = 130, hot_coolant = 115   too hot from here on, C (111..160, 95..140)
//   cold = 5aaaff                   a cold engine's colour
//   cruise_when = auto              the cruise card only with a reason (warming up, filter, too hot, ice), or always
//   cruise_ice = on                 3 C and less outside is such a reason
//   cruise_maneuver / cruise_temps / cruise_title = on, cruise_road = off   parts of the cruise card
//   idle = quiet                    the HUD without a destination (hud_idle.hpp): quiet = empty unless there is a reason,
//                                   info = temperatures and the track all the time, map = the phone's map
//   idle_track / idle_ice = on      the track, and 3 C or less outside, on those pages
//   debug = off                     the raw Android Auto fields instead of the road name (
//                                   nav_vector.hpp nav_debug_line: compare Google Maps and Waze)
//   label = off                     the profile's name in the bottom right corner (on by default while cycling)
//   jam = ff5040                    the remaining time's colour when Google Maps shows it in red
//   primary = ffffff / accent = ffa600 / muted = 606060   colours, RRGGBB
//   night = auto                    these three colours instead, so that the picture dazzles less: auto = while the car says it is
//                                   night, day = never, night = always (on = auto, off = day)
//   night_primary = ffc480 / night_accent = ff7a00 / night_muted = 604a30   (chosen from pictures, 2026-12-29)
//   abbreviate = on                 a road name that does not fit: "Aleja" -> "Al.", "Generała" -> "gen.", ..., then
//                                   one size smaller, only then cut with "..."
//   eta = on                        HUD beta: the remaining time in Google Maps' traffic colour (not beside lanes)
//   fast_card = on                  HUD beta: the quicker search for the card on the phone's map (off = as before 25.12.2026)
//   time_near = off                 the remaining time near a maneuver too; on = as before 2026-12-29
//   arrival / rest = on             far from it: the time of arrival, the distance left to the destination
//   bar_colour = off                the approach bar in the accent colour, else in the text's
//   lane_lines = off                lines between the lanes
//   alert_word = off                an alert's word and age ("Policja 3 min"); an unmarked car's name always stays
//   alert_frame = on                an alert ahead in a thin red frame; the road name stands below the bar meanwhile
//   large_dist = on                 a larger distance to the maneuver
//   comma = off                     a decimal comma in distances: "1,2 km" (the phone's own text otherwise)
//   lang = en                       the cruise card's labels: en (Oil, Coolant, Outside) or pl (Olej, Płyn, Zewn.);
//                                   without the line: the iDrive language
//
//   remote = off                    pictures and BMW's own arrow on command over SSH, in P (hud_remote.hpp, docs/hud-remote.md)
//   lanes_bmw = off                 the lanes in the HUD's own row below its orange line too (test, hud_bmw_lanes.hpp)
//   grid = off                      lines every 10 pixels with figures over the picture: what does the car cut off?
//   layout = 2                      where everything stands: 0 as designed, or 20 pixels lower (chosen in a G31, 2026-12-27)
//                                   with 1 the same sizes, 2 a larger maneuver and distance, 3 more room between the lines;
//                                   NAME.x / .y / .size below it change single elements on top
//   mark = 0                        a small number (1..99) in the top right corner, to name the look when several are compared
//   all.x / all.y / all.size        the whole picture moved right / down (pixels of 277 x 160, -277..277) and its size
//                                   (%, 20..300); the same for each element: icon, exit, dist, unit, bar, route, lanes,
//                                   next, time, status, shields, road, address, alert, ... (nav_vector.hpp place_name)
//   [big]                           a profile: the lines above any [section], then its own lines
//   line = 140
//   profile = big                   the profile to use (default: the lines above any section, named "default")
//   cycle = default, big, debug     or take turns, cycle_s seconds each (default 8), to compare looks while driving
//
// Unknown keys and bad values are counted and skipped (nbt-aad logs the first). Pure: test_hud_options.cpp.
#pragma once
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "nav_vector.hpp"

namespace aa_cluster {
namespace hud {

enum { HudMaxProfiles = 8, HudNameMax = NavLabelMax, HudMaxConfig = 8192, HudCycleDefaultS = 8 };

enum HudIdle { HudIdleQuiet = 0, HudIdleInfo, HudIdleMap, HudIdleKinds };
inline const char* hud_idle_name(unsigned k) {
    static const char* const kNames[] = {"quiet", "info", "map"};
    return kNames[k < HudIdleKinds ? k : HudIdleMap];
}

enum HudNight { HudNightAuto = 0, HudNightDay, HudNightAlways, HudNightKinds };
inline const char* hud_night_name(unsigned k) {
    static const char* const kNames[] = {"auto", "day", "night"};
    return kNames[k < HudNightKinds ? k : HudNightAuto];
}

struct HudProfile {
    char name[HudNameMax + 1];
    NavStyle style;
    unsigned cruise_m;
    bool bar_speed;   // the bar's range from the car's speed (hud_settings.hpp BarRange); bar_m without one
    bool status;      // the car's state on the HUD (car/car_status.hpp): too hot, and the next two
    bool warmup, dpf, dpf_soon; // the warm-up dot; the particulate filter's regeneration; its notice beforehand
    bool cruise_ice;  // cold outside is a reason for the cruise card (CruiseReason)
    uint8_t idle;     // HudIdle
    bool idle_track, idle_ice;
    bool label_set;   // the profile says label = on/off (else on while cycling)
};

struct HudOptions {
    int vector;                                   // -1 the file does not say, 0 off, 1 on
    bool frames;                                  // save raw map pictures to USB
    bool remote;                                  // hud_remote.hpp
    bool lanes_bmw;                               // hud_bmw_lanes.hpp
    bool alerts;                                  // listen for the phone's road alerts
    unsigned demo_fps;                            // the HUD demo's most pictures a second (demo/gate.hpp)
    unsigned alert_show_s, alert_remind_m, alert_remind_s, alert_quiet_m;   // road_alert.hpp Fold
    bool alert_colour, alert_hint;                // alert_speed.hpp
    unsigned alert_amber, alert_red;
    bool alert_car, alert_age, alert_dim;         // road_alert.hpp DetailRules
    unsigned alert_car_s, alert_dim_min, alert_dim_rating;
    unsigned alert_hint_gap;                                                 // s, SectionHint::next
    unsigned alert_passed_m;                                                 // road_alert.hpp Passed
    bool roundabout_hold;                                                    // roundabout_hold.hpp
    int osm_rings;                                                           // ring_guide.hpp Mode: 0 off, 1 check, 2 on
    unsigned alert_from_m;                                                   // road_alert.hpp Reach
    uint8_t night;                                                           // HudNight, hud_night_on
    NavRgb night_primary, night_accent, night_muted;
    char profile[HudNameMax + 1];
    char cycle[HudMaxProfiles + 1][HudNameMax + 1];
    unsigned cycles, cycle_s;
    HudProfile base;                              // "default": the lines above any section
    HudProfile profiles[HudMaxProfiles];
    unsigned count;
    unsigned errors;
    char first_error[96];
};

// Defaults: everything shown, white and amber, the cruise distance and alpha from nbt-aad.env.
inline void hud_options_reset(HudOptions& o, unsigned cruise_m, uint8_t alpha) {
    memset(&o, 0, sizeof(o));
    o.vector = -1;
    o.cycle_s = HudCycleDefaultS;
    o.demo_fps = 30;
    o.alert_show_s = 4;
    o.alert_remind_m = 300;
    o.alert_remind_s = 3;
    o.alert_quiet_m = 150;
    o.alert_colour = o.alert_hint = true;
    o.alert_red = 10;
    o.alert_car = o.alert_age = o.alert_dim = true;
    o.alert_car_s = 7;
    o.alert_dim_min = 60;
    o.alert_dim_rating = 3;
    o.alert_from_m = 0;
    o.alert_passed_m = 50;
    o.roundabout_hold = true;
    o.osm_rings = 2;
    o.alert_hint_gap = 5;
    o.night = HudNightAuto;
    const NavRgb primary = {255, 196, 128}, accent = {255, 122, 0}, muted = {96, 74, 48};
    o.night_primary = primary;
    o.night_accent = accent;
    o.night_muted = muted;
    snprintf(o.base.name, sizeof(o.base.name), "default");
    o.base.style = nav_style_default();
    o.base.style.alpha = alpha;
    o.base.style.parts = PartsFramed;
    o.base.cruise_m = cruise_m;
    o.base.bar_speed = true;
    o.base.status = o.base.warmup = o.base.dpf = o.base.dpf_soon = true;
    o.base.cruise_ice = true;
    o.base.idle = HudIdleQuiet;
    o.base.idle_track = o.base.idle_ice = true;
}

inline bool hud_parse_bool(const char* v, bool& out) {
    if (!strcmp(v, "1") || !strcmp(v, "on") || !strcmp(v, "yes") || !strcmp(v, "true")) { out = true; return true; }
    if (!strcmp(v, "0") || !strcmp(v, "off") || !strcmp(v, "no") || !strcmp(v, "false")) { out = false; return true; }
    return false;
}
inline bool hud_parse_long(const char* v, long low, long high, long& out) {
    if (!*v) return false;
    char* end = 0;
    const long n = strtol(v, &end, 10);
    if (!end || *end || n < low || n > high) return false;
    out = n;
    return true;
}
inline bool hud_parse_rgb(const char* v, NavRgb& out) {
    if (*v == '#') ++v;
    if (strlen(v) != 6) return false;
    unsigned n[3];
    for (int i = 0; i < 3; ++i) {
        n[i] = 0;
        for (int k = 0; k < 2; ++k) {
            const char c = v[2 * i + k];
            const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10
                        : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
            if (d < 0) return false;
            n[i] = n[i] * 16 + unsigned(d);
        }
    }
    out.r = uint8_t(n[0]);
    out.g = uint8_t(n[1]);
    out.b = uint8_t(n[2]);
    return true;
}

// The on/off keys that are one bit of the style.
enum HudBitGroup { BitShow, BitCruise, BitText, BitParts };
struct HudBit {
    const char* key;
    HudBitGroup group;
    uint8_t bit;
};
inline const HudBit* hud_bit(const char* key) {
    static const HudBit kBits[] = {
        {"lanes", BitShow, ShowLanes}, {"bar", BitShow, ShowBar}, {"road", BitShow, ShowRoad},
        {"exit_number", BitShow, ShowExitNumber}, {"other_exits", BitShow, ShowOtherExits}, {"unit", BitShow, ShowUnit},
        {"debug", BitShow, ShowDebug}, {"label", BitShow, ShowLabel}, {"cruise_maneuver", BitCruise, CruiseManeuver},
        {"cruise_temps", BitCruise, CruiseTemps}, {"cruise_title", BitCruise, CruiseTitle},
        {"cruise_road", BitCruise, CruiseRoad}, {"route", BitCruise, PageRoute}, {"next", BitCruise, PageNext},
        {"shields", BitCruise, PageShields}, {"abbreviate", BitText, TextAbbreviate}, {"comma", BitText, TextComma},
        {"eta", BitText, TextEta}, {"fast_card", BitText, TextFastCard},
        {"time_near", BitParts, PartTimeNear}, {"arrival", BitParts, PartArrival}, {"rest", BitParts, PartRest},
        {"bar_colour", BitParts, PartBarColour}, {"lane_lines", BitParts, PartLaneLines}, {"alert_word", BitParts, PartAlertWord},
        {"alert_frame", BitParts, PartAlertFrame}, {"large_dist", BitParts, PartLargeDist}};
    for (size_t i = 0; i < sizeof(kBits) / sizeof(kBits[0]); ++i)
        if (!strcmp(key, kBits[i].key)) return &kBits[i];
    return 0;
}

// "dist.x", "dist.y", "dist.size": 1 = taken, 0 = not such a key, -1 = no such element or a bad value.
inline int hud_place_key(NavStyle& s, const char* key, const char* v) {
    const char* const dot = strchr(key, '.');
    if (!dot) return 0;
    for (int i = 0; i < PlaceCount; ++i) {
        const char* const name = place_name(i);
        if (strlen(name) != size_t(dot - key) || strncmp(key, name, size_t(dot - key))) continue;
        const bool x = !strcmp(dot, ".x"), y = !strcmp(dot, ".y"), size = !strcmp(dot, ".size");
        long n;
        if ((!x && !y && !size) || !hud_parse_long(v, size ? long(PlaceSizeMin) : -long(PlaceMoveMax), size ? PlaceSizeMax : PlaceMoveMax, n)) return -1;
        if (size) s.place[i].size = uint16_t(n);
        else (x ? s.place[i].x : s.place[i].y) = int16_t(n);
        return 1;
    }
    return -1;
}

// `layout`: sets the places of the maneuver page's elements.
enum { LayoutDesigned = 0, LayoutLow, LayoutLarge, LayoutAiry, Layouts };
inline void hud_layout(NavStyle& s, unsigned layout) {
    static const struct { uint8_t place; int8_t x, y; uint8_t size; } kLarge[] = {
        {PlaceIcon, -3, -12, 117}, {PlaceDist, 0, -6, 130}, {PlaceRoute, 0, -2, 108}, {PlaceBar, 0, -3, 100}},
        kAiry[] = {{PlaceIcon, 0, -8, 100}, {PlaceDist, 0, -17, 100}, {PlaceBar, 0, -13, 100}, {PlaceRoute, 0, -12, 100},
                   {PlaceNext, 0, -6, 100}, {PlaceTime, 0, -6, 100}, {PlaceLanes, 0, -6, 100}, {PlaceStatus, 0, -6, 100}};
    const uint8_t all[] = {PlaceAll, PlaceIcon, PlaceDist, PlaceRoute, PlaceBar, PlaceNext, PlaceTime, PlaceLanes, PlaceStatus};
    const NavStyle usual = nav_style_default();
    for (size_t i = 0; i < sizeof(all); ++i) s.place[all[i]] = usual.place[all[i]];
    if (layout == LayoutDesigned) return;
    s.place[PlaceAll].y = 20;
    const size_t n = layout == LayoutLarge ? sizeof(kLarge) / sizeof(kLarge[0]) : layout == LayoutAiry ? sizeof(kAiry) / sizeof(kAiry[0]) : 0;
    for (size_t i = 0; i < n; ++i) {
        NavPlace& p = s.place[layout == LayoutLarge ? kLarge[i].place : kAiry[i].place];
        p.x = layout == LayoutLarge ? kLarge[i].x : kAiry[i].x;
        p.y = layout == LayoutLarge ? kLarge[i].y : kAiry[i].y;
        p.size = layout == LayoutLarge ? kLarge[i].size : kAiry[i].size;
    }
}

// One profile key. False: unknown key or bad value.
inline bool hud_profile_key(HudProfile& p, const char* key, const char* v) {
    NavStyle& s = p.style;
    if (const int placed = hud_place_key(s, key, v)) return placed > 0;
    if (!strcmp(key, "grid")) return hud_parse_bool(v, s.grid);
    if (const HudBit* b = hud_bit(key)) {
        bool on;
        if (!hud_parse_bool(v, on)) return false;
        uint8_t& bits = b->group == BitShow ? s.show : b->group == BitCruise ? s.cruise : b->group == BitParts ? s.parts : s.text;
        bits = uint8_t(on ? bits | b->bit : bits & ~b->bit);
        if (b->group == BitShow && b->bit == ShowLabel) p.label_set = true;
        return true;
    }
    long n;
    if (!strcmp(key, "layout")) {
        if (!hud_parse_long(v, 0, Layouts - 1, n)) return false;
        hud_layout(s, unsigned(n));
        return true;
    }
    if (!strcmp(key, "mark")) {
        if (!hud_parse_long(v, 0, StyleMarkMax, n)) return false;
        s.mark = uint8_t(n);
        return true;
    }
    if (!strcmp(key, "bar_speed")) return hud_parse_bool(v, p.bar_speed);
    if (!strcmp(key, "status")) {
        if (!hud_parse_bool(v, p.status)) return false;
        p.warmup = p.dpf = p.dpf_soon = p.status;
        return true;
    }
    if (!strcmp(key, "warmup") || !strcmp(key, "dpf") || !strcmp(key, "dpf_soon")) {   // on after status = off: only this one, and too hot
        bool on;
        if (!hud_parse_bool(v, on)) return false;
        (key[0] == 'w' ? p.warmup : key[3] ? p.dpf_soon : p.dpf) = on;
        if (on) p.status = true;
        return true;
    }
    if (!strcmp(key, "roundabout")) {
        const int k = !strcmp(v, "color") ? 0 : !strcmp(v, "phone") ? TextRingPhone : !strcmp(v, "drawn") ? TextRingDrawn : -1;
        if (k < 0) return false;
        s.text = uint8_t((s.text & ~(TextRingPhone | TextRingDrawn)) | k);
        return true;
    }
    if (!strcmp(key, "cruise_ice")) return hud_parse_bool(v, p.cruise_ice);
    if (!strcmp(key, "idle_track")) return hud_parse_bool(v, p.idle_track);
    if (!strcmp(key, "idle_ice")) return hud_parse_bool(v, p.idle_ice);
    if (!strcmp(key, "idle")) {
        for (unsigned k = 0; k < HudIdleKinds; ++k)
            if (!strcmp(v, hud_idle_name(k))) { p.idle = uint8_t(k); return true; }
        return false;
    }
    if (!strcmp(key, "warm_oil")) {
        if (!hud_parse_long(v, 65, 110, n)) return false;
        s.warm_oil = uint8_t(n);
    } else if (!strcmp(key, "warm_gearbox")) {
        if (!hud_parse_long(v, 20, 70, n)) return false;
        s.warm_gearbox = uint8_t(n);
    } else if (!strcmp(key, "hot_oil")) {
        if (!hud_parse_long(v, 111, 160, n)) return false;
        s.hot_oil = uint8_t(n);
    } else if (!strcmp(key, "hot_coolant")) {
        if (!hud_parse_long(v, 95, 140, n)) return false;
        s.hot_coolant = uint8_t(n);
    } else if (!strcmp(key, "cold")) {
        return hud_parse_rgb(v, s.cold);
    } else if (!strcmp(key, "cruise_when")) {
        if (strcmp(v, "auto") && strcmp(v, "always")) return false;
        s.cruise = uint8_t(!strcmp(v, "auto") ? s.cruise | CruiseAuto : s.cruise & ~CruiseAuto);
    } else if (!strcmp(key, "lang")) {
        if (strcmp(v, "en") && strcmp(v, "pl")) return false;
        s.text = uint8_t(!strcmp(v, "pl") ? s.text | TextPolish : s.text & ~TextPolish);
    } else if (!strcmp(key, "cruise_m")) {
        if (!hud_parse_long(v, 0, 200000, n)) return false;
        p.cruise_m = unsigned(n);
    } else if (!strcmp(key, "cruise_km")) {
        if (!hud_parse_long(v, 0, 200, n)) return false;
        p.cruise_m = unsigned(n * 1000);
    } else if (!strcmp(key, "alpha")) {
        if (!hud_parse_long(v, 0, 255, n)) return false;
        s.alpha = uint8_t(n);
    } else if (!strcmp(key, "line")) {
        if (!hud_parse_long(v, StyleLineMin, StyleLineMax, n)) return false;
        s.line_pct = uint8_t(n);
    } else if (!strcmp(key, "text")) {
        if (!hud_parse_long(v, StyleTextMin, StyleTextMax, n)) return false;
        s.text_pct = uint8_t(n);
    } else if (!strcmp(key, "entry")) {
        if (!hud_parse_long(v, 0, StyleEntryMax, n)) return false;
        s.entry = uint8_t(n);
    } else if (!strcmp(key, "icon")) {
        if (!hud_parse_long(v, StyleIconMin, StyleIconMax, n)) return false;
        s.icon_pct = uint8_t(n);
    } else if (!strcmp(key, "road_y")) {
        if (!hud_parse_long(v, StyleRoadYMin, StyleRoadYMax, n)) return false;
        s.road_y = uint8_t(n);
    } else if (!strcmp(key, "bar_m")) {
        if (!hud_parse_long(v, StyleBarMin, StyleBarMax, n)) return false;
        s.bar_m = uint16_t(n);
    } else if (!strcmp(key, "primary")) {
        return hud_parse_rgb(v, s.primary);
    } else if (!strcmp(key, "accent")) {
        return hud_parse_rgb(v, s.accent);
    } else if (!strcmp(key, "jam")) {
        return hud_parse_rgb(v, s.jam);
    } else if (!strcmp(key, "muted")) {
        return hud_parse_rgb(v, s.muted);
    } else {
        return false;
    }
    return true;
}

inline void hud_trim(char*& b, char*& e) {
    while (b < e && (*b == ' ' || *b == '\t')) ++b;
    while (e > b && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r')) --e;
}
inline void hud_error(HudOptions& o, unsigned line, const char* what) {
    if (!o.errors++) snprintf(o.first_error, sizeof(o.first_error), "line %u: %s", line, what);
}

// The lines of buf (changed in place) into o. menu, if any, is parsed the same way before the first [profile], or at the
// end without one.
inline void hud_options_lines(HudOptions& o, char* buf, char* menu) {
    HudProfile* cur = &o.base;
    unsigned line_no = 0;
    char* p = buf;
    while (*p) {
        char* end = strchr(p, '\n');
        char* next = end ? end + 1 : p + strlen(p);
        if (!end) end = next;
        ++line_no;
        // a comment: '#' at the start of the line or after a space, unless a colour follows it ("accent = #ffa600")
        char* hash = (char*)memchr(p, '#', size_t(end - p));
        while (hash && !(hash == p || ((hash[-1] == ' ' || hash[-1] == '\t') && !isxdigit((unsigned char)hash[1]))))
            hash = (char*)memchr(hash + 1, '#', size_t(end - hash - 1));
        if (hash) end = hash;
        char *b = p, *e = end;
        hud_trim(b, e);
        p = next;
        if (b == e) continue;
        *e = 0;
        if (*b == '[') {
            if (menu) { hud_options_lines(o, menu, 0); menu = 0; }
            char* close = strchr(b, ']');
            char *nb = b + 1, *ne = close ? close : e;
            hud_trim(nb, ne);
            if (!close || close[1] || nb == ne || size_t(ne - nb) > HudNameMax) {
                hud_error(o, line_no, "bad [name]");
                continue;
            }
            *ne = 0;
            if (o.count >= HudMaxProfiles) { hud_error(o, line_no, "more than 8 profiles"); cur = 0; continue; }
            cur = &o.profiles[o.count++];
            *cur = o.base;
            snprintf(cur->name, sizeof(cur->name), "%s", nb);
            continue;
        }
        char* eq = strchr(b, '=');
        if (!eq) { hud_error(o, line_no, "no '='"); continue; }
        char *kb = b, *ke = eq, *vb = eq + 1, *ve = e;
        hud_trim(kb, ke);
        hud_trim(vb, ve);
        *ke = 0;
        *ve = 0;
        bool ok = true;
        if (!strcmp(kb, "vector")) {
            bool on;
            ok = cur == &o.base && hud_parse_bool(vb, on);
            if (ok) o.vector = on ? 1 : 0;
        } else if (!strcmp(kb, "frames")) {
            ok = cur == &o.base && hud_parse_bool(vb, o.frames);
        } else if (!strcmp(kb, "remote")) {
            ok = cur == &o.base && hud_parse_bool(vb, o.remote);
        } else if (!strcmp(kb, "lanes_bmw")) {
            ok = cur == &o.base && hud_parse_bool(vb, o.lanes_bmw);
        } else if (!strcmp(kb, "night")) {
            bool on;
            unsigned k = 0;
            while (k < HudNightKinds && strcmp(vb, hud_night_name(k))) ++k;
            if (k == HudNightKinds && hud_parse_bool(vb, on)) k = on ? HudNightAuto : HudNightDay;
            ok = cur == &o.base && k < HudNightKinds;
            if (ok) o.night = uint8_t(k);
        } else if (!strcmp(kb, "night_primary") || !strcmp(kb, "night_accent") || !strcmp(kb, "night_muted")) {
            ok = cur == &o.base && hud_parse_rgb(vb, kb[6] == 'p' ? o.night_primary : kb[6] == 'a' ? o.night_accent : o.night_muted);
        } else if (!strcmp(kb, "osm_rings")) {
            bool on = false;
            const bool check = !strcmp(vb, "check");
            ok = cur == &o.base && (check || hud_parse_bool(vb, on));
            if (ok) o.osm_rings = check ? 1 : on ? 2 : 0;
        } else if (!strcmp(kb, "roundabout_hold")) {
            ok = cur == &o.base && hud_parse_bool(vb, o.roundabout_hold);
        } else if (!strcmp(kb, "alerts")) {
            ok = cur == &o.base && hud_parse_bool(vb, o.alerts);
        } else if (!strcmp(kb, "alert_colour") || !strcmp(kb, "alert_hint")) {
            ok = cur == &o.base && hud_parse_bool(vb, kb[6] == 'c' ? o.alert_colour : o.alert_hint);
        } else if (!strcmp(kb, "alert_car") || !strcmp(kb, "alert_age") || !strcmp(kb, "alert_dim")) {
            ok = cur == &o.base && hud_parse_bool(vb, kb[6] == 'c' ? o.alert_car : kb[6] == 'a' ? o.alert_age : o.alert_dim);
        } else if (!strncmp(kb, "alert_", 6) && !strchr(kb, '.') && !hud_bit(kb)) {
            const struct { const char* key; long low, high; unsigned* to; } kAlert[] = {
                {"alert_show_s", 0, 600, &o.alert_show_s}, {"alert_remind_m", 0, 5000, &o.alert_remind_m},
                {"alert_remind_s", 1, 60, &o.alert_remind_s}, {"alert_quiet_m", 0, 1000, &o.alert_quiet_m},
                {"alert_amber", 0, 30, &o.alert_amber}, {"alert_red", 1, 60, &o.alert_red},
                {"alert_from_m", 0, 20000, &o.alert_from_m}, {"alert_hint_gap", 2, 5, &o.alert_hint_gap},
                {"alert_passed_m", 0, 5000, &o.alert_passed_m},
                {"alert_car_s", 0, 60, &o.alert_car_s}, {"alert_dim_min", 1, 1440, &o.alert_dim_min},
                {"alert_dim_rating", 0, 10, &o.alert_dim_rating}};
            ok = false;
            for (size_t i = 0; i < sizeof(kAlert) / sizeof(kAlert[0]) && cur == &o.base; ++i) {
                long n;
                if (strcmp(kb, kAlert[i].key) || !hud_parse_long(vb, kAlert[i].low, kAlert[i].high, n)) continue;
                *kAlert[i].to = unsigned(n);
                ok = true;
            }
        } else if (!strcmp(kb, "demo_fps")) {
            long n;
            ok = cur == &o.base && hud_parse_long(vb, 5, 60, n);
            if (ok) o.demo_fps = unsigned(n);
        } else if (!strcmp(kb, "profile")) {
            ok = cur == &o.base && strlen(vb) <= HudNameMax;
            if (ok) snprintf(o.profile, sizeof(o.profile), "%s", vb);
        } else if (!strcmp(kb, "cycle_s")) {
            long n;
            ok = cur == &o.base && hud_parse_long(vb, 2, 600, n);
            if (ok) o.cycle_s = unsigned(n);
        } else if (!strcmp(kb, "cycle")) {
            ok = cur == &o.base;
            o.cycles = 0;
            for (char* t = vb; ok && *t;) {
                char* comma = strchr(t, ',');
                char *tb = t, *te = comma ? comma : t + strlen(t);
                t = comma ? comma + 1 : te;
                hud_trim(tb, te);
                if (tb == te) continue;
                if (size_t(te - tb) > HudNameMax || o.cycles > HudMaxProfiles) { ok = false; break; }
                memcpy(o.cycle[o.cycles], tb, size_t(te - tb));
                o.cycle[o.cycles++][te - tb] = 0;
            }
        } else if (!cur) {
            continue;   // inside a profile that did not fit
        } else {
            ok = hud_profile_key(*cur, kb, vb);
        }
        if (!ok) {
            char what[80];
            snprintf(what, sizeof(what), "'%.20s' not understood (global keys: above any [x])", kb);
            hud_error(o, line_no, what);
        }
    }
    if (menu) hud_options_lines(o, menu, 0);
}

// Parses the file's text (len bytes, need not be terminated) on top of hud_options_reset's defaults, and the iDrive
// menu's lines (hud_menu.hpp) on top of those above any [profile]: defaults < file < menu < a profile's own lines.
inline void hud_options_parse(HudOptions& o, const char* text, size_t len, const char* menu = 0, size_t menu_len = 0) {
    static char buf[HudMaxConfig + 1], menu_buf[HudMaxConfig + 1];
    if (len > HudMaxConfig) { hud_error(o, 0, "file too long, only its start is read"); len = HudMaxConfig; }
    if (menu_len > HudMaxConfig) menu_len = HudMaxConfig;
    memcpy(buf, text, len);
    buf[len] = 0;
    if (menu_len) memcpy(menu_buf, menu, menu_len);
    menu_buf[menu_len] = 0;
    hud_options_lines(o, buf, menu_len ? menu_buf : 0);
}

inline const HudProfile* hud_find(const HudOptions& o, const char* name) {
    if (!name[0] || !strcmp(name, o.base.name)) return &o.base;
    for (unsigned i = 0; i < o.count; ++i)
        if (!strcmp(o.profiles[i].name, name)) return &o.profiles[i];
    return 0;
}

// The profile in use at now_ms, with its label: the cycle's turn, else `profile`, else the default lines. A name that
// is not defined counts as the default.
inline HudProfile hud_active(const HudOptions& o, uint32_t now_ms) {
    const HudProfile* p = 0;
    if (o.cycles) {
        const unsigned turn = unsigned(now_ms / 1000u / (o.cycle_s ? o.cycle_s : 1u)) % o.cycles;
        p = hud_find(o, o.cycle[turn]);
    } else {
        p = hud_find(o, o.profile);
    }
    HudProfile out = p ? *p : o.base;
    snprintf(out.style.label, sizeof(out.style.label), "%s", out.name);
    if (o.cycles && !out.label_set) out.style.show |= ShowLabel;
    return out;
}

// car_night: what the car's day/night signal says.
inline bool hud_night_on(const HudOptions& o, bool car_night) { return o.night == HudNightAlways || (o.night == HudNightAuto && car_night); }
// The night colours in place of the profile's own. Warnings, traffic, shields and signs
// keep theirs.
inline void hud_night_look(HudProfile& p, const HudOptions& o, bool car_night) {
    if (!hud_night_on(o, car_night)) return;
    p.style.primary = o.night_primary;
    p.style.accent = o.night_accent;
    p.style.muted = o.night_muted;
}

// On: the file's vector key, else nbt-aad.env's NBT_KOMBI_HUD_VECTOR.
inline bool hud_vector_on(const HudOptions& o, bool env_on) { return o.vector < 0 ? env_on : o.vector == 1; }

// Whether any profile shows temperatures (cruise card) or the warm-up dot: the MOST temperature reader is needed.
inline bool hud_wants_temps(const HudOptions& o, bool env_on, bool beta = false) {
    if (!beta && !hud_vector_on(o, env_on)) return false;
    if (o.base.status || o.base.idle != HudIdleMap) return true;
    if (o.base.cruise_m && (o.base.style.cruise & CruiseTemps)) return true;
    for (unsigned i = 0; i < o.count; ++i)
        if (o.profiles[i].status || o.profiles[i].idle != HudIdleMap || (o.profiles[i].cruise_m && (o.profiles[i].style.cruise & CruiseTemps))) return true;
    return false;
}

} // namespace hud
} // namespace aa_cluster
