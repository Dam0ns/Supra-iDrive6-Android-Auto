// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Reading a few values from the engine and the gearbox through the car's gateway (HSFZ, TCP 6801). Used by
// tools/diagprobe.cpp only, never by the daemon.
// Only two requests can leave this file: OBD "show current data" (01 pid) and UDS "read data by identifier"
// (22 did did), to the engine (12) or the gearbox (18). build_read() makes every frame and refuses all else, so there
// is no session change, no tester present, no write, no routine and no fault clearing.
#pragma once
#include <errno.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

namespace diag {

enum { Engine = 0x12, Gearbox = 0x18, Tester = 0xF4, MaxReply = 256 };

inline bool read_only(int ecu, const uint8_t* uds, int n) {
    if (!uds || (ecu != Engine && ecu != Gearbox)) return false;
    return (n == 2 && uds[0] == 0x01 && ecu == Engine) || (n == 3 && uds[0] == 0x22);
}
// The whole frame: length, control word 1, tester, ECU, request. 0 when it is not a plain read.
inline int build_read(int ecu, const uint8_t* uds, int n, uint8_t out[16]) {
    if (!read_only(ecu, uds, n)) return 0;
    const uint8_t head[8] = {0, 0, 0, uint8_t(n + 2), 0, 1, Tester, uint8_t(ecu)};
    memcpy(out, head, 8);
    memcpy(out + 8, uds, n);
    return 8 + n;
}

enum Answer {
    Ok,          // data
    Refused,     // the ECU said no (Reply::code)
    Silent,      // no answer in time
    Lost,        // the connection is gone
    Foreign,     // the gateway refuses us, or a frame for another tester came: somebody else is at work
    NotAllowed   // not a read; nothing was sent
};
struct Reply {
    int n, code;
    uint8_t data[MaxReply];     // without the service and the echoed pid / did
};

class Link {
public:
    explicit Link(int fd) : fd_(fd) {}
    Answer ask(int ecu, const uint8_t* uds, int n, Reply& out, int wait_ms = 1500, int busy_ms = 5000) {
        uint8_t frame[16], head[6], body[1024];
        out.n = out.code = 0;
        const int size = build_read(ecu, uds, n, frame);
        if (!size) return NotAllowed;
        const int64_t start = now_ms();
        int64_t until = start + wait_ms;
        if (move(frame, size, true, until) != size) return Lost;
        for (;;) {
            int got = move(head, 6, false, until);
            if (got == 0) return Silent;
            if (got != 6) return Lost;                             // half a frame: the stream can't be trusted any more
            const uint32_t len = uint32_t(head[0]) << 24 | uint32_t(head[1]) << 16 | uint32_t(head[2]) << 8 | head[3];
            const int control = head[4] << 8 | head[5];
            if (len > sizeof(body) || (len && move(body, int(len), false, now_ms() + 1000) != int(len))) return Lost;
            if (control == 0x12) {                                 // the gateway asks if we are still here
                const uint8_t alive[8] = {0, 0, 0, 2, 0, 0x13, 0, Tester};
                if (move(alive, 8, true, now_ms() + 1000) != 8) return Lost;
                continue;
            }
            if (control >= 0x40) { out.code = control; return Foreign; }
            if (control != 1 || len < 3) continue;                 // 2: the gateway's echo of our request
            if (body[1] != Tester) return Foreign;
            if (body[0] != ecu) continue;
            const uint8_t* const r = body + 2;
            const int rn = int(len) - 2;
            if (r[0] == 0x7F) {
                if (rn != 3 || r[1] != uds[0]) continue;
                if (r[2] == 0x78) { until = start + busy_ms; continue; }   // "wait, still working"
                out.code = r[2];
                return Refused;
            }
            if (rn < n || r[0] != uds[0] + 0x40 || memcmp(r + 1, uds + 1, n - 1)) continue;    // late, of another read
            out.n = rn - n < MaxReply ? rn - n : int(MaxReply);
            memcpy(out.data, r + n, out.n);
            return Ok;
        }
    }
    static int64_t now_ms() {
        timespec t;
        clock_gettime(CLOCK_MONOTONIC, &t);
        return int64_t(t.tv_sec) * 1000 + t.tv_nsec / 1000000;
    }

private:
    // Bytes moved: `size`, or fewer when the time is over (0 = nothing at all), or -1 when the connection is gone.
    int move(const uint8_t* data, int size, bool write, int64_t until) {
        int done = 0;
        while (done < size) {
            const int64_t left = until - now_ms();
            pollfd p = {fd_, short(write ? POLLOUT : POLLIN), 0};
            const int r = left > 0 ? poll(&p, 1, int(left)) : 0;
            if (r < 0 && errno == EINTR) continue;
            if (r < 0) return -1;
            if (r == 0) return done;
            const ssize_t k = write ? send(fd_, data + done, size - done, MSG_NOSIGNAL_)
                                    : recv(fd_, const_cast<uint8_t*>(data) + done, size - done, 0);
            if (k < 0 && (errno == EINTR || errno == EAGAIN)) continue;
            if (k <= 0) return -1;
            done += int(k);
        }
        return done;
    }
    int fd_;
#ifdef MSG_NOSIGNAL
    enum { MSG_NOSIGNAL_ = MSG_NOSIGNAL };
#else
    enum { MSG_NOSIGNAL_ = 0 };                                    // QNX: the caller ignores SIGPIPE
#endif
    Link(const Link&);
    Link& operator=(const Link&);
};

// Which pids of a block of 32 exist: the answer to 01 00, 01 20, 01 40...
inline bool pid_listed(const uint8_t map[4], int base, int pid) {
    const int k = pid - base - 1;
    return k >= 0 && k < 32 && (map[k / 8] >> (7 - k % 8) & 1);
}

// The value in words; "?" when the bytes don't fit what the standard (SAE J1979) says.
inline void describe(int pid, const uint8_t* d, int n, char* out, size_t size) {
    snprintf(out, size, "?");
    if (pid == 0x05 || pid == 0x5C || pid == 0x46) {
        if (n == 1) snprintf(out, size, "%d C", d[0] - 40);
    } else if (pid == 0x78 || pid == 0x7C) {                       // up to four sensors, 0.1 C from -40
        if (n != 9) return;
        size_t at = 0;
        for (int i = 0; i < 4 && at < size; ++i)
            if (d[0] >> i & 1) {
                const int tenths = (d[1 + 2 * i] << 8 | d[2 + 2 * i]) - 400;
                at += snprintf(out + at, size - at, "%s%d: %d C", at ? ", " : "sensor ", i + 1, tenths / 10);
            }
        if (!at) snprintf(out, size, "no sensor");
    } else if (pid == 0x7A) {                                      // pressure over the filter, 0.01 kPa
        if (n == 7 && (d[0] & 1)) snprintf(out, size, "%d Pa over the filter", int(int16_t(d[1] << 8 | d[2])) * 10);
    } else if (pid == 0x8B) {
        if (n != 7) return;
        size_t at = 0;
        if (d[0] & 1) at += snprintf(out, size, "regeneration %s", d[1] & 1 ? "RUNNING" : "off");
        if ((d[0] & 2) && at < size) at += snprintf(out + at, size - at, "%stype %s", at ? ", " : "", d[1] & 2 ? "active" : "passive");
        if ((d[0] & 4) && at < size) at += snprintf(out + at, size - at, "%s%d%% to the next", at ? ", " : "", d[2] * 100 / 255);
        if (!at) snprintf(out, size, "no regeneration state");
    }
}

struct Pace { int gap_ms, wait_ms, busy_ms; };
inline Pace gentle() { Pace p = {1000, 1500, 5000}; return p; }

// The probe's run: what the engine lists, then the values we want of those, then the gearbox oil. One request at a time
// with a pause before each, and nothing is tried twice. A lost connection, a refusal by the gateway or a frame for
// another tester ends it. An engine that does not answer is left alone; the gearbox is still asked once. A second tester
// on a connection of its own can't be seen from here: nothing else may be connected.
class Probe {
public:
    Probe(Link& link, FILE* out, const Pace& pace, const volatile bool* stop = 0)
        : link_(link), out_(out), pace_(pace), stop_(stop), asked_(0) {}
    // 0: went through; 1: ended early.
    int run() {
        static const struct { int pid; const char* name; } kWant[] = {
            {0x05, "coolant"}, {0x46, "outside"}, {0x5C, "engine oil"}, {0x78, "exhaust temperature"},
            {0x7A, "filter pressure"}, {0x7C, "filter temperature"}, {0x8B, "filter regeneration"}};
        Reply r;
        uint8_t maps[5][4];
        memset(maps, 0, sizeof(maps));
        Answer a = Ok;
        for (int b = 0; b < 5; ++b) {
            if (b && !(maps[b - 1][3] & 1)) break;                 // the last bit says if there is a next block
            const uint8_t uds[2] = {0x01, uint8_t(b * 0x20)};
            a = ask(Engine, uds, 2, "list of values", r);
            if (a == Ok && r.n == 4) memcpy(maps[b], r.data, 4);
            else if (a == Ok) say("  a list of another length: ignored\n");
            if (over(a)) return 1;
            if (a != Ok) break;
        }
        for (size_t i = 0; i < sizeof(kWant) / sizeof(kWant[0]) && a != Silent; ++i) {
            const int pid = kWant[i].pid, b = (pid - 1) / 0x20;
            if (!pid_listed(maps[b], b * 0x20, pid)) {
                fprintf(out_, "01 %02X %-20s not listed by the engine, not asked\n", pid, kWant[i].name);
                continue;
            }
            const uint8_t uds[2] = {0x01, uint8_t(pid)};
            a = ask(Engine, uds, 2, kWant[i].name, r);
            if (a == Ok) {
                char text[128];
                describe(pid, r.data, r.n, text, sizeof(text));
                fprintf(out_, "        = %s\n", text);
            }
            if (over(a)) return 1;
        }
        const uint8_t oil[3] = {0x22, 0xDA, 0x12};                 // known from other gearboxes: raw - 48
        a = ask(Gearbox, oil, 3, "gearbox oil", r);
        if (a == Ok && (r.n == 1 || r.n == 2))
            fprintf(out_, "        = %d C, if it is coded as in other cars\n", (r.n == 2 ? r.data[0] << 8 | r.data[1] : r.data[0]) - 48);
        if (over(a)) return 1;
        fprintf(out_, "done, %d requests\n", asked_);
        return 0;
    }
    int asked() const { return asked_; }

private:
    void say(const char* t) { fputs(t, out_); fflush(out_); }
    bool stopped() const { return stop_ && *stop_; }
    Answer ask(int ecu, const uint8_t* uds, int n, const char* name, Reply& r) {
        for (int left = pace_.gap_ms; left > 0 && !stopped(); left -= 50) poll(0, 0, left < 50 ? left : 50);
        if (stopped()) return Lost;
        ++asked_;
        const Answer a = link_.ask(ecu, uds, n, r, pace_.wait_ms, pace_.busy_ms);
        for (int i = 0; i < n; ++i) fprintf(out_, "%02X ", uds[i]);
        fprintf(out_, "%-20s ", name);
        if (a == Ok) for (int i = 0; i < r.n; ++i) fprintf(out_, "%02X ", r.data[i]);
        else if (a == Refused) fprintf(out_, "refused, code %02X", r.code);
        else if (a == Silent) fprintf(out_, "no answer");
        else if (a == Foreign) fprintf(out_, "another tester, or the gateway refuses us (%02X)", r.code);
        else fprintf(out_, "connection lost");
        say("\n");
        return a;
    }
    bool over(Answer a) {
        if (stopped()) { say("stopped by hand\n"); return true; }
        if (a != Lost && a != Foreign && a != NotAllowed) return false;
        say("ended early: not connecting again\n");
        return true;
    }
    Link& link_;
    FILE* out_;
    Pace pace_;
    const volatile bool* stop_;
    int asked_;
    Probe(const Probe&);
    Probe& operator=(const Probe&);
};

}  // namespace diag
