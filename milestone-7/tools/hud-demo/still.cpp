// Draws moments of the HUD demo as PPM pictures and measures a frame: still OUT_DIR scene seconds ... for scenes on
// their own, still OUT_DIR show seconds ... for the whole show, still OUT_DIR to time every scene.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include "cluster/video/demo/show.hpp"
using namespace aa_cluster::demo;
static double now() { timeval t; gettimeofday(&t, 0); return t.tv_sec * 1e3 + t.tv_usec / 1e3; }
static void save(const char* dir, int s, unsigned at, const uint8_t* px) {
    char name[300];
    snprintf(name, sizeof(name), "%s/%02d-%06u.ppm", dir, s, at);
    FILE* f = fopen(name, "wb");
    if (!f) { perror(name); exit(1); }
    fprintf(f, "P6 %d %d 255\n", int(W), int(H));
    for (int p = 0; p < W * H; ++p) { const uint8_t c[3] = {px[p * 4 + 2], px[p * 4 + 1], px[p * 4]}; fwrite(c, 1, 3, f); }
    fclose(f);
}
int main(int argc, char** argv) {
    static uint8_t px[W * H * 4];
    static Show show;
    if (argc < 2) return 2;
    const double hole = now();
    show.frame(1u << HoleScene, 5000, px, W * 4);
    if (argc > 2 && !strcmp(argv[2], "show")) {   // moments of the whole show
        for (int i = 3; i < argc; ++i) {
            const unsigned at = unsigned(atof(argv[i]) * 1000);
            for (int k = 3; k >= 0; --k) if (at >= unsigned(k) * 16) show.frame((1u << SceneCount) - 1, at - k * 16, px, W * 4);
            save(argv[1], 99, at, px);
        }
        return 0;
    }
    if (argc == 2) printf("first picture of the black hole %.0f ms\n", now() - hole);
    for (int i = 2; i + 1 < argc; i += 2) {
        const int s = atoi(argv[i]);
        const unsigned at = unsigned(atof(argv[i + 1]) * 1000);
        for (int k = 6; k >= 0; --k) if (at >= unsigned(k) * 16) show.frame(1u << s, at - k * 16, px, W * 4);
        save(argv[1], s, at, px);
    }
    if (argc == 2)
        for (int s = 0; s < SceneCount; ++s) {
            double worst = 0, sum = 0;
            int n = 0;
            for (unsigned ms = 0; ms < sceneSeconds(s) * 1000; ms += 100, ++n) { const double a = now(); show.frame(1u << s, ms, px, W * 4); const double d = now() - a; sum += d; if (d > worst) worst = d; }
            printf("scene %2d  mean %.2f ms  worst %.2f ms\n", s, sum / n, worst);
        }
    return 0;
}
