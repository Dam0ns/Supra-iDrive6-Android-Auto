// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Raw map pictures saved while driving (raw_frame_saver.hpp): when one is taken, and the files on the stick.
#define AA_RAW_FRAME_REQUEST "frame-saver.request"
#define AA_RAW_FRAME_PNG "frame-saver.png"
#include "cluster/video/raw_frame_saver.hpp"
#include <assert.h>
#include <pthread.h>
#include <string>
#include <vector>
using namespace aa_cluster;

static FrameInput at(uint32_t seq, int metres) {
    FrameInput in = {true, seq, 34, metres, "8006 t34 a- n- L0 u1 300 #7"};
    return in;
}
static bool is(const char* got, const char* want) { return want ? got && !strcmp(got, want) : !got; }

static void schedule() {
    FrameSchedule s;
    FrameInput none = at(1, 900);
    none.route = false;
    assert(is(s.due(none, 0), 0) && is(s.due(none, 100000), 0));      // no route: never
    uint32_t t = 0xffffff00u;                                         // the clock wraps during the drive
    assert(is(s.due(at(1, 900), t), 0));
    assert(is(s.due(at(1, 900), t + 1499), 0));                       // the banner may still change
    assert(is(s.due(at(1, 900), t + 1500), "step"));
    assert(is(s.due(at(1, 850), t + 1750), 0) && is(s.due(at(1, 300), t + 20000), 0));
    assert(is(s.due(at(1, 200), t + 21000), "near"));
    assert(is(s.due(at(1, 150), t + 30000), 0));                      // once per step
    assert(is(s.due(at(1, 150), t + 81000), "time"));
    assert(is(s.due(at(2, 100), t + 81500), 0));                      // two steps close together: 3 s apart
    assert(is(s.due(at(2, 100), t + 83500), 0));
    assert(is(s.due(at(2, 100), t + 84000), "step"));
    assert(is(s.due(at(2, 50), t + 90000), 0));                       // that one was near already
    assert(is(s.due(at(3, -1), t + 91000), 0));
    assert(is(s.due(at(3, -1), t + 92500), "step") && is(s.due(at(3, -1), t + 99000), 0));   // distance not known
}

// The player's part: takes one request and writes a picture.
static void* player(void*) {
    std::vector<uint8_t> bgra(800 * 480 * 4, 0x40);
    RawFrameRequest request;
    for (uint64_t now = 1; now < 200; ++now) {
        if (request.take(now * 1000000)) { assert(raw_frame_write(&bgra[0], 800, 480, 3200)); return 0; }
        usleep(10000);
    }
    return 0;
}
static bool exists(const std::string& p) { return access(p.c_str(), F_OK) == 0; }

static void files() {
    assert(!system("rm -rf frame-saver-mnt frame-saver.request frame-saver.png && mkdir -p frame-saver-mnt/hdd"));
    const char* root = "frame-saver-mnt";
    char name[64] = "";
    assert(frame_save(at(1, 300), "step", name, sizeof(name), root) == FrameNoStick);
    assert(!exists(AA_RAW_FRAME_REQUEST));                            // without a stick the player is not asked
    const std::string dir = "frame-saver-mnt/umass01200t7/aa-frames/";
    assert(!mkdir("frame-saver-mnt/umass01200t7", 0777));
    for (int i = 1; i <= 2; ++i) {
        pthread_t thread;
        assert(!pthread_create(&thread, 0, player, 0));
        assert(frame_save(at(1, 300), i == 1 ? "step" : "near", name, sizeof(name), root) == FrameSaved);
        pthread_join(thread, 0);
        assert(!strcmp(name, i == 1 ? "0001-t34-step.png" : "0002-t34-near.png"));
        struct stat st;
        assert(!stat((dir + name).c_str(), &st) && uint32_t(st.st_size) == nbt::png::fileSize(800, 480));
        assert(!exists(dir + name + ".part") && !exists(AA_RAW_FRAME_PNG));
    }
    char line[256] = "";
    FILE* f = fopen((dir + "frames.csv").c_str(), "r");
    assert(f && fgets(line, sizeof(line), f));
    fclose(f);
    assert(strstr(line, "0001-t34-step.png;") == line && strstr(line, ";step;300;8006 t34 a- n- L0 u1 300 #7\n"));
    // Numbers go on after a gap; no player: the request is taken back.
    assert(!rename((dir + "0002-t34-near.png").c_str(), (dir + "0298-t34-near.png").c_str()));
    unsigned count, highest;
    frame_count(dir.c_str(), count, highest);
    assert(count == 2 && highest == 298);
    assert(frame_save(at(1, 300), "time", name, sizeof(name), root) == FrameNoPicture && !exists(AA_RAW_FRAME_REQUEST));
    // Full: nothing is asked for, written or deleted.
    for (int i = 2; i < FrameMaxFiles; ++i) {
        char extra[32];
        snprintf(extra, sizeof(extra), "%04d-x.png", 1000 + i);
        FILE* e = fopen((dir + extra).c_str(), "w"); assert(e); fclose(e);
    }
    assert(frame_save(at(1, 300), "time", name, sizeof(name), root) == FrameFolderFull && !exists(AA_RAW_FRAME_REQUEST));
    frame_count(dir.c_str(), count, highest);
    assert(count == FrameMaxFiles);
    assert(!system("rm -rf frame-saver-mnt"));
}

int main() {
    schedule();
    files();
    puts("PASS raw pictures at each maneuver: schedule, numbering, complete files, csv, no stick, no player, full folder");
}
