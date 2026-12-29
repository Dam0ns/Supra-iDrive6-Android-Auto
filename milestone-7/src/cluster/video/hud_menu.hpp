// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// What iDrive's Settings > "HUD & car data" and "Debug" pages change: hud-menu.conf in the data dir, a short list of
// hud-vector.conf keys written by the iDrive app only. It is read on top of hud-vector.conf's lines above any [profile]
// (hud_options.hpp), so the menu wins over them, a profile's own lines win over the menu, and what the menu never
// touched stays as the file says. Shared by nbt-aad and the iDrive app. Pure: test_hud_options.cpp.
#pragma once
#include <stdio.h>
#include <string.h>
#include "hud_options.hpp"

namespace aa_cluster {
namespace hud {

static const char* const kHudMenuName = "hud-menu.conf";
enum { HudMaxMenu = 2048 };

// The value of an on/off key as the HUD uses it (the default lines, not a chosen profile). Unknown keys: false.
inline bool hud_option_on(const HudOptions& o, const char* key, bool vector_env = false) {
    const HudProfile& p = o.base;
    if (!strcmp(key, "vector")) return hud_vector_on(o, vector_env);
    if (!strcmp(key, "frames")) return o.frames;
    if (!strcmp(key, "alerts")) return o.alerts;
    if (!strcmp(key, "remote")) return o.remote;
    if (!strcmp(key, "lanes_bmw")) return o.lanes_bmw;
    if (!strcmp(key, "osm_rings")) return o.osm_rings == 2;
    if (!strcmp(key, "grid")) return p.style.grid;
    if (!strcmp(key, "alert_colour")) return o.alert_colour;
    if (!strcmp(key, "alert_hint")) return o.alert_hint;
    if (!strcmp(key, "status")) return p.status;
    if (!strcmp(key, "warmup")) return p.status && p.warmup;
    if (!strcmp(key, "dpf")) return p.status && p.dpf;
    if (!strcmp(key, "bar_speed")) return p.bar_speed;
    if (!strcmp(key, "cruise_ice")) return p.cruise_ice;
    if (!strcmp(key, "idle_track")) return p.idle_track;
    if (!strcmp(key, "idle_ice")) return p.idle_ice;
    if (!strcmp(key, "cruise_when")) return (p.style.cruise & CruiseAuto) != 0;   // on = auto, only with a reason
    if (const HudBit* b = hud_bit(key)) {
        const uint8_t bits = b->group == BitShow ? p.style.show : b->group == BitCruise ? p.style.cruise : b->group == BitParts ? p.style.parts : p.style.text;
        return (bits & b->bit) != 0;
    }
    return false;
}
// The value of a number the menu changes: icon, text, line, road_y. Others: 0.
inline int hud_option_number(const HudOptions& o, const char* key) {
    const NavStyle& s = o.base.style;
    return !strcmp(key, "icon") ? s.icon_pct : !strcmp(key, "text") ? s.text_pct : !strcmp(key, "line") ? s.line_pct
         : !strcmp(key, "road_y") ? s.road_y : 0;
}
inline const char* hud_option_word(const char* key, bool on) {
    if (!strcmp(key, "cruise_when")) return on ? "auto" : "always";
    if (!strcmp(key, "osm_rings")) return on ? "on" : "check";   // off the HUD, still checked in the log
    return on ? "on" : "off";
}

// Ready-made looks of the maneuver page: every NavParts key set at once. As designed, fewer elements, an alert in a frame.
enum { HudLooks = 3, HudLookKeys = 8 };
inline const char* hud_look_key(unsigned i) {
    static const char* const kKeys[HudLookKeys] = {"time_near", "arrival", "rest", "bar_colour", "lane_lines", "alert_word", "alert_frame", "large_dist"};
    return kKeys[i < HudLookKeys ? i : 0];
}
inline uint8_t hud_look_parts(unsigned look) {
    const uint8_t fewer = PartArrival | PartRest;
    return look == 1 ? fewer : look == 2 ? uint8_t(PartsFramed) : uint8_t(PartsUsual);
}

// Puts "key = value" into the menu file's text (size bytes with the terminator), in place of the key's old line;
// value 0 only takes the key out. False (text unchanged) when it would not fit.
inline bool hud_menu_put(char* text, size_t size, const char* key, const char* value) {
    char out[HudMaxMenu + 1];
    size_t n = 0;
    const size_t klen = strlen(key);
    for (const char* p = text; *p;) {
        const char* end = strchr(p, '\n');
        const size_t len = end ? size_t(end - p) : strlen(p);
        const char* const line = p;
        p += len + (end ? 1 : 0);
        if (!len || (len > klen && !strncmp(line, key, klen) && (line[klen] == ' ' || line[klen] == '='))) continue;
        if (n + len + 1 >= sizeof(out)) return false;
        memcpy(out + n, line, len);
        n += len;
        out[n++] = '\n';
    }
    out[n] = 0;
    if (value) {
        const int w = snprintf(out + n, sizeof(out) - n, "%s = %s\n", key, value);
        if (w < 0 || size_t(w) >= sizeof(out) - n) return false;
        n += size_t(w);
    }
    if (n >= size) return false;
    memcpy(text, out, n + 1);
    return true;
}

// The settings in one line, for the log: what was on during a drive.
inline void hud_options_summary(const HudOptions& o, bool vector_env, char* out, size_t size) {
    static const char* const kKeys[] = {"vector", "frames", "alerts", "alert_colour", "alert_hint", "warmup", "dpf", "route", "eta", "next", "lanes", "shields",
                                        "exit_number", "bar", "comma", "cruise_when", "cruise_ice", "idle_track", "idle_ice", "debug", "remote", "lanes_bmw", "osm_rings", "grid",
                                        "time_near", "arrival", "rest", "bar_colour", "lane_lines", "alert_word", "alert_frame", "large_dist"};
    const NavStyle& s = o.base.style;
    int n = snprintf(out, size, "night %s, idle %s, alert_amber %u, alert_red %u, cruise_km %u, icon %u, text %u, line %u, road_y %u",
                     hud_night_name(o.night), hud_idle_name(o.base.idle), o.alert_amber, o.alert_red, o.base.cruise_m / 1000u, unsigned(s.icon_pct), unsigned(s.text_pct), unsigned(s.line_pct), unsigned(s.road_y));
    for (size_t i = 0; i < sizeof(kKeys) / sizeof(kKeys[0]) && n > 0 && size_t(n) < size; ++i)
        n += snprintf(out + n, size - size_t(n), ", %s %s", kKeys[i],
                      !strcmp(kKeys[i], "osm_rings") && !o.osm_rings ? "off" : hud_option_word(kKeys[i], hud_option_on(o, kKeys[i], vector_env)));
}

} // namespace hud
} // namespace aa_cluster
