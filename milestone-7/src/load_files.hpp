// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// The load of the head unit (docs/load.md) between the iDrive app, nbt-aad and the test program: files in RAM.
// The app writes kLoadRequest (Settings > HUD > Debug > Tests > "Load on the head unit"); nbt-aad takes it away, starts
// `kombi-player --load-test`, and says in kLoadState how far it is: one word of LoadState. The test's result goes to
// <data dir>/kLoadResultName: one line per function, "percent of the whole head unit * 100|key|Polish name|English name".
// kLoadNow: what nbt-aad's meter saw last, "busy|free MB|total MB|nbt-aad|player", percents * 10, -1 = not known.
#pragma once
#include <stdio.h>
#include <string.h>

namespace nbt {
namespace load {

static const char* const kLoadRequest = "/tmp/aa-load.request";
static const char* const kLoadState = "/tmp/aa-load.state";
static const char* const kLoadNow = "/tmp/aa-load.now";
static const char* const kLoadPlayer = "/tmp/aa-load.player";   // the player's own costs of its last minute (load_cost.hpp), rows like the result's
static const char* const kLoadPicture = "/tmp/aa-load-test.png";  // the map picture the test saves
static const char* const kLoadResultName = "load-test.txt";

enum LoadState { LoadIdle = 0, LoadRunning, LoadDone, LoadNotParked, LoadStopped, LoadFailed, LoadStates };
inline const char* loadStateName(int s) {
    static const char* const kNames[] = {"idle", "running", "done", "not-parked", "stopped", "failed"};
    return kNames[s >= 0 && s < LoadStates ? s : int(LoadFailed)];
}
inline int loadStateParse(const char* text) {
    const size_t n = strcspn(text ? text : "", " \r\n");
    for (int i = 0; n && i < LoadStates; ++i)
        if (strlen(loadStateName(i)) == n && !strncmp(text, loadStateName(i), n)) return i;
    return LoadIdle;
}

struct LoadRow { int pct100; char key[24], pl[48], en[48]; };
inline bool loadRowParse(const char* line, LoadRow& r) {
    return sscanf(line, "%d|%23[^|]|%47[^|]|%47[^|\r\n]", &r.pct100, r.key, r.pl, r.en) == 4 && r.pct100 >= 0;
}

} // namespace load
} // namespace nbt
