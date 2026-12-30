// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// The HUD without a destination: what it shows instead of the phone's map (hud-vector.conf `idle`, iDrive: Settings >
// HUD > Navigation > "No destination").
//   quiet   nothing, until there is a reason: the engine warms up (the dot and the oil temperature), 3 C or less outside
//           (IdleShowMs large, then a small sign), something runs too hot, a new track (IdleShowMs)
//   info    oil, coolant and outside temperature and the track, all the time; too hot and ice as above
//   map     the phone's map, as before
// Only on the HUD: the car gives the picture either to the HUD or to the cluster (the player says which, protocol.hpp
// SinkCluster / SinkHud), and the cluster keeps the map. A road alert goes before these pages (bridge.cpp).
// Which page: here, in nbt-aad. Drawing: hud_renderer.hpp. Pure: tests/cluster_video/test_hud_options.cpp.
#pragma once
#include <stdint.h>
#include <string.h>
#include "nav_vector.hpp"

namespace aa_cluster {
namespace hud {

enum { IdleShowMs = 5000 };

class IdlePages {
public:
    IdlePages() : ice_(false), ice_new_(false), ice_at_(0), track_new_(false), track_at_(0) { title_[0] = 0; }

    // Every round, also with a route: a track that began during it is not new afterwards. title: what plays now, "" = none.
    void look(uint32_t now, int outside, const char* title) {
        if (outside != NavTempNone) {   // no value for a moment changes nothing
            const bool ice = outside <= (ice_ ? 40 : 30);   // until above 4 C
            if (ice != ice_) { ice_new_ = ice; ice_at_ = 0; }
            ice_ = ice;
        }
        if (track_new_ && uint32_t(now - track_at_) >= uint32_t(IdleShowMs)) track_new_ = false;
        if (title[0] && strncmp(title, title_, NavTextMax)) {
            nav_set_text(title_, NavTextMax, title);
            track_new_ = true;
            track_at_ = now;
        }
    }
    // The page into f (nav_clear'ed, its status set): the view and only the values it draws.
    void page(uint32_t now, bool info, bool ice_wanted, bool track_wanted, int oil, int coolant, int outside,
              const char* title, const char* artist, NavVectorFields& f) {
        const bool ice = ice_ && ice_wanted;
        f.idle_view = uint8_t(info ? IdleInfo : IdleQuiet);
        if (ice && ice_new_) {   // its time runs only while it is seen
            if (!ice_at_) ice_at_ = now | 1u;
            if (int32_t(now - ice_at_) < int32_t(IdleShowMs) && outside != NavTempNone) f.idle_view = IdleIce;
            else if (outside != NavTempNone) ice_new_ = false;
        }
        if (f.idle_view == IdleQuiet && track_wanted && track_new_) f.idle_view = IdleTrack;
        if (info || (f.status_dot && !(f.status_flags & (StatusRegen | StatusRegenDone | StatusRegenSoon)))) f.oil = int16_t(oil);
        if (info) f.coolant = int16_t(coolant);
        if (info || ice) f.outside = int16_t(outside);
        if (track_wanted && (f.idle_view == IdleTrack || f.idle_view == IdleInfo)) {
            nav_set_text(f.title, NavTextMax, title);
            if (f.idle_view == IdleTrack) nav_set_text(f.idle_artist, NavTextMax, artist);
        }
    }

private:
    bool ice_, ice_new_;
    uint32_t ice_at_;
    bool track_new_;
    uint32_t track_at_;
    char title_[NavTextMax + 1];
};

} // namespace hud
} // namespace aa_cluster
