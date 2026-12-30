// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// The mixer's pacing against the car's audio clock (src/audio/device_pace.hpp).
#include "audio/device_pace.hpp"
#include <stdio.h>
#include <math.h>

using nbt::DevicePace;

static int fails = 0;
#define CHECK(c) do { if (!(c)) { ++fails; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

// BrowserAudio::mixerLoop and the A2I worker, ms of audio: 23.22 ms blocks, 150 ms ahead of the monotonic clock, into a
// 139 ms queue; the worker takes 5.805 ms at a time on a clock ppm faster, and plays silence when there is nothing.
// taken_ms = what the input takes at once when it opens. stall: the mixer sleeps for 250 ms at that second.
struct Sim { int silent, first_s, shift; double low, high, end; };
static Sim run(double ppm, double taken_ms, int seconds, bool pace_on, int stall_s = -1) {
    const double block = 1024.0 / 44.1, buf = 256.0 / 44.1, cap = 24576.0 / 176.4;
    DevicePace pace;
    double queue = 0, played = 0, next_take = 0, busy_until = 0, t0 = 0;
    Sim r = { 0, -1, 0, 1e9, 0, 0 };
    bool full = false;   // the queue was filled once: silence before that is the start
    double at_open = taken_ms;
    for (int t = 0; t < seconds * 1000; ++t) {
        while (t >= next_take) {
            if (queue >= buf) queue -= buf;
            else if (full) { ++r.silent; if (r.first_s < 0) r.first_s = t / 1000; }
            next_take += buf / (1.0 + ppm * 1e-6);
        }
        if (t == stall_s * 1000) busy_until = t + 250;
        if (t < busy_until) continue;
        if (played > t - t0 + 150) continue;                     // the pacing sleep
        if (played > 160) {
            full = true;
            const int d = pace_on ? pace.step(queue, (uint64_t)t) : 0;
            t0 -= d;
            if (t > 60000) { if (queue < r.low) r.low = queue; if (queue > r.high) r.high = queue; }
        }
        if (queue + block > cap) continue;                       // a full queue: the write waits
        queue += block;
        played += block;
        const double take = at_open < queue ? at_open : queue;
        queue -= take;
        at_open -= take;
    }
    r.shift = pace.shift();
    r.end = pace.level();
    return r;
}

int main() {
    const int three_hours = 3 * 3600;
    {   // the car of 2026-12-24
        const Sim was = run(47, 75, three_hours, false), now = run(47, 75, three_hours, true);
        printf("+47 ppm, 3 h: %d silent buffers from second %d on before; %d now (queue %.0f..%.0f ms, clock moved %+d ms)\n",
               was.silent, was.first_s, now.silent, now.low, now.high, now.shift);
        CHECK(was.silent > 60 && was.first_s > 600 && was.first_s < 2400);
        CHECK(now.silent == 0 && now.low > 25);
        CHECK(fabs(now.shift - 47e-6 * three_hours * 1000.0) < 10);
    }
    const double ppms[] = { -300, -47, 0, 10, 300 };
    for (unsigned i = 0; i < sizeof(ppms) / sizeof(ppms[0]); ++i) {
        const Sim s = run(ppms[i], 75, three_hours, true);
        printf("%+.0f ppm: %d silent, queue %.0f..%.0f ms, %+d ms\n", ppms[i], s.silent, s.low, s.high, s.shift);
        CHECK(s.silent == 0 && s.low > 25 && s.high < 100);
    }
    {   // an input that leaves almost nothing in the queue: raised to the floor
        const Sim s = run(47, 125, 3600, true);
        CHECK(s.end > 36);
    }
    {   // the mixer was late once: that is heard once, and the queue comes back to its level
        const Sim s = run(47, 75, 3600, true, 600);
        printf("one 250 ms stall: %d silent buffers, level %.0f ms at the end\n", s.silent, s.end);
        CHECK(s.silent > 0 && s.silent < 60 && s.end < 80);
    }
    {   // steps: none while learning, then at most one a second, and none inside the slack
        DevicePace p;
        uint64_t t = 1000;
        for (; t < 12000; t += 23) CHECK(p.step(60, t) == 0);
        CHECK(p.holding() && p.target() > 59 && p.target() < 61);
        int sum = 0;
        for (; t < 22000; t += 23) sum += p.step(30, t);
        CHECK(sum >= 8 && sum <= 11 && p.shift() == sum);
        p.reset();
        CHECK(!p.holding() && p.shift() == 0);
    }
    if (fails) { printf("test_device_pace: %d failure(s)\n", fails); return 1; }
    printf("test_device_pace OK\n");
    return 0;
}
