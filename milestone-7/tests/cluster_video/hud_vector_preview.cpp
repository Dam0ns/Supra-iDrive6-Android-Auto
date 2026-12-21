// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host previews of the vector HUD (src/cluster/video/hud_renderer.hpp): each scenario goes through the real packet
// encoder and parser, then the renderer, at the G30 HUD's 277 x 160 and the cluster's 620 x 313, and is written as a
// PNG (and a PPM) into the output directory. From milestone-7: make -C tests hud-vector-preview
// (or build/cluster_video/hud_vector_preview DIR). These are the renderer's pixels, not a photo of the car's HUD:
// its optics, brightness and colour are still a car check.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include "cluster/video/hud_renderer.hpp"
#include "screenshot_png.hpp"

using namespace aa_cluster;

static bool put_file(void* ctx, const uint8_t* p, size_t n) { return fwrite(p, 1, n, (FILE*)ctx) == n; }

static bool save(const std::string& dir, const char* name, const uint8_t* px, int w, int h) {
    std::vector<uint8_t> raw(nbt::png::rawSize(w, h));
    nbt::png::packRows(px, w, h, w * 4, &raw[0]);
    FILE* f = fopen((dir + "/" + name + ".png").c_str(), "wb");
    if (!f) return false;
    const bool ok = nbt::png::write(&put_file, f, &raw[0], w, h);
    fclose(f);
    FILE* p = fopen((dir + "/" + name + ".ppm").c_str(), "wb");
    if (!p) return false;
    fprintf(p, "P6\n%d %d\n255\n", w, h);
    for (int i = 0; i < w * h; ++i) { fputc(px[i * 4 + 2], p); fputc(px[i * 4 + 1], p); fputc(px[i * 4], p); }
    fclose(p);
    return ok;
}

struct Scenario {
    const char* name;
    NavVectorFields f;
};

static NavVectorFields base(int type, const char* road, int metres, const char* dist, int unit) {
    NavVectorFields f;
    nav_clear(f);
    f.flags = FlagGuidance | FlagStepMetres;
    f.step_seq = 7;
    f.aa_type = uint8_t(type);
    f.step_m = metres;
    f.aa_unit = uint8_t(unit);
    snprintf(f.road, sizeof(f.road), "%s", road);
    snprintf(f.dist_text, sizeof(f.dist_text), "%s", dist);
    return f;
}
static NavVectorFields roundabout(int angle, int exit, const char* road, bool left_traffic = false) {
    NavVectorFields f = base(left_traffic ? 33 : 35, road, 180, "180", 1);
    f.flags |= FlagExitAngle | FlagExitNumber;
    f.exit_angle = int16_t(angle);
    f.exit_number = uint8_t(exit);
    return f;
}
static void lane(NavVectorFields& f, int shape, bool take, int shape2 = 0, bool take2 = false) {
    NavLane& l = f.lane[f.lanes++];
    l.count = shape2 ? 2 : 1;
    l.shape[0] = uint8_t(shape);
    l.highlighted[0] = take;
    l.shape[1] = uint8_t(shape2);
    l.highlighted[1] = take2;
}

int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : "/tmp/hud-vector-preview";
    std::vector<Scenario> all;
    Scenario s;
    s.name = "01-roundabout-exit1-90"; s.f = roundabout(90, 1, "Ząbkowska"); all.push_back(s);
    s.name = "02-roundabout-exit2-180"; s.f = roundabout(180, 2, "Aleja Marszałka Józefa Piłsudskiego"); all.push_back(s);
    s.name = "03-roundabout-exit3-270"; s.f = roundabout(270, 3, "Świętokrzyska"); all.push_back(s);
    s.name = "04-roundabout-exit4-315"; s.f = roundabout(315, 4, "Łódzka"); all.push_back(s);
    s.name = "05-roundabout-left-traffic-exit2-180"; s.f = roundabout(180, 2, "Abbey Road", true); all.push_back(s);
    s.name = "06-roundabout-no-angle"; s.f = roundabout(0, 3, "Rondo Daszyńskiego");
    s.f.flags &= uint8_t(~FlagExitAngle); all.push_back(s);
    s.name = "06b-roundabout-no-angle-left-traffic"; s.f = roundabout(0, 2, "Abbey Road", true);
    s.f.flags &= uint8_t(~FlagExitAngle); all.push_back(s);
    s.f = base(22, "S8 Warszawa-Wrocław", 350, "350", 1);   // OFF_RAMP_SLIGHT_RIGHT
    lane(s.f, 1, false); lane(s.f, 1, false); lane(s.f, 1, true, 3, true); lane(s.f, 3, true);
    s.name = "07-motorway-exit-4-lanes-350m"; all.push_back(s);
    s.name = "08-sharp-left-50m"; s.f = base(9, "Żelazna", 50, "50", 1); all.push_back(s);
    s.f = base(36, "", 12400, "12.4", 2);
    s.f.flags |= FlagCruise;
    s.f.oil = 925; s.f.coolant = 884; s.f.outside = 214;
    snprintf(s.f.title, sizeof(s.f.title), "%s", "Kult - Arahja");
    s.name = "09-cruise-temps-title"; all.push_back(s);
    // Stage 5 asymmetric roundabout, below the confidence threshold: drawn by the basic renderer (four-way stubs).
    s.f = roundabout(235, 3, "Rondo ONZ");
    s.f.junction.present = true; s.f.junction.source = GeometryExternal; s.f.junction.confidence = 60;
    s.f.junction.kind = JunctionRoundabout; s.f.junction.step_seq = s.f.step_seq; s.f.junction.arms = 3;
    s.f.junction.arm[0].heading = 180; s.f.junction.arm[0].role = ArmEntry;
    s.f.junction.arm[1].heading = 40; s.f.junction.arm[1].role = ArmOther;
    s.f.junction.arm[2].heading = 300; s.f.junction.arm[2].role = ArmOther;
    s.name = "10-stage5-low-confidence-fallback"; all.push_back(s);
    s.f.junction.confidence = 95;
    s.name = "11-stage5-geometry-used"; all.push_back(s);
    s.name = "12-normal-right"; s.f = base(8, "Marszałkowska", 120, "120", 1); all.push_back(s);
    s.name = "13-keep-left-fork"; s.f = base(25, "A2 Poznań", 1200, "1.2", 2); all.push_back(s);
    s.name = "14-u-turn-left"; s.f = base(11, "Puławska", 80, "80", 1); all.push_back(s);
    s.name = "15-destination"; s.f = base(39, "Dworzec Centralny", 30, "30", 1); all.push_back(s);
    s.name = "16-straight"; s.f = base(36, "Wisłostrada", 900, "900", 1); all.push_back(s);
    // Looks from hud-vector.conf (hud_options.hpp): Polish labels and a decimal comma, the debug line with the
    // profile's label (as while cycling), thick lines without the bar, a long name abbreviated.
    s.f = base(36, "", 12400, "12.4", 2);
    s.f.flags |= FlagCruise;
    s.f.oil = 925; s.f.coolant = 884; s.f.outside = 214;
    snprintf(s.f.title, sizeof(s.f.title), "%s", "Kult - Arahja");
    s.f.has_style = true; s.f.style = nav_style_default();
    s.f.style.text |= TextPolish | TextComma;
    s.name = "17-cruise-polish-comma"; all.push_back(s);
    s.f = roundabout(270, 3, "Rondo Daszyńskiego");
    s.f.aa_api = NavApiState; s.f.step_seq = 12;
    s.f.has_style = true; s.f.style = nav_style_default();
    s.f.style.show |= ShowDebug | ShowLabel;
    snprintf(s.f.style.label, sizeof(s.f.style.label), "%s", "debug");
    s.name = "18-debug-line-label"; all.push_back(s);
    s.f = base(7, "Aleja Generała Władysława Sikorskiego", 250, "250", 1);
    s.f.has_style = true; s.f.style = nav_style_default();
    s.f.style.line_pct = 150; s.f.style.show &= uint8_t(~ShowBar);
    s.name = "19-thick-no-bar-abbreviated"; all.push_back(s);

    static uint8_t px[800 * 480 * 4];
    static const int kSizes[][2] = {{277, 160}, {620, 313}};
    int written = 0;
    for (size_t i = 0; i < all.size(); ++i) {
        uint8_t payload[MaxNavPayload];
        const unsigned n = nav_vector_payload(payload, sizeof(payload), all[i].f);
        hud::NavState st;
        if (!n || !parse_nav_vector(payload, n, st.f)) {
            printf("FAIL %s: packet round trip\n", all[i].name);
            return 1;
        }
        st.received_ms = 1000;
        for (int k = 0; k < 2; ++k) {
            hud::Canvas cv = {px, kSizes[k][0], kSizes[k][1], unsigned(kSizes[k][0] * 4)};
            const char* used = hud::render_hud(st, 1000, cv, 255);
            char name[96];
            snprintf(name, sizeof(name), "%s-%dx%d", all[i].name, cv.w, cv.h);
            if (!save(dir, name, px, cv.w, cv.h)) {
                printf("FAIL cannot write %s/%s\n", dir.c_str(), name);
                return 1;
            }
            printf("%s %s\n", name, used);
            ++written;
        }
    }
    printf("wrote %d previews to %s\n", written, dir.c_str());
    return 0;
}
