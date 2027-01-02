// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Damaged files, positions and steps that make no sense: the car's code must refuse or ignore them, never crash.
//   g++ -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined -I milestone-7/src
//       tools/osm-roundabouts/tests/broken_files.cpp -o broken_files
//   ./broken_files roundabouts.bin roundabout-ways.bin 4000
#include <assert.h>
#include <unistd.h>
#include <vector>
#include "cluster/video/ring_guide.hpp"
using namespace aa_cluster;
typedef std::vector<uint8_t> Bytes;
static uint32_t seed = 9;
static uint32_t any() { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed; }
static int around_zero(int most) { return int(any() % unsigned(2 * most + 1)) - most; }
static Bytes read_file(const char* path) {
    Bytes v;
    FILE* f = fopen(path, "rb");
    for (int c; f && (c = fgetc(f)) != EOF; ) v.push_back(uint8_t(c));
    if (f) fclose(f);
    return v;
}
static void write_file(const char* path, const Bytes& v, size_t n) {
    FILE* f = fopen(path, "wb");
    assert(f && fwrite(&v[0], 1, n, f) == n);
    fclose(f);
}
// A few bytes changed, rarely in the header, and now and then the end missing.
static size_t damage(Bytes& v, size_t header) {
    for (int i = int(any() % 4); i >= 0; --i) v[any() % 20 ? header + any() % (v.size() - header) : any() % v.size()] = uint8_t(any());
    return any() % 40 ? v.size() : any() % v.size();
}
static unsigned lines;
static void say(const char* line) { assert(strlen(line) < 480); ++lines; }

int main(int argc, char** argv) {
    const Bytes base = argc == 4 ? read_file(argv[1]) : Bytes(), ways = argc == 4 ? read_file(argv[2]) : Bytes();
    if (base.size() < 100 || ways.size() < 100) { puts("usage: broken_files roundabouts.bin roundabout-ways.bin ROUNDS"); return 2; }
    char a_file[] = "/tmp/broken_base_XXXXXX", b_file[] = "/tmp/broken_ways_XXXXXX";
    close(mkstemp(a_file));
    close(mkstemp(b_file));
    unsigned bases = 0, tables = 0, drawn = 0;
    for (int round = 0; round < atoi(argv[3]); ++round) {
        Bytes x = base, y = ways;
        const unsigned which = any() % 3;
        const size_t nx = round && which != 1 ? damage(x, 16) : x.size(), ny = round && which != 0 ? damage(y, 32) : y.size();
        write_file(a_file, x, nx);
        write_file(b_file, y, ny);
        RingGuide g;
        g.on_line(&say);
        if (!g.db().load(a_file)) continue;
        ++bases;
        const bool table = g.ways().load(b_file, g.db());
        tables += table;
        if (table && any() % 4 == 0 && truncate(b_file, long(any() % ny))) return 2;     // cut short while in use
        uint32_t now = any(), seq = 1;
        int to_go = 5000;
        double lat = 0, lon = 0;
        for (int i = 0; i < 3000; ++i, now += 1000) {
            static const int types[] = {35, 34, 32, 30, 43, 45, 46, 8};
            NavVectorFields s;
            nav_clear(s);
            s.flags = uint8_t(any() % 50 ? FlagGuidance | FlagStepMetres | FlagExitNumber | FlagExitAngle : any());
            s.aa_type = uint8_t(types[any() % 20 ? 0 : any() % 8]);
            s.exit_number = uint8_t(any() % 30 ? any() % 5 : any());
            s.exit_angle = int16_t(any() % 30 ? 90 * (1 + any() % 4) : any());
            if (any() % 40 == 0) { ++seq; to_go = int(any() % 7000); }
            s.step_seq = seq;
            s.step_key = seq / 2;
            s.step_m = any() % 60 ? to_go : int(any());
            to_go -= int(any() % 25);
            if (to_go < 0) to_go = 0;
            const RbRing* ring;
            const RbArm* arm;
            if (i % 40 == 0 && g.db().by_number(any() % g.db().all_arms(), ring, arm)) {
                lat = ring->lat_e6 * 1e-6 + around_zero(100) * 1e-5;
                lon = ring->lon_e6 * 1e-6 + around_zero(100) * 1e-5;
            }
            lat += around_zero(10) * 1e-5;
            lon += around_zero(10) * 1e-5;
            RingGuide::Fix fix = {any() % 20 ? now | 1u : 0, any() % 300 ? lat : any() * 1e300, any() % 300 ? lon : -1.0 * any(), any() % 4000, float(any() % 360), any() % 50};
            if (any() % 500 == 0) { fix.lat = NAN; fix.deg = NAN; }
            if (g.next(s, fix, RingGuide::On, now)) { ++drawn; g.apply(s); assert(s.junction.arms <= NavMaxArms); }
        }
    }
    unlink(a_file);
    unlink(b_file);
    printf("no crash: %u damaged bases and %u damaged tables were taken, %u drawings, %u log lines\n", bases, tables, drawn, lines);
    return 0;
}
