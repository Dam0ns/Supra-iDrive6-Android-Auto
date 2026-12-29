// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef NBT_RHMIAPP_HOLD_LADDER_HPP
#define NBT_RHMIAPP_HOLD_LADDER_HPP

// Getting iDrive onto our blank state 13 when it does not come at the first request. The idea and most of the pacing are
// from upstream PR 443 (issue #40), without its screen gate: here the picture stays up while we ask.
//
// iDrive takes a focus event from our app while one of our states is on top, and can refuse it from its own screens. On
// the G31 (car log 2026-12-24) it refused event 53 (our menu) three times and event 52 (the blank state) three times, and
// nobody asked again for 75 minutes: every key also drove iDrive, and the MAP key left BMW's map waiting under the
// picture. Two of nine starts went that way, the cause is not known, and nothing says yet that iDrive takes a request
// later in such a run. So: more requests, bounded, by another way too, and only once the usual ones had no effect.
//   kAskState   event 52, the blank state itself
//   kOpenMenu   event 53, our menu; its focus asks for 52 at once (onMenuFocus)
//   kGoHome     event 50, iDrive's main menu; our menu is asked for next
// Seven requests about 2 s apart, three every 6 s, then slow ones while iDrive's screen stands still. Our menu follows the
// main menu soon in every phase: iDrive takes it best from there. After those first ten
// a new iDrive screen (the driver's MAP key) starts a short attempt of three once it has stood still for 4 s.
//
// Pure logic, no I/O: times are monotonic ms from the caller, unit test tests/test_hold_ladder.cpp.

#include <stdint.h>

namespace nbt {

class HoldLadder {
public:
    enum Step { kWait, kAskState, kOpenMenu, kGoHome, kGiveUp /* once per attempt */ };
    enum { kBurst = 7, kSlow = 10, kPatient = 16, kShort = 3, kMaxRearms = 8, kBudget = 40 };

    HoldLadder() : spent_(0) { reset(); }

    // A new attempt: Android Auto came on screen, or iDrive was on the blank state. The budget is not refilled here.
    void reset() {
        done_ = short_ = rearms_ = 0;
        lastMs_ = 0;
        gaveUp_ = false;
    }
    // One of our states has iDrive's focus: requests from there are taken.
    void ownFocus() { spent_ = 0; }
    // A focus event went out, also one fired outside next().
    void fired(uint32_t now) {
        if (!done_) done_ = 1;
        ++spent_;
        lastMs_ = now | 1u;
    }
    // A request went out so recently that iDrive may still act on it.
    bool inFlight(uint32_t now) const { return lastMs_ && since(now, lastMs_) < 1500u; }
    // iDrive shows another screen. Within 2.5 s of a request it is the answer to that request.
    void screenChanged(uint32_t now) {
        if (done_ < kSlow || short_ || rearms_ >= kMaxRearms || (lastMs_ && since(now, lastMs_) < 2500u)) return;
        short_ = kShort;
        ++rearms_;
    }
    // menuOnTop: one of our pages has the focus, only the blank state is left to ask for. stableMs: how long iDrive's
    // screen has not changed. The caller fires what this returns and reports it with fired().
    Step next(uint32_t now, bool menuOnTop, uint32_t stableMs) {
        const uint32_t waited = lastMs_ ? since(now, lastMs_) : 0xFFFFFFFFu;
        if (spent_ >= kBudget || (!short_ && done_ >= kPatient)) {
            short_ = 0;
            if (gaveUp_) return kWait;
            gaveUp_ = true;
            return kGiveUp;
        }
        if (short_) {
            if (stableMs < 4000u || waited < kGapMs) return kWait;
            static const Step kSteps[kShort] = { kOpenMenu, kGoHome, kOpenMenu };
            const Step s = kSteps[kShort - short_--];
            return menuOnTop ? kAskState : s;
        }
        static const Step kSteps[kPatient] = {
            kAskState, kOpenMenu, kGoHome, kOpenMenu, kAskState, kGoHome, kOpenMenu,   // the first one is the caller's
            kGoHome, kOpenMenu, kAskState,
            kGoHome, kOpenMenu, kAskState, kGoHome, kOpenMenu, kAskState
        };
        const bool home = done_ > 0 && kSteps[done_ - 1] == kGoHome;
        if (waited < (home ? kGapMs : gap(done_)) || (done_ >= kSlow && stableMs < (home ? 4000u : 10000u))) return kWait;
        const Step s = kSteps[done_++];
        return menuOnTop ? kAskState : s;
    }

private:
    static const uint32_t kGapMs = 1900;   // two 1 s status polls, less a little for one that comes early
    static uint32_t since(uint32_t now, uint32_t then) {   // a stamp is "now | 1", so it can be 1 ms ahead
        const int32_t d = (int32_t)(now - then);
        return d < 0 ? 0u : (uint32_t)d;
    }
    static uint32_t gap(int done) { return done < kBurst ? kGapMs : done < kSlow ? 5900u : 45000u; }

    int done_, short_, rearms_, spent_;
    uint32_t lastMs_;
    bool gaveUp_;
};

} // namespace nbt

#endif // NBT_RHMIAPP_HOLD_LADDER_HPP
