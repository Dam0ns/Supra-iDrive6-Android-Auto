// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// One sheet of the HUD beta's navigation pages at 277 x 160 (docs/hud-preview/hud-nav.png), drawn by the player's own
// code from made-up data and the made-up phone picture (banner_picture.hpp). From milestone-7: make -C tests hud-nav-preview
// Where the car covers the picture (photo of a G31), below y 142, a thin line is drawn; grey: the place kept for
// HudStatusOverlay. Both are the sheet's, not the HUD's.
#include <stdio.h>
#include <string.h>
#include <vector>
#include "cluster/video/hud_renderer.hpp"
#include "cluster/video/road_alert.hpp"
#include "cluster/video/alert_speed.hpp"
#include "phone_card.hpp"
#include "screenshot_png.hpp"

using namespace aa_cluster;
namespace pic = banner_picture;
enum { W = 277, H = 160, Scale = 2, Gap = 12, Title = 26, Columns = 3, Rows = 11 };
enum { CellW = W * Scale + Gap, CellH = H * Scale + Title + Gap, SheetW = CellW * Columns + Gap, SheetH = CellH * Rows + Gap };
static uint8_t sheet[SheetW * SheetH * 4], phone[pic::W * pic::H * 4], page[W * H * 4];
static int cells;

static bool put_file(void* ctx, const uint8_t* p, size_t n) { return fwrite(p, 1, n, (FILE*)ctx) == n; }

static hud::NavState state(int type, int metres, const char* dist, int unit, const char* road) {
    hud::NavState st;
    nav_clear(st.f);
    st.f.flags = FlagGuidance;
    if (metres >= 0) { st.f.flags |= FlagStepMetres; st.f.step_m = metres; }
    st.f.aa_type = uint8_t(type);
    st.f.aa_unit = uint8_t(unit);
    nav_set_text(st.f.dist_text, NavDistTextMax, dist);
    nav_set_text(st.f.road, NavTextMax, road);
    st.f.has_style = true;
    st.f.style = nav_style_default();
    st.f.style.text |= TextVideoIcon | TextComma | TextPolish;
    return st;
}
// What the phone would show for this maneuver, drawn on the made-up picture and cut out of it again. type: the arrow on
// the card; next: the one in its "then" row, 0 = none.
static const VideoIcon* cut(bool night, int traffic, int type, int next, const char* time = "36 min", int angle = 0) {
    static VideoIcon icons[Rows * Columns];
    const pic::Card card = {night, traffic, type, angle, next, time, "20 km", "15:31"};
    pic::draw_card(phone, card);
    BannerBox box;
    VideoIcon& icon = icons[cells];
    return read_banner_icon(phone, pic::W, pic::H, pic::W * 4, box, icon) ? &icon : 0;
}
static void lane(NavVectorFields& f, int shape, bool take) {
    NavLane& l = f.lane[f.lanes++];
    l.count = 1;
    l.shape[0] = uint8_t(shape);
    l.highlighted[0] = take;
}
static void add(const char* title, const hud::NavState& st) {
    hud::Canvas cv = {page, W, H, W * 4}, out = {sheet, SheetW, SheetH, SheetW * 4};
    hud::render_hud(st, 0, cv, 255);
    const int ox = Gap + cells % Columns * CellW, oy = Gap + cells / Columns * CellH;
    ++cells;
    const hud::Rgb white = {235, 235, 235}, line = {90, 40, 40}, kept = {38, 38, 38};
    hud::draw_text(out, card::kRegular17, float(ox), float(oy + 17), W * Scale, title, 1, white);
    for (int y = 0; y < H * Scale; ++y)
        for (int x = 0; x < W * Scale; ++x) {
            const int px = x / Scale, py = y / Scale;
            const uint8_t* p = page + (py * W + px) * 4;
            hud::Rgb c = {p[2], p[1], p[0]};
            if (!(p[0] | p[1] | p[2])) {
                if (py == 142) c = line;
                if (!st.f.idle_view && !nav_has_status(st.f) && !st.f.lanes && !st.f.has(FlagCruise) && px >= hud::StatusX && px < hud::StatusX + hud::StatusW && py >= hud::StatusY && py < hud::StatusY + hud::StatusH) c = kept;
            }
            out.blend(ox + x, oy + Title + y, 255, c);
        }
}

static int write_sheet(const char* path) {
    const int h = Gap + (cells + Columns - 1) / Columns * CellH;
    std::vector<uint8_t> raw(nbt::png::rawSize(SheetW, h));
    nbt::png::packRows(sheet, SheetW, h, SheetW * 4, &raw[0]);
    FILE* f = fopen(path, "wb");
    const bool ok = f && nbt::png::write(&put_file, f, &raw[0], SheetW, h);
    if (f) fclose(f);
    if (!ok) { printf("cannot write %s\n", path); return 1; }
    printf("wrote %s\n", path);
    return 0;
}

int main(int argc, char** argv) {
    if (argc != 2 && argc != 3) { printf("usage: %s out.png [status|alerts|speed|arrows|details|idle]\n", argv[0]); return 2; }
    const bool status = argc == 3 && !strcmp(argv[2], "status"), alerts = argc == 3 && !strcmp(argv[2], "alerts"),
               idle = argc == 3 && !strcmp(argv[2], "idle");
    hud::Canvas all = {sheet, SheetW, SheetH, SheetW * 4};
    all.clear(255);
    for (int i = 0; i < SheetW * SheetH; ++i) sheet[i * 4] = sheet[i * 4 + 1] = sheet[i * 4 + 2] = 60;
    hud::NavState st;
    if (idle) {   // no destination (hud_idle.hpp)
        static const struct { const char* title; int view, dot, flags, oil, coolant, outside, track; } kIdle[] = {
            {"Pusty: zwyk\xC5\x82" "a jazda", IdleQuiet, 0, 0, NavTempNone, NavTempNone, NavTempNone, 0},
            {"Pusty: zimny silnik", IdleQuiet, DotCold, 0, 540, NavTempNone, NavTempNone, 0},
            {"Pusty: olej 60-80\xC2\xB0", IdleQuiet, DotYellow, 0, 720, NavTempNone, NavTempNone, 0},
            {"Pusty: 3\xC2\xB0 lub mniej, 5 s", IdleIce, 0, 0, NavTempNone, NavTempNone, 20, 0},
            {"Pusty: potem ma\xC5\x82y znak", IdleQuiet, 0, 0, NavTempNone, NavTempNone, 20, 0},
            {"Pusty: zimny silnik i mr\xC3\xB3z", IdleQuiet, DotCold, 0, 120, NavTempNone, -70, 0},
            {"Pusty: nowy utw\xC3\xB3r, 5 s", IdleTrack, 0, 0, NavTempNone, NavTempNone, NavTempNone, 1},
            {"Pusty: utw\xC3\xB3r, zimno", IdleTrack, DotCold, 0, 120, NavTempNone, -70, 1},
            {"Pusty: wypalanie DPF", IdleQuiet, 0, StatusRegen, NavTempNone, NavTempNone, NavTempNone, 0},
            {"Oba: przegrzany p\xC5\x82yn", IdleQuiet, 0, StatusHotCoolant, NavTempNone, NavTempNone, NavTempNone, 0},
            {"Sta\xC5\x82y: rozgrzany silnik", IdleInfo, 0, 0, 940, 890, 80, 1},
            {"Sta\xC5\x82y: zimny silnik, 2\xC2\xB0", IdleInfo, DotCold, 0, 540, 710, 20, 1}};
        for (size_t i = 0; i < sizeof(kIdle) / sizeof(kIdle[0]); ++i) {
            st = state(0, -1, "", 0, "");
            st.f.flags = 0;
            st.f.idle_view = uint8_t(kIdle[i].view);
            st.f.status_dot = uint8_t(kIdle[i].dot);
            st.f.status_flags = uint8_t(kIdle[i].flags);
            st.f.status_egt = 6100; st.f.status_hot = 1180;
            st.f.oil = int16_t(kIdle[i].oil); st.f.coolant = int16_t(kIdle[i].coolant); st.f.outside = int16_t(kIdle[i].outside);
            if (kIdle[i].track) { strcpy(st.f.title, "Nights"); if (kIdle[i].view == IdleTrack) strcpy(st.f.idle_artist, "Frank Ocean"); }
            add(kIdle[i].title, st);
        }
        return write_sheet(argv[1]);
    }
    if (argc == 3 && !strcmp(argv[2], "details")) {   // what else the phone knows of a report (road_alert.hpp DetailRules)
        static const struct { const char *title, *raw, *model, *colour, *plate; int where, fresh, type, m, limit, dir, age; } kDetails[] = {   // where: 0 no route, 1 route, 2 near the maneuver, 3 folded
            {"Bez trasy", "UndercoverSkoda", "Superb", "czarny", "WZ 12345", 0, 1, AlertUnmarked, 6900, 0, 0, -1},
            {"Bez trasy, d\xC5\x82ugi model", "UndercoverOther", "Passat Variant", "srebrny", "WPR 12345", 0, 1, AlertUnmarked, 6900, 0, 1, -1},
            {"Bez rejestracji", "UndercoverSkoda", "Superb", "czarny", "", 1, 1, AlertUnmarked, 6900, 0, 0, -1},
            {"Z tras\xC4\x85, pierwsze 7 s", "UndercoverSkoda", "Superb", "czarny", "WZ 12345", 1, 1, AlertUnmarked, 6900, 0, 0, -1},
            {"Potem model z odleg\xC5\x82o\xC5\x9B" "ci\xC4\x85", "UndercoverSkoda", "Superb", "czarny", "WZ 12345", 1, 0, AlertUnmarked, 6700, 0, 0, -1},
            {"D\xC5\x82ugi model, pierwsze 7 s", "UndercoverOther", "Passat Variant", "srebrny", "WPR 12345", 1, 1, AlertUnmarked, 6900, 0, 0, -1},
            {"D\xC5\x82ugi model, potem, ze strza\xC5\x82k\xC4\x85", "UndercoverOther", "Passat Variant", "srebrny", "WPR 12345", 1, 0, AlertUnmarked, 6700, 0, 1, -1},
            {"Blisko manewru, pierwsze 4 s", "UndercoverSkoda", "Superb", "czarny", "WZ 12345", 2, 1, AlertUnmarked, 6900, 0, 0, -1},
            {"Potem zwini\xC4\x99ty", "UndercoverSkoda", "Superb", "czarny", "WZ 12345", 3, 0, AlertUnmarked, 6700, 0, 0, -1},
            {"Bez trasy, sprzed 3 min", "DynamicPolice", "", "", "", 0, 1, AlertPolice, 600, 70, 0, 180},
            {"Z tras\xC4\x85, sprzed 3 min", "DynamicPolice", "", "", "", 1, 1, AlertPolice, 600, 70, 0, 180},
            {"Limit i strza\xC5\x82ka: sam wiek", "DynamicPolice", "", "", "", 1, 1, AlertPolice, 600, 120, 1, 180},
            {"Bez trasy, stare", "DynamicPolice", "", "", "", 0, 1, AlertPolice, 600, 70, 0, 7200},
            {"Z tras\xC4\x85, stare", "DynamicPolice", "", "", "", 1, 1, AlertPolice, 600, 70, 0, 7200},
            {"Zwini\xC4\x99ty, stare", "DynamicPolice", "", "", "", 3, 1, AlertPolice, 500, 70, 0, 7200},
            {"D\xC5\x82ugi opis", "DynamicRoadworks", "", "", "", 1, 1, AlertRoadwork, 1500, 0, 0, 2700},
            {"Najcia\xC5\x9Bniej: 12,4 km, limit, strza\xC5\x82ka", "DynamicPolice", "", "", "", 1, 1, AlertPolice, 12400, 120, 1, 2700},
            {"Stoj\xC4\x85" "cy pojazd", "DynamicStoppedVehicle", "", "", "", 1, 1, AlertHazard, 800, 0, 0, 720}};
        const alert::DetailRules rules = {true, true, true, 7000, 60, 3};
        for (size_t i = 0; i < sizeof(kDetails) / sizeof(kDetails[0]); ++i) {
            const int where = kDetails[i].where;
            hud::NavState st = where < 2 ? state(36, 1200, "1,2", 3, "Aleja Krakowska") : state(8, 280, "280", 1, "Aleja Krakowska");
            if (!where) st.f.flags = 0;
            alert::Packet p;
            memset(&p, 0, sizeof(p));
            snprintf(p.raw, sizeof(p.raw), "%s", kDetails[i].raw);
            snprintf(p.model, sizeof(p.model), "%s", kDetails[i].model);
            snprintf(p.colour, sizeof(p.colour), "%s", kDetails[i].colour);
            snprintf(p.plate, sizeof(p.plate), "%s", kDetails[i].plate);
            p.state = AlertAhead; p.type = uint8_t(kDetails[i].type); p.metres = kDetails[i].m; p.limit = uint16_t(kDetails[i].limit);
            p.dir = uint8_t(kDetails[i].dir); p.age_s = kDetails[i].age; p.rating = -1;
            alert::apply(&p, st.f, where == 3);
            alert::apply_details(&p, st.f, rules, !where || kDetails[i].fresh);
            add(kDetails[i].title, st);
        }
        return write_sheet(argv[1]);
    }
    if (argc == 3 && !strcmp(argv[2], "speed")) {   // the colour by the car's speed, the hint in a section (alert_speed.hpp)
        static const struct { const char *title, *raw; int route, folded, state, type, m, limit, avg, level, hint; } kSpeed[] = {
            {"Fotoradar, jedziesz 48", "StaticSpeedCamera", 1, 0, AlertAhead, AlertSpeedCamera, 600, 50, 0, LevelCalm, 0},
            {"Fotoradar, jedziesz 55", "StaticSpeedCamera", 1, 0, AlertAhead, AlertSpeedCamera, 600, 50, 0, LevelOver, 0},
            {"Fotoradar, jedziesz 62", "StaticSpeedCamera", 1, 0, AlertAhead, AlertSpeedCamera, 600, 50, 0, LevelFast, 0},
            {"Policja, jedziesz 68", "DynamicPolice", 1, 0, AlertAhead, AlertPolice, 800, 70, 0, LevelCalm, 0},
            {"Policja, jedziesz 76", "DynamicPolice", 1, 0, AlertAhead, AlertPolice, 800, 70, 0, LevelOver, 0},
            {"Policja, jedziesz 85", "DynamicPolice", 1, 0, AlertAhead, AlertPolice, 800, 70, 0, LevelFast, 0},
            {"Bez limitu: jak dot\xC4\x85" "d", "UndercoverSkoda", 1, 0, AlertAhead, AlertUnmarked, 800, 0, 0, LevelNone, 0},
            {"Zwini\xC4\x99ty przy manewrze, jedziesz 76", "DynamicPolice", 1, 1, AlertAhead, AlertPolice, 650, 70, 0, LevelOver, 0},
            {"Wypadek: kolor bez zmian", "DynamicAccident", 1, 0, AlertAhead, AlertAccident, 1500, 0, 0, LevelNone, 0},
            {"OPP: \xC5\x9Brednia w normie", "SectionSpeedCamera", 1, 0, AlertSection, AlertAverageSpeed, 3400, 120, 117, LevelCalm, 0},
            {"OPP: za szybko, z podpowiedzi\xC4\x85", "SectionSpeedCamera", 1, 0, AlertSection, AlertAverageSpeed, 3400, 120, 124, LevelOver, 112},
            {"OPP: du\xC5\xBCo za szybko", "SectionSpeedCamera", 1, 0, AlertSection, AlertAverageSpeed, 12400, 120, 131, LevelFast, 104},
            {"Bez trasy: fotoradar, jedziesz 62", "StaticSpeedCamera", 0, 0, AlertAhead, AlertSpeedCamera, 600, 50, 0, LevelFast, 0},
            {"Bez trasy: OPP z podpowiedzi\xC4\x85", "SectionSpeedCamera", 0, 0, AlertSection, AlertAverageSpeed, 3400, 120, 124, LevelOver, 112},
            {"Bez trasy: OPP, pocz\xC4\x85tek niewidziany", "SectionSpeedCamera", 0, 0, AlertSection, AlertAverageSpeed, 3400, 120, 124, LevelOver, 0}};
        for (size_t i = 0; i < sizeof(kSpeed) / sizeof(kSpeed[0]); ++i) {
            st = state(8, 250, "250", 1, "Pu\xC5\x82" "awska");
            if (kSpeed[i].route) st.icon = cut(false, 1, 8, 0, "12 min");
            else st.f.flags = 0;
            alert::Packet p;
            memset(&p, 0, sizeof(p));
            snprintf(p.raw, sizeof(p.raw), "%s", kSpeed[i].raw);
            p.state = uint8_t(kSpeed[i].state); p.type = uint8_t(kSpeed[i].type);
            p.metres = kSpeed[i].m; p.limit = uint16_t(kSpeed[i].limit); p.avg = uint16_t(kSpeed[i].avg);
            alert::apply(&p, st.f, kSpeed[i].folded != 0);
            alert::apply_speed(st.f, uint8_t(kSpeed[i].level), unsigned(kSpeed[i].hint));
            add(kSpeed[i].title, st);
        }
        return write_sheet(argv[1]);
    }
    if (argc == 3 && !strcmp(argv[2], "arrows")) {   // both at once: the colour by the speed and the direction arrow, the tightest lines
        static const struct { const char *title, *road, *raw; int route, folded, type, m, limit, dir, level; } kBoth[] = {
            {"Fotoradar z prawej z przodu, jedziesz 48", "Pu\xC5\x82" "awska", "StaticSpeedCamera", 1, 0, AlertSpeedCamera, 600, 50, 1, LevelCalm},
            {"Fotoradar z lewej, jedziesz 55", "Pu\xC5\x82" "awska", "StaticSpeedCamera", 1, 0, AlertSpeedCamera, 600, 50, 6, LevelOver},
            {"Fotoradar z lewej z przodu, jedziesz 62", "Pu\xC5\x82" "awska", "StaticSpeedCamera", 1, 0, AlertSpeedCamera, 350, 50, 7, LevelFast},
            {"Policja z prawej, limit 120, jedziesz 118", "Pu\xC5\x82" "awska", "DynamicPolice", 1, 0, AlertPolice, 800, 120, 2, LevelCalm},
            {"Policja z ty\xC5\x82" "u, jedziesz 126", "Pu\xC5\x82" "awska", "DynamicPolice", 1, 0, AlertPolice, 800, 120, 4, LevelOver},
            {"Policja z prawej z przodu, jedziesz 135", "Pu\xC5\x82" "awska", "DynamicPolice", 1, 0, AlertPolice, 1200, 120, 1, LevelFast},
            {"Najcia\xC5\x9Bniej: 12,4 km, limit 140", "Pu\xC5\x82" "awska", "UndercoverSkoda", 1, 0, AlertUnmarked, 12400, 140, 1, LevelFast},
            {"Nieoznakowany bez limitu", "Pu\xC5\x82" "awska", "UndercoverSkoda", 1, 0, AlertUnmarked, 1200, 0, 7, LevelNone},
            {"Przed odcinkowym: bez strza\xC5\x82ki", "S8 Bia\xC5\x82ystok", "SectionSpeedCamera", 1, 0, AlertAverageSpeed, 1200, 120, 1, LevelOver},
            {"Zwini\xC4\x99ty przy manewrze, z lewej", "Pu\xC5\x82" "awska", "DynamicPolice", 1, 1, AlertPolice, 650, 70, 6, LevelOver},
            {"Zwini\xC4\x99ty, d\xC5\x82uga ulica, z prawej", "Aleja Marsza\xC5\x82ka J\xC3\xB3zefa Pi\xC5\x82sudskiego", "StaticSpeedCamera", 1, 1, AlertSpeedCamera, 1200, 50, 2, LevelFast},
            {"Zwini\xC4\x99ty, najcia\xC5\x9Bniej: 12,4 km", "Aleja Marsza\xC5\x82ka J\xC3\xB3zefa Pi\xC5\x82sudskiego", "DynamicPolice", 1, 1, AlertPolice, 12400, 120, 4, LevelFast},
            {"Bez trasy: fotoradar z lewej z przodu", "", "StaticSpeedCamera", 0, 0, AlertSpeedCamera, 1200, 50, 7, LevelFast},
            {"Bez trasy: policja z ty\xC5\x82" "u", "", "DynamicPolice", 0, 0, AlertPolice, 600, 120, 4, LevelOver},
            {"Bez trasy: nieoznakowany z prawej", "", "UndercoverBmw", 0, 0, AlertUnmarked, 12400, 0, 2, LevelNone}};
        for (size_t i = 0; i < sizeof(kBoth) / sizeof(kBoth[0]); ++i) {
            st = state(8, 250, "250", 1, kBoth[i].road);
            if (kBoth[i].route) st.icon = cut(false, 1, 8, 0, "12 min");
            else st.f.flags = 0;
            alert::Packet p;
            memset(&p, 0, sizeof(p));
            snprintf(p.raw, sizeof(p.raw), "%s", kBoth[i].raw);
            p.state = AlertAhead; p.type = uint8_t(kBoth[i].type); p.metres = kBoth[i].m;
            p.limit = uint16_t(kBoth[i].limit); p.dir = uint8_t(kBoth[i].dir);
            alert::apply(&p, st.f, kBoth[i].folded != 0);
            alert::apply_speed(st.f, uint8_t(kBoth[i].level), 0);
            add(kBoth[i].title, st);
        }
        return write_sheet(argv[1]);
    }
    if (alerts) {
        static const struct { const char *title, *road, *raw; int folded, state, type, m, limit, avg, step; } kFold[] = {
            {"Blisko manewru: nowy alert, 4 s", "Pu\xC5\x82" "awska", "StaticSpeedCamera", 0, AlertAhead, AlertSpeedCamera, 800, 50, 0, 420},
            {"Potem zwini\xC4\x99ty, wraca ulica", "Pu\xC5\x82" "awska", "StaticSpeedCamera", 1, AlertAhead, AlertSpeedCamera, 650, 50, 0, 270},
            {"Przypomnienie 300 m przed, 3 s", "Pu\xC5\x82" "awska", "StaticSpeedCamera", 0, AlertAhead, AlertSpeedCamera, 300, 50, 0, 180},
            {"Zwini\xC4\x99ty, d\xC5\x82uga ulica", "Aleja Marsza\xC5\x82ka J\xC3\xB3zefa Pi\xC5\x82sudskiego", "DynamicPolice", 1, AlertAhead, AlertPolice, 1200, 70, 0, 250},
            {"Zwini\xC4\x99ty odcinkowy, w normie", "S8 Bia\xC5\x82ystok", "SectionSpeedCamera", 1, AlertSection, AlertAverageSpeed, 3400, 120, 117, 250},
            {"Zwini\xC4\x99ty odcinkowy, za szybko", "S8 Bia\xC5\x82ystok", "SectionSpeedCamera", 1, AlertSection, AlertAverageSpeed, 3400, 120, 127, 250}};
        for (size_t i = 0; i < sizeof(kFold) / sizeof(kFold[0]); ++i) {
            char dist[8];
            snprintf(dist, sizeof(dist), "%d", kFold[i].step);
            st = state(8, kFold[i].step, dist, 1, kFold[i].road);
            st.icon = cut(false, 1, 8, 0, "12 min");
            alert::Packet p;
            memset(&p, 0, sizeof(p));
            snprintf(p.raw, sizeof(p.raw), "%s", kFold[i].raw);
            p.state = uint8_t(kFold[i].state); p.type = uint8_t(kFold[i].type);
            p.metres = kFold[i].m; p.limit = uint16_t(kFold[i].limit); p.avg = uint16_t(kFold[i].avg);
            alert::apply(&p, st.f, kFold[i].folded != 0);
            add(kFold[i].title, st);
        }
        static const struct { const char *title, *raw; int route, state, type, m, limit, avg; } kAlerts[] = {
            {"Policja, na trasie", "DynamicPolice", 1, AlertAhead, AlertPolice, 600, 70, 0},
            {"Nieoznakowany, bez limitu", "UndercoverSkoda", 1, AlertAhead, AlertUnmarked, 800, 0, 0},
            {"Fotoradar", "StaticSpeedCamera", 1, AlertAhead, AlertSpeedCamera, 350, 50, 0},
            {"\xC5\x9Awiat\xC5\x82" "a", "StaticSpeedAndRedLightCamera", 1, AlertAhead, AlertRedLight, 200, 50, 0},
            {"Zbli\xC5\xBC" "a si\xC4\x99 odcinkowy", "SectionSpeedCamera", 1, AlertAhead, AlertAverageSpeed, 1200, 120, 0},
            {"W odcinkowym, w normie", "SectionSpeedCamera", 1, AlertSection, AlertAverageSpeed, 3400, 120, 117},
            {"W odcinkowym, za szybko", "SectionSpeedCamera", 1, AlertSection, AlertAverageSpeed, 420, 120, 127},
            {"\xC5\x9Arednia jeszcze nieznana", "SectionSpeedCamera", 1, AlertSection, AlertAverageSpeed, 8200, 120, 0},
            {"Wypadek", "DynamicAccident", 1, AlertAhead, AlertAccident, 1500, 0, 0},
            {"Roboty", "DynamicRoadworks", 1, AlertAhead, AlertRoadwork, 700, 0, 0},
            {"Zagro\xC5\xBC" "enie", "DynamicStoppedVehicle", 1, AlertAhead, AlertHazard, 450, 0, 0},
            {"Nieznany typ", "", 1, AlertAhead, AlertOther, 300, 0, 0},
            {"Bez trasy: policja", "DynamicPolice", 0, AlertAhead, AlertPolice, 600, 70, 0},
            {"Bez trasy: nieoznakowany", "DynamicUndercover", 0, AlertAhead, AlertUnmarked, 800, 100, 0},
            {"Bez trasy: fotoradar", "StaticSpeedCamera", 0, AlertAhead, AlertSpeedCamera, 1200, 50, 0},
            {"Bez trasy: odcinkowy, w normie", "SectionSpeedCamera", 0, AlertSection, AlertAverageSpeed, 3400, 120, 117},
            {"Bez trasy: odcinkowy, za szybko", "SectionSpeedCamera", 0, AlertSection, AlertAverageSpeed, 420, 120, 127},
            {"Bez trasy: wypadek", "DynamicAccident", 0, AlertAhead, AlertAccident, 1500, 0, 0}};
        for (size_t i = 0; i < sizeof(kAlerts) / sizeof(kAlerts[0]); ++i) {
            st = state(8, 250, "250", 1, "Pu\xC5\x82" "awska");
            if (kAlerts[i].route) st.icon = cut(false, 1, 8, i == 1 ? 7 : 0, "12 min");
            else st.f.flags = 0;
            if (i == 2) for (int k = 0; k < 4; ++k) lane(st.f, k == 3 ? 5 : 1, k == 3);
            alert::Packet p;
            memset(&p, 0, sizeof(p));
            snprintf(p.raw, sizeof(p.raw), "%s", kAlerts[i].raw);
            p.state = uint8_t(kAlerts[i].state); p.type = uint8_t(kAlerts[i].type);
            p.metres = kAlerts[i].m; p.limit = uint16_t(kAlerts[i].limit); p.avg = uint16_t(kAlerts[i].avg);
            alert::apply(&p, st.f);
            add(kAlerts[i].title, st);
        }
        static const struct { const char *title, *road, *raw; int route, folded, type, m, limit, dir; } kAside[] = {
{"Policja z prawej z przodu","Pu" "\xC5" "\x82" "awska","DynamicPolice",1,0,AlertPolice,600,70,1},
{"Nieoznakowany z prawej","Pu" "\xC5" "\x82" "awska","UndercoverSkoda",1,0,AlertUnmarked,800,0,2},
{"Fotoradar z lewej z przodu","Pu" "\xC5" "\x82" "awska","StaticSpeedCamera",1,0,AlertSpeedCamera,350,50,7},
{"Zwini" "\xC4" "\x99" "ty: policja z lewej","Pu" "\xC5" "\x82" "awska","DynamicPolice",1,1,AlertPolice,650,70,6},
{"Zwini" "\xC4" "\x99" "ty: d" "\xC5" "\x82" "uga ulica, z ty" "\xC5" "\x82" "u","Aleja Marsza" "\xC5" "\x82" "ka J" "\xC3" "\xB3" "zefa Pi" "\xC5" "\x82" "sudskiego","UndercoverBmw",1,1,AlertUnmarked,1200,0,4},
{"Na wprost: bez strza" "\xC5" "\x82" "ki, jak dzi" "\xC5" "\x9B" "","Pu" "\xC5" "\x82" "awska","StaticSpeedCamera",1,0,AlertSpeedCamera,800,50,0},
{"Bez trasy: nieoznakowany z prawej","","UndercoverBmw",0,0,AlertUnmarked,800,0,2},
{"Bez trasy: policja z ty" "\xC5" "\x82" "u","","DynamicPolice",0,0,AlertPolice,600,70,4},
{"Bez trasy: fotoradar z lewej z przodu","","StaticSpeedCamera",0,0,AlertSpeedCamera,1200,50,7}};
        for (size_t i = 0; i < sizeof(kAside) / sizeof(kAside[0]); ++i) {
            st = state(8, 250, "250", 1, kAside[i].road);
            if (kAside[i].route) st.icon = cut(false, 1, 8, 0, "12 min"); else st.f.flags = 0;
            alert::Packet p; memset(&p, 0, sizeof(p)); snprintf(p.raw, sizeof(p.raw), "%s", kAside[i].raw);
            p.state = AlertAhead; p.type = uint8_t(kAside[i].type); p.metres = kAside[i].m;
            p.limit = uint16_t(kAside[i].limit); p.dir = uint8_t(kAside[i].dir);
            alert::apply(&p, st.f, kAside[i].folded != 0);
            add(kAside[i].title, st);
        }
        return write_sheet(argv[1]);
    }
    if (status) {
        static const struct { const char* title; int dot, flags, next; } kCar[] = {
            {"Zimny silnik: olej do 60\xC2\xB0", DotCold, 0, 0}, {"W trakcie: olej 60-80\xC2\xB0", DotYellow, 0, 0},
            {"Rozgrzany: zielona przez 10 s", DotGreen, 0, 0}, {"Potem nic", DotNone, 0, 0},
            {"Wypalanie DPF", DotNone, StatusRegen, 0}, {"DPF bez temperatury, silnik w trakcie", DotYellow, StatusRegen, 0},
            {"\"Potem\" i wypalanie DPF", DotNone, StatusRegen, 7}, {"\"Potem\" i kropka", DotYellow, 0, 7},
            {"Przegrzany olej", DotNone, StatusHotOil, 0}, {"Przegrzany p\xC5\x82yn", DotNone, StatusHotCoolant, 0}};
        for (int i = 0; i < 10; ++i) {
            st = state(8, i == 3 ? 300 : 250, i == 3 ? "300" : "250", 1, "Pu\xC5\x82" "awska");
            st.icon = cut(i % 2 == 1, 1, 8, kCar[i].next, "12 min");
            if (i == 9) st.f.dest_s = 5100;
            st.f.status_dot = uint8_t(kCar[i].dot);
            st.f.status_flags = uint8_t(kCar[i].flags);
            if (i != 5) st.f.status_egt = 6100;
            st.f.status_hot = i == 8 ? 1320 : 1170;
            add(kCar[i].title, st);
        }
        for (int i = 0; i < 2; ++i) {
            st = state(36, 700, "700", 1, "S8 Bia\xC5\x82ystok");
            st.icon = cut(false, 0, 36, 0);
            for (int k = 0; k < 6; ++k) lane(st.f, 1, k < 4);
            if (i) { st.f.status_flags = StatusRegen; st.f.status_egt = 6100; }
            add(i ? "6 pas\xC3\xB3w i DPF: bez kresek" : "6 pas\xC3\xB3w bez statusu", st);
        }
        static const struct { const char* title; int oil, coolant, outside, dot, flags; } kFar[] = {
            {"Daleka trasa: zimny silnik", 540, 710, 80, DotCold, 0}, {"Daleka trasa: DPF", 940, 890, 80, DotNone, StatusRegen},
            {"Daleka trasa: mr\xC3\xB3z", 950, 900, -20, DotNone, 0}, {"Daleka trasa bez powodu: zwyk\xC5\x82" "a strona", 950, 900, 80, DotNone, 0}};
        for (int i = 0; i < 4; ++i) {
            st = state(36, 42000, "42", 3, "S8 Bia\xC5\x82ystok");
            st.icon = cut(false, i == 2 ? 3 : 1, 36, 0, "36 min");
            if (i < 3) st.f.flags |= FlagCruise;
            st.f.oil = int16_t(kFar[i].oil); st.f.coolant = int16_t(kFar[i].coolant); st.f.outside = int16_t(kFar[i].outside);
            st.f.status_dot = uint8_t(kFar[i].dot);
            st.f.status_flags = uint8_t(kFar[i].flags);
            st.f.status_egt = 6100;
            add(kFar[i].title, st);
        }
        static const struct { const char* title; int dot, flags; } kAbove[] = {
            {"Daleko, przegrzany p\xC5\x82yn", DotNone, StatusHotCoolant}, {"Daleko, DPF", DotNone, StatusRegen},
            {"Daleko, zimny silnik", DotCold, 0}};
        for (int i = 0; i < 3; ++i) {
            st = state(8, 3400, "3,4", 3, "G\xC5\x82\xC3\xB3wna");
            st.f.dest_s = 180; st.f.dest_unit = 3;
            strcpy(st.f.dest_text, "3,4"); strcpy(st.f.eta, "15:20");
            st.icon = cut(false, 1, 8, 0, "3 min");
            st.f.status_dot = uint8_t(kAbove[i].dot);
            st.f.status_flags = uint8_t(kAbove[i].flags);
            st.f.status_egt = 6100; st.f.status_hot = 1180;
            add(kAbove[i].title, st);
        }
        return write_sheet(argv[1]);
    }
    st = state(8, 250, "250", 1, "631 J\xC3\xB3zefa Pi\xC5\x82sudskiego");
    st.icon = cut(false, 1, 8, 0, "12 min");
    add("Google Maps, dzie\xC5\x84, droga 631", st);
    st = state(8, 800, "800", 1, "S8 Bia\xC5\x82ystok");
    st.icon = cut(true, 2, 6, 0);
    add("Google Maps, noc, S8, daleko od manewru", st);
    st = state(8, 150, "150", 1, "Aleja Marsza\xC5\x82ka J\xC3\xB3zefa Pi\xC5\x82sudskiego");
    st.icon = cut(false, 0, 8, 7);
    lane(st.f, 4, false); lane(st.f, 1, false); lane(st.f, 1, true); lane(st.f, 5, true);
    add("Pasy ruchu, d\xC5\x82uga nazwa", st);
    st = state(8, 200, "200", 1, "\xC5\x9Awi\xC4\x99tojerska");
    st.icon = cut(false, 0, 8, 7);
    add("Potem: strza\xC5\x82ka wyci\xC4\x99te z obrazu", st);
    st = state(36, 4200, "4,2", 3, "S8 Bia\xC5\x82ystok");
    st.icon = cut(false, 3, 36, 0);
    add("Jazda prosto, korek, dane z obrazu", st);
    st = state(36, -1, "", 0, "Wolska");
    st.icon = cut(true, 3, 36, 0);
    st.f.dest_s = 2160; st.f.dest_unit = 3;
    strcpy(st.f.dest_text, "20"); strcpy(st.f.eta, "15:31");
    add("Bez odleg\xC5\x82o\xC5\x9B" "ci do manewru, dane z telefonu", st);
    st = state(39, 30, "30", 1, "w kierunku: Netto / Fabryczna 82");
    st.icon = cut(false, 0, 39, 0, "1 min");
    add("Cel w 2 liniach, ostatnie 40 m", st);
    st = state(7, 120, "120", 1, "Grochowska");
    st.f.style.text &= uint8_t(~TextVideoIcon);
    add("Waze przed: cie\xC5\x84sza strza\xC5\x82ka", st);
    st = state(7, 120, "120", 1, "Grochowska");
    add("Waze po: grubsza strza\xC5\x82ka", st);
    st = state(35, 180, "180", 1, "DK7 Krak\xC3\xB3w");
    st.f.flags |= FlagExitAngle | FlagExitNumber;
    st.f.exit_angle = 270; st.f.exit_number = 3;
    st.f.dest_s = 5400;
    add("Bez obrazu: rondo z danych", st);
    st = state(4, 350, "350", 1, "60 Ciechan\xC3\xB3w");
    st.f.next_type = 8;
    add("Bez obrazu, nast\xC4\x99pny manewr z danych", st);
    st = state(8, 30, "30", 1, "Prusa 8");
    st.icon = cut(true, 0, 8, 0, "9 min");
    add("Zaraz skr\xC4\x99t, numer domu bez tarczy", st);
    for (int lanes = 5; lanes <= 6; ++lanes) {
        st = state(lanes == 5 ? 22 : 36, lanes == 5 ? 400 : 700, lanes == 5 ? "400" : "700", 1, lanes == 5 ? "S8 Wroc\xC5\x82" "aw" : "S8 Bia\xC5\x82ystok");
        st.icon = cut(lanes == 6, 0, lanes == 5 ? 6 : 36, 0);
        for (int i = 0; i < lanes; ++i) lane(st.f, lanes == 5 && i > 3 ? 3 : 1, lanes == 5 ? i > 2 : i < 4);
        add(lanes == 5 ? "5 pas\xC3\xB3w, do pustego miejsca" : "6 pas\xC3\xB3w, do pustego miejsca", st);
    }
    st = state(8, 90, "90", 1, "11 Listopada");
    st.icon = cut(false, 1, 8, 0, "4 min");
    add("Ulica z liczb\xC4\x85: bez tarczy", st);

    static const int kExit[] = {90, 180, 270};
    static const char* const kExitTitle[] = {"Rondo: 1. zjazd", "Rondo: 2. zjazd", "Rondo: 3. zjazd"};
    for (int i = 0; i < 3; ++i) {
        st = state(35, 150, "150", 1, "Fabryczna");
        st.icon = cut(i == 1, 0, 35, 0, "9 min", kExit[i]);
        st.f.flags |= FlagExitNumber;
        st.f.exit_number = uint8_t(i + 1);
        add(kExitTitle[i], st);
    }

    return write_sheet(argv[1]);
}
