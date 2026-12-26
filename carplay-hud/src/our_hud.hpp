// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Our vector HUD (milestone-7/src/cluster/video/hud_renderer.hpp) as a second look for ftojke's CarPlay HUD: its state
// file (hg_ipc.h) becomes a NavVector, drawn by the same code as under Android Auto. No I/O but the style file.
#ifndef CP_OUR_HUD_HPP
#define CP_OUR_HUD_HPP

#include "hg_ipc.h"
#include "hg_kombi.hpp"
#include "cp_maneuver_map.hpp"
#include "cluster/video/hud_renderer.hpp"
#include "cluster/video/native/presentation.hpp"

#include <stdio.h>
#include <string.h>

namespace cp {
namespace our {

// "ours" or "original" (or no file: original). The RAM file wins and is gone after a restart.
#define CP_STYLE_SHMEM_PATH "/dev/shmem/cphud_style"
#define CP_STYLE_VAR_PATH   "/var/opt/aa-cp/hud_style"

inline int read_style(const char* path) {   // 1 ours, 0 original, -1 no answer
    char b[16];
    FILE* f = fopen(path, "rb");
    if (!f) return -1;
    const size_t n = fread(b, 1, sizeof(b) - 1, f);
    fclose(f);
    b[n] = 0;
    if (!strncmp(b, "ours", 4)) return 1;
    if (!strncmp(b, "original", 8)) return 0;
    return -1;
}
inline bool wanted(const char* ram = CP_STYLE_SHMEM_PATH, const char* disk = CP_STYLE_VAR_PATH) {
    const int r = read_style(ram);
    return (r >= 0 ? r : read_style(disk)) == 1;
}

// ---- the maneuver --------------------------------------------------------------------------------------------------

// Apple's exit angle (0 ahead, + right, - left) as Android Auto's (1..360, how far round the ring the car drives).
inline int ring_angle(int apple, bool left_traffic) {
    const int a = detail::normAngle180(apple), r = left_traffic ? a + 180 : 180 - a;
    return r <= 0 ? 360 : r;
}
inline bool valid_angle(int has, int a) { return has && a >= -360 && a <= 360; }

inline int aa_by_angle(int angle, bool left_traffic) {
    const int a = detail::normAngle180(angle), mag = a < 0 ? -a : a, right = a > 0;
    if (mag <= 20) return 36;
    if (mag <= 65) return 5 + right;
    if (mag <= 125) return 7 + right;
    if (mag <= 165) return 9 + right;
    return left_traffic ? 12 : 11;
}

// CarPlay's maneuver type as Android Auto's NavigationStep.Maneuver.Type, which the renderer draws from.
inline int aa_from_iap2(int t, bool left, bool has_angle, int angle) {
    const int by_angle = has_angle ? aa_by_angle(angle, left) : 36;
    const bool to_left = has_angle ? angle < 0 : left;   // a ramp that does not name its side
    const int ring = left ? 33 : 35;
    if (t >= IM_ROUNDABOUT_EXIT_1 && t <= IM_ROUNDABOUT_EXIT_19) return ring;
    switch (t) {
        case IM_START_ROUTE: return 1;
        case IM_LEFT_TURN: case IM_LEFT_TURN_AT_END: return 7;
        case IM_RIGHT_TURN: case IM_RIGHT_TURN_AT_END: return 8;
        case IM_U_TURN: case IM_START_ROUTE_U_TURN: case IM_U_TURN_WHEN_POSSIBLE: return left ? 12 : 11;
        case IM_ENTER_ROUNDABOUT: case IM_EXIT_ROUNDABOUT: case IM_U_TURN_AT_ROUNDABOUT: return ring;
        case IM_OFF_RAMP: return to_left ? 21 : 22;
        case IM_ON_RAMP: return to_left ? 13 : 14;
        case IM_HWY_OFF_RAMP_LEFT: return 21;
        case IM_HWY_OFF_RAMP_RIGHT: return 22;
        case IM_KEEP_LEFT: return 3;
        case IM_KEEP_RIGHT: return 4;
        case IM_ENTER_FERRY: case IM_EXIT_FERRY: case IM_CHANGE_FERRY: return 37;
        case IM_SHARP_LEFT: return 9;
        case IM_SHARP_RIGHT: return 10;
        case IM_SLIGHT_LEFT: return 5;
        case IM_SLIGHT_RIGHT: return 6;
        case IM_CHANGE_HIGHWAY_LEFT: return 25;
        case IM_CHANGE_HIGHWAY_RIGHT: return 26;
        case IM_NOT_SET: return 36;
        default: return cpIsArrival(t) ? 39 : by_angle;
    }
}

// The KOMBI direction (Waze, read off the screen, has no CarPlay type). angle: the ring's, 0 = not known.
inline int aa_from_kombi(int d, int& angle) {
    static const int kRing[] = {180, 135, 90, 45, 360, 315, 270, 225};   // DIR_ROUNDABOUT_CCW_STR .. _HL
    angle = 0;
    if (d >= kombi::DIR_ROUNDABOUT_CCW_STR && d <= kombi::DIR_ROUNDABOUT_CCW_HL) {
        angle = kRing[d - kombi::DIR_ROUNDABOUT_CCW_STR];
        return 35;
    }
    switch (d) {
        case kombi::DIR_HALF_LEFT: return 5;
        case kombi::DIR_HALF_RIGHT: return 6;
        case kombi::DIR_TIGHT_LEFT: return 9;
        case kombi::DIR_TIGHT_RIGHT: return 10;
        case kombi::DIR_LEFT: return 7;
        case kombi::DIR_RIGHT: return 8;
        case kombi::DIR_UTURN_LEFT: return 11;
        case kombi::DIR_UTURN_RIGHT: return 12;
        case kombi::DIR_DESTINATION: return 39;
        case kombi::DIR_ROUNDABOUT_CW: return 32;
        case kombi::DIR_ROUNDABOUT_CCW: return 34;
        case kombi::DIR_HIGHWAY_IN_L: return 13;
        case kombi::DIR_HIGHWAY_IN_R: return 14;
        case kombi::DIR_HIGHWAY_OUT_L: return 21;
        case kombi::DIR_HIGHWAY_OUT_R: return 22;
        case kombi::DIR_LANE_CHANGE_L: case kombi::DIR_FORK_LEFT: return 25;
        case kombi::DIR_LANE_CHANGE_R: case kombi::DIR_FORK_RIGHT: return 26;
        default: return 36;
    }
}

inline bool is_ring(int aa) { return aa >= 32 && aa <= 35; }

inline int aa_unit(int u) {
    switch (u) {
        case kombi::U_KM: return 3;
        case kombi::U_MI: return 5;
        case kombi::U_M: return 1;
        case kombi::U_YD: return 7;
        case kombi::U_FT: return 6;
        default: return 0;
    }
}
inline int lane_shape(int arrow) {   // KOMBI lane arrow -> Android Auto's lane shape
    static const uint8_t kShape[] = {0, 1, 2, 3, 6, 7, 4, 5, 8, 9};
    return arrow >= 0 && arrow < 10 ? kShape[arrow] : 0;
}

inline aa_cluster::NavStyle look() {
    aa_cluster::NavStyle s = aa_cluster::nav_style_default();
    s.text = uint8_t(s.text | aa_cluster::TextPolish | aa_cluster::TextComma);
    return s;
}

inline void fields_from_state(const cp_hg_state_t& st, aa_cluster::NavVectorFields& f) {
    using namespace aa_cluster;
    nav_clear(f);
    f.flags = FlagGuidance;
    f.step_seq = 1;
    f.has_style = true;
    f.style = look();
    const bool left = st.has_iap2 && st.driving_side == 1;
    if (left) f.flags |= FlagLeftTraffic;
    int angle = 0;
    const bool has_angle = valid_angle(st.has_exit_angle, st.exit_angle);
    if (st.has_iap2) {
        f.aa_type = uint8_t(aa_from_iap2(st.iap2_type, left, has_angle, st.exit_angle));
        if (st.iap2_type == IM_U_TURN_AT_ROUNDABOUT) angle = 360;
        else if (has_angle) angle = ring_angle(st.exit_angle, left);
    } else {
        f.aa_type = uint8_t(aa_from_kombi(st.direction, angle));
    }
    if (st.arrival) f.aa_type = 39;
    if (is_ring(f.aa_type)) {
        if (angle) { f.flags |= FlagExitAngle; f.exit_angle = int16_t(angle); }
        if (st.roundabout_exit > 0 && st.roundabout_exit < 100) {
            f.flags |= FlagExitNumber;
            f.exit_number = uint8_t(st.roundabout_exit);
        }
        // The ring's other arms, when the phone names them. The entry is the one behind the car.
        const int n = st.junction_count < 0 ? 0 : st.junction_count > CP_HG_MAX_ARMS ? CP_HG_MAX_ARMS : st.junction_count;
        NavJunction& j = f.junction;
        for (int i = 0; angle && i < n && j.arms < NavMaxArms; ++i) {
            const int a = detail::normAngle180(st.junction_angle[i]);
            const int off = detail::normAngle180(a - st.exit_angle);
            if (a >= 160 || a <= -160 || (off > -15 && off < 15)) continue;
            j.arm[j.arms].heading = int16_t(a < 0 ? a + 360 : a);
            j.arm[j.arms++].role = ArmOther;
        }
        if (j.arms) {
            j.present = true;
            j.source = GeometryExternal;
            j.confidence = 100;
            j.kind = JunctionRoundabout;
            j.step_seq = f.step_seq;
        }
    }
    if (st.has_distance && st.distance_m >= 0) { f.flags |= FlagStepMetres; f.step_m = st.distance_m; }
    if (strcmp(st.dist_text, "-")) nav_set_text(f.dist_text, NavDistTextMax, st.dist_text);
    f.aa_unit = uint8_t(aa_unit(st.unit));
    nav_set_text(f.road, NavTextMax, st.road);
    for (int i = 0; i < st.lane_count && i < 8; ++i) {
        const int shape = lane_shape(st.lane_arrow[i]);
        if (!shape) { f.lanes = 0; break; }
        NavLane& l = f.lane[f.lanes++];
        l.count = 1;
        l.shape[0] = uint8_t(shape);
        l.highlighted[0] = st.lane_kind[i] == 1;
    }
    if (st.dest_m > 0) {
        f.flags2 |= Flag2DestMetres;
        f.dest_m = st.dest_m;
        if (st.unit == kombi::U_MI || st.unit == kombi::U_FT || st.unit == kombi::U_YD) {   // never km beside miles
            const int64_t tenths = (int64_t(st.dest_m) * 10000 + 804672) / 1609344;
            if (tenths >= 100) snprintf(f.dest_text, sizeof(f.dest_text), "%d", int((tenths + 5) / 10));
            else snprintf(f.dest_text, sizeof(f.dest_text), "%d.%d", int(tenths / 10), int(tenths % 10));
            f.dest_unit = 5;
        }
    }
    if (st.dest_s > 0) f.dest_s = st.dest_s;
    if (st.has_next) {
        const bool na = valid_angle(st.next_has_angle, st.next_angle);
        f.next_type = uint8_t(aa_from_iap2(st.next_type, left, na, st.next_angle));
        if (is_ring(f.next_type)) {
            if (st.next_type == IM_U_TURN_AT_ROUNDABOUT) f.next_angle = 360;
            else if (na) f.next_angle = int16_t(ring_angle(st.next_angle, left));
        }
    }
}

inline bool same_picture(const cp_hg_state_t& a, const cp_hg_state_t& b) {
    cp_hg_state_t x = a, y = b;
    x.seq_begin = y.seq_begin = x.seq_end = y.seq_end = 0;
    x.ts_ms = y.ts_ms = 0;
    return !memcmp(&x, &y, sizeof(x));
}

// hg::RenderParams::draw
inline void draw(const void* state, uint8_t* dst, int w, int h, int stride) {
    static aa_cluster::hud::NavState nav;   // several kB: not on the stack
    fields_from_state(*(const cp_hg_state_t*)state, nav.f);
    nav.received_ms = 0;
    nav.icon = 0;
    aa_cluster::hud::Canvas cv = {dst, w, h, unsigned(stride)};
    aa_cluster::hud::render_hud(nav, 0, cv, 255);
}

// ---- the KOMBI side ------------------------------------------------------------------------------------------------

// kombi-player's way to keep a picture up at any distance: the car is told it stands 180 m before the maneuver, the
// near view starts at 1000 m, and the car's own arrow, texts and lanes stay empty, since our picture has them.
const double kHoldPosM = hg::kTemplateM0PosM + 180.0;
const double kHoldThresholdM = 1000.0;

inline bool hold_graph(const nbt::kombinav::Graph& g, std::vector<nbt::kombinav::Frame>& frames) {
    if (!g.start(kombi::DIR_STRAIGHT, " ", "0", kombi::U_M, frames)) return false;
    hg::patchGraphForHg(g, frames, true, kHoldThresholdM, kHoldPosM, false);
    for (size_t i = 0; i < frames.size(); ++i) {
        nbt::kombinav::Frame& f = frames[i];
        if (f.body.empty()) continue;
        unsigned size = unsigned(f.body.size());
        if (!::kombi::pip::detail::clearManeuverArrow(f.method, &f.body[0], size, false) ||
            !::kombi::pip::detail::clearNavigationLabels(f.method, &f.body[0], size)) return false;
        f.body.resize(size);
    }
    return true;
}
// Now and then: the same position again, so that a lost connection is noticed.
inline void hold_refresh(const nbt::kombinav::Graph& g, std::vector<nbt::kombinav::Frame>& frames) {
    frames.clear();
    hg::appendPositionAndState(g, kHoldPosM, frames);
    hg::appendCommit(g.handle(), frames);
}

} // namespace our
} // namespace cp

#endif
