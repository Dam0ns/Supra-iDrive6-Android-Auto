// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// The vector HUD renderer (src/cluster/video/hud_renderer.hpp): roundabout exits drawn at the right heading in both
// traffic directions, maneuver mapping, Polish text from the built-in font, the cruise card, the background alpha,
// every size drawn inside its canvas, and the Stage 5 fallback rule (source, confidence, step, age).
#include "cluster/video/hud_renderer.hpp"
#include "cluster/video/hud_options.hpp"
#include "cluster/video/hud_settings.hpp"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <vector>
#include <string.h>

using namespace aa_cluster;
using namespace aa_cluster::hud;

static uint8_t px[800 * 480 * 4];

static NavState roundabout(int type, int angle, int exit) {
    NavState st;
    nav_clear(st.f);
    st.f.flags = FlagGuidance | FlagStepMetres | FlagExitAngle | FlagExitNumber;
    st.f.aa_type = uint8_t(type);
    st.f.step_m = 150;
    st.f.exit_angle = int16_t(angle);
    st.f.exit_number = uint8_t(exit);
    st.f.step_seq = 5;
    st.received_ms = 0;
    return st;
}

static bool is_accent(const Canvas& cv, int x, int y) {
    if (x < 0 || y < 0 || x >= cv.w || y >= cv.h) return false;
    const uint8_t* p = cv.px + y * cv.stride + x * 4;
    const Palette pal = default_palette();
    return abs(p[2] - pal.accent.r) < 30 && abs(p[1] - pal.accent.g) < 30 && abs(p[0] - pal.accent.b) < 30;
}
// Accent pixels next to the point at radius r along heading h from the ring's centre.
static unsigned accent_at(const Canvas& cv, float h, float r) {
    const Layout L = layout_for(cv.w, cv.h);
    const float size = IconSize * L.s;
    const float cx = L.X(IconX) + size * 0.5f, cy = L.Y(IconY) + size * RingCY / 100.0f;
    const int x = int(cx + r * size / 100.0f * hx(h)), y = int(cy + r * size / 100.0f * hy(h));
    unsigned n = 0;
    const int near = size < 100 ? 2 : 3;   // a wider look at a small icon would reach the ring beside the point
    for (int dy = -near; dy <= near; ++dy)
        for (int dx = -near; dx <= near; ++dx) n += is_accent(cv, x + dx, y + dy);
    return n;
}

static void test_roundabout_exits() {
    static const int kAngles[] = {45, 90, 135, 180, 225, 270, 315};
    for (int k = 0; k < 2; ++k) {
        Canvas cv = {px, k ? 620 : 277, k ? 313 : 160, unsigned((k ? 620 : 277) * 4)};
        for (int traffic = 0; traffic < 2; ++traffic) {
            const bool cw = traffic == 1;
            for (int i = 0; i < 7; ++i) {
                // ENTER_AND_EXIT_CCW_WITH_ANGLE (right-hand traffic) / ..._CW_WITH_ANGLE (left-hand traffic)
                NavState st = roundabout(cw ? 33 : 35, kAngles[i], i + 1);
                assert(maneuver_of(st.f).glyph == GlyphRoundabout && maneuver_of(st.f).clockwise == cw);
                render_hud(st, 0, cv, 255);
                const float h = exit_heading(cw, kAngles[i]);
                // the exit arm is drawn where the exit is, outside the ring
                assert(accent_at(cv, h, RingR + 10) > 10);
                // and nowhere else outside the ring (the mirror image, the opposite side)
                const float mirror = wrap360(360.0f - h);
                if (fabsf(wrap360(mirror - h + 180) - 180) > 40) assert(accent_at(cv, mirror, RingR + 10) == 0);
                // the way round starts at the entry and runs the right way: just past the entry it is lit on the
                // travel side only
                const float after = wrap360(cw ? 180 + 35 : 180 - 35), before = wrap360(cw ? 180 - 35 : 180 + 35);
                assert(accent_at(cv, after, RingR) > 10);
                if (kAngles[i] <= 270) assert(accent_at(cv, before, RingR) == 0);
            }
        }
    }
    // Right-hand traffic: exit 90 is on the right, 270 on the left. Left-hand traffic: the other way round.
    assert(exit_heading(false, 90) == 90 && exit_heading(false, 270) == 270 && exit_heading(false, 180) == 0);
    assert(exit_heading(true, 90) == 270 && exit_heading(true, 270) == 90);
    // The plain ENTER / EXIT types follow the traffic side.
    NavState st = roundabout(30, 90, 1);
    assert(!maneuver_of(st.f).clockwise);
    st.f.flags |= FlagLeftTraffic;
    assert(maneuver_of(st.f).clockwise);
    // A missing or out-of-range angle never invents an exit.
    st = roundabout(35, 0, 2);
    assert(maneuver_of(st.f).exit_angle == 0);
    st = roundabout(35, 361, 2);
    assert(maneuver_of(st.f).exit_angle == 0);
    // Without an angle: the whole ring in amber (no gap, no exit arm), a white chevron at the top
    Canvas cv = {px, 277, 160, 277 * 4};
    for (int traffic = 0; traffic < 2; ++traffic) {
        st = roundabout(traffic ? 33 : 35, 0, 3);
        st.f.flags &= uint8_t(~FlagExitAngle);
        render_hud(st, 0, cv, 255);
        for (int h = 30; h < 360; h += 30)
            assert(accent_at(cv, float(h), RingR) > 10);
        for (int h = 0; h < 360; h += 45) assert(accent_at(cv, float(h), RingR + 10) == 0);
        const Layout L = layout_for(cv.w, cv.h);
        const float size = IconSize * L.s;
        const int tx = int(L.X(IconX) + size * 0.5f), ty = int(L.Y(IconY) + size * (RingCY - RingR) / 100.0f);
        unsigned white = 0;
        for (int dy = -3; dy <= 3; ++dy)
            for (int dx = -4; dx <= 4; ++dx) {
                const uint8_t* p = px + (ty + dy) * cv.stride + (tx + dx) * 4;
                white += p[0] > 200 && p[1] > 200 && p[2] > 200;
            }
        assert(white > 4);
    }
}

static void test_maneuver_mapping() {
    NavVectorFields f;
    nav_clear(f);
    struct { int type; Glyph glyph; bool left; } kCases[] = {
        {1, GlyphStraight, false}, {36, GlyphStraight, false}, {3, GlyphKeep, true}, {4, GlyphKeep, false},
        {5, GlyphSlight, true}, {8, GlyphNormal, false}, {9, GlyphSharp, true}, {12, GlyphUTurn, false},
        {15, GlyphNormal, true}, {22, GlyphOffRamp, false}, {25, GlyphKeep, true}, {28, GlyphMerge, false},
        {44, GlyphRoundabout, false}, {39, GlyphDestination, false}, {37, GlyphStraight, false}, {0, GlyphStraight, false}};
    for (size_t i = 0; i < sizeof(kCases) / sizeof(kCases[0]); ++i) {
        f.aa_type = uint8_t(kCases[i].type);
        const Maneuver m = maneuver_of(f);
        assert(m.glyph == kCases[i].glyph && m.left == kCases[i].left);
    }
}

static void test_polish_text() {
    // Every Polish letter has its own glyph in each built-in font (no head unit font, no '?').
    static const char* const kLetters = "ąćęłńóśźżĄĆĘŁŃÓŚŹŻ";
    const card::Font* fonts[] = {&card::kBold34, &card::kBold28, &card::kRegular22, &card::kRegular17};
    for (int k = 0; k < 4; ++k) {
        const char* s = kLetters;
        const card::GlyphView q = card::glyph_for(*fonts[k], '?');
        int letters = 0;
        while (*s) {
            const unsigned c = card::next_char(s);
            assert(card::glyph_index(c) >= 0);
            const card::GlyphView g = card::glyph_for(*fonts[k], c);
            assert(g.alpha && g.alpha != q.alpha && g.w > 0);
            ++letters;
        }
        assert(letters == 18);
    }
    // A long Polish name is cut with "..." inside its box, never past it.
    Canvas cv = {px, 277, 160, 277 * 4};
    cv.clear(255);
    const float w = draw_text(cv, card::kBold28, 10, 40, 150, "Aleja Marszałka Józefa Piłsudskiego", 0.82f,
                              default_palette().primary);
    assert(w <= 150 && w > 100);
    for (int y = 0; y < 160; ++y)
        for (int x = 161; x < 277; ++x) assert(!px[(y * 277 + x) * 4]);
    // the distance: the phone's text and unit, or metres rounded the way a driver reads them
    NavVectorFields f;
    nav_clear(f);
    char fig[24], unit[8];
    strcpy(f.dist_text, "0,3");
    f.aa_unit = 2;
    format_distance(f, fig, sizeof(fig), unit, sizeof(unit));
    assert(!strcmp(fig, "0,3") && !strcmp(unit, "km"));
    f.dist_text[0] = 0;
    f.flags = FlagStepMetres;
    f.step_m = 347;
    format_distance(f, fig, sizeof(fig), unit, sizeof(unit));
    assert(!strcmp(fig, "350") && !strcmp(unit, "m"));
    f.step_m = 12449;
    format_distance(f, fig, sizeof(fig), unit, sizeof(unit));
    assert(!strcmp(fig, "12") && !strcmp(unit, "km"));
    f.step_m = 1260;
    format_distance(f, fig, sizeof(fig), unit, sizeof(unit));
    assert(!strcmp(fig, "1.3") && !strcmp(unit, "km"));
}

static void test_cruise_and_alpha() {
    NavState st = roundabout(8, 0, 0);
    st.f.flags = FlagGuidance | FlagStepMetres | FlagCruise;
    st.f.step_m = 12000;
    st.f.oil = 1450;   // very hot: drawn in the hot colour
    st.f.coolant = 880;
    st.f.outside = NavTempNone;
    strcpy(st.f.title, "Kult - Arahja");
    Canvas cv = {px, 277, 160, 277 * 4};
    render_hud(st, 0, cv, 0);
    const Palette pal = default_palette();
    unsigned hot = 0, transparent = 0;
    for (int i = 0; i < 277 * 160; ++i) {
        const uint8_t* p = px + i * 4;
        if (abs(p[2] - pal.hot.r) < 20 && abs(p[1] - pal.hot.g) < 20 && abs(p[0] - pal.hot.b) < 20) ++hot;
        if (!p[3]) { assert(!p[0] && !p[1] && !p[2]); ++transparent; }
    }
    assert(hot > 50);
    assert(transparent > 277 * 160 / 2);   // the background stays see-through with alpha 0
    render_hud(st, 0, cv, 255);
    for (int i = 0; i < 277 * 160; ++i) assert(px[i * 4 + 3] == 255);
}

// Pixels in the colour within the rectangle.
static unsigned count_colour(const Canvas& cv, int x0, int y0, int x1, int y1, Rgb c) {
    unsigned n = 0;
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x) {
            const uint8_t* p = cv.px + y * cv.stride + x * 4;
            if (abs(p[2] - c.r) < 30 && abs(p[1] - c.g) < 30 && abs(p[0] - c.b) < 30) ++n;
        }
    return n;
}

static void test_style() {
    // Polish abbreviations: whole words only, then the rest unchanged
    char out[NavTextMax + 1];
    abbreviate_road("Aleja Marszałka Józefa Piłsudskiego", out, sizeof(out));
    assert(!strcmp(out, "Al. Marsz. Józefa Piłsudskiego"));
    abbreviate_road("Plac Świętego Jana", out, sizeof(out));
    assert(!strcmp(out, "pl. św. Jana"));
    abbreviate_road("Rondo Bohaterów Wojska Polskiego", out, sizeof(out));
    assert(!strcmp(out, "R. Boh. WP"));
    abbreviate_road("Wybrzeże Powstańców Warszawy", out, sizeof(out));
    assert(!strcmp(out, "Wyb. Powst. Warszawy"));
    abbreviate_road("Kaplica Aleja", out, sizeof(out));   // "Aleja" at the end has no space after it
    assert(!strcmp(out, "Kaplica Aleja"));
    abbreviate_road("Nowaleja Ulica x", out, sizeof(out));   // inside a word: no
    assert(!strcmp(out, "Nowaleja ul. x"));
    // the safe area: nothing of the icon in the top or left 8 pixels, 10 above the road name's capitals
    Canvas cv = {px, 277, 160, 277 * 4};
    for (int type = 0; type <= 46; ++type) {
        NavState st = roundabout(type, type == 34 ? 180 : 315, 2);
        st.f.flags &= uint8_t(~FlagStepMetres);   // no bar
        render_hud(st, 0, cv, 255);
        for (int y = 0; y < 160; ++y)
            for (int x = 0; x < 277; ++x)
                if (y < 8 || x < 8 || (x < 130 && y > 121)) assert(!px[(y * 277 + x) * 4 + 1]);
    }
    // a style: colours, no bar, no exit number, no road; the debug line in the accent colour
    NavState st = roundabout(35, 90, 3);
    strcpy(st.f.road, "Ząbkowska");
    st.f.has_style = true;
    st.f.style = nav_style_default();
    const NavRgb green = {0, 255, 0};
    st.f.style.accent = green;
    render_hud(st, 0, cv, 255);
    const Rgb g = {0, 255, 0}, white = {255, 255, 255};
    assert(count_colour(cv, 0, 0, 277, 160, g) > 200 && count_colour(cv, 0, 0, 277, 160, default_palette().accent) == 0);
    assert(count_colour(cv, 0, 98, 277, 160, white) > 50);            // the road name
    st.f.style.show &= uint8_t(~(ShowRoad | ShowBar));
    render_hud(st, 0, cv, 255);
    assert(count_colour(cv, 0, 98, 277, 160, white) == 0);
    assert(count_colour(cv, ColX, BarY, ColRight, BarY + BarH, g) == 0);
    st.f.style.show |= ShowDebug;
    render_hud(st, 0, cv, 255);
    assert(count_colour(cv, 0, 98, 277, 160, g) > 5 && count_colour(cv, 0, 98, 277, 160, white) == 0);
    // the style's alpha wins over the player's
    st.f.style.alpha = 0;
    render_hud(st, 0, cv, 255);
    assert(px[3] == 0);
    // the debug line
    NavVectorFields f;
    nav_clear(f);
    strcpy(f.dist_text, "1.2");
    f.aa_unit = 2;
    char line[64];
    f.aa_api = NavApiLegacy;
    f.flags = FlagExitAngle;
    f.exit_angle = 90;
    nav_debug_line(f, line, sizeof(line));
    assert(!strcmp(line, "8004 t0 a90 n- L0 u2 1.2 #0"));
    nav_debug_line(f, line, sizeof(line), false);
    assert(!strcmp(line, "8004 t0 a90 n- L0 u2 1.2"));
}

static void test_inside_canvas() {
    // Drawn with a guard band around the canvas: nothing is written past its rows or its width.
    static const int kSizes[][2] = {{277, 160}, {620, 313}, {460, 237}, {100, 60}};
    for (int k = 0; k < 4; ++k) {
        const int w = kSizes[k][0], h = kSizes[k][1], stride = (w + 16) * 4;
        static uint8_t guarded[(800 + 16) * (480 + 2) * 4];
        memset(guarded, 0x5A, sizeof(guarded));
        Canvas cv = {guarded + stride, w, h, unsigned(stride)};
        for (int type = 0; type <= 46; ++type) {
            NavState st = roundabout(type, 300, 12);
            strcpy(st.f.road, "Bardzo długa nazwa ulicy, która na pewno się nie zmieści");
            st.f.lanes = NavMaxLanes;
            for (int i = 0; i < NavMaxLanes; ++i) { st.f.lane[i].count = 1; st.f.lane[i].shape[0] = uint8_t(i % 10); }
            render_hud(st, 0, cv, 255);
        }
        for (int i = 0; i < stride; ++i) assert(guarded[i] == 0x5A && guarded[stride * (h + 1) + i] == 0x5A);
        for (int y = 0; y < h; ++y)
            for (int x = w * 4; x < stride; ++x) assert(guarded[stride * (y + 1) + x] == 0x5A);
    }
}

static void test_geometry_fallback() {
    NavState st = roundabout(35, 235, 3);
    NavJunction& j = st.f.junction;
    j.present = true;
    j.source = GeometryExternal;
    j.confidence = 80;
    j.kind = JunctionRoundabout;
    j.step_seq = st.f.step_seq;
    j.age_ms = 100;
    st.received_ms = 10000;
    assert(geometry_usable(st, 10000) && !strcmp(choose_renderer(st, 10000).name(), "external"));
    j.confidence = 79;
    assert(!geometry_usable(st, 10000) && !strcmp(choose_renderer(st, 10000).name(), "basic"));
    j.confidence = 100;
    j.source = GeometryAaOnly;
    assert(!geometry_usable(st, 10000));
    j.source = GeometryExternal;
    j.step_seq = st.f.step_seq + 1;   // made for another step
    assert(!geometry_usable(st, 10000));
    j.step_seq = st.f.step_seq;
    assert(geometry_usable(st, 10000 + GeometryMaxAgeMs - 101));
    assert(!geometry_usable(st, 10000 + GeometryMaxAgeMs - 100));   // stale with the time since it came
    j.age_ms = GeometryMaxAgeMs;                                     // stale when sent
    assert(!geometry_usable(st, 10000));
    j.age_ms = 0;
    j.kind = JunctionNone;
    assert(!geometry_usable(st, 10000));
    j.kind = JunctionRoundabout;
    j.present = false;
    assert(!geometry_usable(st, 10000));
    // With unusable geometry the picture is exactly the basic one: no mix of the two.
    static uint8_t a[277 * 160 * 4], b[277 * 160 * 4];
    Canvas ca = {a, 277, 160, 277 * 4}, cb = {b, 277, 160, 277 * 4};
    NavState plain = roundabout(35, 235, 3);
    render_hud(plain, 10000, ca, 255);
    j.present = true;
    j.confidence = 60;
    j.arms = 1;
    j.arm[0].heading = 40;
    j.arm[0].role = ArmOther;
    assert(!strcmp(render_hud(st, 10000, cb, 255), "basic"));
    assert(!memcmp(a, b, sizeof(a)));
    j.confidence = 95;
    assert(!strcmp(render_hud(st, 10000, cb, 255), "external"));
    assert(memcmp(a, b, sizeof(a)) != 0);
}

// The defaults nbt-aad starts from without hud-vector.conf (hud_options_file.hpp).
static bool env_wants_temps() {
    static HudOptions o;
    hud_options_reset(o, idle_distance_m(), background_alpha());
    return hud_wants_temps(o, vector_setting());
}

static void test_settings() {
    // Cruise beyond the distance, back to the maneuver within it, with 10 % hysteresis on the way out.
    assert(!cruise_next(false, true, 5000, 0));          // off
    assert(!cruise_next(false, false, 5000, 1000));      // no distance known
    assert(cruise_next(true, false, 0, 1000));           // a new step's distance not there yet: stays
    assert(!cruise_next(true, false, 0, 0));
    assert(!cruise_next(false, true, 20000, 20000));
    assert(cruise_next(false, true, 20001, 20000));
    assert(cruise_next(true, true, 18000, 20000));       // stays
    assert(!cruise_next(true, true, 17999, 20000));
    assert(!cruise_next(false, true, 19000, 20000));     // on the way back up: not before 20 km again
    unsetenv("NBT_KOMBI_HUD_VECTOR");
    unsetenv("NBT_KOMBI_HUD_IDLE_DIST_M");
    unsetenv("NBT_KOMBI_HUD_ALPHA");
    assert(!vector_setting() && idle_distance_m() == 20000 && background_alpha() == 255 && !env_wants_temps());
    setenv("NBT_KOMBI_HUD_VECTOR", "1", 1);
    setenv("NBT_KOMBI_HUD_IDLE_DIST_M", "1500", 1);
    setenv("NBT_KOMBI_HUD_ALPHA", "0", 1);
    assert(vector_setting() && idle_distance_m() == 1500 && background_alpha() == 0 && env_wants_temps());
    setenv("NBT_KOMBI_HUD_IDLE_DIST_M", "12km", 1);      // not a number: the default
    setenv("NBT_KOMBI_HUD_ALPHA", "999", 1);             // clamped
    assert(idle_distance_m() == 20000 && background_alpha() == 255);
    setenv("NBT_KOMBI_HUD_VECTOR", "0", 1);
    assert(!vector_setting());
    unsetenv("NBT_KOMBI_HUD_VECTOR");
    unsetenv("NBT_KOMBI_HUD_IDLE_DIST_M");
    unsetenv("NBT_KOMBI_HUD_ALPHA");
}

// The car hides the lowest part of the HUD's inset (photo of a G31, 2026-12-22): nothing may be drawn there, long
// letters included; road_y moves the line. Setting off, "0 m" and its bar are left out.
static int lowest_row(const Canvas& cv) {
    for (int y = cv.h - 1; y >= 0; --y)
        for (int x = 0; x < cv.w; ++x)
            if (cv.px[y * cv.stride + x * 4 + 1] > 40) return y;
    return -1;
}
static void test_visible_area() {
    Canvas cv = {px, 277, 160, 277 * 4};
    for (int cruise = 0; cruise < 2; ++cruise) {
        NavState st = roundabout(8, 0, 0);
        strcpy(st.f.road, "w kierunku: \xC5\x9Awi\xC4\x99tojerska, gpqy");
        strcpy(st.f.title, "gpqy");
        if (cruise) st.f.flags |= FlagCruise;
        render_hud(st, 0, cv, 255);
        assert(lowest_row(cv) > 110 && lowest_row(cv) <= 126);
        st.f.has_style = true;
        st.f.style = nav_style_default();
        st.f.style.road_y = StyleRoadYMin;
        const int before = lowest_row(cv);
        render_hud(st, 0, cv, 255);
        assert(before - lowest_row(cv) == StyleRoadYDefault - StyleRoadYMin);
    }
    static uint8_t other[277 * 160 * 4];
    Canvas co = {other, 277, 160, 277 * 4};
    NavState st = roundabout(1, 0, 0);
    st.f.step_m = 0;
    strcpy(st.f.dist_text, "0");
    st.f.aa_unit = 1;
    render_hud(st, 0, cv, 255);
    for (int y = 0; y < 60; ++y) for (int x = ColX - 4; x < 277; ++x) assert(px[(y * 277 + x) * 4 + 1] == 0);
    st.f.aa_type = 8;                                  // a turn at 0 m still says so
    render_hud(st, 0, co, 255);
    bool said = false;
    for (int x = ColX; x < 277; ++x) said = said || other[(30 * 277 + x) * 4 + 1] > 200;
    assert(said);
}

// NavParts: each one alone changes the page it is for, the usual ones are not sent, and the frame stays above the car's line.
static void test_parts() {
    static uint8_t other[277 * 160 * 4], wire[MaxNavPayload];
    Canvas cv = {px, 277, 160, 277 * 4}, co = {other, 277, 160, 277 * 4};
    for (int bit = 0; bit < 8; ++bit) {
        NavState st = roundabout(8, 0, 0);
        NavVectorFields& f = st.f;
        const bool far = (1 << bit) & (PartArrival | PartRest);
        f.flags = FlagGuidance | FlagStepMetres;
        f.step_m = far ? 4200 : 200;
        strcpy(f.dist_text, far ? "4,2" : "200");
        f.aa_unit = far ? 3 : 1;
        strcpy(f.road, "Wolska");
        f.dest_s = 1320; f.dest_unit = 3;
        strcpy(f.dest_text, "20"); strcpy(f.eta, "15:31");
        f.has_style = true;
        f.style = nav_style_default();
        if ((1 << bit) == PartLaneLines) {
            f.lanes = 3;
            for (int i = 0; i < 3; ++i) { f.lane[i].count = 1; f.lane[i].shape[0] = 1; }
        }
        if ((1 << bit) & (PartAlertWord | PartAlertFrame)) {
            f.alert_state = AlertAhead; f.alert_type = AlertPolice; f.alert_m = 800; f.alert_limit = 70;
            strcpy(f.alert_text, "Policja");
        }
        const unsigned usual = nav_vector_payload(wire, sizeof(wire), f);
        render_hud(st, 0, cv, 255);
        f.style.parts = uint8_t(PartsUsual ^ (1 << bit));
        const unsigned n = nav_vector_payload(wire, sizeof(wire), f);
        assert(usual && n == usual + 5);
        NavVectorFields back;
        assert(parse_nav_vector(wire, n, back) && back.style.parts == f.style.parts && nav_same_style(back.style, f.style));
        render_hud(st, 0, co, 255);
        assert(memcmp(px, other, sizeof(other)));
        if ((1 << bit) == PartAlertFrame) {
            f.style.place[PlaceAll].y = 20;                // where it stands in a G31
            render_hud(st, 0, co, 255);
            assert(lowest_row(co) <= 142);
        }
    }
}

// all.y moves the whole picture by exactly that much; one element's place leaves the others alone; the grid is drawn.
static void test_places() {
    static uint8_t other[277 * 160 * 4];
    Canvas cv = {px, 277, 160, 277 * 4}, co = {other, 277, 160, 277 * 4};
    NavState st = roundabout(8, 0, 0);
    strcpy(st.f.road, "Wolska");
    st.f.has_style = true;
    st.f.style = nav_style_default();
    render_hud(st, 0, cv, 255);
    st.f.style.place[PlaceAll].y = 12;
    render_hud(st, 0, co, 255);
    assert(!memcmp(px, other + 12 * 277 * 4, (160 - 12) * 277 * 4));
    st.f.style.place[PlaceAll].y = 0;
    st.f.style.place[PlaceRoad].y = 9;
    render_hud(st, 0, co, 255);
    assert(lowest_row(co) == lowest_row(cv) + 9 && !memcmp(px, other, 90 * 277 * 4));
    st.f.style.place[PlaceRoad].y = 277;               // out of the picture altogether
    st.f.style.place[PlaceIcon].size = 300;
    render_hud(st, 0, co, 255);
    st.f.style = nav_style_default();
    st.f.style.grid = true;
    render_hud(st, 0, co, 255);
    assert(other[1] > 40 && other[(159 * 277 + 276) * 4 + 1] > 40);   // its border is the picture's edge

    // Moved down: a long name ends before the corner the car hides, and an address stays readable.
    st.f.style = nav_style_default();
    st.f.style.place[PlaceAll].y = 20;
    strcpy(st.f.road, "Bohater\xC3\xB3w Getta Jagiello\xC5\x84skiego");
    render_hud(st, 0, co, 255);
    for (int y = LowY; y < 160; ++y) for (int x = LowRight + 1; x < 277; ++x) assert(other[(y * 277 + x) * 4 + 1] < 40);
    st.f.aa_type = 39;
    strcpy(st.f.road, "Netto");
    strcpy(st.f.address, "ul. Fabryczna 82, gjy");
    render_hud(st, 0, co, 255);
    assert(lowest_row(co) > LastBaseline && lowest_row(co) <= LastBaseline + 6);
    st.f.style.mark = 2;                               // the small number: in the corner, whatever has moved
    render_hud(st, 0, cv, 255);
    unsigned in = 0;
    for (int y = 0; y < 160; ++y) for (int x = 0; x < 277; ++x) {
        const bool differs = memcmp(px + (y * 277 + x) * 4, other + (y * 277 + x) * 4, 4) != 0;
        assert(!differs || (x > 225 && x < 252 && y > 5 && y < 26));
        in += differs;
    }
    assert(in > 20);
}

static NavState route_state(int type, int metres) {
    NavState st;
    nav_clear(st.f);
    st.f.flags = FlagGuidance | (metres >= 0 ? FlagStepMetres : 0);
    st.f.aa_type = uint8_t(type);
    st.f.step_m = metres;
    st.f.aa_unit = 1;
    st.f.dest_s = 2160;
    st.f.dest_unit = 3;
    strcpy(st.f.dest_text, "20");
    strcpy(st.f.eta, "15:31");
    strcpy(st.f.road, "Wolska");
    return st;
}
// The icon after "Then", as large as the phone can draw it, stays clear of the route's row above and the road below: in the
// car a U-turn touched the comma of "8,3 km".
static void test_next_clear() {
    static uint8_t without[277 * 160 * 4];
    Canvas cv = {px, 277, 160, 277 * 4}, co = {without, 277, 160, 277 * 4};
    static VideoIcon card;
    card.clear();
    card.w = card.h = 20;
    NavState st = route_state(1, -1);
    st.icon = &card;
    st.f.has_style = true;
    st.f.style = nav_style_default();
    st.f.style.text |= TextVideoIcon | TextComma | TextPolish;
    strcpy(st.f.dest_text, "8,3");
    render_hud(st, 0, co, 255);
    card.next.w = card.next.h = 20;
    memset(card.next.a, 255, sizeof(card.next.a));
    render_hud(st, 0, cv, 255);
    int first = 160, last = 0, comma = 0;
    for (int y = 0; y < 160; ++y)
        for (int x = ColX; x < StatusX; ++x) {
            const int at = (y * 277 + x) * 4 + 1;
            if (without[at] > 40 && y < 80) comma = y;
            if (px[at] > 200 && without[at] < 40) { if (y < first) first = y; if (y > last) last = y; }
        }
    assert(comma >= RowBaseline && first - comma >= 2 && last < 92);
}

static void test_route_and_bar() {
    Canvas cv = {px, 277, 160, 277 * 4};
    const Rgb far = {150, 150, 150}, now = {255, 230, 170}, soft = {190, 190, 190}, white = {255, 255, 255};
    const int y0 = BarY + 2, y1 = BarY + BarH - 2;
    struct { int metres; Rgb colour; } kBar[] = {{800, far}, {300, default_palette().accent}, {30, now}};
    for (int i = 0; i < 3; ++i) {
        NavState st = route_state(8, kBar[i].metres);
        render_hud(st, 0, cv, 255);
        assert(count_colour(cv, ColX, y0, ColX + 8, y1, kBar[i].colour) > 8);
        // the remaining time is below the bar only near the maneuver
        assert((count_colour(cv, ColX, StripY, StripRight, StripY + StripH, white) > 60) == (kBar[i].metres <= 1000));
    }
    // far away the rest of the route has the bar's place, and nothing without the option
    NavState st = route_state(8, 3000);
    render_hud(st, 0, cv, 255);
    assert(count_colour(cv, ColX, RowBaseline - 14, ColRight, RowBaseline, soft) > 40);
    assert(count_colour(cv, ColX, StripY + 4, StripRight, StripY + StripH, far) > 20);
    st.f.has_style = true;
    st.f.style = nav_style_default();
    st.f.style.cruise &= uint8_t(~PageRoute);
    render_hud(st, 0, cv, 255);
    assert(count_colour(cv, ColX, y0, ColX + 8, y1, far) > 8);
    // no distance: the time is the large figure
    st = route_state(36, -1);
    render_hud(st, 0, cv, 255);
    assert(count_colour(cv, ColX, 14, ColRight, DistBaseline, white) > 150);
    // Setting off, Google Maps sends "0" "m" without the metres (photo of the car, 2026-12-22): the time alone, not over it
    static uint8_t alone[277 * 160 * 4];
    Canvas ca = {alone, 277, 160, 277 * 4};
    st = route_state(1, -1);
    render_hud(st, 0, ca, 255);
    strcpy(st.f.dist_text, "0");
    render_hud(st, 0, cv, 255);
    assert(!memcmp(px, alone, sizeof(alone)));
    // at a turn "0 m" is the distance and stays
    st = route_state(8, -1);
    strcpy(st.f.dist_text, "0");
    // another distance without the metres is a distance: no route figures over it
    for (int i = 0; i < 2; ++i) {
        const NavState full = st;
        render_hud(st, 0, cv, 255);
        assert(count_colour(cv, ColX, 14, ColRight, DistBaseline, white) > 60);
        strcpy(st.f.eta, "");
        st.f.dest_s = 0;
        st.f.dest_text[0] = 0;
        render_hud(st, 0, ca, 255);
        for (int y = 0; y < StripY; ++y) assert(!memcmp(px + y * 277 * 4, alone + y * 277 * 4, 277 * 4));
        st = full;
        strcpy(st.f.dist_text, "350");
    }
    // far away the arrival is right above the status place: clear rows between them, and the status ends above the road
    for (int k = 0; k < 6; ++k) {
        static const int kFlags[] = {StatusHotOil, StatusHotCoolant, StatusRegen, StatusRegen, 0, 0};
        st = route_state(8, 3400);
        strcpy(st.f.road, "");
        st.f.status_flags = uint8_t(kFlags[k]);
        st.f.status_hot = 1180;
        st.f.status_egt = int16_t(k == 3 ? NavTempNone : 6100);
        st.f.status_dot = uint8_t(k == 3 || k == 4 ? DotCold : k == 5 ? DotYellow : DotNone);
        render_hud(st, 0, cv, 255);
        int above = 0, inside = 0, below = 0;
        for (int y = StatusY; y < 110; ++y)
            for (int x = StatusX - 4; x < 277; ++x) {
                const uint8_t* p = px + (y * 277 + x) * 4;
                if (p[0] < 60 && p[1] < 60 && p[2] < 60) continue;
                ++(y < StatusY + 6 ? above : y < StatusY + StatusH + 3 ? inside : below);
            }
        assert(!above && inside > 60 && !below);
    }
    // a regeneration that has finished: "DPF OK" in green, on the maneuver page and on both pages without a destination
    for (int k = 0; k < 3; ++k) {
        int green[2];
        for (int with = 0; with < 2; ++with) {
            st = route_state(8, 250);
            if (k) { st.f.flags = 0; st.f.idle_view = uint8_t(k == 1 ? IdleQuiet : IdleInfo); }
            st.f.status_flags = uint8_t(with ? StatusRegenDone : StatusRegen);
            st.f.status_egt = 6100;
            const HudStatusOverlay o = status_of(st.f);
            assert(o.visible && o.good == (with == 1) && !strcmp(o.text, "DPF") && !strcmp(o.value, with ? "OK" : "610\xC2\xB0""C"));
            cv.clear(255);
            render_hud(st, 0, cv, 255);
            green[with] = 0;
            for (int i = 0; i < 277 * 160; ++i) green[with] += px[i * 4] == kStatusGreen.b && px[i * 4 + 1] == kStatusGreen.g && px[i * 4 + 2] == kStatusGreen.r;
        }
        assert(!green[0] && green[1] > 40);
    }
    st = route_state(8, 250);
    st.f.status_flags = StatusRegenSoon;
    st.f.status_load = 100;
    {
        const HudStatusOverlay o = status_of(st.f);
        assert(o.visible && o.plain && !o.good && !o.hot && !strcmp(o.text, "DPF") && !strcmp(o.value, "100%"));
        st.f.status_flags |= StatusRegen;                // one that runs goes first
        assert(!status_of(st.f).plain);
        CruiseReason reason;                             // and a notice that may stay all day does not turn the page
        st.f.status_flags = StatusRegenSoon;
        assert(!reason.next(st.f, 100));
        st.f.status_flags = StatusRegen;
        assert(reason.next(st.f, 100));
    }
    // beside a status an hour and more is written briefly, with larger digits
    {
        char text[32];
        st = route_state(8, 250);
        st.f.dest_s = 5100;
        route_text(st.f, RouteTime, false, text, sizeof(text));
        assert(!strcmp(text, "1 h 25 min"));
        route_text(st.f, RouteTime, false, text, sizeof(text), true);
        assert(!strcmp(text, "1 h 25"));
        const RoutePart time = RouteTime;
        const Rgb col[1] = {white};
        int tall[2];
        for (int k = 0; k < 2; ++k) {                    // room for the long form, room for the brief one only
            cv.clear(255);
            const float room = k ? route_part(cv, st.f, 0, RouteTime, false, 0, 0, 16, white, false, true) + 1 : 200;
            assert(route_row(cv, st.f, 0, &time, 1, false, 10, 60, room, 16, 0, col));
            int top = 160, right = 0;
            for (int y = 0; y < 160; ++y) for (int x = 0; x < 277; ++x)
                if (px[(y * 277 + x) * 4] > 128) { if (y < top) top = y; if (x > right) right = x; }
            tall[k] = 60 - top;
            assert(right < 10 + room + 1);
        }
        assert(tall[0] == tall[1]);
    }
    // the status place: empty without a status whatever is drawn (lanes may use it), and with one nothing else is in it
    for (int type = 0; type <= 46; ++type)
        for (int metres = -1; metres < 6000; metres = metres < 0 ? 0 : metres * 3 + 20)
            for (int lanes = 0; lanes <= NavMaxLanes; lanes += 4) {
                st = route_state(type, metres);
                st.f.next_type = uint8_t(type);
                st.f.dest_s = 40000;
                strcpy(st.f.road, "Netto / Fabryczna 82");
                for (int with = 0; with < 2; ++with) {
                    if (with != (lanes > 0)) continue;
                    st.f.status_dot = uint8_t(with ? DotCold : DotNone);
                    st.f.status_flags = uint8_t(with ? StatusRegen : 0);
                    st.f.status_egt = 6100;
                    render_hud(st, 0, ca, 255);   // without lanes
                    st.f.lanes = uint8_t(lanes);
                    for (int i = 0; i < lanes; ++i) { st.f.lane[i].count = 1; st.f.lane[i].shape[0] = uint8_t(i % 10); st.f.lane[i].highlighted[0] = i & 1; }
                    render_hud(st, 0, cv, 255);
                    int drawn = 0;
                    for (int y = StatusY; y < StatusY + StatusH; ++y)
                        for (int x = StatusX; x < StatusX + StatusW; ++x) {
                            const int at = (y * 277 + x) * 4;
                            assert(!memcmp(px + at, alone + at, 4));
                            drawn += (px[at] | px[at + 1] | px[at + 2]) != 0;
                        }
                    assert(with ? drawn > 200 : !drawn);
                }
                assert(lowest_row(cv) <= 132);
            }
    // the status draws only in its place, on the cruise card in the top right corner
    for (int dot = DotNone; dot <= DotGreen; ++dot)
        for (int regen = 0; regen < 5; ++regen)   // 1, 2 the filter; 3, 4 too hot
            for (int cruise = 0; cruise < 2; ++cruise) {
                st = route_state(8, cruise ? 30000 : 200);
                if (cruise) st.f.flags |= FlagCruise;
                render_hud(st, 0, ca, 255);
                st.f.status_dot = uint8_t(dot);
                st.f.status_flags = uint8_t(regen > 2 ? StatusHotOil << (regen - 3) : regen ? StatusRegen : 0);
                st.f.status_egt = regen == 2 ? 10500 : NavTempNone;
                st.f.status_hot = 1210;
                if (regen == 4) st.f.style.text |= TextPolish;
                render_hud(st, 0, cv, 255);
                const int x0 = cruise ? CruiseStatusX : StatusX, y0 = cruise ? CruiseStatusY : StatusY;
                int drawn = 0;
                for (int y = 0; y < 160; ++y)
                    for (int x = 0; x < 277; ++x) {
                        if (!memcmp(px + (y * 277 + x) * 4, alone + (y * 277 + x) * 4, 4)) continue;
                        ++drawn;
                        assert(x >= x0 - 1 && x <= x0 + StatusW && y >= y0 - 1 && y <= y0 + StatusH);
                    }
                assert(dot || regen ? drawn > 80 : !drawn);
            }
    // squeezed lanes: only their arrows; wide ones have lines between them
    st = route_state(36, 200);
    st.f.lanes = 6;
    for (int i = 0; i < 6; ++i) { st.f.lane[i].count = 1; st.f.lane[i].shape[0] = 1; st.f.lane[i].highlighted[0] = true; }
    for (int k = 0; k < 2; ++k) {
        st.f.status_dot = uint8_t(k ? DotYellow : DotNone);
        render_hud(st, 0, cv, 255);
        int grey = 0;
        for (int y = StripY; y < StripY + StripH; ++y)
            for (int x = ColX; x < StripRight; ++x) {
                const uint8_t* p = px + (y * 277 + x) * 4;
                grey += p[0] > 40 && p[0] == p[1] && p[1] == p[2];
            }
        assert(k ? !grey : grey > 60);
    }
    // the card with a reason keeps the route's time; the temperatures' colours are the dot's
    st = route_state(8, 30000);
    st.f.flags |= FlagCruise;
    st.f.oil = 540; st.f.coolant = 1160; st.f.outside = 200;
    strcpy(st.f.title, "Song");
    render_hud(st, 0, cv, 255);
    const Rgb cold = {90, 170, 255}, hot = {255, 64, 48}, warming = {255, 230, 0};
    assert(count_colour(cv, 0, 60, 90, 95, cold) > 20 && count_colour(cv, 90, 60, 170, 95, hot) > 20);
    strcpy(st.f.title, "Another");
    render_hud(st, 0, ca, 255);
    assert(!memcmp(px, alone, sizeof(alone)));      // the time, not the track
    st.f.has_style = true;
    st.f.style.cruise &= uint8_t(~CruiseAuto);
    render_hud(st, 0, ca, 255);
    assert(memcmp(px, alone, sizeof(alone)));
    st.f.oil = 790;
    render_hud(st, 0, cv, 255);
    assert(count_colour(cv, 0, 60, 90, 95, warming) > 20);
    // the reason itself
    CruiseReason why;
    NavVectorFields car;
    nav_clear(car);
    assert(!why.next(car, NavTempNone) && !why.next(car, 31) && why.next(car, 30) && why.next(car, 40) && !why.next(car, 41));
    car.status_dot = DotYellow;
    assert(why.next(car, 200));
    car.status_dot = DotNone; car.status_flags = StatusRegen;
    assert(why.next(car, 200));
    // six lanes as wide as they can be while the place is free, and all of them drawn
    st = route_state(8, 200);
    st.f.lanes = 6;
    for (int i = 0; i < 6; ++i) { st.f.lane[i].count = 1; st.f.lane[i].shape[0] = 1; st.f.lane[i].highlighted[0] = true; }
    int right[2];
    for (int k = 0; k < 2; ++k) {
        st.f.status_dot = uint8_t(k ? DotYellow : DotNone);
        render_hud(st, 0, cv, 255);
        for (right[k] = 276; right[k] > 0 && !count_colour(cv, right[k], StripY, right[k] + 1, StripY + StripH, default_palette().accent);) --right[k];
    }
    assert(right[0] > StatusX + 30 && right[0] < StatusX + StatusW && right[1] < StripRight);
    // a lane with two directions: the other one's head stands out from the one to take, on its own side
    static const struct { int other, take; } kForks[] = {{1, 4}, {4, 1}, {1, 5}, {5, 1}, {1, 3}, {1, 2}, {5, 4}, {4, 5}, {7, 1}, {8, 1}};
    for (size_t i = 0; i < sizeof(kForks) / sizeof(kForks[0]); ++i)
        for (int order = 0; order < 2; ++order) {
            st = route_state(8, 200);
            st.f.lanes = 1;
            NavLane& l = st.f.lane[0];
            l.count = 2;
            l.shape[order] = uint8_t(kForks[i].take); l.highlighted[order] = true;
            l.shape[!order] = uint8_t(kForks[i].other); l.highlighted[!order] = false;
            render_hud(st, 0, cv, 255);
            int x0[2] = {277, 277}, x1[2] = {0, 0}, y0[2] = {160, 160};
            for (int y = StripY; y < StripY + StripH; ++y)
                for (int x = 0; x < 277; ++x)
                    for (int c = 0; c < 2; ++c) {
                        if (x < ColX - 4 || !count_colour(cv, x, y, x + 1, y + 1, c ? default_palette().accent : default_palette().muted)) continue;
                        if (x < x0[c]) x0[c] = x;
                        if (x > x1[c]) x1[c] = x;
                        if (y < y0[c]) y0[c] = y;
                    }
            assert(x1[0] && x1[1]);
            const int side = lane_side(kForks[i].other);
            assert(side < 0 ? x0[1] - x0[0] >= 5 : side > 0 ? x1[0] - x1[1] >= 5 : y0[1] - y0[0] >= 3);
        }
    // two lines at a destination; one line's place is free then
    st = route_state(39, 30);
    strcpy(st.f.road, "Netto");
    strcpy(st.f.address, "Fabryczna 82, 05-092");
    const Rgb address = {170, 170, 170};
    render_hud(st, 0, cv, 255);
    assert(count_colour(cv, 0, 110, 277, 130, address) > 40 && count_colour(cv, 0, 88, 277, 108, white) > 40);
    // a shield, not for a house number
    const Rgb yellow = {255, 205, 0}, red = {205, 25, 35};
    strcpy(st.f.road, "631 J\xC3\xB3zefa");
    render_hud(st, 0, cv, 255);
    assert(count_colour(cv, 0, 95, 80, 125, yellow) > 150);
    strcpy(st.f.road, "Fabryczna 82");
    render_hud(st, 0, cv, 255);
    assert(!count_colour(cv, 0, 95, 277, 125, yellow) && !count_colour(cv, 0, 95, 277, 125, red));
}

// A road alert: in the road name's line on a route, on the whole picture without one, the rest untouched.
static void test_road_alert() {
    static uint8_t px[277 * 160 * 4], before[277 * 160 * 4];
    Canvas cv = {px, 277, 160, 277 * 4};
    const Rgb over = {255, 64, 48}, sign = {235, 30, 35};
    for (int route = 0; route < 2; ++route)
        for (int type = 0; type < AlertTypes; ++type) {
            NavState st = route_state(8, 250);
            strcpy(st.f.road, "Prusa");
            if (!route) st.f.flags = 0;
            render_hud(st, 0, cv, 255);
            memcpy(before, px, sizeof(px));
            st.f.alert_state = AlertAhead;
            st.f.alert_type = uint8_t(type);
            st.f.alert_m = 600;
            st.f.alert_limit = 70;
            strcpy(st.f.alert_text, "Nieoznakowany");
            render_hud(st, 0, cv, 255);
            assert(memcmp(before, px, sizeof(px)));
            assert(count_colour(cv, 0, 0, 277, 160, sign) > 60);
            // nothing under the car's edge, nor in the fade at the right
            for (int y = 0; y < 160; ++y)
                for (int x = 0; x < 277; ++x)
                    if (y >= 142 || x >= 264) { const uint8_t* p = px + (y * 277 + x) * 4; assert(!(p[0] | p[1] | p[2])); }
            if (route) assert(!memcmp(before, px, 277 * 4 * 90));   // the maneuver stays as it was
        }
    // too fast in the section: the average turns red
    for (int route = 0; route < 2; ++route)
        for (int avg = 117; avg <= 127; avg += 10) {
            NavState st = route_state(8, 250);
            if (!route) st.f.flags = 0;
            st.f.alert_state = AlertSection;
            st.f.alert_type = AlertAverageSpeed;
            st.f.alert_m = 3400;
            st.f.alert_limit = 120;
            st.f.alert_avg = uint16_t(avg);
            render_hud(st, 0, cv, 255);
            assert((count_colour(cv, 0, 0, 277, 160, over) > 30) == (avg > 120));
        }
    // folded: the road name is back, the alert small behind it, whatever the length of the name
    static const char* const kRoads[] = {"Prusa", "Aleja Marsza\xC5\x82ka J\xC3\xB3zefa Pi\xC5\x82sudskiego", "S8 Bia\xC5\x82ystok"};
    const Rgb white = default_palette().primary;
    for (int k = 0; k < 6; ++k) {
        NavState st = route_state(8, 250);
        strcpy(st.f.road, kRoads[k % 3]);
        st.f.alert_state = uint8_t(k < 3 ? AlertAhead : AlertSection);
        st.f.alert_type = uint8_t(k < 3 ? AlertAccident : AlertAverageSpeed);
        st.f.alert_flags = AlertFolded;
        st.f.alert_m = 350;
        st.f.alert_limit = 120;
        st.f.alert_avg = 127;
        render_hud(st, 0, cv, 255);
        assert(count_colour(cv, 170, 95, 252, 130, over) > 30 && !count_colour(cv, 0, 95, 150, 130, over));
        assert(count_colour(cv, 50, 95, 100, 125, white) > 20);
        // a gap between them
        int gap = 0, best = 0;
        for (int x = 100; x < 250; ++x) {
            bool empty = true;
            for (int y = 96; y < 128; ++y) { const uint8_t* q = px + (y * 277 + x) * 4; if (q[0] | q[1] | q[2]) empty = false; }
            gap = empty ? gap + 1 : 0;
            if (gap > best) best = gap;
        }
        assert(best >= 6);
    }
    // an address below the name and many shields end before it too: the alert's place is as with a short name
    for (int k = 0; k < 6; ++k) {
        NavState st = route_state(k < 2 ? 39 : 8, 250);
        strcpy(st.f.road, k == 0 ? "Netto" : k == 1 ? "Netto / Aleja Marsza\xC5\x82ka J\xC3\xB3zefa Pi\xC5\x82sudskiego 12"
                          : k == 2 ? "S8" : k == 3 ? "S8 / 61 / 631 Bia\xC5\x82ystok" : k == 4 ? "S8" : "S86 / 631 / 632 / 633");
        st.f.alert_state = AlertAhead;
        st.f.alert_type = AlertAccident;
        st.f.alert_flags = uint8_t(AlertFolded | (k > 3 ? 3 << AlertDirShift : 0));
        st.f.alert_m = 12600;
        render_hud(st, 0, cv, 255);
        if (!(k & 1)) { memcpy(before, px, sizeof(px)); continue; }
        int left = 277;   // where the alert begins in the picture before
        for (int x = 276; x > 90; --x) {
            bool empty = true;
            for (int y = 96; y < 142; ++y) { const uint8_t* q = before + (y * 277 + x) * 4; if (q[0] | q[1] | q[2]) empty = false; }
            if (!empty) left = x;
        }
        assert(left > 120 && left < 220);
        for (int y = 96; y < 142; ++y) assert(!memcmp(before + (y * 277 + left - 4) * 4, px + (y * 277 + left - 4) * 4, (277 - left + 4) * 4));
        assert(memcmp(before, px, sizeof(px)));
    }
    // the arrow to the side: every direction differs, stays clear of the edges and of the maneuver
    const Rgb amber = {255, 180, 0};
    for (int look = 0; look < 3; ++look) {   // 0 the whole line, 1 folded, 2 without a route
        std::vector<std::vector<uint8_t> > seen;
        for (int dir = 0; dir < 8; ++dir) {
            NavState st = route_state(8, 250);
            strcpy(st.f.road, kRoads[1]);
            if (look == 2) st.f.flags = 0;
            st.f.alert_state = AlertAhead;
            st.f.alert_type = AlertSpeedCamera;
            st.f.alert_flags = uint8_t((look == 1 ? AlertFolded : 0) | dir << AlertDirShift);
            st.f.alert_m = 12600;
            st.f.alert_limit = 120;
            strcpy(st.f.alert_text, "Nieoznakowany");
            render_hud(st, 0, cv, 255);
            if (!dir) memcpy(before, px, sizeof(px));
            assert((count_colour(cv, 80, look == 2 ? 50 : 94, 277, look == 2 ? 94 : 142, amber) > 20) == (dir > 0));
            if (look < 2) assert(!memcmp(before, px, 277 * 4 * 90));
            for (int y = 0; y < 160; ++y)
                for (int x = 0; x < 277; ++x)
                    if (y >= 142 || x >= 264) { const uint8_t* p = px + (y * 277 + x) * 4; assert(!(p[0] | p[1] | p[2])); }
            const std::vector<uint8_t> now(px, px + sizeof(px));
            for (size_t i = 0; i < seen.size(); ++i) assert(seen[i] != now);
            seen.push_back(now);
        }
    }
    // the details, also the longest: inside the part the car shows, the maneuver untouched; dimmed: at most half as bright
    static const char *const kModels[] = {"Superb", "Passat Variant", "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW"}, *const kPlates[] = {"", "WPR 12345", "WWWWWWWWWWWWWWW"};
    for (int k = 0; k < 3 * 3 * 2 * 2 * 3 * 2; ++k) {
        NavState st = route_state(8, 250);
        const bool page = k / 18 % 2 != 0, aside = k / 9 % 2 != 0;
        const int look = k / 36 % 3;          // 0 plain, 1 with an age, 2 folded
        strcpy(st.f.road, kRoads[1]);
        if (page) st.f.flags = 0;
        st.f.alert_state = AlertAhead;
        st.f.alert_type = AlertUnmarked;
        st.f.alert_flags = uint8_t((look == 2 ? AlertFolded : 0) | (aside ? 1 << AlertDirShift : 0));
        st.f.alert_m = 12600;
        st.f.alert_limit = k / 108 ? 120 : 0;
        strcpy(st.f.alert_text, kModels[k % 3]);
        strcpy(st.f.alert_plate, kPlates[k / 3 % 3]);
        strcpy(st.f.alert_car, "srebrny");
        if (look == 1) strcpy(st.f.alert_age, "45 min");
        render_hud(st, 0, cv, 255);
        memcpy(before, px, sizeof(px));
        st.f.alert_flags |= AlertDim;
        render_hud(st, 0, cv, 255);
        assert(memcmp(before, px, sizeof(px)) && !cv.dim);
        if (!page) assert(!memcmp(before, px, 277 * 4 * 90));
        int most = 0;
        for (int y = 0; y < 160; ++y)
            for (int x = 0; x < 277; ++x) {
                const uint8_t* p = px + (y * 277 + x) * 4;
                if (y >= 142 || x >= 264) assert(!(p[0] | p[1] | p[2]));
                for (int c = 0; c < 3; ++c) if (page && p[c] > most) most = p[c];
            }
        assert(most <= 128);
    }
    {   // beside an arrow a long model name is shown without its last word
        NavState st = route_state(8, 250);
        st.f.alert_state = AlertAhead; st.f.alert_type = AlertUnmarked; st.f.alert_flags = 1 << AlertDirShift; st.f.alert_m = 6700;
        strcpy(st.f.alert_text, "Passat");
        render_hud(st, 0, cv, 255);
        memcpy(before, px, sizeof(px));
        strcpy(st.f.alert_text, "Passat Variant");
        render_hud(st, 0, cv, 255);
        assert(!memcmp(before, px, sizeof(px)));
    }
    char n[16];
    const char* unit;
    static const struct { int m; const char *n, *unit; } kDist[] = {
        {-1, "", ""}, {0, "0", "m"}, {604, "600", "m"}, {994, "990", "m"}, {995, "1,0", "km"}, {3440, "3,4", "km"}, {9949, "9,9", "km"}, {12640, "12,6", "km"}};
    for (size_t i = 0; i < sizeof(kDist) / sizeof(kDist[0]); ++i) {
        alert_distance(kDist[i].m, true, n, sizeof(n), unit);
        assert(!strcmp(n, kDist[i].n) && !strcmp(unit, kDist[i].unit));
    }
}

static void test_bar_range() {
    BarRange b;
    assert(b.next(true, 2900, -1, 500) == 500);            // far away it follows the speed
    assert(b.next(true, 2880, 1000, 500) == 300 && b.next(true, 2860, 2000, 500) == 600 && b.next(true, 2850, 3000, 500) == 1000);
    assert(!b.near && b.next(true, 990, 3000, 500) == 1000 && b.near);
    assert(b.next(true, 700, 1000, 500) == 1000);          // braking inside it: it stays
    assert(b.next(true, 20, 300, 500) == 1000);
    assert(b.next(true, 400, 1000, 500) == 300);           // the next maneuver
    assert(b.next(false, 0, 2000, 500) == 600 && b.near);  // a gap in the distance changes no page

    // 27.12.: around 60 km/h the page went between the bar and the route's time
    BarRange c;
    assert(c.next(true, 1300, 1700, 500, 1) == 600 && !c.near);
    assert(c.next(true, 1250, 1600, 500, 1) == 300 && !c.near);
    for (int m = 1140; m > 600; m -= 10) assert(c.next(true, m, m % 20 ? 1600 : 1700, 500, 1) == 600 && c.near);
    assert(c.next(true, 470, 1500, 500, 1) == 600 && c.near);
    assert(c.next(true, 480, 1500, 500, 1) == 600 && c.near);
    assert(c.next(true, 520, 1500, 500, 2) == 300 && c.near);   // another maneuver, its own length
    assert(c.next(false, 0, 1500, 500, 3) == 300 && !c.near);
    assert(c.next(true, 601, 1500, 500, 3) == 300 && !c.near);
    assert(c.next(true, 599, 1500, 500, 3) == 300 && c.near && c.next(true, 603, 1500, 500, 3) == 300 && c.near);
}

// The bar's page and the route's: RouteNear keeps the bar, RouteWaits leaves the distance's place and the bar empty.
static void test_near_page() {
    enum { W = 277, H = 160 };
    static uint8_t px[3][W * H * 4];
    for (int k = 0; k < 3; ++k) {
        Canvas cv = {px[k], W, H, W * 4};
        NavState st;
        nav_clear(st.f);
        st.f.flags = uint8_t(FlagGuidance | (k == 2 ? 0 : FlagStepMetres));
        st.f.aa_type = 8;
        st.f.has_style = true;
        st.f.style.bar_m = 300;
        st.f.step_m = 700;
        st.f.dest_s = 540;
        if (k < 2) { strcpy(st.f.dist_text, "700"); st.f.aa_unit = 1; }
        st.f.route_flags = uint8_t(k == 0 ? 0 : k == 1 ? RouteNear : RouteWaits);
        render_hud(st, 0, cv, 1);
    }
    int lit[3] = {0, 0, 0};                                // the row where the bar's middle is, from its middle on
    for (int k = 0; k < 3; ++k)
        for (int x = 190; x < 250; ++x) {
            const uint8_t* p = px[k] + ((BarY + BarH / 2) * W + x) * 4;
            lit[k] += p[0] + p[1] + p[2] > 60;
        }
    assert(lit[0] < 50 && lit[1] == 60 && lit[2] == 0);
    for (int y = 0; y < DistBaseline; ++y)
        for (int x = ColX; x < ColRight; ++x) assert(!px[2][(y * W + x) * 4 + 1]);
}

// Without a destination: an empty picture is really empty, nothing below the visible part, no two pages alike.
static void test_idle_pages() {
    enum { W = 277, H = 160 };
    static uint8_t px[W * H * 4];
    Canvas cv = {px, W, H, W * 4};
    std::vector<std::vector<uint8_t> > seen;
    for (int k = 0; k < 8; ++k) {
        NavState st;
        nav_clear(st.f);
        st.f.has_style = true;
        st.f.idle_view = uint8_t(k == 3 ? IdleIce : k == 5 ? IdleTrack : k == 6 ? IdleInfo : IdleQuiet);
        if (k == 1 || k == 7) { st.f.status_dot = DotCold; st.f.oil = 540; }
        if (k == 2 || k == 3 || k == 7) st.f.outside = -120;
        if (k == 4) { st.f.status_flags = StatusHotCoolant; st.f.status_hot = 1180; }
        if (k == 5 || k == 6) strcpy(st.f.title, "A track with a name much too long for the picture it is on");
        if (k == 5) strcpy(st.f.idle_artist, "Artist");
        if (k == 6) { st.f.oil = 1042; st.f.coolant = 1001; st.f.outside = -120; }
        render_hud(st, 0, cv, 255);
        int lit = 0;
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                const uint8_t* p = px + (y * W + x) * 4;
                if (!(p[0] | p[1] | p[2])) continue;
                ++lit;
                assert(y < 136 && x > 8 && x < 264);
            }
        assert(k ? lit > 100 : !lit);
        const std::vector<uint8_t> now(px, px + sizeof(px));
        for (size_t i = 0; i < seen.size(); ++i) assert(seen[i] != now);
        seen.push_back(now);
        st.f.flags = FlagGuidance;                       // a route goes first
        render_hud(st, 0, cv, 255);
        assert(std::vector<uint8_t>(px, px + sizeof(px)) != now);
    }
}

// The masks are kept between pictures and only the picture's own part of them is cleared (hud_raster.hpp Mask::begin):
// nothing of a picture of another size may show.
static void test_sizes_in_turn() {
    const NavState st = roundabout(35, 90, 1);
    static uint8_t first[277 * 160 * 4];
    Canvas small = {px, 277, 160, 277 * 4}, large = {px, 620, 313, 620 * 4};
    render_hud(st, 0, small, 255);
    memcpy(first, px, sizeof(first));
    render_hud(roundabout(35, 270, 3), 0, large, 255);
    render_hud(st, 0, small, 255);
    assert(!memcmp(first, px, sizeof(first)));
    // and with rubbish everywhere in a mask
    static Mask mk;
    memset(mk.m, 255, sizeof(mk.m));
    mk.begin(277, 160);
    for (int i = 0; i < 277 * 160; ++i) assert(!mk.m[i]);
}

int main() {
    test_sizes_in_turn();
    test_idle_pages();
    test_road_alert();
    test_bar_range();
    test_near_page();
    test_route_and_bar();
    test_next_clear();
    test_visible_area();
    test_places();
    test_parts();
    test_settings();
    test_style();
    test_roundabout_exits();   // after a styled picture: a packet without a style is drawn in the default colours
    test_maneuver_mapping();
    test_polish_text();
    test_cruise_and_alpha();
    test_inside_canvas();
    test_geometry_fallback();
    printf("hud_renderer: all tests passed\n");
    return 0;
}
