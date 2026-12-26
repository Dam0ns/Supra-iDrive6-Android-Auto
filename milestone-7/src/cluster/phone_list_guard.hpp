// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// The steering wheel's phone button opens iDrive's list of recent calls on the cluster, and the thumb wheel scrolls it.
// Our own list (ric_list_client) opens on any turn of that wheel, so it came up over the calls (G31, 2026-12-25). From the
// phone button on the wheel is iDrive's, until its list closes:
//   - iDrive tells the KOMBI which list is up (value of type 0x2E, 0xFFFFFFFF = none; known from its track list, for the
//     calls inferred): "none" after a list was up ends it.
//   - Nothing of that seen: IdleMs after the last press or turn, so a long search keeps it.
//   - A list seen but never closed: LongMs after the last press or turn.
// Pure logic, not locked: tests/test_phone_list_guard.cpp.
#ifndef CLUSTER_PHONE_LIST_GUARD_HPP
#define CLUSTER_PHONE_LIST_GUARD_HPP

#include <stdint.h>

namespace nbt {
namespace riclist {

class PhoneListGuard {
public:
    enum { IdleMs = 15000, LongMs = 60000 };
    enum { kNone = 0xFFFFFFFFu };
    PhoneListGuard() : active_(false), seen_(false), last_(0), why_("") {}

    void phoneButton(uint32_t now) {
        if (!active(now)) seen_ = false;
        active_ = true;
        last_ = now;
    }
    // The wheel was turned or pressed. True = it belongs to iDrive's list.
    bool wheel(uint32_t now) {
        if (!active(now)) return false;
        last_ = now;
        return true;
    }
    // iDrive told the KOMBI which list is up. track: its own track list, so the calls are gone.
    void shown(uint32_t value, uint32_t track, uint32_t now) {
        if (!active(now)) return;
        if (value == (uint32_t)kNone) { if (seen_) end("iDrive closed its list"); }
        else if (value == track) { if (seen_) end("iDrive shows its track list"); }
        else seen_ = true;
    }
    bool active(uint32_t now) {
        if (active_ && now - last_ >= (uint32_t)(seen_ ? LongMs : IdleMs)) end(seen_ ? "a minute without the wheel" : "15 s without the wheel, no list seen");
        return active_;
    }
    const char* why() const { return why_; }   // why the last one ended

private:
    bool active_, seen_;
    uint32_t last_;
    const char* why_;
    void end(const char* why) { active_ = false; why_ = why; }
};

}  // namespace riclist
}  // namespace nbt

#endif
