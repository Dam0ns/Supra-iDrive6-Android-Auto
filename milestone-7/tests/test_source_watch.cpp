// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// car/source_watch.hpp: pause Android Auto when another source takes the speakers. The tables are the frames captured
// on a G30 (upstream PR #454, 2026-12-09); 0x1c1 (eSRC_TEL_REF) is always on and often first.
#include "car/source_watch.hpp"

#include <stdio.h>

using nbt::SourceWatch;

static int g_failed = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_failed; } } while (0)
#define T(a) a, sizeof(a)

static const uint8_t kFm[]   = {0, 0, 0x00, 0x01, 0, 0x01, 0xc1, 0};
static const uint8_t kAa[]   = {0, 0, 0x01, 0xc1, 0, 0x01, 0xd0, 0};
static const uint8_t kUsb[]  = {0, 0, 0x01, 0xc1, 0, 0x03, 0x12, 0};
static const uint8_t kCd[]   = {0, 0, 0x01, 0xc1, 0};               // no disc: only the reference
static const uint8_t kNone[] = {0, 0};
static const uint8_t kDown[] = {0, 0, 0x01, 0xc1, 0, 0x01, 0xd0, 2};   // ours listed, but not up
static const uint8_t kBad[]  = {0, 0, 0x00, 0x01};

static const uint32_t W = SourceWatch::kSettleMs;

// One switch away from Android Auto, then the wait: once, and only after kSettleMs.
static void away(SourceWatch& w, const uint8_t* p, size_t n, uint32_t t) {
    w.onTable(T(kAa), true, t);
    CHECK(!w.due(true, false, t + W * 2));
    w.onTable(p, n, true, t);
    CHECK(!w.due(true, false, t + W - 1));
    CHECK(w.due(true, false, t + W));
    CHECK(!w.due(true, false, t + W * 3));
    w.onTable(p, n, true, t + W * 3);              // the same source again
    CHECK(!w.due(true, false, t + W * 6));
}

int main() {
    {
        SourceWatch w(0x1d0);
        away(w, T(kFm), 1000);
        away(w, T(kUsb), 100000);
        away(w, T(kCd), 200000);
        away(w, T(kDown), 300000);
        away(w, T(kFm), 0xFFFFFF00u);              // across the clock's wrap
    }
    {   // the empty table in the middle of a switch, and a malformed one, change nothing
        SourceWatch w(0x1d0);
        w.onTable(T(kAa), true, 0);
        w.onTable(T(kNone), true, 10);
        w.onTable(T(kBad), true, 20);
        w.onTable(NULL, 0, true, 30);
        CHECK(!w.due(true, false, 10000));
        w.onTable(T(kFm), true, 10000);
        CHECK(w.due(true, false, 10000 + W));
    }
    {   // not ours to pause: never owned; paused, in a call or released by us when the table came
        SourceWatch w(0x1d0);
        w.onTable(T(kFm), true, 0);
        CHECK(!w.due(true, false, 10000));
        w.onTable(T(kAa), true, 10000);
        w.onTable(T(kFm), false, 10000);
        CHECK(!w.due(true, false, 20000));
    }
    {   // back before the wait is over
        SourceWatch w(0x1d0);
        w.onTable(T(kAa), true, 0);
        w.onTable(T(kFm), true, 100);
        w.onTable(T(kAa), true, 200);
        CHECK(!w.due(true, false, 10000));
    }
    {   // the call's status came after the table; the pause stays dropped once the call is over
        SourceWatch w(0x1d0);
        w.onTable(T(kAa), true, 0);
        w.onTable(T(kFm), true, 100);
        CHECK(!w.due(true, true, 500));
        CHECK(!w.due(true, false, 10000));
    }
    {   // the phone stopped by itself; the session ended
        SourceWatch w(0x1d0);
        w.onTable(T(kAa), true, 0);
        w.onTable(T(kFm), true, 100);
        CHECK(!w.due(false, false, 500));
        CHECK(!w.due(true, false, 10000));
        w.onTable(T(kAa), true, 20000);
        w.reset();
        w.onTable(T(kFm), true, 20100);
        CHECK(!w.due(true, false, 30000));
    }
    if (g_failed) return 1;
    printf("[PASS] test_source_watch\n");
    return 0;
}
