// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Whose fault a gap in the phone's music is (src/rx_timing.hpp).
#include "rx_timing.hpp"
#include <stdio.h>

using nbt::RxTiming;

static int fails = 0;
#define CHECK(c) do { if (!(c)) { ++fails; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

// The session thread at work: a wait for the link, then a frame and what it takes to handle it.
struct Link {
    RxTiming t;
    uint32_t now;
    uint64_t pts;
    explicit Link(uint32_t start) : now(start), pts(1000000) { t.reset(now); }
    void wait(uint32_t ms, uint32_t backlog = 0) {
        t.waiting(now);
        now += ms;
        t.ready(now, t.longWait(now) ? backlog : 0u);
    }
    void other(uint8_t ch, uint32_t bytes, uint32_t work) { t.frame(ch, bytes); now += work; }
    bool music(RxTiming::Gap* g, uint32_t pts_step_ms = 42) {
        t.frame(9, 8192);
        now += 1;
        pts += (uint64_t)pts_step_ms * 1000u;
        return t.music(now, pts, 42, 8192, g);
    }
};

int main() {
    RxTiming::Gap g;
    {   // steady music: no gap, and one a minute in the report
        Link l(0xFFFFF000u);   // across the wrap
        for (int i = 0; i < 1500; ++i) { l.wait(42); CHECK(!l.music(&g)); }
        RxTiming::Report r;
        CHECK(l.t.report(l.now, &r) && r.span_ms >= 60000 && r.gaps == 0 && r.longest_gap_ms == 43);
        CHECK(!l.t.report(l.now + 1000, &r) && l.t.gaps() == 0);
    }
    {   // nothing came at all, then the late audio
        Link l(1000);
        l.wait(42); l.music(&g);
        l.wait(400, 1448);
        CHECK(l.music(&g) && g.ms == 401 && g.cause == RxTiming::kQuiet && g.longest_wait_ms == 400 && g.waited_ms == 400);
        CHECK(g.other_bytes == 0 && g.skipped_ms == 0 && g.worked_ms == 1);
        l.wait(42);
        CHECK(!l.music(&g));                      // the next one starts from zero
        l.wait(300);
        CHECK(l.music(&g, 340) && g.skipped_ms == 298);   // the phone dropped what it did not send
        CHECK(l.t.gaps() == 2);
    }
    {   // video keeps coming, music does not
        Link l(5000);
        l.wait(42); l.music(&g);
        for (int i = 0; i < 10; ++i) { l.wait(25); l.other(6, 30000, 3); }
        CHECK(l.music(&g) && g.cause == RxTiming::kOtherTraffic && g.other_bytes == 300000 && g.longest_work_ms == 4);
    }
    {   // one message took us long; its channel is named, and the rest of the wait is short
        Link l(5000);
        l.wait(42); l.music(&g);
        l.wait(20); l.other(12, 900, 250); l.wait(10);
        CHECK(l.music(&g) && g.cause == RxTiming::kOwnWork && g.longest_work_ms == 250 && g.work_channel == 12);
        RxTiming::Report r;
        l.wait(60000);
        l.t.musicStopped();
        l.wait(1);
        CHECK(!l.music(&g));                      // STOP / START: not a gap
        CHECK(l.t.report(l.now, &r) && r.gaps == 1 && r.causes[RxTiming::kOwnWork] == 1 && r.longest_work_ms == 250 &&
              r.work_channel == 12);
    }
    {   // a long wait that ends with a full socket
        Link l(5000);
        l.wait(42); l.music(&g);
        l.wait(300, 32768);
        CHECK(l.music(&g) && g.cause == RxTiming::kLateWake && g.backlog == 32768);
        l.wait(RxTiming::kPauseMs);               // the phone paused without a STOP
        CHECK(!l.music(&g));
    }
    if (fails) { printf("test_rx_timing: %d failure(s)\n", fails); return 1; }
    printf("test_rx_timing OK\n");
    return 0;
}
