// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Compiled as C++98 by check.py only: nbt-aad's side of the vector HUD options (hud-vector.conf) and the HUD demo must build with the
// QNX SDP 6.5 compiler too (no lambdas, range-for, nullptr, override).
#include "cluster/video/demo/show.hpp"
#include "cluster/video/alert_speed.hpp"
#include "cluster/video/hud_idle.hpp"
#include "cluster/video/hud_options_file.hpp"
#include "cluster/video/hud_remote_feed.hpp"
#include "cluster/video/hud_bmw_lanes.hpp"
#include "cluster/video/moment.hpp"
#include "cluster/video/raw_frame_saver.hpp"

int main() {
    aa_cluster::hud::HudOptions o;
    aa_cluster::hud::hud_options_now(o);
    return aa_cluster::hud::cruise_wants_temps() ? 1 : 0;
}
