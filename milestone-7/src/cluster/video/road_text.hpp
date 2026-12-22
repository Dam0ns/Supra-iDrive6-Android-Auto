// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// The road name as the vector HUD shows it: without the words that only cost width, with Polish road numbers taken
// off its start (drawn as shields) and a place and its address told apart (drawn on two lines).
// A number is a road only at the start of the name: "Fabryczna 82" is an address. One or two digits alone are never a
// road ("3 Maja", "11 Listopada"), so "60 Ciechan\xC3\xB3w" stays text; "DK60" is one.
// Written by hand: GCC 4.4.2 has no usable <regex>. Pure: tests/cluster_video/test_road_text.cpp.
#pragma once
#include <string.h>
#include "nav_vector.hpp"

namespace aa_cluster {
namespace hud {

enum ShieldColour { ShieldRed = 0, ShieldYellow = 1 };   // motorways, expressways, national; voivodeship roads
enum { RoadShields = 3 };
struct RoadShield {
    char text[6];
    uint8_t colour;
};
struct RoadText {
    RoadShield shield[RoadShields];
    unsigned shields;
    char name[NavTextMax + 1];      // the first (or only) line
    char second[NavTextMax + 1];    // the address below it, "" = one line
};

inline bool road_digit(char c) { return c >= '0' && c <= '9'; }

// Skips one of the lead-ins at p (its first letter in either case).
inline const char* skip_lead(const char* p) {
    static const char* const kLeads[] = {"w kierunku: ", "w kierunku ", "kieruj si\xC4\x99 na ", "ul. ", "al. "};
    for (size_t i = 0; i < sizeof(kLeads) / sizeof(kLeads[0]); ++i) {
        const size_t n = strlen(kLeads[i]);
        if ((*p == kLeads[i][0] || *p == kLeads[i][0] - 32) && !strncmp(p + 1, kLeads[i] + 1, n - 1)) {
            const char* rest = p + n;
            while (*rest == ' ') ++rest;
            if (*rest) return rest;
        }
    }
    return p;
}

// A road number at p that ends with the word: its length, 0 = none.
inline unsigned shield_at(const char* p, RoadShield& out) {
    unsigned letters = 0, digits = 0;
    while (p[letters] >= 'A' && p[letters] <= 'Z') ++letters;
    if (letters > 2) return 0;
    int number = 0;
    while (road_digit(p[letters + digits]) && digits < 4) number = number * 10 + (p[letters + digits++] - '0');
    if (!digits || digits > 3 || p[letters] == '0') return 0;
    const unsigned n = letters + digits;
    if (p[n] && p[n] != ' ' && p[n] != '/' && p[n] != ',') return 0;
    bool red = false, yellow = false;
    if (letters == 1 && p[0] == 'A') red = number <= 8 || number == 18;
    else if (letters == 1 && p[0] == 'S') red = number <= 86;
    else if (letters == 2 && !strncmp(p, "DK", 2)) red = number <= 99;
    else if (letters == 2 && !strncmp(p, "DW", 2)) yellow = digits == 3;
    else if (!letters) yellow = digits == 3;
    if (!red && !yellow) return 0;
    const unsigned skip = letters == 2 ? 2 : 0;          // the signs say "7" and "631", not "DK7"
    memcpy(out.text, p + skip, n - skip);
    out.text[n - skip] = 0;
    out.colour = uint8_t(red ? ShieldRed : ShieldYellow);
    return n;
}

inline void road_trim_end(char* s) {
    size_t n = strlen(s);
    for (;;) {
        const size_t before = n;
        while (n && (s[n - 1] == ' ' || s[n - 1] == '/' || s[n - 1] == ',' || s[n - 1] == '\n')) --n;
        // a name the phone cut short: "Netto /..." (three dots or the one character)
        size_t dots = 0;
        if (n >= 3 && !strncmp(s + n - 3, "...", 3)) dots = 3;
        else if (n >= 3 && !strncmp(s + n - 3, "\xE2\x80\xA6", 3)) dots = 3;
        size_t k = n - dots;
        while (dots && k && s[k - 1] == ' ') --k;
        if (dots && k && s[k - 1] == '/') n = k - 1;
        if (n == before) break;
    }
    s[n] = 0;
}

// arrival: the maneuver is a destination, where a comma also parts a place from its address.
inline void read_road(const char* road, bool arrival, const char* address, bool shields, RoadText& out) {
    memset(&out, 0, sizeof(out));
    const char* p = road;
    while (*p == ' ') ++p;
    for (const char* next = skip_lead(p); next != p; next = skip_lead(p)) p = next;
    while (shields && out.shields < RoadShields) {
        const unsigned n = shield_at(p, out.shield[out.shields]);
        if (!n) break;
        ++out.shields;
        p += n;
        while (*p == ' ' || *p == '/' || *p == ',') ++p;
    }
    if (out.shields)
        for (const char* next = skip_lead(p); next != p; next = skip_lead(p)) p = next;
    nav_set_text(out.name, NavTextMax, p);
    road_trim_end(out.name);
    if (!out.name[0] && !out.shields) nav_set_text(out.name, NavTextMax, road);
    if (out.shields) return;
    char* cut = strchr(out.name, '\n');
    size_t gap = 1;
    if (!cut && (cut = strstr(out.name, " / ")) != 0) gap = 3;
    if (!cut && arrival && (cut = strstr(out.name, ", ")) != 0) gap = 2;
    if (cut) {
        const char* const rest = skip_lead(cut + gap);
        nav_set_text(out.second, NavTextMax, rest);
        *cut = 0;
        road_trim_end(out.name);
    } else if (arrival && address && address[0]) {
        nav_set_text(out.second, NavTextMax, skip_lead(address));
        if (char* comma = strchr(out.second, ',')) *comma = 0;
        if (!strcmp(out.second, out.name)) out.second[0] = 0;
    }
    road_trim_end(out.second);
}

} // namespace hud
} // namespace aa_cluster
