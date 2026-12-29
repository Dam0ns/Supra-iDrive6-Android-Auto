// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// How the iDrive app asks for its blank state again (rhmiapp/hold_ladder.hpp).
#include "../rhmiapp/hold_ladder.hpp"
#include <stdio.h>

using nbt::HoldLadder;

static int fails = 0;
#define CHECK(c) do { if (!(c)) { ++fails; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

// Polls once a second, reports what was fired, returns the steps as letters.
static void run(HoldLadder& l, uint32_t& t, int seconds, uint32_t stable, bool menu, char* out) {
    int n = 0;
    for (int i = 0; i < seconds; ++i, t += 1000) {
        const HoldLadder::Step s = l.next(t, menu, stable);
        if (s == HoldLadder::kWait) continue;
        out[n++] = s == HoldLadder::kAskState ? 'S' : s == HoldLadder::kOpenMenu ? 'M' : s == HoldLadder::kGoHome ? 'H' : 'x';
        if (s != HoldLadder::kGiveUp) l.fired(t);
    }
    out[n] = 0;
}
static bool is(const char* a, const char* b) {
    while (*a && *a == *b) { ++a; ++b; }
    return *a == *b;
}

int main() {
    char s[256];
    HoldLadder l;
    uint32_t t = 0xffffc000u;                        // over the wrap of the clock
    l.fired(t);                                      // the caller's own first request
    run(l, t, 13, 0, false, s);      CHECK(is(s, "MHMSHM"));
    run(l, t, 20, 0, false, s);      CHECK(is(s, "HMS"));
    run(l, t, 600, 0, false, s);     CHECK(is(s, ""));       // iDrive's screen keeps moving: the driver uses it
    // The slow phase: iDrive's screen stands still, only a request for the main menu changes it. Our menu is asked for soon after.
    int home = 0;
    {
        HoldLadder slow = l;
        uint32_t u = t, at = 0;
        for (int i = 0; i < 600; ++i, u += 1000) {
            const HoldLadder::Step step = slow.next(u, false, at ? u - at : 60000);
            if (step == HoldLadder::kOpenMenu && !home) home = int((u - at) / 1000);
            if (step == HoldLadder::kGoHome) at = u;
            if (step != HoldLadder::kWait && step != HoldLadder::kGiveUp) slow.fired(u);
        }
    }
    run(l, t, 600, 60000, false, s); CHECK(is(s, "HMSHMSx"));
    CHECK(home >= 1 && home <= 5);
    l.screenChanged(t);
    run(l, t, 60, 3000, false, s);   CHECK(is(s, ""));
    run(l, t, 60, 5000, false, s);   CHECK(is(s, "MHMx") || is(s, "MHM"));
    for (int i = 0; i < 50; ++i) { t += 5000; l.screenChanged(t); run(l, t, 20, 5000, false, s); }
    CHECK(is(s, ""));                                // the budget is used up

    l.reset();
    run(l, t, 60, 60000, false, s);  CHECK(is(s, "x"));      // reset() does not refill it, one of our states does
    l.ownFocus();
    l.reset();
    l.fired(t);
    l.screenChanged(t + 1000);                       // the answer to our own request, and the attempt still runs
    run(l, t, 5, 5000, true, s);     CHECK(is(s, "SS"));     // our menu on top: only the state is asked for

    if (fails) { printf("test_hold_ladder: %d failure(s)\n", fails); return 1; }
    printf("test_hold_ladder OK\n");
    return 0;
}
