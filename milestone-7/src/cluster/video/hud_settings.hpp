// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// The vector HUD's settings (hud_renderer.hpp, docs/hud-vector.md), all from nbt-aad.env, all off by default:
//   NBT_KOMBI_HUD_VECTOR=1          draw the next maneuver instead of the phone's map while an Android Auto route is
//                                   up and the picture is navigation's (picture_priority.hpp tier 4); needs a
//                                   Screen-based Cluster map profile (G30, Supra, Automatic, Rolls-Royce HUD)
//   NBT_KOMBI_HUD_IDLE_DIST_M=1000  the cruise card (temperatures, track) while the next maneuver is further than this;
//                                   0 or unset = always the maneuver. Turns the temperature reader on.
//   NBT_KOMBI_HUD_ALPHA=0..255      the background's alpha (default 255: opaque black, which the HUD shows as
//                                   see-through, like the media card); read by kombi-player
//   NBT_KOMBI_HUD_BETA=1 / 0        the HUD beta: the same HUD with the maneuver icon cut out of the phone's map
//                                   (banner_icon.hpp); wins over iDrive: Cluster panel > HUD view (kHudBetaFlag).
//                                   The vector HUD, when it is on, goes first
// hud-vector.conf (hud_options.hpp) wins over the first three while nbt-aad runs; these are its defaults.
// Pure apart from getenv: tests/cluster_video/test_hud_renderer.cpp.
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "nav_vector.hpp"

namespace aa_cluster {
namespace hud {

inline bool env_on(const char* name) {
    const char* e = getenv(name);
    return e && (!strcmp(e, "1") || !strcmp(e, "on") || !strcmp(e, "yes") || !strcmp(e, "true"));
}
inline long env_number(const char* name, long fallback, long low, long high) {
    const char* e = getenv(name);
    if (!e || !*e) return fallback;
    char* end = 0;
    const long v = strtol(e, &end, 10);
    if (!end || *end) return fallback;
    return v < low ? low : v > high ? high : v;
}

static const char* const kHudBetaFlag = "hud-beta";   // in the data dir; there = the beta, missing = the whole map

inline bool vector_setting() { return env_on("NBT_KOMBI_HUD_VECTOR"); }
inline unsigned idle_distance_m() { return unsigned(env_number("NBT_KOMBI_HUD_IDLE_DIST_M", 0, 0, 100000)); }
inline uint8_t background_alpha() { return uint8_t(env_number("NBT_KOMBI_HUD_ALPHA", 255, 0, 255)); }

// Cruise or maneuver for the next step step_m away: cruise beyond idle_m; once in cruise it stays until the maneuver
// is within idle_m, out of it only beyond idle_m + 10 % (a distance that wobbles at the threshold does not flash).
// No distance: what it was (a new step's distance comes a moment after the step, nav_vector_view.hpp).
inline bool cruise_next(bool cruising, bool has_distance, int32_t step_m, unsigned idle_m) {
    if (!idle_m) return false;
    if (!has_distance) return cruising;
    const int64_t limit = cruising ? int64_t(idle_m) : int64_t(idle_m) + idle_m / 10;
    return int64_t(step_m) > limit;
}

// Why the cruise card is worth its place on a long stretch (CruiseAuto): the engine is warming up, the filter is being
// burned clean, something is too hot, or it is cold enough outside for ice (3 C, until above 4). Else the maneuver page
// with the route's time stays.
struct CruiseReason {
    bool ice;
    CruiseReason() : ice(false) {}
    bool next(const NavVectorFields& status, int outside) {
        ice = outside != NavTempNone && outside <= (ice ? 40 : 30);
        return ice || nav_has_status(status);
    }
};

// The approach bar's length for the car's speed: about 20 s of driving, in three steps (a length that follows every
// km/h would move the bar by itself). speed_cms < 0: not known, bar_m from the options.
// Once the maneuver is within the length it stays until the next maneuver: braking for the turn must not refill the bar.
struct BarRange {
    int range_m, last_m;
    bool inside;
    BarRange() : range_m(0), last_m(0), inside(false) {}
    int next(bool has_distance, int32_t step_m, int speed_cms, int bar_m) {
        if (!has_distance) { inside = false; return range_m = pick(speed_cms, bar_m); }
        if (inside && (step_m > last_m + 50 || step_m > range_m)) inside = false;   // another maneuver
        last_m = step_m;
        if (!inside) {
            range_m = pick(speed_cms, bar_m);
            inside = step_m <= range_m;
        }
        return range_m;
    }
    static int pick(int speed_cms, int bar_m) {
        if (speed_cms < 0) return bar_m;
        const int kmh = speed_cms * 36 / 1000;
        return kmh < 60 ? 300 : kmh <= 90 ? 600 : 1000;
    }
};

} // namespace hud
} // namespace aa_cluster
