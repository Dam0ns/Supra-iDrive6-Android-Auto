// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test for cluster/phone_list_guard.hpp: the thumb wheel is iDrive's while its recent calls are on the cluster.
#include "cluster/phone_list_guard.hpp"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#undef NDEBUG
using nbt::riclist::PhoneListGuard;

int main() {
    const uint32_t track = 0x6B, calls = 0x80, none = 0xFFFFFFFFu;
    for (int wrap = 0; wrap < 2; ++wrap) {
        const uint32_t t = wrap ? 0u - 5000u : 1000u;
        {   // no button: ours
            PhoneListGuard g;
            assert(!g.wheel(t));
            g.shown(calls, track, t);
            g.shown(none, track, t);
            assert(!g.wheel(t));
        }
        {   // the list closes: ours at once
            PhoneListGuard g;
            g.phoneButton(t);
            g.shown(none, track, t + 50);      // the track list that was up before goes first
            assert(g.wheel(t + 100));
            g.shown(calls, track, t + 200);
            assert(g.wheel(t + 40000));        // reading names for a long time
            g.shown(none, track, t + 41000);
            assert(!g.wheel(t + 41001) && strstr(g.why(), "closed"));
            g.phoneButton(t + 50000);          // the next time starts afresh
            g.shown(none, track, t + 50010);
            assert(g.wheel(t + 50020));
        }
        {   // iDrive's messages not seen: every turn keeps it, 15 s of rest end it
            PhoneListGuard g;
            g.phoneButton(t);
            for (int i = 1; i <= 10; ++i) assert(g.wheel(t + i * 14000));
            assert(!g.wheel(t + 155000));
        }
        {   // its end not seen
            PhoneListGuard g;
            g.phoneButton(t);
            g.shown(calls, track, t);
            assert(g.wheel(t + 59000) && !g.wheel(t + 119000));
        }
        {   // its track list instead
            PhoneListGuard g;
            g.phoneButton(t);
            g.shown(calls, track, t);
            g.shown(track, track, t + 1);
            assert(!g.wheel(t + 2));
        }
    }
    puts("phone list guard: ok");
    return 0;
}
