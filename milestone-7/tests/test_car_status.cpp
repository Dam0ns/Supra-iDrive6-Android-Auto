// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// The HUD's car status (car/car_status.hpp): the collector's file, when it is believed, and the warm-up dot.
#include "car/car_status.hpp"

#include <stdio.h>
#include <sys/stat.h>

using namespace nbt::car;

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("[FAIL] %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

static bool parse(const char* t, CarStatus& s, uint32_t& seq) { return parseCarStatus(t, strlen(t), s, seq); }
static CarStatus feed(CarStatusFeed& f, const char* t, uint32_t now) { return f.update(t, t ? strlen(t) : 0, now); }

int main() {
    CarStatus s;
    uint32_t seq = 0;
    CHECK(parse("v=1\nseq=7\noil=85.5\ngearbox=-3\nregen=1\negt=610\nsoot=12\n", s, seq));
    CHECK(seq == 7 && s.oil == 855 && s.gearbox == -30 && s.regen == 1 && s.egt == 6100);
    CHECK(parse("v=1\r\nseq=8\r\nregen=0", s, seq) && s.regen == 0 && s.oil == kTempNone && s.egt == kTempNone);
    static const char* const kBad[] = {"", "seq=1\n", "v=1\n", "v=2\nseq=1\n", "v=1\nseq=\n", "v=1\nseq=-1\n", "v=1\nseq=1\noil=\n",
                                       "v=1\nseq=1\noil=8x\n", "v=1\nseq=1\noil=999\n", "v=1\nseq=1\noil=85.55\n", "v=1\nseq=1\noil=.\n",
                                       "v=1\nseq=1\negt=9999999\n", "v=1\nseq=1\nregen=2\n", "v=1\nseq=1\nregen=10\n", "v=1\nseq=1\noil=-\n"};
    for (size_t i = 0; i < sizeof(kBad) / sizeof(kBad[0]); ++i) CHECK(!parse(kBad[i], s, seq));

    // a file left behind by a dead collector is never believed; a living one is until it stops
    CarStatusFeed f;
    const char* const one = "v=1\nseq=1\nregen=1\n";
    const char* const two = "v=1\nseq=2\nregen=1\n";
    for (uint32_t t = 0; t < 60000; t += 2000) CHECK(feed(f, one, t).regen == -1);
    CHECK(feed(f, two, 60000).regen == 1);
    CHECK(feed(f, two, 60000 + kCarStatusStaleMs - 1).regen == 1);
    CHECK(feed(f, two, 60000 + kCarStatusStaleMs).regen == -1);
    CHECK(feed(f, one, 80000).regen == 1);          // restarted, its count from the start
    CHECK(feed(f, 0, 82000).regen == -1);           // file gone
    CHECK(feed(f, two, 84000).regen == -1);         // and to be proven again
    CHECK(feed(f, "v=1\nseq=3\nregen=", 86000).regen == -1);
    CarStatusFeed w;                                // the clock wraps
    feed(w, one, 0xFFFFF000u);
    CHECK(feed(w, two, 0xFFFFFF00u).regen == 1 && feed(w, two, 0x100u).regen == 1 && feed(w, two, 10000u).regen == -1);

    // old values go while the collector still writes
    CarStatus aged;
    CHECK(parse("v=1\nseq=1\nregen=1\negt=610\nengine_age=20\ngearbox=30\ngearbox_age=80\n", aged, seq));
    CHECK(aged.current(0).regen == 1 && aged.current(9000).gearbox == 300 && aged.current(10000).gearbox == kTempNone);
    CHECK(aged.current(14999).egt == 6100 && aged.current(15000).regen == -1 && aged.current(15000).egt == kTempNone);
    CHECK(parse("v=1\nseq=1\nregen=0\negt=310\nengine_age=89\n", aged, seq) && aged.current(999).regen == 0 && aged.current(1000).regen == -1);
    CHECK(parse("v=1\nseq=1\nregen=1\nengine_age=4294967295\n", aged, seq) && aged.current(5000).regen == -1);
    CHECK(!parse("v=1\nseq=1\nengine_age=-1\n", aged, seq) && !parse("v=1\nseq=1\ngearbox_age=\n", aged, seq));

    // "finished": 15 s, and not beside a new regeneration
    CHECK(parse("v=1\nseq=1\nregen=0\nregen_done=4\n", aged, seq) && aged.current(10999).regenDone == 4 && aged.current(11000).regenDone == kCarDoneNone);
    CHECK(parse("v=1\nseq=1\nregen=1\nregen_done=4\n", aged, seq) && aged.current(0).regenDone == kCarDoneNone);
    CHECK(parse("v=1\nseq=1\nregen=0\n", aged, seq) && aged.current(0).regenDone == kCarDoneNone && !parse("v=1\nseq=1\nregen_done=x\n", aged, seq));

    // how full the filter is; a scale that goes below 0 spoils nothing else
    CHECK(parse("v=1\nseq=1\nload=92\nregen=0\nengine_age=80\n", aged, seq) && aged.load == 92 && aged.current(10000).load == -1);
    CHECK(parse("v=1\nseq=1\nload=-0\nregen=0\n", aged, seq) && aged.load == -1 && aged.regen == 0);
    LoadNotice n;
    CHECK(n.next(-1, false) == -1 && n.next(89, false) == -1 && n.next(90, false) == 90 && n.next(92, false) == 92);
    CHECK(n.next(89, false) == 89 && n.next(88, false) == 88 && n.next(87, false) == -1 && n.next(89, false) == -1);   // it wobbles
    CHECK(n.next(100, false) == 100 && n.next(100, true) == -1 && n.next(100, false) == 100);   // cut short: still due
    CHECK(n.next(18, true) == -1 && n.next(18, false) == -1);

    char buf[64];
    CHECK(readCarStatusFile("/nonexistent/aa", buf, sizeof(buf)) == -1);
    const char* const fifo = "test_car_status.fifo";
    unlink(fifo);
    if (!mkfifo(fifo, 0600)) {                      // must not block
        CHECK(readCarStatusFile(fifo, buf, sizeof(buf)) <= 0);
        unlink(fifo);
    }

    // a cold start
    WarmUp u;
    uint32_t t = 1000;
    CHECK(u.next(kTempNone, kTempNone, 80, 40, t) == kDotNone);
    CHECK(u.next(-100, kTempNone, 80, 40, t) == kDotCold);
    CHECK(u.next(599, kTempNone, 80, 40, t) == kDotCold);
    CHECK(u.next(600, kTempNone, 80, 40, t) == kDotYellow);
    CHECK(u.next(590, kTempNone, 80, 40, t) == kDotYellow);   // no flicker around 60
    CHECK(u.next(560, kTempNone, 80, 40, t) == kDotYellow);
    CHECK(u.next(559, kTempNone, 80, 40, t) == kDotCold);
    CHECK(u.next(799, kTempNone, 80, 40, t) == kDotYellow);
    CHECK(u.next(kTempNone, kTempNone, 80, 40, t) == kDotNone);   // no value: no dot, picked up again
    CHECK(u.next(800, 390, 80, 40, t) == kDotYellow);             // the gearbox is behind
    CHECK(u.next(800, 400, 80, 40, t) == kDotGreen);
    CHECK(u.next(780, 400, 80, 40, t + 9999) == kDotGreen);
    CHECK(u.next(800, 400, 80, 40, t + 10000) == kDotNone);
    CHECK(u.next(700, 300, 80, 40, t + 20000) == kDotNone);       // a stop on the way: not again
    CHECK(u.next(499, 300, 80, 40, t + 30000) == kDotCold);       // cold again
    // warm when first seen (Android Auto connected on the way): nothing
    WarmUp v;
    CHECK(v.next(900, kTempNone, 80, 40, t) == kDotNone && v.next(910, kTempNone, 80, 40, t + 2000) == kDotNone);
    WarmUp x;
    CHECK(x.next(820, kTempNone, 85, 40, t) == kDotYellow && x.next(850, kTempNone, 85, 40, t) == kDotGreen);

    // wobbling at the threshold: green goes on through 76, below it is yellow again and the 10 s start anew
    WarmUp y;
    CHECK(y.next(790, kTempNone, 80, 40, 0) == kDotYellow && y.next(800, kTempNone, 80, 40, 2000) == kDotGreen);
    CHECK(y.next(760, kTempNone, 80, 40, 4000) == kDotGreen && y.next(801, kTempNone, 80, 40, 6000) == kDotGreen);
    CHECK(y.next(759, kTempNone, 80, 40, 8000) == kDotYellow && y.next(799, kTempNone, 80, 40, 10000) == kDotYellow);
    CHECK(y.next(800, kTempNone, 80, 40, 12000) == kDotGreen && y.next(800, kTempNone, 80, 40, 20000) == kDotGreen);
    CHECK(y.next(800, kTempNone, 80, 40, 22000) == kDotNone && y.next(740, kTempNone, 80, 40, 24000) == kDotNone);

    TooHot h;
    t = 0xFFFFF000u;                                 // over the clock's wrap
    for (int i = 0; i < 8; ++i, t += 2000) CHECK(!h.next(1300, 120, t));   // one bad reading, repeated for 14 s
    CHECK(!h.next(1100, 120, t) && !h.next(1200, 120, t + 2000) && !h.next(1200, 120, t + 17900));
    CHECK(h.next(1200, 120, t + 18000) && h.next(1160, 120, t + 20000) && !h.next(1159, 120, t + 22000));
    CHECK(!h.next(1210, 120, t + 24000) && h.next(1210, 120, t + 40000) && !h.next(kTempNone, 120, t + 42000));
    CHECK(!h.next(1210, 120, t + 44000));

    if (fails) return 1;
    printf("[PASS] test_car_status\n");
    return 0;
}
