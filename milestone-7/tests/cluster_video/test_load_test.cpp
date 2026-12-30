// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// load_test.hpp from start to end with a small made-up roundabout base, and load_cost.hpp.
#undef NDEBUG
#define NBT_HAND_APP_DIR "/tmp/aa-load-test-app"
#define NBT_HAND_DATA_DIR "/tmp/aa-load-test-data"
#include <assert.h>
#include "cluster/video/load_test.hpp"
using namespace aa_cluster;

static void test_costs() {
    LoadCosts c;
    char line[320], rows[320];
    assert(!c.report(1000, 2, line, sizeof(line), rows, sizeof(rows)));      // the first look only starts the minute
    for (int i = 0; i < 300; ++i) c.add(PartIcon, 8000);
    c.add(PartDraw, 3000);
    c.add(PartDraw, 5000);
    assert(!c.report(60000, 2, line, sizeof(line), rows, sizeof(rows)));
    assert(c.report(61000, 2, line, sizeof(line), rows, sizeof(rows)));
    assert(!strcmp(line, "AA_CLUSTER_LOAD seconds=60 decode=0/0ms/worst0ms/0.00% icon=300/2400ms/worst8ms/2.00% draw=2/8ms/worst5ms/0.01% post=0/0ms/worst0ms/0.00%"));
    assert(!strcmp(rows, "200|icon|Mapa: szukanie ikony|Map: finding the icon\n1|draw|HUD: rysowanie|HUD: drawing\n"));
    nbt::load::LoadRow r;
    assert(nbt::load::loadRowParse(rows, r) && r.pct100 == 200);
    assert(c.report(121000, 2, line, sizeof(line), rows, sizeof(rows)) && !rows[0]);   // a new minute from 0
}

// The capture thread adds while the main thread reports: nothing is lost, and a worst time stays within its minute.
static volatile bool adding = true;
static void* capture(void* c) {
    for (int i = 0; i < 200000; ++i) static_cast<LoadCosts*>(c)->add(PartIcon, 8000);
    adding = false;
    return 0;
}
static void test_costs_threads() {
    LoadCosts c;
    char line[320], rows[320];
    unsigned runs = 0, n = 0;
    uint32_t now = 1000;
    c.report(now, 2, line, sizeof(line), rows, sizeof(rows));
    pthread_t t;
    assert(!pthread_create(&t, 0, &capture, &c));
    for (bool last = false; !last;) {
        last = !adding;
        if (last) pthread_join(t, 0);
        c.add(PartDraw, 1000);
        assert(c.report(now += 60000, 2, line, sizeof(line), rows, sizeof(rows)));
        assert(sscanf(strstr(line, "icon="), "icon=%u/", &n) == 1);
        assert(strstr(line, n ? "/worst8ms/" : "icon=0/0ms/worst0ms/") && strstr(line, "draw=1/1ms/worst1ms/"));
        runs += n;
    }
    assert(runs == 200000);
}

static void base() {      // 40 roundabouts with four roads each
    std::vector<RbRing> rings;
    std::vector<RbArm> arms;
    for (int i = 0; i < 40; ++i) {
        const RbRing r = {52000000 + i * 5000, 20000000, uint32_t(arms.size()), 1257, 4, 0};
        rings.push_back(r);
        static const int8_t e[4] = {0, 1, 0, -1}, n[4] = {-1, 0, 1, 0};
        for (int k = 0; k < 4; ++k) {
            const RbArm a = {uint16_t(k * 16384), 3, uint8_t(128 - k * 64), int8_t(e[k] * 22), int8_t(n[k] * 22), int8_t(e[k] * 50), int8_t(n[k] * 50)};
            arms.push_back(a);
        }
    }
    FILE* f = fopen(NBT_HAND_DATA_DIR "/roundabouts.bin", "wb");
    const uint32_t h[4] = {0x3142524e, 20261229, uint32_t(rings.size()), uint32_t(arms.size())};
    fwrite(h, 1, 16, f);
    fwrite(&rings[0], 16, rings.size(), f);
    fwrite(&arms[0], 8, arms.size(), f);
    fclose(f);
}
static void roads() {     // and the roads that lead to them: a cell of 0.01 deg each, 200 points in it
    const uint32_t cells = 24, each = 200, h[8] = {0x3157524e, 20261229, 40, 160, 10000, cells, cells * each, 150}, end[2] = {0xffffffffu, cells * each};
    FILE* f = fopen(NBT_HAND_DATA_DIR "/roundabout-ways.bin", "wb");
    fwrite(h, 1, 32, f);
    for (uint32_t c = 0; c < cells; ++c) { const uint32_t cell[2] = {(5198 + c) << 16 | 1333, c * each}; fwrite(cell, 1, 8, f); }
    fwrite(end, 1, 8, f);
    for (uint32_t i = 0; i < cells * each; ++i) { const uint8_t p[6] = {85, uint8_t(i * 5), uint8_t(i * 64), uint8_t(i % 60), uint8_t(i % 160), 0}; fwrite(p, 1, 6, f); }
    fclose(f);
}
static std::string content(const char* path) {
    std::string s;
    if (FILE* f = fopen(path, "r")) { char b[4096]; s.assign(b, fread(b, 1, sizeof(b), f)); fclose(f); }
    return s;
}

int main() {
    using namespace loadtest;
    test_costs();
    test_costs_threads();
    mkdir(NBT_HAND_DATA_DIR, 0755);
    base();
    static const char* const kResult = NBT_HAND_DATA_DIR "/load-test.txt";
    static const char* const kLive = NBT_HAND_DATA_DIR "/live.txt";
    FILE* f = fopen(kLive, "w");
    fputs("9999|icon|Mapa: szukanie ikony|Map: finding the icon\nrubbish\n", f);
    fclose(f);
    unlink(kResult);
    const Pace quick = {1, 3, 2};

    Work work;
    const char* why = "";
    assert(work.prepare(RingNear, why) && work.places() > 20);
    assert(!work.prepare(RingFar, why) && strstr(why, "roundabout-ways.bin"));
    roads();
    // The made-up picture has a card and the icon on it is found: the search goes its whole way.
    const Result seen = measure(work, IconSearch, quick, stopped());
    assert(seen.ran && seen.calls > 3 && seen.us > 0 && seen.worst_us >= seen.us && seen.counted_us() >= seen.us);
    // Its map picture goes as soon as it is measured, not only at the end.
    assert(measure(work, MapPicture, quick, stopped()).ran && access(nbt::load::kLoadPicture, F_OK));
    const Result r = {true, "", 1, 2000, 0, 3000};
    assert(r.counted_us() == 3000 && r.pct(4, 2) == 0.6 && r.pct(4, 0) == 1.2);

    assert(load_test(kResult, kLive, quick, 2) == 0);
    const std::string text = content(kResult);
    printf("%s", text.c_str());
    assert(text.compare(0, 10, "9999|icon|") == 0 && text.find("icon-search") == std::string::npos && text.find("|turn|") != std::string::npos);
    assert(text.find("|osm-near|") != std::string::npos && text.find("|osm-far|") != std::string::npos && text.find("rubbish") == std::string::npos);
    int last = 1 << 30, lines = 0;
    for (size_t at = 0; at < text.size(); at = text.find('\n', at) + 1, ++lines) {
        nbt::load::LoadRow row;
        assert(nbt::load::loadRowParse(text.c_str() + at, row) && row.pct100 <= last);
        for (const char* p = row.pl; *p; ++p) assert((unsigned char)*p < 0x80);      // iDrive's own lines take ASCII only
        last = row.pct100;
    }
    assert(lines >= 12 && access(nbt::load::kLoadPicture, F_OK));
    // Stopped half way: the last result stays.
    on_stop(SIGTERM);
    assert(load_test(kResult, kLive, quick, 2) == 4 && content(kResult) == text);
    unlink(kResult); unlink(kLive); unlink(NBT_HAND_DATA_DIR "/roundabouts.bin"); unlink(NBT_HAND_DATA_DIR "/roundabout-ways.bin"); rmdir(NBT_HAND_DATA_DIR);
    printf("ok\n");
    return 0;
}
