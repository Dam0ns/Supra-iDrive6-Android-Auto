// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef CAR_SOURCE_WATCH_HPP
#define CAR_SOURCE_WATCH_HPP

// Pause Android Auto when the driver picks another car audio source (NBT_PAUSE_ON_SOURCE_SWITCH, native audio only).
// Without it the phone keeps streaming silently. From upstream PR #454, with the guards below added.
//
// The ConnectionMaster (MOST FBlock 0x03) broadcasts its connection table on fkt 0xC03 after every source change: a
// 2-byte header, then 3-byte entries (ConnId high, ConnId low, state); state 0x00 = up. Android Auto's Entertainment
// stream is ConnId 0x1d0. A G30 capture (PR #454) showed always-on entries (0x1c1 eSRC_TEL_REF, often first) and
// car-specific ids for the other sources, so the only question asked is whether 0x1d0 is in the table: it leaving while
// something else is up is a hand-away.
//
// Not every hand-away is the driver's choice, and nothing resumes the music afterwards, so:
//   - 0x1d0 also leaves when we release the source ourselves (NBT_BROWSER_IDLE_S without sound, e.g. a silent passage):
//     only a table that arrives while we still hold the route counts (routed);
//   - a phone call takes the speakers and the phone pauses and resumes by itself: never during a call;
//   - the pause waits kSettleMs and is dropped if 0x1d0 is back by then, a call has started or the phone has stopped.
//
// Pure and host-tested (tests/test_source_watch.cpp). Not locked: the caller holds one mutex for onTable() and due().

#include <stddef.h>
#include <stdint.h>

namespace nbt {

class SourceWatch {
public:
    static const uint32_t kSettleMs = 1500;

    explicit SourceWatch(uint16_t ours) : ours_(ours), owned_(false), pending_(false), since_(0) {}

    // One C03 payload. active: the phone is playing, we hold the route and there is no call.
    void onTable(const uint8_t* p, size_t n, bool active, uint32_t now) {
        bool ours = false, other = false;
        if (!p || n < 2 || (n - 2) % 3 != 0) return;
        for (size_t i = 2; i + 3 <= n; i += 3) {
            if (p[i + 2] != 0x00) continue;
            if ((uint16_t)(((uint16_t)p[i] << 8) | p[i + 1]) == ours_) ours = true;
            else other = true;
        }
        if (ours) { owned_ = true; pending_ = false; return; }
        if (!other) return;                       // nothing up: the gap in the middle of a switch
        if (owned_ && active) { pending_ = true; since_ = now; }
        owned_ = false;
    }

    // Main loop, every tick. True once per hand-away: pause the phone now.
    bool due(bool playing, bool inCall, uint32_t now) {
        if (!pending_) return false;
        if (!playing || inCall) { pending_ = false; return false; }
        if ((uint32_t)(now - since_) < kSettleMs) return false;
        pending_ = false;
        return true;
    }

    void reset() { owned_ = pending_ = false; }   // the phone session ended

private:
    uint16_t ours_;
    bool owned_;       // the last table with anything up had ours in it
    bool pending_;     // a hand-away waits for kSettleMs
    uint32_t since_;
};

}  // namespace nbt

#endif
