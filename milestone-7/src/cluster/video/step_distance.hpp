// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Waze says "0" right after a change of maneuver and the real distance up to 2 s later (drive of 2026-12-27: "0", then
// 160 m; "0", then 370 m). A new maneuver therefore has no distance until its first one above zero; after that a zero is
// real. Pure logic: tests/cluster_video/test_step_distance.cpp.
#pragma once
#include "nav_vector.hpp"

namespace aa_cluster {

class StepDistance {
public:
    StepDistance() : key_(0), any_(false), waits_(false) {}
    // f: the step from the phone; its distance is taken out while it is not known. True then (RouteWaits).
    bool next(NavVectorFields& f) {
        if (!any_ || f.step_key != key_) {   // not step_seq: that one counts a change of lanes too
            any_ = waits_ = true;
            key_ = f.step_key;
        }
        if (waits_ && (f.has(FlagStepMetres) ? f.step_m > 0 : strpbrk(f.dist_text, "123456789") != 0)) waits_ = false;
        if (!waits_) return false;
        f.flags &= uint8_t(~(FlagStepMetres | FlagStepSeconds));
        f.step_m = f.step_s = 0;
        f.dist_text[0] = 0;
        return true;
    }

private:
    uint32_t key_;
    bool any_, waits_;
};

} // namespace aa_cluster
