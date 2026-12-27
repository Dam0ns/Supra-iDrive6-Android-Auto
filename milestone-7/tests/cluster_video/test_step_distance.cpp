// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test for cluster/video/step_distance.hpp: a new maneuver's "0" is not its distance yet.
#include "cluster/video/step_distance.hpp"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do { if (!(x)) { printf("%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)
using namespace aa_cluster;

// metres < 0: the text alone, as Waze sends its "0"
static NavVectorFields step(uint32_t key, uint32_t seq, const char* text, int metres) {
    NavVectorFields f;
    nav_clear(f);
    f.flags = uint8_t(FlagGuidance | (metres >= 0 ? FlagStepMetres : 0));
    f.step_key = key;
    f.step_seq = seq;
    f.step_m = metres > 0 ? metres : 0;
    nav_set_text(f.dist_text, NavDistTextMax, text);
    return f;
}
static bool shown(StepDistance& s, NavVectorFields f, const char* text) {
    const bool had = f.has(FlagStepMetres), waits = s.next(f);
    CHECK(f.has(FlagGuidance) && waits == !text[0]);
    return !strcmp(f.dist_text, text) && f.has(FlagStepMetres) == (had && !waits);
}

int main() {
    StepDistance s;
    CHECK(shown(s, step(0, 1, "0", -1), ""));       // setting off
    CHECK(shown(s, step(4, 2, "0", -1), ""));
    CHECK(shown(s, step(4, 2, "", -1), ""));
    CHECK(shown(s, step(4, 2, "370", 370), "370"));
    CHECK(shown(s, step(4, 2, "0", -1), "0"));      // the way is driven: this one is real
    CHECK(shown(s, step(4, 3, "0", -1), "0"));      // only the lanes changed
    CHECK(shown(s, step(9, 4, "0", 0), ""));
    CHECK(shown(s, step(9, 4, "0,2", -1), "0,2"));  // km as text alone
    CHECK(shown(s, step(12, 5, "20", 20), "20"));   // close, with its distance: at once
    CHECK(shown(s, step(15, 6, "0", -1), "") && shown(s, step(15, 6, "0", -1), ""));   // never another one
    puts("step distance: ok");
    return 0;
}
