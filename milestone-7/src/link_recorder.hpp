// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// The last minute of the Android Auto link, kept in memory and written to the log only when a session ends by itself.
// Car log 2026-12-30: before most of the drops music and video came late, but the log could not tell the phone from the
// Wi-Fi. LinkRecorder: second by second what came and how long nothing did. WifiNotes: the head unit's own Wi-Fi, that is
// its network counters and what its driver wrote to the system log, up to a few seconds after the end.
// Tests: tests/test_link_recorder.cpp.
#ifndef LINK_RECORDER_HPP
#define LINK_RECORDER_HPP

#include <ctype.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <time.h>

namespace nbt {

// Session thread only, times in ms (wrap-safe), no clock of its own.
class LinkRecorder {
public:
    enum { kSecs = 60 };
    enum Kind { kVideo, kMap, kMusic, kOther, kKinds };
    LinkRecorder() { reset(0); }
    void reset(uint32_t now) {
        start_ = last_ = now;
        for (int i = 0; i < kSecs; ++i) sec_[i].id = ~0u;
    }
    // n bytes came from the phone.
    void data(uint32_t now, uint32_t n) {
        Sec& s = at(now);
        const uint32_t quiet = now - last_;
        if (quiet > s.quiet_ms) s.quiet_ms = quiet;
        s.bytes += n;
        last_ = now;
    }
    void message(uint32_t now, Kind k) { ++at(now).count[k]; }
    void sent(uint32_t now, uint32_t took_ms) {
        Sec& s = at(now);
        ++s.sent;
        if (took_ms > s.send_ms) s.send_ms = took_ms;
    }
    // Once a second: the bytes that wait unread in the socket. Many = we are behind, not the phone.
    bool backlogDue(uint32_t now) { return !at(now).asked; }
    void backlog(uint32_t now, uint32_t bytes) {
        Sec& s = at(now);
        s.asked = true;
        s.waiting = bytes;
    }
    // The bytes of ours the phone has not acknowledged yet: the most in this second.
    void unacked(uint32_t now, uint32_t bytes) {
        Sec& s = at(now);
        if (bytes > s.unacked) s.unacked = bytes;
    }
    void dump(uint32_t now) const {
        const uint32_t id = (now - start_) / 1000u;
        printf("[Link] the last %u s, second by second (messages; quiet = the longest time without a byte):\n",
               (unsigned)(id + 1 < (uint32_t)kSecs ? id + 1 : (uint32_t)kSecs));
        for (uint32_t back = kSecs; back-- > 0;) {
            if (back > id) continue;
            const Sec& s = sec_[(id - back) % kSecs];
            if (s.id != id - back) { printf("[Link]  -%2u s: nothing\n", (unsigned)back); continue; }
            printf("[Link]  -%2u s: %4u kB, video %u, map %u, music %u, other %u, quiet %u ms, unread %u B, sent %u (longest %u ms), not acknowledged %u B\n",
                   (unsigned)back, (unsigned)(s.bytes / 1024u), (unsigned)s.count[kVideo], (unsigned)s.count[kMap],
                   (unsigned)s.count[kMusic], (unsigned)s.count[kOther], (unsigned)s.quiet_ms, (unsigned)s.waiting,
                   (unsigned)s.sent, (unsigned)s.send_ms, (unsigned)s.unacked);
        }
        printf("[Link] the last byte came %u ms ago\n", (unsigned)(now - last_));
    }

private:
    struct Sec { uint32_t id, bytes, count[kKinds], quiet_ms, waiting, sent, send_ms, unacked; bool asked; };
    Sec& at(uint32_t now) {
        const uint32_t id = (now - start_) / 1000u;
        Sec& s = sec_[id % kSecs];
        if (s.id != id) {
            memset(&s, 0, sizeof(s));
            s.id = id;
        }
        return s;
    }
    Sec sec_[kSecs];
    uint32_t start_, last_;
};

// Whether the phone acknowledges what we send. send() only fills the socket's queue, so a stall on the way out shows
// nowhere else (drive of 2027-01-02: the phone got nothing for 6 to 9 s while its own data kept coming and no send
// failed). The caller looks at the queue now and then. Session thread, times in ms (wrap-safe), no clock of its own.
class SendWatch {
public:
    enum { kLookMs = 100, kStallMs = 400 };
    struct Stall { uint32_t ms, most_queued; };
    SendWatch() { reset(0); }
    void reset(uint32_t now) {
        sent_ = acked_ = most_ = longest_ = stalls_ = 0;
        since_ = looked_ = now;
    }
    void sent(uint32_t now, uint32_t bytes) {
        if (sent_ == acked_) since_ = now;   // nothing was waiting
        sent_ += bytes;
    }
    bool due(uint32_t now) const { return now - looked_ >= (uint32_t)kLookMs; }
    // queued: sent by us and not acknowledged by the phone's TCP. True = a stall just ended.
    bool look(uint32_t now, uint32_t queued, Stall* out) {
        looked_ = now;
        const uint32_t acked = sent_ - queued;
        if (queued && acked == acked_) {
            if (queued > most_) most_ = queued;
            return false;
        }
        const bool was = take(now, out);
        acked_ = acked;
        since_ = now;
        most_ = queued;
        return was;
    }
    bool stalled(uint32_t now) const { return most_ && now - since_ >= (uint32_t)kStallMs; }
    // At the session's end: a stall that still goes on.
    bool ending(uint32_t now, Stall* out) { return take(now, out); }
    uint32_t stalls() const { return stalls_; }
    uint32_t longest() const { return longest_; }

private:
    bool take(uint32_t now, Stall* out) {
        if (!stalled(now)) return false;
        out->ms = now - since_;
        out->most_queued = most_;
        ++stalls_;
        if (out->ms > longest_) longest_ = out->ms;
        most_ = 0;
        return true;
    }
    uint32_t sent_, acked_, since_, looked_, most_, longest_, stalls_;
};

// Any thread.
class WifiNotes {
public:
    enum { kLines = 160, kLineMax = 200, kSamples = 40, kSampleMs = 2000, kBeforeMs = 60000, kAfterMs = 5000 };
    struct Counters { uint32_t in_packets, in_errors, in_drops, out_packets, out_errors, collisions; };
    WifiNotes() : lines_(0), samples_(0), pending_(false), end_ms_(0) {
        pthread_mutex_init(&mu_, NULL);
        ifname_[0] = 0;
    }
    // A line of the system log. Only what the Wi-Fi, its access point and the network stack say is kept, without
    // hardware addresses.
    void line(const char* text, uint32_t now) {
        if (!wanted(text)) return;
        pthread_mutex_lock(&mu_);
        Line& l = line_[lines_++ % kLines];
        l.ms = now;
        snprintf(l.text, sizeof(l.text), "%s", text);
        maskAddresses(l.text);
        pthread_mutex_unlock(&mu_);
    }
    void sessionStarts(const char* ifname) {   // "" = not a network interface (USB)
        pthread_mutex_lock(&mu_);
        if (strncmp(ifname_, ifname, sizeof(ifname_) - 1)) samples_ = 0;   // the same one goes on: its notes are still to be written
        snprintf(ifname_, sizeof(ifname_), "%.15s", ifname);
        pthread_mutex_unlock(&mu_);
    }
    void sessionEnded(uint32_t now) {
        pthread_mutex_lock(&mu_);
        pending_ = true;
        end_ms_ = now;
        pthread_mutex_unlock(&mu_);
    }
    // Whether the counters are due, and of which interface.
    bool sampleDue(uint32_t now, char* ifname, size_t size) {
        pthread_mutex_lock(&mu_);
        const bool due = ifname_[0] && (!samples_ || now - sample_[(samples_ - 1) % kSamples].ms >= (uint32_t)kSampleMs);
        if (due) snprintf(ifname, size, "%.15s", ifname_);
        pthread_mutex_unlock(&mu_);
        return due;
    }
    void sample(uint32_t now, const Counters& c) {
        pthread_mutex_lock(&mu_);
        Sample& s = sample_[samples_++ % kSamples];
        s.ms = now;
        s.c = c;
        pthread_mutex_unlock(&mu_);
    }
    // About once a second, on a thread nobody waits for: writes the notes a few seconds after a session's end.
    void tick(uint32_t now) {
        pthread_mutex_lock(&mu_);
        const bool due = pending_ && now - end_ms_ >= (uint32_t)kAfterMs;
        if (due) pending_ = false;
        if (due) dump();
        pthread_mutex_unlock(&mu_);
    }

    static bool wanted(const char* text) {
        static const char* const kWords[] = { "mv8787", "mlan", "wlan", "wifi", "wi-fi", "hostapd", "uap0", "wfd0", "io-pkt",
                                              "dhcp", "mbuf", "deauth", "disassoc", "NO_MEM" };
        for (size_t i = 0; i < sizeof(kWords) / sizeof(kWords[0]); ++i)
            for (const char* p = text; *p; ++p) {
                size_t k = 0;
                while (kWords[i][k] && tolower((unsigned char)p[k]) == tolower((unsigned char)kWords[i][k])) ++k;
                if (!kWords[i][k]) return true;
            }
        return false;
    }
    // xx:xx:xx:xx:xx:xx (or with -): x's for the digits.
    static void maskAddresses(char* t) {
        const size_t n = strlen(t);
        for (size_t i = 0; i + 17 <= n; ++i) {
            size_t k = 0;
            while (k < 17 && (k % 3 == 2 ? t[i + k] == ':' || t[i + k] == '-' : isxdigit((unsigned char)t[i + k]) != 0)) ++k;
            if (k < 17) continue;
            for (k = 0; k < 17; ++k) if (k % 3 != 2) t[i + k] = 'x';
            i += 16;
        }
    }

private:
    struct Line { uint32_t ms; char text[kLineMax]; };
    struct Sample { uint32_t ms; Counters c; };
    // Seconds before (-) or after the session's end.
    double rel(uint32_t ms) const { return (int32_t)(ms - end_ms_) / 1000.0; }
    bool inside(uint32_t ms) const { return (int32_t)(end_ms_ - ms) <= (int32_t)kBeforeMs; }
    void dump() const {
        if (ifname_[0]) {
            printf("[Link] %s around the end (s; packets in / out; new errors in, out, drops, collisions):\n", ifname_);
            const uint32_t first = samples_ > (uint32_t)kSamples ? samples_ - (uint32_t)kSamples : 0;
            for (uint32_t i = first + 1; i < samples_; ++i) {
                const Sample &a = sample_[(i - 1) % kSamples], &b = sample_[i % kSamples];
                if (!inside(b.ms)) continue;
                printf("[Link]  %+6.1f: %u / %u; %u, %u, %u, %u\n", rel(b.ms), (unsigned)(b.c.in_packets - a.c.in_packets),
                       (unsigned)(b.c.out_packets - a.c.out_packets), (unsigned)(b.c.in_errors - a.c.in_errors),
                       (unsigned)(b.c.out_errors - a.c.out_errors), (unsigned)(b.c.in_drops - a.c.in_drops),
                       (unsigned)(b.c.collisions - a.c.collisions));
            }
            if (samples_ < 2) printf("[Link]  no counters\n");
        }
        printf("[Link] the head unit's Wi-Fi in the system log around the end:\n");
        const uint32_t first = lines_ > (uint32_t)kLines ? lines_ - (uint32_t)kLines : 0;
        unsigned shown = 0;
        for (uint32_t i = first; i < lines_; ++i) {
            const Line& l = line_[i % kLines];
            if (!inside(l.ms)) continue;
            printf("[Link]  %+6.1f: %s\n", rel(l.ms), l.text);
            ++shown;
        }
        if (!shown) printf("[Link]  nothing\n");
    }

    pthread_mutex_t mu_;
    Line line_[kLines];
    uint32_t lines_;
    Sample sample_[kSamples];
    uint32_t samples_;
    char ifname_[16];
    bool pending_;
    uint32_t end_ms_;
    WifiNotes(const WifiNotes&);
    WifiNotes& operator=(const WifiNotes&);
};

inline WifiNotes& wifiNotes() {
    static WifiNotes notes;
    return notes;
}
inline uint32_t linkMs() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)ts.tv_sec * 1000u + (uint32_t)(ts.tv_nsec / 1000000);
}

} // namespace nbt

#endif // LINK_RECORDER_HPP
