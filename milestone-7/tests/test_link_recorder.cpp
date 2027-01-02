// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test for src/link_recorder.hpp: the last minute of the link and the Wi-Fi's notes around a session's end.
#include "link_probe.hpp"
#include <assert.h>
#include <stdlib.h>
#include <unistd.h>
using namespace nbt;

static const char* const kOut = "/tmp/nbt_link_recorder.out";
static std::string take() {
    fflush(stdout);
    std::string s;
    FILE* f = fopen(kOut, "rb");
    char b[4096];
    size_t n;
    while (f && (n = fread(b, 1, sizeof(b), f)) > 0) s.append(b, n);
    if (f) fclose(f);
    assert(freopen(kOut, "w", stdout));
    return s;
}
static bool in(const std::string& s, const char* t) { return s.find(t) != std::string::npos; }

int main() {
    assert(freopen(kOut, "w", stdout));
    // 100 s of a link that began just before the clock wraps, then 3 s in which the phone stalls.
    LinkRecorder r;
    const uint32_t t0 = 0xFFFFFFFFu - 5000u;
    r.reset(t0);
    for (uint32_t t = 0; t < 100000; t += 50) {
        r.data(t0 + t, 2048);
        r.message(t0 + t, t % 100 ? LinkRecorder::kMusic : LinkRecorder::kVideo);
        r.sent(t0 + t, t == 99000 ? 7 : 0);
        if (r.backlogDue(t0 + t)) r.backlog(t0 + t, 4096);
    }
    r.data(t0 + 102300, 1024);
    r.dump(t0 + 102310);
    std::string s = take();
    assert(in(s, "the last 60 s, second by second"));
    assert(in(s, "[Link]  -59 s:   40 kB, video 10, map 0, music 10, other 0, quiet 50 ms, unread 4096 B, sent 20 (longest 0 ms), not acknowledged 0 B\n"));
    assert(!in(s, "-60 s"));
    assert(in(s, "[Link]  - 3 s:   40 kB, video 10, map 0, music 10, other 0, quiet 50 ms, unread 4096 B, sent 20 (longest 7 ms), not acknowledged 0 B\n"));
    assert(in(s, "[Link]  - 2 s: nothing\n") && in(s, "[Link]  - 1 s: nothing\n"));
    assert(in(s, "quiet 2350 ms") && in(s, "the last byte came 10 ms ago"));

    // Our sends: acks that come back are no stall, a queue that stands still is, until the phone takes something again.
    SendWatch sw;
    SendWatch::Stall st;
    sw.reset(t0);
    uint32_t t = t0;
    for (int i = 0; i < 100; ++i) {          // 10 s: always 50 bytes on their way, never the same ones
        sw.sent(t, 50);
        assert(sw.due(t += 100) && !sw.look(t, 50, &st));
    }
    for (uint32_t q = 100; q <= 3500; q += 50) {   // 6.9 s: every one of ours waits
        sw.sent(t, 50);
        assert(!sw.look(t += 100, q, &st));
    }
    assert(sw.stalled(t) && !sw.due(t + 99));
    assert(sw.look(t += 100, 0, &st) && st.ms == 7000 && st.most_queued == 3500);
    assert(!sw.look(t += 5000, 0, &st) && !sw.stalled(t));   // nothing to send is no stall
    sw.sent(t += 5000, 10);   // and the time before it does not count
    assert(!sw.look(t += 100, 10, &st) && !sw.look(t += 200, 10, &st));
    assert(!sw.stalled(t) && sw.ending(t + 9000, &st) && st.ms == 9300 && sw.stalls() == 2 && sw.longest() == 9300);

    // The TCP counters: a line only when something was resent.
    TcpNotes tn;
    TcpCounts tc = {108, 190, 0, 900};
    tn.sample(tc);
    tc.dup_acks += 3;
    tn.sample(tc);
    assert(take().empty());
    ++tc.timeouts;
    ++tc.resent;
    tn.sample(tc);
    assert(in(take(), "1 retransmit timeouts, 1 resent, 0 duplicate acks, 0 persist (since the radio started: 109, 191, 903, 0)"));

    // The Wi-Fi: only its own lines, no hardware address, from a minute before to 5 s after the end.
    static WifiNotes w;
    char ifn[16];
    assert(!w.sampleDue(1000, ifn, sizeof(ifn)));   // no session yet
    w.sessionStarts("uap0");
    WifiNotes::Counters c = {100, 0, 0, 50, 0, 0};
    assert(w.sampleDue(90000, ifn, sizeof(ifn)) && !strcmp(ifn, "uap0"));
    w.sample(90000, c);
    assert(!w.sampleDue(91000, ifn, sizeof(ifn)));
    c.in_packets = 300; c.out_errors = 4;
    w.sample(98000, c);
    w.line("mv8787 an old line", 1000);
    w.line("mv8787_recv_event: STA 0a:1B:2c:3d:4e:5f left", 99500);
    w.line("some other program says something", 99600);
    w.sessionEnded(100000);
    w.line("HOSTAPD after the end", 102000);
    w.sessionStarts("uap0");   // the phone is back before the notes are written
    w.tick(104000);
    assert(take().empty());
    w.tick(105000);
    s = take();
    assert(in(s, "[Link]    -2.0: 200 / 0; 0, 4, 0, 0\n"));
    assert(in(s, "[Link]    -0.5: mv8787_recv_event: STA xx:xx:xx:xx:xx:xx left\n"));
    assert(in(s, "[Link]    +2.0: HOSTAPD after the end\n"));
    assert(!in(s, "old line") && !in(s, "other program"));
    w.tick(106000);
    assert(take().empty());   // once

    unlink(kOut);
    fprintf(stderr, "test_link_recorder: OK\n");
    return 0;
}
