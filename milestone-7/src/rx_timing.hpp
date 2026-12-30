// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef RX_TIMING_HPP
#define RX_TIMING_HPP

#include <stdint.h>
#include <stddef.h>

namespace nbt {

// Where a gap in the phone's music comes from. One thread reads the link, decrypts and hands out video, audio and
// navigation, so "the phone sent no audio" can also mean that this thread was late. For every gap between two music
// frames this keeps what the thread did meanwhile: waited for the link, or worked, and what else arrived.
//
// It cannot tell the phone from the Wi-Fi: both are a quiet link. And a full socket after a long wait only hints at a
// late wake-up, because Wi-Fi also delivers in bursts. Session thread only, times in ms (wrap-safe), no clock of its own.
class RxTiming {
public:
    enum { kGapMs = 150, kLongWaitMs = 100, kBacklogBytes = 8192, kPauseMs = 5000, kReportMs = 60000 };
    enum Cause { kQuiet = 0, kOtherTraffic, kOwnWork, kLateWake, kCauses };

    struct Gap {
        uint32_t ms;            // between the two music frames
        uint32_t waited_ms, longest_wait_ms;
        uint32_t worked_ms, longest_work_ms;
        uint8_t work_channel;   // of the longest stretch of work
        uint32_t backlog;       // the most bytes already waiting after a long wait
        uint32_t other_bytes;   // what came on other channels meanwhile
        int32_t skipped_ms;     // the music's timestamps moved on by this much more than one frame: audio that never comes
        Cause cause;
    };
    struct Report { uint32_t span_ms, longest_gap_ms, gaps, causes[kCauses], longest_work_ms; uint8_t work_channel; };

    RxTiming() { reset(0); }
    void reset(uint32_t now) {      // a session starts
        mark_ = now;
        working_ = true;
        channel_ = 0;
        music_ = false;
        gaps_ = 0;
        clearGap();
        clearReport(now);
    }

    // Around select().
    void waiting(uint32_t now) {
        endWork(now);
        working_ = false;
        mark_ = now;
    }
    // backlog: the bytes waiting in the socket; only asked for when longWait(now).
    void ready(uint32_t now, uint32_t backlog) {
        const uint32_t w = now - mark_;
        waited_ += w;
        if (w > longest_wait_) longest_wait_ = w;
        if (w >= kLongWaitMs && backlog > backlog_) backlog_ = backlog;
        working_ = true;
        mark_ = now;
    }
    bool longWait(uint32_t now) const { return !working_ && now - mark_ >= kLongWaitMs; }

    // A frame header: what the work from here on is for.
    void frame(uint8_t channel, uint32_t bytes) { channel_ = channel; other_bytes_ += bytes; }

    // A complete music frame of frame_ms at pts_us. True = it came after a gap worth a look.
    bool music(uint32_t now, uint64_t pts_us, uint32_t frame_ms, uint32_t frame_bytes, Gap* out) {
        endWork(now);
        mark_ = now;
        bool hit = false;
        const uint32_t gap = music_ ? now - music_ms_ : 0u;
        if (music_ && gap < (uint32_t)kPauseMs) {   // longer = the phone paused without a STOP
            if (gap > report_.longest_gap_ms) report_.longest_gap_ms = gap;
            if (gap >= kGapMs) {
                Gap g;
                g.ms = gap;
                g.waited_ms = waited_;
                g.longest_wait_ms = longest_wait_;
                g.worked_ms = worked_;
                g.longest_work_ms = longest_work_;
                g.work_channel = longest_channel_;
                g.backlog = backlog_;
                g.other_bytes = other_bytes_ > frame_bytes ? other_bytes_ - frame_bytes : 0;
                const int64_t step = pts_us && pts_us_ && pts_us > pts_us_ ? (int64_t)((pts_us - pts_us_) / 1000u) : 0;
                g.skipped_ms = step > (int64_t)frame_ms && step < 60000 ? (int32_t)(step - (int64_t)frame_ms) : 0;
                g.cause = judge(g);
                ++report_.gaps;
                ++report_.causes[g.cause];
                ++gaps_;
                if (out) *out = g;
                hit = true;
            }
        }
        music_ = true;
        music_ms_ = now;
        pts_us_ = pts_us;
        clearGap();
        return hit;
    }
    void musicStopped() { music_ = false; clearGap(); }   // STOP / START: the pause is not a gap
    uint32_t gaps() const { return gaps_; }               // since the session started

    // Once a minute while music plays.
    bool report(uint32_t now, Report* out) {
        if (now - report_ms_ < kReportMs) return false;
        report_.span_ms = now - report_ms_;
        if (out) *out = report_;
        clearReport(now);
        return true;
    }

    static const char* causeName(Cause c) {
        switch (c) {
            case kOwnWork: return "our own work took the time";
            case kLateWake: return "data was already waiting: this thread may have been woken late";
            case kOtherTraffic: return "other data kept coming, the music did not";
            default: return "nothing came: the phone or the Wi-Fi";
        }
    }

private:
    static Cause judge(const Gap& g) {
        if (g.worked_ms >= g.ms / 2u) return kOwnWork;
        if (g.backlog >= (uint32_t)kBacklogBytes) return kLateWake;
        if (g.longest_wait_ms < g.ms / 2u) return kOtherTraffic;
        return kQuiet;
    }
    void endWork(uint32_t now) {
        if (!working_) return;
        const uint32_t w = now - mark_;
        worked_ += w;
        if (w > longest_work_) { longest_work_ = w; longest_channel_ = channel_; }
        if (w > report_.longest_work_ms) { report_.longest_work_ms = w; report_.work_channel = channel_; }
    }
    void clearGap() {
        waited_ = longest_wait_ = worked_ = longest_work_ = backlog_ = other_bytes_ = 0;
        longest_channel_ = 0;
    }
    void clearReport(uint32_t now) {
        report_ms_ = now;
        report_ = Report();
    }

    uint32_t mark_;         // when the current wait or stretch of work began
    bool working_;
    uint8_t channel_;
    bool music_;            // music_ms_ and pts_us_ are of this stream
    uint32_t music_ms_;
    uint64_t pts_us_;
    uint32_t gaps_;
    uint32_t waited_, longest_wait_, worked_, longest_work_, backlog_, other_bytes_;
    uint8_t longest_channel_;
    uint32_t report_ms_;
    Report report_;
};

} // namespace nbt

#endif // RX_TIMING_HPP
