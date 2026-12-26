// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// CarPlay's messages -> the hook's decoder -> the state file's struct -> our picture, on the PC. Writes previews.
#include "our_hud.hpp"
#include "hg_render.hpp"
#include "../build/src/hook/cp_bridge.h"
#include "../build/src/tests/iap2_build.hpp"
#include "screenshot_png.hpp"
#include <string>
#include <vector>

using namespace aa_cluster;
static int fails = 0;
#define EQ(a, b) do { const long x_ = long(a), y_ = long(b); if (x_ != y_) { ++fails; \
    printf("FAIL %s:%d %s = %ld, wanted %ld\n", __FILE__, __LINE__, #a, x_, y_); } } while (0)

static bool put_file(void* c, const uint8_t* p, size_t n) { return fwrite(p, 1, n, (FILE*)c) == n; }
static void save(const std::string& path, const uint8_t* px, int w, int h) {
    std::vector<uint8_t> raw(nbt::png::rawSize(w, h));
    nbt::png::packRows(px, w, h, w * 4, &raw[0]);
    FILE* f = fopen(path.c_str(), "wb");
    if (f) { nbt::png::write(&put_file, f, &raw[0], w, h); fclose(f); }
}

typedef std::vector<uint8_t> Bytes;
static void feed(uint16_t id, const Bytes& p) { cp_bridge_on_message(id, p.empty() ? 0 : &p[0], p.size()); }
static void step(int index, int type, const char* road, int angle, const int* arms, int n) {
    Bytes p;
    t::u16(p, cp::iap2::RGM_INDEX, uint16_t(index));
    t::u8(p, cp::iap2::RGM_TYPE, uint8_t(type));
    t::u8(p, cp::iap2::RGM_DRIVING_SIDE, 0);
    if (angle != 1000) t::i16(p, cp::iap2::RGM_EXIT_ANGLE, angle);
    for (int i = 0; i < n; ++i) t::i16(p, cp::iap2::RGM_JUNCTION_ANGLE, arms[i]);
    t::str(p, cp::iap2::RGM_AFTER_ROAD, road);
    feed(cp::iap2::MSG_RG_MANEUVER, p);
}
static void update(int metres, int index, int next, int dest_m, int dest_s) {
    Bytes p, l;
    t::u8(p, cp::iap2::RGU_ROUTE_STATE, 1);
    t::u8(p, cp::iap2::RGU_SOURCE_SUPPORTS, 1);
    t::u32(p, cp::iap2::RGU_DIST_MANEUVER, uint32_t(metres));
    t::u32(p, cp::iap2::RGU_DIST_REMAINING, uint32_t(dest_m));
    t::u32(p, cp::iap2::RGU_TIME_REMAINING, uint32_t(dest_s));
    cp::iap2::wrBE16(l, uint16_t(index));
    if (next >= 0) cp::iap2::wrBE16(l, uint16_t(next));
    cp::iap2::putTlv(p, cp::iap2::RGU_MANEUVER_LIST, &l[0], l.size());
    feed(cp::iap2::MSG_RG_UPDATE, p);
}
static cp_hg_state_t state() {   // as hook/cp_kombi.cpp publishHgState
    cp_maneuver_t m;
    cp_bridge_current(&m);
    EQ(m.valid, 1);
    cp_hg_state_t s;
    memset(&s, 0, sizeof(s));
    s.direction = m.direction; s.roundabout_exit = m.roundabout_exit; s.has_exit_angle = m.has_exit_angle;
    s.exit_angle = m.exit_angle; s.arrival = m.arrival; s.unit = m.unit; s.has_distance = m.has_distance;
    s.distance_m = int32_t(m.distance_m); s.lane_count = m.lane_count;
    memcpy(s.lane_kind, m.lane_kind, 8); memcpy(s.lane_arrow, m.lane_arrow, 8);
    snprintf(s.dist_text, sizeof(s.dist_text), "%s", m.dist_text); snprintf(s.road, sizeof(s.road), "%s", m.road);
    s.has_iap2 = m.has_iap2; s.iap2_type = m.iap2_type; s.driving_side = m.driving_side; s.junction_count = m.junction_count;
    for (int i = 0; i < 8; ++i) s.junction_angle[i] = m.junction_angle[i];
    s.dest_m = m.dest_m; s.dest_s = m.dest_s; s.has_next = m.has_next; s.next_type = m.next_type;
    s.next_has_angle = m.next_has_angle; s.next_angle = m.next_angle;
    return s;
}
static void picture(const std::string& dir, const char* name, const cp_hg_state_t& s) {
    static uint8_t px[620 * 313 * 4];
    cp::hg::RenderParams rp;
    rp.draw = cp::our::draw;
    rp.data = &s;
    cp::hg::renderInsetBgra(px, 277, 160, 277 * 4, rp);
    unsigned lit = 0;
    for (int i = 0; i < 277 * 160; ++i) lit += px[i * 4] > 60 || px[i * 4 + 2] > 60;
    if (lit < 300) { ++fails; printf("FAIL %s: empty picture\n", name); }
    save(dir + "/" + name + ".png", px, 277, 160);
    cp::hg::renderInsetBgra(px, 620, 313, 620 * 4, rp);
}

int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : ".";
    NavVectorFields f;
    cp_bridge_reset();
    const int arms[] = {180, 105, 10, -90};
    step(0, 30, "Rondo Daszyńskiego", -90, arms, 4);
    step(1, 2, "Marszałkowska", 1000, 0, 0);
    update(180, 0, 1, 14800, 1260);
    cp_hg_state_t s = state();
    cp::our::fields_from_state(s, f);
    EQ(f.aa_type, 35); EQ(f.exit_angle, 270); EQ(f.exit_number, 3); EQ(f.step_m, 180);
    EQ(f.junction.present, 1); EQ(f.junction.arms, 2); EQ(f.junction.arm[0].heading, 105); EQ(f.junction.arm[1].heading, 10);
    EQ(f.next_type, 8); EQ(f.dest_m, 14800); EQ(f.dest_s, 1260);
    picture(dir, "1-rondo", s);

    update(120, 1, -1, 14700, 1200);      // the last maneuver: nothing after it
    step(1, 2, "Marszałkowska", 1000, 0, 0);
    s = state();
    cp::our::fields_from_state(s, f);
    EQ(f.aa_type, 8); EQ(f.next_type, 0); EQ(f.junction.present, 0);
    step(2, 1, "Świętokrzyska", 1000, 0, 0);
    update(120, 1, 2, 14700, 1200);
    s = state();
    cp::our::fields_from_state(s, f);
    EQ(f.next_type, 7);
    picture(dir, "2-skret", s);

    step(3, 23, "S8 Wrocław", 1000, 0, 0);
    update(350, 3, -1, 340000, 12000);
    s = state();
    s.lane_count = 3;
    s.lane_kind[0] = 2; s.lane_kind[1] = 1; s.lane_kind[2] = 1;
    s.lane_arrow[0] = 1; s.lane_arrow[1] = 1; s.lane_arrow[2] = 3;
    cp::our::fields_from_state(s, f);
    EQ(f.aa_type, 22); EQ(f.lanes, 3); EQ(f.lane[2].shape[0], 3); EQ(f.lane[0].highlighted[0], 0); EQ(f.lane[2].highlighted[0], 1);
    picture(dir, "3-zjazd", s);

    step(4, 13, "A2 Poznań", 1000, 0, 0);
    update(12400, 4, -1, 148000, 5040);
    s = state();
    cp::our::fields_from_state(s, f);
    EQ(f.aa_type, 3); EQ(f.step_m, 12400);
    picture(dir, "4-daleko", s);

    // Waze: no CarPlay type, only the KOMBI direction read off the screen.
    memset(&s, 0, sizeof(s));
    s.direction = cp::kombi::DIR_ROUNDABOUT_CCW_R; s.roundabout_exit = 1; s.has_distance = 1; s.distance_m = 90; s.unit = 3;
    snprintf(s.dist_text, sizeof(s.dist_text), "90"); snprintf(s.road, sizeof(s.road), "Prosta");
    cp::our::fields_from_state(s, f);
    EQ(f.aa_type, 35); EQ(f.exit_angle, 90); EQ(f.aa_unit, 1);
    s.direction = cp::kombi::DIR_ROUNDABOUT_CCW;
    cp::our::fields_from_state(s, f);
    EQ(f.aa_type, 34); EQ(f.flags & FlagExitAngle, 0);

    // Every type and angle draws something and never leaves the enum; left-hand traffic turns the ring round.
    EQ(cp::our::ring_angle(-90, true), 90); EQ(cp::our::ring_angle(90, false), 90); EQ(cp::our::ring_angle(180, false), 360);
    EQ(cp::our::ring_angle(-180, true), 360); EQ(cp::our::ring_angle(-180, false), 360);
    memset(&s, 0, sizeof(s));
    s.has_iap2 = 1; s.has_exit_angle = 1; s.road[0] = 'A';
    for (int t = 0; t < 256; ++t) for (int a = -360; a <= 360; a += 45) {
        s.iap2_type = t; s.exit_angle = a;
        cp::our::fields_from_state(s, f);
        if (f.aa_type > 46 || (cp::our::is_ring(f.aa_type) && (f.exit_angle < 1 || f.exit_angle > 360))) { ++fails; printf("FAIL type %d angle %d\n", t, a); }
    }
    // Miles stay miles.
    s.unit = cp::kombi::U_MI; s.dest_m = 16093;
    cp::our::fields_from_state(s, f);
    if (strcmp(f.dest_text, "10")) { ++fails; printf("FAIL miles '%s'\n", f.dest_text); }

    // The graph that holds our picture: the resource attached, 1000 m, no arrow, no texts.
    nbt::kombinav::Graph g(0xC8u, 255);
    std::vector<nbt::kombinav::Frame> fr;
    EQ(cp::our::hold_graph(g, fr), 1);
    int attached = 0, near_view = 0, arrows = 0;
    for (size_t i = 0; i < fr.size(); ++i) {
        const Bytes& b = fr[i].body;
        if (fr[i].method == 11 && b.size() == 71 && b[8] == 7 && nbt::kombinav::getU32(b, 35) == 0x02000000u) ++attached;
        if (fr[i].method == 10 && b.size() == 59 && b[8] == 34 && nbt::kombinav::getF64(&b[38]) == 1000.0) ++near_view;
        if (fr[i].method == 10 && b.size() > 33 && b[8] == 15 && b[33]) ++arrows;
    }
    EQ(attached >= 1, 1); EQ(near_view >= 1, 1); EQ(arrows, 0);

    // The switch.
    const std::string ram = dir + "/ram", disk = dir + "/disk";
    remove(ram.c_str()); remove(disk.c_str());
    EQ(cp::our::wanted(ram.c_str(), disk.c_str()), 0);
    FILE* o = fopen(disk.c_str(), "w"); fputs("ours\n", o); fclose(o);
    EQ(cp::our::wanted(ram.c_str(), disk.c_str()), 1);
    o = fopen(ram.c_str(), "w"); fputs("original\n", o); fclose(o);
    EQ(cp::our::wanted(ram.c_str(), disk.c_str()), 0);
    remove(ram.c_str()); remove(disk.c_str());
    printf(fails ? "%d FAILED\n" : "our_hud: all passed\n", fails);
    return fails != 0;
}
