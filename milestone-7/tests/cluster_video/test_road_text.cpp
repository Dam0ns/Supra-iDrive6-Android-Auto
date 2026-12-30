// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Road names for the vector HUD (road_text.hpp): lead-ins dropped, road numbers only at the start of a name and never a
// house number, a place and its address on two lines.
#include "cluster/video/road_text.hpp"

#include <assert.h>
#include <stdio.h>
#include <string.h>

using namespace aa_cluster::hud;

struct Case { const char *road; bool arrival; const char *address, *shields, *name, *second; };   // shields: "S8r 631y"

int main() {
    static const Case kCases[] = {
        {"w kierunku: Fabryczna", false, "", "", "Fabryczna", ""},
        {"W kierunku Netto", false, "", "", "Netto", ""},
        {"Kieruj się na ul. Wolska", false, "", "", "Wolska", ""},
        {"al. Jerozolimskie", false, "", "", "Jerozolimskie", ""},
        {"ul. ", false, "", "", "ul.", ""},                       // nothing would be left
        {"Alzacka", false, "", "", "Alzacka", ""},
        {"", false, "", "", "", ""},
        {"S8", false, "", "S8r", "", ""},
        {"S8 Białystok", false, "", "S8r", "Białystok", ""},
        {"w kierunku: A2 / S8 Poznań", false, "", "A2r S8r", "Poznań", ""},
        {"A18 Olszyna", false, "", "A18r", "Olszyna", ""},
        {"DK7 Kraków", false, "", "7r", "Kraków", ""},
        {"DW631 Marki", false, "", "631y", "Marki", ""},
        {"631 Józefa Piłsudskiego", false, "", "631y", "Józefa Piłsudskiego", ""},
        {"631 ul. Wolska", false, "", "631y", "Wolska", ""},
        // a street that starts with a number, beside a road number: only the road gets a shield
        {"627 3 Maja", false, "", "627y", "3 Maja", ""},
        {"627/3 Maja", false, "", "627y", "3 Maja", ""},
        {"627 / 3 Maja", false, "", "627y", "3 Maja", ""},
        {"627, 3 Maja", false, "", "627y", "3 Maja", ""},
        {"DW627/3 Maja", false, "", "627y", "3 Maja", ""},
        {"627 ul. 3 Maja", false, "", "627y", "3 Maja", ""},
        {"627 3 maja", false, "", "627y", "3 maja", ""},
        {"1 Praskiego Pułku", false, "", "", "1 Praskiego Pułku", ""},
        {"27 Wołyńskiej Dywizji", false, "", "", "27 Wołyńskiej Dywizji", ""},
        {"303 Dywizjonu", false, "", "", "303 Dywizjonu", ""},
        {"S8 / 11 Listopada", false, "", "S8r", "11 Listopada", ""},
        {"60 3 Maja", false, "", "60r", "3 Maja", ""},
        {"60 / 3 Maja", false, "", "60r", "3 Maja", ""},
        {"627 / 60 CiechanÃ³w", false, "", "627y 60r", "CiechanÃ³w", ""},
        // European roads
        {"S8 / E67 / 7 Gdańsk", false, "", "S8r E67g 7r", "Gdańsk", ""},
        {"A2 / E30 Poznań", false, "", "A2r E30g", "Poznań", ""},
        {"E77", false, "", "E77g", "", ""},
        {"E372 / 3 Maja", false, "", "E372g", "3 Maja", ""},
        {"E4 Nowhere", false, "", "", "E4 Nowhere", ""},
        {"E30a", false, "", "", "E30a", ""},
        {"Ełk", false, "", "", "Ełk", ""},
        // not road numbers
        {"Prusa 8", false, "", "", "Prusa 8", ""},
        {"Fabryczna 82", true, "", "", "Fabryczna 82", ""},
        {"Fabryczna 631", false, "", "", "Fabryczna 631", ""},
        {"Dywizjonu 303", false, "", "", "Dywizjonu 303", ""},
        {"3 Maja", false, "", "", "3 Maja", ""},
        {"11 Listopada", false, "", "", "11 Listopada", ""},
        {"60 Ciechanów", false, "", "60r", "Ciechanów", ""},
        {"7 Łomża", false, "", "7r", "Łomża", ""},
        {"60 / 631 Płock", false, "", "60r 631y", "Płock", ""},
        {"S8 / 60", false, "", "S8r 60r", "", ""},
        {"8", false, "", "8r", "", ""},
        {"36 Pułku Piechoty", false, "", "", "36 Pułku Piechoty", ""},
        {"17 Września", false, "", "", "17 Września", ""},
        {"99 Nowhere", false, "", "", "99 Nowhere", ""},
        {"60 na", false, "", "", "60 na", ""},
        {"1000-lecia", false, "", "", "1000-lecia", ""},
        {"100-lecia", false, "", "", "100-lecia", ""},
        {"A9 Nowhere", false, "", "", "A9 Nowhere", ""},
        {"S87 Nowhere", false, "", "", "S87 Nowhere", ""},
        {"S08 Nowhere", false, "", "", "S08 Nowhere", ""},
        {"S8a", false, "", "", "S8a", ""},
        // cut short by the phone
        {"Netto /...", false, "", "", "Netto", ""},
        {"Netto / \xE2\x80\xA6", false, "", "", "Netto", ""},
        {"Netto /", false, "", "", "Netto", ""},
        {"Netto...", false, "", "", "Netto...", ""},
        // two lines
        {"Netto / Fabryczna 82", false, "", "", "Netto", "Fabryczna 82"},
        {"w kierunku: Netto / ul. Fabryczna 82", true, "", "", "Netto", "Fabryczna 82"},
        {"Netto, Fabryczna 82", true, "", "", "Netto", "Fabryczna 82"},
        {"Netto, Fabryczna 82", false, "", "", "Netto, Fabryczna 82", ""},
        {"Netto\nFabryczna 82", false, "", "", "Netto", "Fabryczna 82"},
        {"Netto", true, "Fabryczna 82, 05-092 Łomianki", "", "Netto", "Fabryczna 82"},
        {"Netto", false, "Fabryczna 82", "", "Netto", ""},
        {"Fabryczna 82", true, "Fabryczna 82, Łomianki", "", "Fabryczna 82", ""}};
    for (size_t i = 0; i < sizeof(kCases) / sizeof(kCases[0]); ++i) {
        const Case& c = kCases[i];
        RoadText r;
        read_road(c.road, c.arrival, c.address, true, r);
        char shields[64] = "";
        for (unsigned k = 0; k < r.shields; ++k) {
            const size_t n = strlen(shields);
            snprintf(shields + n, sizeof(shields) - n, "%s%s%c", k ? " " : "", r.shield[k].text,
                     r.shield[k].colour == ShieldRed ? 'r' : r.shield[k].colour == ShieldYellow ? 'y' : 'g');
        }
        const bool ok = !strcmp(shields, c.shields) && !strcmp(r.name, c.name) && !strcmp(r.second, c.second);
        if (!ok) printf("'%s': shields '%s' name '%s' second '%s'\n", c.road, shields, r.name, r.second);
        assert(ok);
    }
    RoadText r;
    read_road("S8 Białystok", false, "", false, r);          // shields = off
    assert(!r.shields && !strcmp(r.name, "S8 Białystok"));
    // the longest name a packet holds
    char longest[aa_cluster::NavTextMax + 1];
    memset(longest, 'a', sizeof(longest) - 1);
    longest[sizeof(longest) - 1] = 0;
    read_road(longest, true, longest, true, r);
    assert(!strcmp(r.name, longest) && !r.second[0]);
    printf("road_text: all tests passed\n");
    return 0;
}
