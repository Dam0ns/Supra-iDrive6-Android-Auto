// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// bench BASE < queries ("lat lon heading to_go"): one answer a line ("lat lon place" or "-"), times on stderr.
#include "../../../milestone-7/src/cluster/video/roundabout_db.hpp"
#include <time.h>
#include <vector>
static double now() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec * 1e-6; }
int main(int, char** v) {
    aa_cluster::RoundaboutDb db;
    double t = now();
    if (!db.load(v[1])) { fprintf(stderr, "bad base\n"); return 1; }
    fprintf(stderr, "%u roundabouts, load %.2f ms\n", db.size(), now() - t);
    std::vector<double> q;
    double x;
    while (scanf("%lf", &x) == 1) q.push_back(x);
    aa_cluster::RoundaboutDb::Match m;
    unsigned most = 0, hits = 0, looked = 0;
    for (size_t i = 0; i + 3 < q.size(); i += 4) {
        if (db.entry(q[i], q[i + 1], float(q[i + 2]), float(q[i + 3]), m)) printf("%d %d %u\n", m.ring->lat_e6, m.ring->lon_e6, m.arm->place);
        else printf("-\n");
        looked += db.looked();
        if (db.looked() > most) most = db.looked();
    }
    t = now();
    for (int k = 0; k < 20; ++k)
        for (size_t i = 0; i + 3 < q.size(); i += 4) hits += db.entry(q[i], q[i + 1], float(q[i + 2]), float(q[i + 3]), m);
    fprintf(stderr, "%u searches, %.2f us each, roundabouts read: %.0f on average, %u at most (%u hits)\n", unsigned(q.size() / 4),
            (now() - t) * 1e3 / 20 / (q.size() / 4), looked / (q.size() / 4.0), most, hits);
}
