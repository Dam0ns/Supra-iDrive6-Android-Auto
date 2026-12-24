// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// HUD beta previews from raw car pictures (aa-frames/*.png on the USB stick, docs/hud-vector.md). For each picture it
// says what was found and writes two HUD pictures at 277 x 160: the whole map as it is now, and the beta. The code is
// the player's own. From milestone-7:
//   make -C tests hud-beta-preview
//   tests/build/cluster_video/hud_beta_preview OUTDIR FRAMES_DIR            every picture in frames.csv
//   tests/build/cluster_video/hud_beta_preview OUTDIR picture.png type metres "distance" unit "road"   (one)
// The pictures show where someone drove: keep them, and what this writes, to yourself. frames.csv has no road names,
// so the road is a made-up one there. Exit status 1 when an icon was not found in some picture.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include "cluster/video/hud_renderer.hpp"
#include "screenshot_png.hpp"

using namespace aa_cluster;
enum { W = 800, H = 480 };

static bool put_file(void* ctx, const uint8_t* p, size_t n) { return fwrite(p, 1, n, (FILE*)ctx) == n; }
static bool save(const std::string& path, const uint8_t* px, int w, int h) {
    std::vector<uint8_t> raw(nbt::png::rawSize(w, h));
    nbt::png::packRows(px, w, h, w * 4, &raw[0]);
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) return false;
    const bool ok = nbt::png::write(&put_file, f, &raw[0], w, h);
    return fclose(f) == 0 && ok;
}
// Only the player's own files: 800 x 480 RGB, zlib "stored" blocks, no row filter (screenshot_png.hpp).
static bool load(const char* path, std::vector<uint8_t>& bgra) {
    std::vector<uint8_t> png(nbt::png::fileSize(W, H)), rows;
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    const bool whole = fread(&png[0], 1, png.size(), f) == png.size() && fgetc(f) == EOF;
    fclose(f);
    if (!whole || png[0] != 0x89 || png[1] != 'P') return false;
    size_t at = 8 + 25 + 8 + 2;
    for (bool last = false; !last;) {
        if (at + 5 > png.size() || png[at] > 1) return false;
        last = png[at] == 1;
        const unsigned n = png[at + 1] | png[at + 2] << 8;
        if (at + 5 + n > png.size()) return false;
        rows.insert(rows.end(), png.begin() + at + 5, png.begin() + at + 5 + n);
        at += 5 + n;
    }
    if (rows.size() != size_t(H) * (W * 3 + 1)) return false;
    bgra.resize(W * H * 4);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            const uint8_t* s = &rows[y * (W * 3 + 1) + 1 + x * 3];
            uint8_t* d = &bgra[(y * W + x) * 4];
            d[0] = s[2]; d[1] = s[1]; d[2] = s[0]; d[3] = 255;
        }
    return true;
}
// The whole map in the HUD's 267 x 160, each pixel the average of what it covers (the car scales twice, a bit softer).
static void whole_map(const std::vector<uint8_t>& in, std::vector<uint8_t>& out) {
    enum { HW = 277, HH = 160, MW = 267 };
    out.assign(HW * HH * 4, 0);
    for (int y = 0; y < HH; ++y)
        for (int x = 0; x < MW; ++x) {
            const int x0 = x * W / MW, x1 = (x + 1) * W / MW, y0 = y * H / HH, y1 = (y + 1) * H / HH;
            unsigned sum[3] = {0, 0, 0}, n = 0;
            for (int v = y0; v < y1; ++v)
                for (int u = x0; u < x1; ++u, ++n)
                    for (int c = 0; c < 3; ++c) sum[c] += in[(v * W + u) * 4 + c];
            uint8_t* p = &out[(y * HW + x + (HW - MW) / 2) * 4];
            for (int c = 0; c < 3; ++c) p[c] = uint8_t(sum[c] / n);
            p[3] = 255;
        }
}
static bool one(const std::string& out, const std::string& path, const std::string& name, int type, int metres,
                const char* dist, int unit, const char* road, int angle = 0, int number = 0) {
    std::vector<uint8_t> px, map;
    if (!load(path.c_str(), px)) { printf("%s: not a raw 800x480 picture\n", path.c_str()); return false; }
    VideoIcon icon;
    BannerBox box = {0, 0, 0, 0};
    const bool found = read_banner_icon(&px[0], W, H, W * 4, box, icon);
    printf("%s type=%d found=%d card=%d,%d %dx%d icon=%dx%d bar=%d,%d,%d next=%dx%d traffic=%d\n", name.c_str(), type, int(found), box.x0, box.y0,
           box.x1 - box.x0, box.y1 - box.y0, icon.w, icon.h, icon.time.w, icon.distance.w, icon.clock.w, icon.next.w, icon.next.h, int(icon.traffic));
    hud::NavState st;
    nav_clear(st.f);
    st.f.flags = FlagGuidance;
    if (metres >= 0) { st.f.flags |= FlagStepMetres; st.f.step_m = metres; }
    st.f.aa_type = uint8_t(type);
    st.f.aa_unit = uint8_t(unit);
    if (angle > 0) { st.f.flags |= FlagExitAngle; st.f.exit_angle = int16_t(angle); }
    if (number > 0) { st.f.flags |= FlagExitNumber; st.f.exit_number = uint8_t(number); }
    nav_set_text(st.f.dist_text, NavDistTextMax, dist);
    nav_set_text(st.f.road, NavTextMax, road);
    st.f.has_style = true;
    st.f.style = nav_style_default();
    st.f.style.text |= TextVideoIcon | TextComma | TextPolish;
    st.icon = found ? &icon : 0;
    std::vector<uint8_t> beta(277 * 160 * 4);
    hud::Canvas cv = {&beta[0], 277, 160, 277 * 4};
    hud::render_hud(st, 0, cv, 255);
    whole_map(px, map);
    if (!save(out + "/" + name + "-map.png", &map[0], 277, 160) || !save(out + "/" + name + "-beta.png", &beta[0], 277, 160))
        printf("%s: cannot write to %s\n", name.c_str(), out.c_str());
    return found;
}

int main(int argc, char** argv) {
    if (argc == 8) {
        std::string name = argv[2];
        name = name.substr(name.find_last_of('/') + 1);
        return one(argv[1], argv[2], name.substr(0, name.rfind('.')), atoi(argv[3]), atoi(argv[4]), argv[5],
                   atoi(argv[6]), argv[7]) ? 0 : 1;
    }
    if (argc != 3) { printf("usage: %s OUTDIR FRAMES_DIR | OUTDIR picture.png type metres distance unit road\n", argv[0]); return 2; }
    const std::string dir = argv[2];
    FILE* csv = fopen((dir + "/frames.csv").c_str(), "r");
    if (!csv) { printf("no frames.csv in %s\n", dir.c_str()); return 2; }
    char line[256];
    unsigned pictures = 0, missing = 0;
    while (fgets(line, sizeof(line), csv)) {
        char* cell[5] = {0, 0, 0, 0, 0};   // file, time, reason, metres, fields
        cell[0] = line;
        for (int i = 1; i < 5 && cell[i - 1]; ++i)
            if ((cell[i] = strchr(cell[i - 1], ';')) != 0) *cell[i]++ = 0;
        const char* const t = strstr(line, "-t");
        if (!cell[3] || !t || !strstr(line, ".png")) continue;
        ++pictures;
        int angle = 0, number = 0;   // "8006 t35 a270 n2 ..."; "-" = not sent
        if (cell[4]) {
            if (const char* a = strstr(cell[4], " a")) angle = atoi(a + 2);
            if (const char* n = strstr(cell[4], " n")) number = atoi(n + 2);
        }
        const std::string file = line;
        missing += !one(argv[1], dir + "/" + file, file.substr(0, file.rfind('.')), atoi(t + 2),
                        *cell[3] ? atoi(cell[3]) : -1, "", 0, "Przyk\xC5\x82" "adowa", angle, number);
    }
    fclose(csv);
    printf("%u pictures, %u without an icon\n", pictures, missing);
    return missing ? 1 : 0;
}
