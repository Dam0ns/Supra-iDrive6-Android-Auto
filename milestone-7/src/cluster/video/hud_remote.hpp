// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// The HUD on command, for visual work in the parked car (docs/hud-remote.md): over SSH a few words go into
// kRemoteFile, nbt-aad takes them within a fifth of a second and answers in kRemoteStatus. They can put up a made-up
// maneuver or alert, a PNG, and in BMW's own guidance graph (below the HUD's orange line) an arrow with distance, road
// and lanes. Settings > HUD > Debug > Tests > "HUD control over SSH" (hud-menu.conf `remote`) switches it on; off by default.
//
// Only while the car stands in P (demo::CarStands), for `time` seconds, and it ends by itself when the car moves, for
// nothing on such a picture says that it is made up.
//
// The words are "key = value", separated by ';' or line ends, and add to what is up already; `reset` starts anew, `off`
// ends it. RemoteCommand reads them, RemoteBmw makes the frames for the cluster. No I/O here: test_hud_remote.cpp.
#pragma once
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>
#include "cluster/j29_graph.hpp"
#include "cluster/nav_msg.hpp"
#include "hud_options.hpp"
#include "nav_vector.hpp"
#include "native/presentation.hpp"
#include "protocol.hpp"

namespace aa_cluster {
namespace remote {

static const char* const kRemoteFile = "/tmp/aa-hud-remote";
static const char* const kRemoteStatus = "/tmp/aa-hud-remote.status";
enum { RemoteMaxText = 2048, RemoteMaxImage = 256 * 1024, RemoteDefaultS = 120, RemoteMaxS = 900, RemoteLooks = 24, BmwTextMax = 63 };

struct TurnName { const char* name; uint8_t type; };   // Android Auto's Maneuver TYPE_*
inline const TurnName* turn_names(unsigned& n) {
    static const TurnName k[] = {
        {"straight", 36}, {"left", 7}, {"right", 8}, {"slight_left", 5}, {"slight_right", 6}, {"sharp_left", 9},
        {"sharp_right", 10}, {"uturn_left", 11}, {"uturn_right", 12}, {"keep_left", 3}, {"keep_right", 4},
        {"ramp_left", 15}, {"ramp_right", 16}, {"exit_left", 23}, {"exit_right", 24}, {"fork_left", 25},
        {"fork_right", 26}, {"merge_left", 27}, {"merge_right", 28}, {"roundabout", 35}, {"roundabout_cw", 33},
        {"destination", 39}};
    n = sizeof(k) / sizeof(k[0]);
    return k;
}
// A name, or the type's number.
inline bool turn_type(const char* v, uint8_t& type) {
    unsigned n;
    const TurnName* const k = turn_names(n);
    for (unsigned i = 0; i < n; ++i) if (!strcmp(v, k[i].name)) { type = k[i].type; return true; }
    long x;
    if (!hud::hud_parse_long(v, 0, 60, x)) return false;
    type = uint8_t(x);
    return true;
}

// "200 m", "1,2 km": the figures as written, Android Auto's unit, metres.
inline bool distance_of(const char* v, char* figures, unsigned size, uint8_t& unit, int32_t& metres) {
    static const struct { const char* name; uint8_t aa; float m; } k[] = {
        {"m", 1, 1}, {"km", 3, 1000}, {"mi", 5, 1609.344f}, {"ft", 6, 0.3048f}, {"yd", 7, 0.9144f}};
    char number[NavDistTextMax + 1];
    unsigned n = 0;
    for (; *v && (isdigit((unsigned char)*v) || *v == '.' || *v == ',') && n < NavDistTextMax; ++v) number[n++] = *v;
    number[n] = 0;
    if (!n || n >= size || !isdigit((unsigned char)number[0])) return false;
    while (*v == ' ') ++v;
    memcpy(figures, number, n + 1);
    if (char* comma = strchr(number, ',')) *comma = '.';
    char* end = 0;
    const double x = strtod(number, &end);
    if (*end) return false;
    for (size_t i = 0; i < sizeof(k) / sizeof(k[0]); ++i) {
        if (strcmp(*v ? v : "m", k[i].name)) continue;
        const double m = x * k[i].m;
        if (m > 9999000.0) return false;
        unit = k[i].aa;
        metres = int32_t(m + 0.5);
        return true;
    }
    return false;
}

// "left straight+right* right": per lane its directions, * = the one to take.
inline bool lanes_of(const char* v, NavVectorFields& f) {
    static const char* const kShapes[] = {"", "straight", "slight_left", "slight_right", "left", "right", "sharp_left", "sharp_right", "uturn_left", "uturn_right"};
    f.lanes = 0;
    if (!strcmp(v, "off")) return true;
    while (*v) {
        while (*v == ' ') ++v;
        if (!*v) break;
        if (f.lanes >= NavMaxLanes) return false;
        NavLane& lane = f.lane[f.lanes];
        lane.count = 0;
        for (;;) {
            const size_t n = strcspn(v, "+* ");
            int shape = 0;
            for (int s = 1; s < 10; ++s) if (strlen(kShapes[s]) == n && !strncmp(kShapes[s], v, n)) shape = s;
            if (!shape || lane.count >= NavMaxDirections) return false;
            v += n;
            lane.shape[lane.count] = uint8_t(shape);
            lane.highlighted[lane.count++] = *v == '*';
            if (*v == '*') ++v;
            if (*v != '+') break;
            ++v;
        }
        if (*v && *v != ' ') return false;
        ++f.lanes;
    }
    return f.lanes > 0;
}

struct RemoteCommand {
    NavVectorFields f;
    bool page;               // our picture is made up (or an image)
    char image[128];         // a PNG (or JPEG) of at most 277 x 160 instead of the page, "" = none
    unsigned seconds;
    unsigned looks;          // hud-vector.conf's keys on top of the settings in use
    char look[RemoteLooks][2][40];
    bool bmw;                // the car's own graph is ours to fill
    int bmw_direction;       // the cluster's own code (nav_msg.hpp kombiDirection), 0 = no arrow
    char bmw_road[BmwTextMax + 1], bmw_dist[NavDistTextMax + 1];
    int bmw_unit, bmw_bar;   // the cluster's; bar: %, 255 = none
    NavVectorFields bmw_lanes;   // only its lanes
    bool hide;               // take our picture out of the graph while this is up
    char error[80];

    RemoteCommand() { clear(); }
    void clear() {
        nav_clear(f);
        page = bmw = hide = false;
        image[0] = bmw_road[0] = bmw_dist[0] = error[0] = 0;
        seconds = RemoteDefaultS;
        looks = 0;
        bmw_direction = 0;
        bmw_unit = -1;
        bmw_bar = 255;
        nav_clear(bmw_lanes);
    }
    bool nothing() const { return !page && !image[0] && !bmw && !looks; }

    enum Result { Bad, Taken, Off };
    // Bad: `error` says what, and nothing of the text counts.
    Result read(const char* text) {
        RemoteCommand next(*this);
        next.error[0] = error[0] = 0;
        char buf[RemoteMaxText + 1];
        snprintf(buf, sizeof(buf), "%s", text);
        for (char* p = buf; *p;) {
            char *b = p, *e = p + strcspn(p, ";\n");
            p = *e ? e + 1 : e;
            hud::hud_trim(b, e);
            *e = 0;
            if (!*b || *b == '#') continue;
            if (!strcmp(b, "off")) return Off;
            if (!strcmp(b, "reset")) { next.clear(); continue; }
            char* const eq = strchr(b, '=');
            char *ke = eq ? eq : e, *vb = eq ? eq + 1 : e;
            hud::hud_trim(b, ke);
            hud::hud_trim(vb, e);
            *ke = 0;
            if (!eq || !next.key(b, vb)) {
                snprintf(error, sizeof(error), "'%.24s' not understood: %.32s", b, eq ? vb : "no '='");
                return Bad;
            }
        }
        *this = next;
        return Taken;
    }

    // The page as it goes to the player: made up, with the look in use and this command's on top.
    void fields(const hud::HudProfile& look_now, NavVectorFields& out) const {
        hud::HudProfile p = look_now;
        for (unsigned i = 0; i < looks; ++i) hud::hud_profile_key(p, look[i][0], look[i][1]);
        out = f;
        out.has_style = true;
        out.style = p.style;
        out.style.text &= uint8_t(~(TextVideoIcon | TextRingPhone));   // no phone's icon: all of it is drawn
    }

private:
    static bool text(char* to, unsigned max, const char* v) { nav_set_text(to, max, v); return true; }
    static bool tenths(int16_t& to, const char* v, long low, long high) {
        long n;
        if (!hud::hud_parse_long(v, low, high, n)) return false;
        to = int16_t(n * 10);
        return true;
    }
    bool set_look(const char* k, const char* v) {
        hud::HudProfile probe;
        memset(&probe, 0, sizeof(probe));
        if (strlen(k) >= sizeof(look[0][0]) || strlen(v) >= sizeof(look[0][1]) || !hud::hud_profile_key(probe, k, v)) return false;
        unsigned i = 0;
        while (i < looks && strcmp(look[i][0], k)) ++i;
        if (i >= RemoteLooks) return false;
        if (i == looks) ++looks;
        snprintf(look[i][0], sizeof(look[i][0]), "%s", k);
        snprintf(look[i][1], sizeof(look[i][1]), "%s", v);
        return true;
    }
    bool key(const char* k, const char* v) {
        long n;
        if (!strcmp(k, "time")) {
            if (!hud::hud_parse_long(v, 5, RemoteMaxS, n)) return false;
            seconds = unsigned(n);
            return true;
        }
        if (!strcmp(k, "bmw") || !strncmp(k, "bmw.", 4)) return bmw_key(k[3] ? k + 4 : "", v);
        if (!strcmp(k, "ours")) {
            if (strcmp(v, "on") && strcmp(v, "hide")) return false;
            hide = v[0] == 'h';
            if (hide) bmw = true;
            return true;
        }
        if (!strcmp(k, "grid") || !strcmp(k, "mark") || !strcmp(k, "layout") || strchr(k, '.')) return set_look(!strncmp(k, "look.", 5) ? k + 5 : k, v);
        if (!strcmp(k, "image")) {
            if (!strcmp(v, "off")) { image[0] = 0; return true; }
            if (v[0] != '/' || strlen(v) >= sizeof(image)) return false;
            snprintf(image, sizeof(image), "%s", v);
            return true;
        }
        if (!page_key(k, v)) return false;
        page = true;
        image[0] = 0;
        return true;
    }
    void route() { f.idle_view = IdleNone; f.flags |= FlagGuidance; }
    bool page_key(const char* k, const char* v) {
        long n;
        if (!strcmp(k, "page")) {
            f.flags &= uint8_t(~(FlagGuidance | FlagCruise));
            f.idle_view = IdleNone;
            if (!strcmp(v, "empty")) f.idle_view = IdleQuiet;
            else if (!strcmp(v, "info")) f.idle_view = IdleInfo;
            else if (!strcmp(v, "ice")) f.idle_view = IdleIce;
            else if (!strcmp(v, "track")) f.idle_view = IdleTrack;
            else if (!strcmp(v, "route")) f.flags |= FlagGuidance;
            else if (!strcmp(v, "card")) f.flags |= FlagGuidance | FlagCruise;
            else return !strcmp(v, "alert");
            return true;
        }
        if (!strcmp(k, "turn")) { route(); return turn_type(v, f.aa_type); }
        if (!strcmp(k, "exit")) {
            if (!hud::hud_parse_long(v, 0, 19, n)) return false;
            f.exit_number = uint8_t(n);
            f.flags = uint8_t(n ? f.flags | FlagExitNumber : f.flags & ~FlagExitNumber);
            return true;
        }
        if (!strcmp(k, "angle")) {
            if (!hud::hud_parse_long(v, 0, 360, n)) return false;
            f.exit_angle = int16_t(n);
            f.flags = uint8_t(n ? f.flags | FlagExitAngle : f.flags & ~FlagExitAngle);
            return true;
        }
        if (!strcmp(k, "dist")) {
            route();
            f.flags |= FlagStepMetres;
            return distance_of(v, f.dist_text, sizeof(f.dist_text), f.aa_unit, f.step_m);
        }
        if (!strcmp(k, "road")) { route(); return text(f.road, NavTextMax, v); }
        if (!strcmp(k, "address")) return text(f.address, NavTextMax, v);
        if (!strcmp(k, "title")) return text(f.title, NavTextMax, v);
        if (!strcmp(k, "artist")) return text(f.idle_artist, NavTextMax, v);
        if (!strcmp(k, "next")) return !strcmp(v, "off") ? (f.next_type = 0, true) : turn_type(v, f.next_type);
        if (!strcmp(k, "arrive")) return text(f.eta, NavDistTextMax, v);
        if (!strcmp(k, "minutes")) {
            if (!hud::hud_parse_long(v, 0, 5999, n)) return false;
            f.dest_s = int32_t(n * 60);
            return true;
        }
        if (!strcmp(k, "to_go")) {
            f.flags2 |= Flag2DestMetres;
            return distance_of(v, f.dest_text, sizeof(f.dest_text), f.dest_unit, f.dest_m);
        }
        if (!strcmp(k, "lanes")) { route(); return lanes_of(v, f); }
        if (!strcmp(k, "dot")) {
            f.status_dot = uint8_t(!strcmp(v, "cold") ? DotCold : !strcmp(v, "yellow") ? DotYellow : !strcmp(v, "green") ? DotGreen : DotNone);
            return f.status_dot || !strcmp(v, "off");
        }
        if (!strcmp(k, "dpf")) {
            f.status_flags &= uint8_t(~(StatusRegen | StatusRegenDone | StatusRegenSoon));
            if (!strcmp(v, "off")) return true;
            if (!strcmp(v, "ok")) { f.status_flags |= StatusRegenDone; return true; }
            char* rest = 0;
            const long full = strtol(v, &rest, 10);
            if (rest != v && !strcmp(rest, "%")) {
                if (full < 0 || full > 100) return false;
                f.status_flags |= StatusRegenSoon;
                f.status_load = uint8_t(full);
                return true;
            }
            f.status_flags |= StatusRegen;
            return tenths(f.status_egt, v, 0, 1200);
        }
        if (!strcmp(k, "hot_oil") || !strcmp(k, "hot_coolant")) {
            const uint8_t bit = k[4] == 'o' ? StatusHotOil : StatusHotCoolant;
            f.status_flags &= uint8_t(~bit);
            if (!strcmp(v, "off")) return true;
            f.status_flags |= bit;
            return tenths(f.status_hot, v, 0, 200);
        }
        if (!strcmp(k, "oil")) return tenths(f.oil, v, -50, 200);
        if (!strcmp(k, "coolant")) return tenths(f.coolant, v, -50, 200);
        if (!strcmp(k, "outside")) return tenths(f.outside, v, -50, 60);
        return alert_key(k, v);
    }
    bool alert_key(const char* k, const char* v) {
        static const char* const kTypes[AlertTypes] = {"other", "police", "unmarked", "camera", "red_light", "average", "accident", "roadwork", "hazard"};
        long n;
        if (!strcmp(k, "alert")) {
            f.alert_state = AlertNone;
            if (!strcmp(v, "off")) return true;
            for (int i = 0; i < AlertTypes; ++i) {
                if (strcmp(v, kTypes[i])) continue;
                f.alert_type = uint8_t(i);
                f.alert_state = uint8_t(i == AlertAverageSpeed && f.alert_avg ? AlertSection : AlertAhead);
                return true;
            }
            return false;
        }
        if (!strcmp(k, "alert_dist")) {
            char figures[NavDistTextMax + 1];
            uint8_t unit;
            return distance_of(v, figures, sizeof(figures), unit, f.alert_m);
        }
        if (!strcmp(k, "alert_limit") || !strcmp(k, "alert_avg")) {
            if (!hud::hud_parse_long(v, 0, 250, n)) return false;
            (k[6] == 'l' ? f.alert_limit : f.alert_avg) = uint16_t(n);
            if (f.alert_type == AlertAverageSpeed && f.alert_state) f.alert_state = uint8_t(f.alert_avg ? AlertSection : AlertAhead);
            return true;
        }
        if (!strcmp(k, "alert_text")) return text(f.alert_text, NavAlertTextMax, v);
        if (!strcmp(k, "alert_age")) return text(f.alert_age, NavAlertAgeMax, v);
        if (!strcmp(k, "alert_plate")) return text(f.alert_plate, NavAlertPlateMax, v);
        if (!strcmp(k, "alert_dir")) {   // eighths of a turn clockwise
            if (!hud::hud_parse_long(v, 0, 7, n)) return false;
            f.alert_flags = uint8_t((f.alert_flags & 15) | n << AlertDirShift);
            return true;
        }
        if (!strcmp(k, "alert_small")) {
            bool on;
            if (!hud::hud_parse_bool(v, on)) return false;
            f.alert_flags = uint8_t(on ? f.alert_flags | AlertFolded : f.alert_flags & ~AlertFolded);
            return true;
        }
        return false;
    }
    bool bmw_key(const char* k, const char* v) {
        long n;
        bmw = true;
        if (!*k) {
            if (!strcmp(v, "off")) {
                bmw = hide = false;
                bmw_direction = 0;
                bmw_road[0] = bmw_dist[0] = 0;
                bmw_bar = 255;
                bmw_lanes.lanes = 0;
                return true;
            }
            uint8_t type;
            if (hud::hud_parse_long(v, 0, 255, n)) bmw_direction = int(n);   // the cluster's own code
            else if (turn_type(v, type)) bmw_direction = nbt::kombinav::kombiDirection(type);
            else return false;
            return true;
        }
        if (!strcmp(k, "road")) return text(bmw_road, BmwTextMax, v);
        if (!strcmp(k, "dist")) {
            uint8_t unit;
            int32_t metres;
            if (!distance_of(v, bmw_dist, sizeof(bmw_dist), unit, metres)) return false;
            bmw_unit = nbt::kombinav::kombiUnit(unit);
            return true;
        }
        if (!strcmp(k, "bar")) {
            if (!strcmp(v, "off")) { bmw_bar = 255; return true; }
            if (!hud::hud_parse_long(v, 0, 100, n)) return false;
            bmw_bar = int(n);
            return true;
        }
        if (!strcmp(k, "lanes")) {
            nbt::kombinav::KombiLanes ignored;
            return lanes_of(v, bmw_lanes) && (!bmw_lanes.lanes || kombi_lanes(ignored));
        }
        return false;
    }

public:
    bool kombi_lanes(nbt::kombinav::KombiLanes& out) const {
        nbt::kombinav::NavView view;
        for (unsigned i = 0; i < bmw_lanes.lanes; ++i) {
            nbt::kombinav::AaLane lane;
            for (unsigned d = 0; d < bmw_lanes.lane[i].count; ++d)
                lane.push_back(nbt::kombinav::LaneDirection(bmw_lanes.lane[i].shape[d], bmw_lanes.lane[i].highlighted[d]));
            view.lanes.push_back(lane);
        }
        return nbt::kombinav::kombiLanes(view, out);
    }
};

// ---- to the player (protocol.hpp Remote) ---------------------------------------------------------------------------

typedef std::vector<uint8_t> Bytes;
inline void remote_header(Bytes& out, RemoteWhat what) {
    out.assign(RemoteHeaderSize, 0);
    out[0] = 1;
    out[1] = uint8_t(what);
}

// The frames of one update of the cluster's graph: the captured maneuver block with this command's arrow and texts;
// what the command leaves out is taken out, not left as captured. False: the template is not as expected.
inline bool bmw_frames(const RemoteCommand& c, bool on, Bytes& out) {
    namespace kn = nbt::kombinav;
    const kn::Graph graph(0, on ? c.bmw_bar : 255);   // the player puts its own handle in
    const std::string road(on ? c.bmw_road : ""), dist(on ? c.bmw_dist : "");
    kn::KombiLanes lanes;
    if (on && c.bmw_lanes.lanes && !c.kombi_lanes(lanes)) return false;
    std::vector<kn::Frame> frames, where;
    if (!graph.maneuver(on ? c.bmw_direction : 0, road, dist, c.bmw_unit, frames, &lanes)) return false;
    double at;
    if (!lanes.empty() && graph.feedPosition(false, 0, at) && graph.position(at, where)) frames.push_back(where[0]);
    for (size_t i = 0; i < frames.size(); ++i) {
        kn::Bytes& b = frames[i].body;
        const bool is_road = frames[i].method == 3;
        unsigned size = unsigned(b.size());
        if ((is_road ? road.empty() : dist.empty()) && !kombi::pip::detail::clearNavigationLabels(frames[i].method, &b[0], size)) return false;
        b.resize(size);
        kombi::pip::detail::attachPip(frames[i].method, &b[0], size);   // the capture itself names no picture
        if (on && c.hide && kombi::pip::detail::isPipReference(frames[i].method, &b[0], size)) kn::putU32(b, 35, kombi::pip::detail::NoResourceId);
        const size_t o = out.size();
        out.resize(o + 4);
        card_put16(&out[o], frames[i].method);
        card_put16(&out[o + 2], size);
        out.insert(out.end(), b.begin(), b.end());
    }
    return true;
}
// Both the update and the one that takes it back, so that the player can do that alone.
inline bool bmw_payload(const RemoteCommand& c, Bytes& out) {
    Bytes now, back;
    if (!bmw_frames(c, c.bmw, now) || !bmw_frames(c, false, back) || back.size() > RemoteMaxBack) return false;
    remote_header(out, RemoteBmw);
    put32(&out[4], uint32_t(now.size()));
    out.insert(out.end(), now.begin(), now.end());
    out.insert(out.end(), back.begin(), back.end());
    return true;
}
// Of such an update with lanes only the last frame, the route position (0x11): the car checks on each one whether the lanes
// are to be shown (j29_graph.hpp). False: there is none in it.
inline bool bmw_position_only(Bytes& b) {
    if (b.size() < RemoteHeaderSize || b[1] != RemoteBmw) return false;
    const size_t end = RemoteHeaderSize + be32(&b[4]);
    size_t last = RemoteHeaderSize;
    for (size_t o = last; o + 4 <= end && end <= b.size(); o += 4 + card_be16(&b[o + 2])) last = o;
    if (end > b.size() || last + 4 + 9 > end || card_be16(&b[last]) != 9 || b[last + 4 + 8] != 17) return false;
    b.erase(b.begin() + RemoteHeaderSize, b.begin() + last);
    put32(&b[4], uint32_t(end - last));
    return true;
}

} // namespace remote
} // namespace aa_cluster
