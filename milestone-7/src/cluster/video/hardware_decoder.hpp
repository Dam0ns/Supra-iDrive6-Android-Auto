// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#pragma once
#include <stdint.h>
#include "banner_icon.hpp"

namespace aa_cluster {

// Owns one native mm-renderer context. Output arrives asynchronously, including
// after the phone stops sending an unchanged map. A worker reads scaled pictures;
// poll only takes the newest completed picture and never waits for readback.
class HardwareDecoder {
    struct Implementation;
    Implementation* implementation_;
    HardwareDecoder(const HardwareDecoder&);
    HardwareDecoder& operator=(const HardwareDecoder&);
public:
    HardwareDecoder();
    ~HardwareDecoder();
    bool open();
    void close();
    int decode(const uint8_t*, unsigned, uint64_t, uint8_t*, bool = true);
    int poll_picture(uint8_t*, bool = true);
    // HUD beta: while on, the maneuver icon on the phone's map is read (poll_icon) instead of whole pictures. Off after
    // open(). true again: the icon is reported afresh, also when it did not change. poll_icon: 1 = a new icon (w = 0: none on the map), 0 = nothing new, -1 = failed.
    void want_icon(bool);
    void fast_card(bool);   // hud-vector.conf fast_card
    int poll_icon(VideoIcon&);
    unsigned unchanged() const;
    unsigned coalesced() const;
    // Supervisor-only recovery of a reaped child's exact renderer context.
    static int cleanup_owner(const char* process_id);
};
} // namespace aa_cluster
