// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test for src/spp_link_policy.hpp: when a silent Bluetooth link is left alone.
#include "spp_link_policy.hpp"
#include <assert.h>
#include <stdio.h>
#undef NDEBUG

int main() {
    nbt::SppSilencePolicy p;
    p.configure(2, 60);
    assert(!p.onLinkEnd(0, false, 100) && p.strikes(0) == 1);
    assert(p.onLinkEnd(0, false, 110) && p.onHold(0, 169) && !p.onHold(0, 170));   // two in a row: MyBMW
    assert(p.releaseIfExpired(0, 170));
    // The drive of 2026-12-25: a silent link at 18:37, a session, a silent link at 19:18. That is one, not two.
    assert(!p.onLinkEnd(0, false, 200) && p.strikes(0) == 1);
    p.sessionStarted();
    assert(p.strikes(0) == 0);
    assert(!p.onLinkEnd(0, false, 2700) && !p.onHold(0, 2701));
    assert(p.onLinkEnd(0, false, 2703) && p.onHold(0, 2704));                       // still held after the second
    p.sessionStarted();
    assert(p.onHold(0, 2705));                                                      // a hold runs out by itself
    puts("spp link policy: ok");
    return 0;
}
