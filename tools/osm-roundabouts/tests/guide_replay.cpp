// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// The car's own code (ring_guide.hpp) on real drives: replay.py --feed drives.txt, then
//   g++ -O2 -I milestone-7/src tools/osm-roundabouts/tests/guide_replay.cpp -o guide_replay && ./guide_replay roundabouts.bin drives.txt [roundabout-ways.bin]
// Prints the lines the car would log: no positions, no names.
#include "cluster/video/ring_guide.hpp"
using namespace aa_cluster;
static void say(const char* l) { puts(l); }
int main(int argc, char** argv) {
    RingGuide g;
    g.on_line(&say);
    FILE* f = argc >= 3 ? fopen(argv[2], "r") : 0;
    if (!f || !g.db().load(argv[1])) { puts("usage: guide_replay roundabouts.bin drives.txt"); return 2; }
    if (argc > 3) printf("roads: %s\n", g.ways().load(argv[3], g.db()) ? "loaded" : "NOT loaded");
    char line[200];
    uint32_t now = 100000, seq = 0;
    int type = 0, angle = 0, number = 0;
    while (fgets(line, sizeof(line), f)) {
        if (line[0] == 'S') {
            sscanf(line, "S %d %d %d", &type, &angle, &number);
            now += 100000;                       // the drive before is over
            seq += 2;
            NavVectorFields none;
            nav_clear(none);
            RingGuide::Fix no = {0, 0, 0, 0, 0, 0};
            g.next(none, no, RingGuide::On, now);
            g.reset();
            continue;
        }
        RingGuide::Fix x = {now, 0, 0, 0, 0, 5};
        int left = 0;
        if (sscanf(line, "F %lf %lf %u %f %d", &x.lat, &x.lon, &x.cms, &x.deg, &left) != 5) continue;
        for (int i = 0; i < 10; ++i, now += 100) {
            NavVectorFields n;
            nav_clear(n);
            n.flags = FlagGuidance | FlagStepMetres;
            n.step_seq = left >= 0 ? seq : seq + 1;
            n.aa_type = uint8_t(left >= 0 ? type : 8);
            n.step_m = left >= 0 ? left : 1000;
            if (left >= 0 && angle) { n.flags |= FlagExitAngle; n.exit_angle = int16_t(angle); }
            if (left >= 0 && number) { n.flags |= FlagExitNumber; n.exit_number = uint8_t(number); }
            if (g.next(n, x, RingGuide::On, now)) g.apply(n);
        }
    }
    return 0;
}
