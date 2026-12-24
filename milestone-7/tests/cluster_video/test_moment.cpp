// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// "Save this moment" (moment.hpp): what is kept in RAM, and the folder on the stick. check.py reads its moment.json too.
#define AA_RAW_FRAME_REQUEST "moment-test.request"
#define AA_RAW_FRAME_PNG "moment-test.png"
#define AA_HUD_PICTURE_REQUEST "moment-hud-test.request"
#define AA_HUD_PICTURE_PNG "moment-hud-test.png"
#include "cluster/video/moment.hpp"
#include <assert.h>
#include <pthread.h>
#include <string>
#include <vector>
using namespace aa_cluster;

static bool exists(const std::string& p) { return access(p.c_str(), F_OK) == 0; }
static long bytes(const std::string& p) { struct stat st; return stat(p.c_str(), &st) ? -1 : long(st.st_size); }

static void history() {
    static MomentHistory<3, 4> h;
    assert(h.count() == 0);
    for (unsigned i = 0; i < 5; ++i) h.add(0x8000 + i, "abcdefgh", i, i * 10);
    assert(h.count() == 3 && h.oldest(0).id == 0x8002 && h.oldest(2).id == 0x8004 && h.oldest(2).kept == 4 && h.oldest(2).at == 40);
    h.add(1, "abcdefgh", 8, 50);
    assert(h.oldest(2).size == 8 && h.oldest(2).kept == 4);      // cut, and it says so
    h.add(2, 0, 0, 60);
    assert(h.oldest(2).kept == 0);
}

// The player's part. which: 1 the map, 2 the HUD's picture
static int which;
static void* player(void*) {
    std::vector<uint8_t> bgra(800 * 480 * 4, 0x40);
    RawFrameRequest map, hud(AA_HUD_PICTURE_REQUEST);
    for (uint64_t now = 1; now < 100; ++now) {
        if ((which & 1) && map.take(now * 1000000)) assert(raw_frame_write(&bgra[0], 800, 480, 3200));
        if ((which & 2) && hud.take(now * 1000000))
            assert(raw_frame_write(&bgra[0], 277, 160, 277 * 4, AA_HUD_PICTURE_PNG ".part") && !rename(AA_HUD_PICTURE_PNG ".part", AA_HUD_PICTURE_PNG));
        usleep(10000);
    }
    return 0;
}

static void files() {
    assert(!system("rm -rf moment-mnt moment-test.* moment-hud-test.* && mkdir -p moment-mnt/hdd"));
    static Moment m;
    m.message(0x8006, "\x0a\x02", 2, 1000);
    m.message(0x8007, "\x10\x20\x30", 3, 2000);
    m.message(0x8003, "\x08\x01", 2, 500);
    const char alert[] = "{\"v\":1,\"id\":\"a\\\\b\",\"raw_type\":\"\xC5\x82\"}\n";
    m.alerts.add(0, alert, sizeof(alert) - 1, 2500);
    NavVectorFields f;
    nav_clear(f);
    f.flags = FlagGuidance;
    nav_set_text(f.road, NavTextMax, "Pu\xC5\x82" "awska");
    static uint8_t out[MaxNavPayload];
    m.sent(out, nav_vector_payload(out, sizeof(out), f), 2900);
    m.speed_cms = 2500; m.gear = 2; m.beta = true;
    snprintf(m.picture, sizeof(m.picture), "navigation");
    char name[64] = "";
    bool map, hud;
    const char* root = "moment-mnt";
    assert(moment_save(m, 3000, true, "", "", name, sizeof(name), map, hud, root) == MomentNoStick);
    assert(!exists(AA_RAW_FRAME_REQUEST) && !exists(AA_HUD_PICTURE_REQUEST));
    assert(!mkdir("moment-mnt/umass0100", 0777));
    const std::string dir = "moment-mnt/umass0100/aa-moments/";
    for (int i = 1; i <= 2; ++i) {
        which = i == 1 ? 3 : 2;                         // the second time there is no map on the way
        pthread_t thread;
        assert(!pthread_create(&thread, 0, player, 0));
        assert(moment_save(m, 3000, true, "lang = pl  # \"x\"\n[a]\n", "icon = 90\n", name, sizeof(name), map, hud, root) == MomentSaved);
        pthread_join(thread, 0);
        assert(strlen(name) == 20 && !strncmp(name, i == 1 ? "0001-" : "0002-", 5) && map == (i == 1) && hud);
        const std::string folder = dir + name;
        assert(bytes(folder + "/map.png") == (map ? long(nbt::png::fileSize(800, 480)) : -1));
        assert(bytes(folder + "/hud.png") == long(nbt::png::fileSize(277, 160)) && bytes(folder + "/moment.json") > 100);
        assert(!exists(folder + ".part") && !exists(AA_HUD_PICTURE_PNG) && !exists(AA_RAW_FRAME_PNG) && !exists(AA_RAW_FRAME_REQUEST));
        if (i == 1) assert(!system(("cp " + folder + "/moment.json moment.json").c_str()));
    }
    for (int i = 3; i <= MomentMaxFolders; ++i) {
        char extra[32];
        snprintf(extra, sizeof(extra), "%04d-x", i);
        assert(!mkdir((dir + extra).c_str(), 0777));
    }
    assert(moment_save(m, 3000, true, "", "", name, sizeof(name), map, hud, root) == MomentFull);
    assert(!exists(AA_HUD_PICTURE_REQUEST) && !exists(dir + "0101-x"));
    assert(!system("rm -rf moment-mnt"));
}

int main() {
    history();
    files();
    puts("PASS a saved moment: messages kept, folder complete, pictures missing, no stick, full stick");
}
