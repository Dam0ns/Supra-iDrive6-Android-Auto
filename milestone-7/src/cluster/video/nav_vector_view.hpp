// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Android Auto's next maneuver (cluster/nav_msg.hpp NavView, the same view the cluster/HUD arrows use) as the vector
// HUD's packet fields (nav_vector.hpp). nbt-aad only: the player never sees a NavView.
// Pure: tests/cluster_video/test_nav_vector.cpp.
#pragma once
#include "cluster/nav_msg.hpp"
#include "nav_vector.hpp"

namespace aa_cluster {

inline int32_t nav_clamp32(int64_t v) {
    return v > 0x7FFFFFFF ? 0x7FFFFFFF : v < -0x7FFFFFFF ? -0x7FFFFFFF : int32_t(v);
}

inline void nav_vector_from_view(const nbt::kombinav::NavView& v, NavVectorFields& f) {
    nav_clear(f);
    f.flags = FlagGuidance;
    f.step_seq = v.step_seq;
    f.step_key = v.step_pos_seq;
    f.aa_type = uint8_t(v.aa_type >= 0 && v.aa_type < 256 ? v.aa_type : 0);
    f.aa_unit = uint8_t(v.aa_unit >= 0 && v.aa_unit < 256 ? v.aa_unit : 0);
    f.aa_api = uint8_t(v.api >= 0 && v.api < 256 ? v.api : 0);
    // A position stored before this step came is the last step's: right after a turn the phone sends the new step
    // first and its distance a moment later (car logs: "SHOW type 24 ... | 0 m"). Its distance is not shown then,
    // as for the arrows (nav_core.cpp Core::newNext).
    const bool stale = v.pos_seq != 0 && v.pos_seq == v.step_pos_seq;
    if (v.has_step_m && !stale) { f.flags |= FlagStepMetres; f.step_m = nav_clamp32(v.step_m); }
    if (v.has_step_s && !stale) { f.flags |= FlagStepSeconds; f.step_s = nav_clamp32(v.step_s); }
    if (v.has_dest_m) { f.flags2 |= Flag2DestMetres; f.dest_m = nav_clamp32(v.dest_m); }
    f.dest_unit = uint8_t(v.dest_unit >= 0 && v.dest_unit < 256 ? v.dest_unit : 0);
    f.dest_s = v.dest_s > 0 ? nav_clamp32(v.dest_s) : 0;
    nav_set_text(f.dest_text, NavDistTextMax, v.dest_text.c_str());
    nav_set_text(f.eta, NavDistTextMax, v.eta.c_str());
    nav_set_text(f.address, NavTextMax, v.address.c_str());
    f.next_type = uint8_t(v.next_type > 0 && v.next_type < 256 ? v.next_type : 0);
    f.next_angle = int16_t(v.next_angle >= 1 && v.next_angle <= 360 ? v.next_angle : 0);
    f.next_number = uint8_t(v.next_number >= 1 && v.next_number <= 255 ? v.next_number : 0);
    if (v.has_exit_angle && v.exit_angle >= 1 && v.exit_angle <= 360) {
        f.flags |= FlagExitAngle;
        f.exit_angle = int16_t(v.exit_angle);
    }
    if (v.has_exit_number && v.exit_number >= 1 && v.exit_number <= 255) {
        f.flags |= FlagExitNumber;
        f.exit_number = uint8_t(v.exit_number);
    }
    nav_set_text(f.road, NavTextMax, v.road.c_str());
    if (!stale) nav_set_text(f.dist_text, NavDistTextMax, v.dist_text.c_str());
    const size_t lanes = v.lanes.size() > size_t(NavMaxLanes) ? size_t(NavMaxLanes) : v.lanes.size();
    f.lanes = uint8_t(lanes);
    for (size_t i = 0; i < lanes; ++i) {
        const nbt::kombinav::AaLane& lane = v.lanes[i];
        const size_t n = lane.size() > size_t(NavMaxDirections) ? size_t(NavMaxDirections) : lane.size();
        f.lane[i].count = uint8_t(n);
        for (size_t d = 0; d < n; ++d) {
            f.lane[i].shape[d] = uint8_t(lane[d].shape >= 0 && lane[d].shape < 128 ? lane[d].shape : 0);
            f.lane[i].highlighted[d] = lane[d].highlighted;
        }
    }
}

} // namespace aa_cluster
