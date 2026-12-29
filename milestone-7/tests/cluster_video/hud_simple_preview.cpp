// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Today's maneuver page and the calmer looks (hud_menu.hpp hud_look_parts), each as a 277 x 160 PPM: OUTDIR/SCENE-LOOK-day|night.ppm
#include <stdio.h>
#include <string.h>
#include "cluster/video/hud_menu.hpp"
#include "cluster/video/hud_renderer.hpp"
#include "cluster/video/road_alert.hpp"
#include "phone_card.hpp"

using namespace aa_cluster;
namespace pic = banner_picture;
enum { W = 277, H = 160 };
static uint8_t phone[pic::W * pic::H * 4], page[W * H * 4];

struct Scene {
    const char* name; int type, m; const char* dist; int unit; const char* road; int traffic, exit, angle, lanes; const char* time;
    const char* alert; int alert_type, alert_m, limit, dir; const char* model;
};
static const Scene kScenes[] = {
    {"prosto", 8, 200, "200", 1, "Wolska", 1, 0, 0, 0, "22 min", 0, 0, 0, 0, 0, ""},
    {"rondo", 35, 150, "150", 1, "Fabryczna", 0, 2, 180, 0, "9 min", 0, 0, 0, 0, 0, ""},
    {"pasy", 8, 700, "700", 1, "S8 Bia\xC5\x82ystok", 1, 0, 0, 4, "22 min", 0, 0, 0, 0, 0, ""},
    {"pasybmw", 8, 700, "700", 1, "S8 Bia\xC5\x82ystok", 1, 0, 0, 0, "22 min", 0, 0, 0, 0, 0, ""},
    {"alert", 8, 900, "900", 1, "Wolska", 1, 0, 0, 0, "12 min", "DynamicPolice", AlertPolice, 800, 70, 0, ""},
    {"daleko", 36, 4200, "4,2", 3, "S8 Bia\xC5\x82ystok", 1, 0, 0, 0, "36 min", 0, 0, 0, 0, 0, ""},
    {"rondomapa", 35, 150, "150", 1, "Fabryczna", 0, 2, 180, 0, "9 min", 0, 0, 0, 0, 0, ""},   // its real exits known
    // the tight ones
    {"x-rondomapa-alert", 35, 150, "150", 1, "Fabryczna", 0, 5, 250, 0, "9 min", "DynamicPolice", AlertPolice, 800, 70, 0, ""},
    {"x-alert-pasy", 8, 700, "700", 1, "S8 Bia\xC5\x82ystok", 1, 0, 0, 6, "22 min", "DynamicPolice", AlertPolice, 12400, 120, 1, ""},
    {"x-alert-ulica", 8, 250, "250", 1, "Aleja Marsza\xC5\x82ka J\xC3\xB3zefa Pi\xC5\x82sudskiego", 1, 0, 0, 0, "22 min", "StaticSpeedCamera", AlertSpeedCamera, 350, 50, 0, ""},
    {"x-alert-s8", 36, 1200, "1,2", 3, "S8 Bia\xC5\x82ystok", 3, 0, 0, 0, "1 h 25 min", "DynamicPolice", AlertPolice, 800, 120, 7, ""},
    {"x-skoda", 8, 900, "900", 1, "Wolska", 1, 0, 0, 0, "12 min", "UndercoverSkoda", AlertUnmarked, 800, 0, 0, "Superb"}};

int main(int argc, char** argv) {
    if (argc != 2) { printf("usage: %s OUTDIR\n", argv[0]); return 2; }
    for (size_t i = 0; i < sizeof(kScenes) / sizeof(kScenes[0]); ++i)
        for (int look = 0; look < 3; ++look)
            for (int night = 0; night < 2; ++night) {
                const Scene& s = kScenes[i];
                static hud::HudOptions o;
                hud::hud_options_reset(o, 0, 255);
                hud::NavState st;
                nav_clear(st.f);
                NavVectorFields& f = st.f;
                f.flags = FlagGuidance | FlagStepMetres;
                f.step_m = s.m; f.aa_type = uint8_t(s.type); f.aa_unit = uint8_t(s.unit);
                nav_set_text(f.dist_text, NavDistTextMax, s.dist);
                nav_set_text(f.road, NavTextMax, s.road);
                if (!strncmp(s.name, "rondomapa", 9) || !strncmp(s.name, "x-rondomapa", 11)) {
                    static const int kArms[] = {60, 100, 130, 215, 290, 325};
                    NavJunction& j = f.junction;
                    j.present = true; j.source = GeometryExternal; j.confidence = 95; j.kind = JunctionRoundabout;
                    j.arms = s.exit == 2 ? 2 : 6;
                    for (int k = 0; k < j.arms; ++k) { j.arm[k].heading = int16_t(s.exit == 2 ? 90 + 180 * k : kArms[k]); j.arm[k].role = ArmOther; }
                    f.flags |= FlagExitAngle; f.exit_angle = int16_t(s.angle);
                }
                if (s.exit) { f.flags |= FlagExitNumber; f.exit_number = uint8_t(s.exit); }
                f.has_style = true;
                f.style = nav_style_default();
                hud::hud_layout(f.style, hud::LayoutLarge);
                f.style.text |= TextVideoIcon | TextComma | TextPolish;
                if (f.junction.present) f.style.text |= TextRingDrawn;
                if (night) { f.style.primary = o.night_primary; f.style.accent = o.night_accent; f.style.muted = o.night_muted; }
                f.style.parts = hud::hud_look_parts(look);
                for (int k = 0; k < s.lanes; ++k) {
                    NavLane& l = f.lane[f.lanes++];
                    l.count = 1;
                    l.shape[0] = uint8_t(k == s.lanes - 1 ? 5 : 1);
                    l.highlighted[0] = k >= s.lanes - 2;
                    if (k == s.lanes - 2 || !k) { l.count = 2; l.shape[1] = uint8_t(k ? 5 : 4); l.highlighted[1] = false; }
                }
                if (s.alert) {
                    alert::Packet p;
                    memset(&p, 0, sizeof(p));
                    snprintf(p.raw, sizeof(p.raw), "%s", s.alert);
                    snprintf(p.model, sizeof(p.model), "%s", s.model);
                    p.state = AlertAhead; p.type = uint8_t(s.alert_type); p.metres = s.alert_m; p.limit = uint16_t(s.limit);
                    p.dir = uint8_t(s.dir); p.age_s = p.rating = -1;
                    alert::apply(&p, f, false);
                    const alert::DetailRules rules = {true, true, true, 7000, 60, 3};
                    alert::apply_details(&p, f, rules, false);
                }
                static VideoIcon icon;
                const pic::Card card = {false, s.traffic, s.type, s.angle, 0, s.time, "20 km", "15:31"};
                pic::draw_card(phone, card);
                BannerBox box;
                icon = VideoIcon();
                if (read_banner_icon(phone, pic::W, pic::H, pic::W * 4, box, icon)) st.icon = &icon;
                else printf("%s: no icon\n", s.name);
                hud::Canvas cv = {page, W, H, W * 4};
                hud::render_hud(st, 0, cv, 255);
                char path[512];
                snprintf(path, sizeof(path), "%s/%s-%d-%s.ppm", argv[1], s.name, look, night ? "night" : "day");
                FILE* out = fopen(path, "wb");
                if (!out) { printf("cannot write %s\n", path); return 1; }
                fprintf(out, "P6\n%d %d\n255\n", W, H);
                for (int k = 0; k < W * H; ++k) { fputc(page[k * 4 + 2], out); fputc(page[k * 4 + 1], out); fputc(page[k * 4], out); }
                fclose(out);
            }
    return 0;
}
