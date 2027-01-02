// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// The NavVector packet (protocol.hpp kind NavVector): the next maneuver as data, for kombi-player's vector HUD
// (hud_renderer.hpp) instead of the phone's cluster video. nbt-aad builds it from Android Auto's navigation status
// (channel 10, cluster/nav_msg.hpp NavView) while NBT_KOMBI_HUD_VECTOR is on and the picture belongs to navigation
// (picture_priority.hpp); the player draws it. Same owner rules as the media card and the temperatures page.
//
// Payload, big-endian, version 1:
//   0  u8   version (1)
//   1  u8   flags (Flag* below)
//   2  u16  fixed header size (>= NavFixedSize): fields a later version appends before the strings are skipped
//   4  u32  step sequence (NavView::step_seq: changes with every new step body)
//   8  u8   Android Auto maneuver type (NavigationStep.Maneuver.Type)
//   9  u8   Android Auto distance unit (1 m, 2/3 km, 4/5 mi, 6 ft, 7 yd, 0 unknown)
//  10  u8   roundabout exit number (FlagExitNumber)
//  11  u8   lane count (<= NavMaxLanes)
//  12  i16  roundabout exit angle, degrees 1..360 (FlagExitAngle)
//  14  u8   which Android Auto messages the step came from (NavApi*: 1 NavigationState, 2 the older NextTurnEvent)
//  15  u8   0
//  16  i32  metres to the maneuver (FlagStepMetres)
//  20  i32  seconds to the maneuver (FlagStepSeconds)
//  24  i32  metres to the destination (FlagDestMetres in flags2)
//  28  3 x i16  oil, coolant, outside: tenths of a degree C, -32768 = none (the cruise card)
//  34  u8   road name bytes (<= NavTextMax)
//  35  u8   distance text bytes (<= NavDistTextMax): the phone's own display value, e.g. "0.3" or "600"
//  36  u8   media title bytes (<= NavTextMax): the cruise card's track
//  37  u8   flags2 (Flag2* below)
//  38  u16  extension bytes (the TLV block at the end)
//  40  road, distance text, title (UTF-8, never cut inside a character)
//      lanes: per lane u8 direction count (<= NavMaxDirections), then per direction u8 (shape << 1 | highlighted)
//      extensions: TLVs of u8 type, u8 0, u16 length, value; unknown types are skipped by their length
//
// Extension Junction (Stage 5 geometry from an external source, geometry_feed.hpp; never sent by Stage 1):
//   u8 source (GeometryAaOnly / GeometryExternal), u8 confidence 0..100, u8 kind (Junction*), u8 arm count (<= 8),
//   u32 step sequence it was made for, u32 age in ms when sent,
//   per arm: i16 heading (degrees, 0 up, clockwise on screen, the entry at 180), u8 role (Arm*), u8 point count
//   (<= NavMaxArmPoints), points as i8 x, i8 y (-127..127 around the junction's centre, y down).
// Extension Places (NavStyle::place, grid): u8 grid (bit 0) and mark (the other bits), u8 count, per element not in its usual place u8 Place, i16 x, i16 y, u16 size %.
// Extension Shields: u8 count (<= NavMaxShields), per shield u8 length (<= NavShieldMax) + bytes (road refs: "S8").
// Extension Style (how to draw it, hud_options.hpp; no Style = nav_style_default()):
//   u8 show (Show*), u8 cruise (Cruise*), u8 background alpha, u8 line width % (StyleLineMin..Max), u8 road text
//   size % (StyleTextMin..Max), u8 roundabout entry length (design units, 0..StyleEntryMax), u16 bar range metres
//   (StyleBarMin..Max), 3 x RGB primary, accent, muted, u8 text options (Text*), u8 label bytes (<= NavLabelMax) + label (the profile's name),
//   then u8 maneuver icon size % (StyleIconMin..Max), u8 the bottom line's baseline (StyleRoadYMin..Max of 160); a
//   sender without these two gets their defaults, then RGB the remaining time in a jam (likewise), then RGB cold and u8
//   oil warm / oil too hot / coolant too hot in C (likewise).
//   Bytes after those are skipped (a later version may append).
//
// Extension Route (the rest of the route; sent when any of it is known):
//   u8 RouteFlags, u8 next maneuver's type (0 = none), i16 its exit angle, u8 its exit number, u8 the destination
//   distance's unit, u16 the car's speed in cm/s (RouteSpeed), i32 seconds to the destination (0 = none), then three
//   strings, each u8 length + bytes: the destination's distance text, the arrival time, its address. Bytes after those
//   are skipped.
//
// Extension Status (the car, sent only when there is something to show; docs/hud-vector.md "Car status"):
//   u8 the warm-up dot (StatusDot), u8 StatusFlags, i16 exhaust temperature, i16 the oil or coolant that is too hot, both
//   in tenths of C (NavTempNone = none). Bytes after those are skipped.
//
// Extension Alert (a road alert from the phone, road_alert.hpp; sent only while there is one):
//   u8 AlertState, u8 AlertType, u8 the section's stage (0 = none), u8 AlertFlags, i32 metres (-1 = not known), u16 speed limit and
//   u16 average speed in km/h (0 = not known), u8 text bytes (<= NavAlertTextMax) + text, then u8 the speed in km/h that
//   still ends the section at the limit (0 or missing = none), then, only when one of them is there, three texts as u8 bytes
//   + text: an unmarked car's colour, its plate, and how old the report is ("3 min"). Bytes after those are skipped.
//
// Extension Idle (no destination set, hud_idle.hpp; sent only then): u8 IdleView, u8 artist bytes (<= NavTextMax) + the
//   artist. The temperatures and the title are the fixed part's. Bytes after those are skipped.
//
// A packet that breaks any bound is refused whole (parse_nav_vector false): the player logs it and keeps the
// picture it had, as for a bad Card. Pure data: tests/cluster_video/test_nav_vector.cpp.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>

namespace aa_cluster {

enum {
    NavVersion = 1,
    NavFixedSize = 40,
    NavTextMax = 159,
    NavDistTextMax = 15,
    NavMaxLanes = 16,
    NavMaxDirections = 4,
    NavMaxArms = 8,
    NavMaxArmPoints = 8,
    NavMaxShields = 4,
    NavShieldMax = 15,
    NavLabelMax = 15,
    RouteSize = 12,       // the Route extension's bytes before its strings
    MaxNavPayload = 4096
};
enum NavFlag {
    FlagGuidance = 1,      // Android Auto has a route up
    FlagCruise = 2,        // the next maneuver is far: show the cruise card (temperatures, track) instead
    FlagLeftTraffic = 4,   // left-hand traffic (roundabouts clockwise) when the maneuver type does not say
    FlagFahrenheit = 8,    // the cruise card's temperatures in F
    FlagStepMetres = 16,
    FlagStepSeconds = 32,
    FlagExitAngle = 64,
    FlagExitNumber = 128
};
enum NavFlag2 { Flag2DestMetres = 1 };
enum NavExtension { ExtJunction = 1, ExtShields = 2, ExtLanesReserved = 3, ExtStyle = 4, ExtRoute = 5, ExtStatus = 6, ExtAlert = 7, ExtIdle = 8, ExtPlaces = 9, ExtParts = 10 };
enum IdleView { IdleNone = 0, IdleQuiet, IdleIce, IdleTrack, IdleInfo, IdleViews };   // the page without a destination
enum StatusDot { DotNone = 0, DotCold, DotYellow, DotGreen };   // car/car_status.hpp WarmDot
enum StatusFlag { StatusRegen = 1, StatusHotOil = 2, StatusHotCoolant = 4, StatusRegenDone = 8, StatusRegenSoon = 16 };   // Regen: the particulate filter is being burned clean; Done: it has just finished; Soon: it is nearly full (status_load)
enum { StatusSize = 7 };
enum AlertState { AlertNone = 0, AlertAhead, AlertSection };   // Section: inside an average speed section
enum AlertType {
    AlertOther = 0, AlertPolice, AlertUnmarked, AlertSpeedCamera, AlertRedLight, AlertAverageSpeed, AlertAccident,
    AlertRoadwork, AlertHazard, AlertTypes
};
enum AlertFlags {
    AlertFolded = 1,      // small, beside the road name
    AlertLevelShift = 1,  // two bits: AlertLevel
    AlertLevelMask = 6,
    AlertDim = 8,         // an old or doubtful report: at half the brightness
    AlertDirShift = 4     // the high bits: where it lies, 1..7 eighths of a turn clockwise; 0 = ahead or not known
};
enum AlertLevel { LevelNone = 0, LevelCalm, LevelOver, LevelFast };   // speed against the limit (alert_speed.hpp); None: not known
enum { AlertSize = 12, NavAlertTextMax = 31, NavAlertColourMax = 23, NavAlertPlateMax = 15, NavAlertAgeMax = 7 };   // the Alert extension's bytes before its text length
enum NavRouteFlag {
    RouteSpeed = 1,
    RouteHeld = 2,        // the car is in this roundabout and the phone already shows the next maneuver (roundabout_hold.hpp)
    RouteNear = 4,        // the approach bar's page, until the next maneuver (hud_settings.hpp BarRange)
    RouteWaits = 8        // a new maneuver, its distance not known yet (step_distance.hpp)
};
enum NavApi { NavApiUnknown = 0, NavApiState = 1, NavApiLegacy = 2 };
enum NavShow {
    ShowLanes = 1,        // the phone's lanes
    ShowBar = 2,          // the approach bar
    ShowRoad = 4,         // the road name
    ShowExitNumber = 8,   // a roundabout's exit number inside the ring
    ShowOtherExits = 16,  // grey stubs where a roundabout's other exits are
    ShowUnit = 32,        // the distance's unit beside the figures
    ShowDebug = 64,       // the raw Android Auto fields instead of the road name (Google Maps / Waze comparison)
    ShowLabel = 128       // the style's label (its profile name) in the corner
};
enum NavCruise {
    CruiseManeuver = 1, CruiseTemps = 2, CruiseTitle = 4, CruiseRoad = 8,   // the cruise card's parts
    // The maneuver page's newer parts (the show byte is full).
    PageRoute = 16,       // far from the maneuver: arrival, remaining distance and time instead of the bar
    PageNext = 32,        // the maneuver after this one
    PageShields = 64,     // road numbers as shields
    CruiseAuto = 128      // the cruise card only with a reason (hud_settings.hpp CruiseReason); it keeps the route's time then
};
enum NavText {
    TextAbbreviate = 1,   // a road name that does not fit: Polish abbreviations first ("Aleja" -> "Al."), then smaller
    TextComma = 2,        // a decimal comma in distances ("1,2 km")
    TextPolish = 4,       // the cruise card's labels in Polish
    TextVideoIcon = 8,    // the maneuver icon from the phone's map (HUD beta, banner_icon.hpp): video frames keep coming
    TextEta = 16,         // with TextVideoIcon: the remaining time from the map too, in its traffic colour
    TextFastCard = 32,    // with TextVideoIcon: the quicker search for the card (banner_icon.hpp CardReader); nothing drawn
    TextRingPhone = 64,   // with TextVideoIcon: the phone's roundabout as it is, white; else its way round in the accent colour
    TextRingDrawn = 128   // ... or the drawn one, when the exit's angle is known
};
enum NavParts {               // what the maneuver page shows beside the maneuver, each on its own
    PartTimeNear = 1,     // the remaining time near a maneuver too, not only far from it
    PartArrival = 2,      // far from it: the time of arrival
    PartRest = 4,         // ... and the distance left to the destination
    PartBarColour = 8,    // the bar in the accent colour; else in the text's
    PartLaneLines = 16,   // lines between the lanes
    PartAlertWord = 32,   // an alert's word ("Police") and age; an unmarked car's name always stays
    PartAlertFrame = 64,  // an alert ahead in a thin red frame, the road name below the bar meanwhile
    PartLargeDist = 128,  // a larger distance
    PartsUsual = PartTimeNear | PartArrival | PartRest | PartBarColour | PartLaneLines | PartAlertWord,
    PartsFramed = PartArrival | PartRest | PartAlertFrame | PartLargeDist   // chosen from pictures, 2026-12-29
};
enum {
    StyleSize = 18,       // the Style extension's bytes before its label length
    StyleTail = 11,       // ... and after the label
    StyleLineMin = 50, StyleLineMax = 200,
    StyleTextMin = 50, StyleTextMax = 150,
    StyleEntryMax = 25, StyleEntryDefault = 17,
    StyleBarMin = 50, StyleBarMax = 5000,
    StyleIconMin = 50, StyleIconMax = 120,
    // The car covers the lowest part of the 277 x 160 inset (its speed line), so the text stays well above it.
    StyleRoadYMin = 90, StyleRoadYMax = 152, StyleRoadYDefault = 118
};
enum GeometrySource { GeometryAaOnly = 0, GeometryExternal = 1 };
enum JunctionKind { JunctionNone = 0, JunctionRoundabout = 1, Junction25D = 2, JunctionMotorwaySplit = 3 };
enum ArmRole { ArmOther = 0, ArmEntry = 1, ArmExit = 2 };
static const int16_t NavTempNone = -32768;

struct NavArm {
    int16_t heading;
    uint8_t role, points;
    int8_t x[NavMaxArmPoints], y[NavMaxArmPoints];
};
struct NavJunction {
    bool present;
    uint8_t source, confidence, kind, arms;
    uint32_t step_seq, age_ms;
    NavArm arm[NavMaxArms];
};
struct NavLane {
    uint8_t count;
    uint8_t shape[NavMaxDirections];
    bool highlighted[NavMaxDirections];
};

struct NavRgb {
    uint8_t r, g, b;
};
// Where and how large each element is, against its usual place (hud-vector.conf "dist.x = 4", "dist.y = -3",
// "dist.size = 120"; the debug build's visual work). PlaceAll moves the whole picture.
enum Place {
    PlaceAll = 0, PlaceIcon, PlaceExit, PlaceDist, PlaceUnit, PlaceBar, PlaceRoute, PlaceLanes, PlaceNext, PlaceTime,
    PlaceStatus, PlaceShields, PlaceRoad, PlaceAddress, PlaceAlert, PlaceAlertSmall, PlaceAlertIcon, PlaceAlertDist,
    PlaceAlertSign, PlaceCruiseIcon, PlaceCruiseDist, PlaceCruiseTemps, PlaceCruiseLine, PlaceIdle, PlaceIdleLine,
    PlaceCount
};
inline const char* place_name(int id) {
    static const char* const kNames[PlaceCount] = {
        "all", "icon", "exit", "dist", "unit", "bar", "route", "lanes", "next", "time", "status", "shields", "road",
        "address", "alert", "alert_small", "alert_icon", "alert_dist", "alert_sign", "cruise_icon", "cruise_dist",
        "cruise_temps", "cruise_line", "idle", "idle_line"};
    return id >= 0 && id < PlaceCount ? kNames[id] : "";
}
enum { PlaceMoveMax = 277, PlaceSizeMin = 20, PlaceSizeMax = 300, PlaceBytes = 7 };
struct NavPlace {
    int16_t x, y;      // pixels of the 277 x 160 design, right and down
    uint16_t size;     // %
    bool usual() const { return !x && !y && size == 100; }
};
struct NavStyle {
    uint8_t show, cruise, alpha, line_pct, text_pct, entry;
    uint16_t bar_m;
    NavRgb primary, accent, muted;
    uint8_t text;
    char label[NavLabelMax + 1];
    uint8_t icon_pct, road_y;
    NavRgb jam;       // the remaining time when Google Maps writes it in red
    NavRgb cold;      // a cold engine: the dot and the temperatures; too hot is always red
    uint8_t warm_oil, hot_oil, hot_coolant;   // C
    uint8_t warm_gearbox;                     // C; for nbt-aad's dot only: not sent, the player draws nothing from it
    NavPlace place[PlaceCount];               // extension Places, sent only when something is not in its usual place
    bool grid;                                // likewise: lines and figures over the picture, to see what the car cuts off
    uint8_t parts;                            // NavParts, extension Parts, sent only when not PartsUsual
    uint8_t mark;                             // likewise: a small number in the corner, to name what is being compared; 0 = none
};
enum { StyleMarkMax = 99 };
// The look without a Style extension: everything shown, white with amber, opaque black background.
inline NavStyle nav_style_default() {
    NavStyle s;
    memset(&s, 0, sizeof(s));
    s.show = ShowLanes | ShowBar | ShowRoad | ShowExitNumber | ShowUnit;   // no ShowOtherExits: Android Auto does not say where they are
    s.cruise = CruiseManeuver | CruiseTemps | CruiseTitle | PageRoute | PageNext | PageShields | CruiseAuto;
    s.alpha = 255;
    s.line_pct = 100;
    s.text_pct = 100;
    s.entry = StyleEntryDefault;
    s.bar_m = 500;
    s.text = TextAbbreviate | TextEta | TextFastCard;
    s.icon_pct = 100;
    s.parts = PartsUsual;
    s.road_y = StyleRoadYDefault;
    const NavRgb primary = {255, 255, 255}, accent = {255, 166, 0}, muted = {96, 96, 96}, jam = {255, 80, 64}, cold = {90, 170, 255};
    s.jam = jam;
    s.cold = cold;
    s.warm_oil = 80;
    s.warm_gearbox = 40;
    s.hot_oil = 130;
    s.hot_coolant = 115;
    s.primary = primary;
    s.accent = accent;
    s.muted = muted;
    for (int i = 0; i < PlaceCount; ++i) s.place[i].size = 100;
    return s;
}
inline bool nav_style_valid(const NavStyle& s) {
    return s.line_pct >= StyleLineMin && s.line_pct <= StyleLineMax && s.text_pct >= StyleTextMin &&
           s.text_pct <= StyleTextMax && s.entry <= StyleEntryMax && s.bar_m >= StyleBarMin && s.bar_m <= StyleBarMax &&
           s.icon_pct >= StyleIconMin && s.icon_pct <= StyleIconMax && s.road_y >= StyleRoadYMin &&
           s.road_y <= StyleRoadYMax;
}
inline unsigned nav_places(const NavStyle& s) {   // how many are not in their usual place
    unsigned n = 0;
    for (int i = 0; i < PlaceCount; ++i) n += !s.place[i].usual();
    return n;
}
inline bool nav_same_style(const NavStyle& a, const NavStyle& b) {
    return a.show == b.show && a.cruise == b.cruise && a.alpha == b.alpha && a.line_pct == b.line_pct &&
           a.text_pct == b.text_pct && a.entry == b.entry && a.bar_m == b.bar_m && a.text == b.text && a.icon_pct == b.icon_pct && a.road_y == b.road_y &&
           !memcmp(&a.jam, &b.jam, sizeof(NavRgb)) && !memcmp(&a.cold, &b.cold, sizeof(NavRgb)) &&
           a.warm_oil == b.warm_oil && a.hot_oil == b.hot_oil && a.hot_coolant == b.hot_coolant &&
           !memcmp(&a.primary, &b.primary, sizeof(NavRgb)) && !memcmp(&a.accent, &b.accent, sizeof(NavRgb)) &&
           !memcmp(&a.muted, &b.muted, sizeof(NavRgb)) && !strcmp(a.label, b.label) && a.grid == b.grid && a.mark == b.mark && a.parts == b.parts &&
           !memcmp(a.place, b.place, sizeof(a.place));
}

struct NavVectorFields {
    uint8_t flags, flags2;
    uint32_t step_seq;
    uint32_t step_key;   // the same for every change of this step's lanes (NavMessages::step_pos_seq); nbt-aad only, not sent
    uint8_t aa_type, aa_unit, exit_number, lanes, aa_api;
    int16_t exit_angle;
    int32_t step_m, step_s, dest_m;
    int16_t oil, coolant, outside;
    char road[NavTextMax + 1], dist_text[NavDistTextMax + 1], title[NavTextMax + 1];
    NavLane lane[NavMaxLanes];
    NavJunction junction;
    uint8_t shields;
    char shield[NavMaxShields][NavShieldMax + 1];
    uint8_t route_flags, next_type, next_number, dest_unit;
    int16_t next_angle;
    uint16_t speed;   // cm/s, with RouteSpeed
    int32_t dest_s;   // 0 = not known
    char dest_text[NavDistTextMax + 1], eta[NavDistTextMax + 1], address[NavTextMax + 1];
    uint8_t status_dot, status_flags, status_load;   // load: %, for StatusRegenSoon
    int16_t status_egt, status_hot;
    uint8_t alert_state, alert_type, alert_stage, alert_flags;
    int32_t alert_m;
    uint16_t alert_limit, alert_avg;
    uint8_t alert_hint;   // km/h, 0 = none
    char alert_text[NavAlertTextMax + 1];
    char alert_car[NavAlertColourMax + 1], alert_plate[NavAlertPlateMax + 1];   // an unmarked car's colour and plate
    char alert_age[NavAlertAgeMax + 1];
    uint8_t idle_view;
    char idle_artist[NavTextMax + 1];
    bool has_style;   // false: draw with nav_style_default()
    NavStyle style;

    bool has(NavFlag f) const { return (flags & f) != 0; }
};

inline void nav_clear(NavVectorFields& f) {
    memset(&f, 0, sizeof(f));
    f.oil = f.coolant = f.outside = f.status_egt = f.status_hot = NavTempNone;
    f.alert_m = -1;
    f.style = nav_style_default();
}
// The style to draw with.
inline const NavStyle& nav_style_of(const NavVectorFields& f) {
    static const NavStyle kDefault = nav_style_default();
    return f.has_style ? f.style : kDefault;
}

inline unsigned nav_cap(unsigned v, unsigned max) { return v > max ? max : v; }
inline unsigned nav_put16(uint8_t* b, unsigned v) { b[0] = uint8_t(v >> 8); b[1] = uint8_t(v); return 2; }
inline unsigned nav_put32(uint8_t* b, uint32_t v) {
    b[0] = uint8_t(v >> 24); b[1] = uint8_t(v >> 16); b[2] = uint8_t(v >> 8); b[3] = uint8_t(v);
    return 4;
}
inline unsigned nav_be16(const uint8_t* b) { return unsigned(b[0]) << 8 | b[1]; }
inline uint32_t nav_be32(const uint8_t* b) {
    return uint32_t(b[0]) << 24 | uint32_t(b[1]) << 16 | uint32_t(b[2]) << 8 | b[3];
}

// Bytes of s that fit max, never cutting a UTF-8 character in half.
inline unsigned nav_text_len(const char* s, unsigned max) {
    unsigned n = 0;
    while (s && s[n] && n < max) ++n;
    while (n && s[n] && (uint8_t(s[n]) & 0xC0) == 0x80) --n;
    return n;
}

// Copies src into dst (room for max bytes and the terminator), cut at a character.
inline void nav_set_text(char* dst, unsigned max, const char* src) {
    const unsigned n = nav_text_len(src, max);
    memcpy(dst, src, n);
    dst[n] = 0;
}

inline bool nav_has_route(const NavVectorFields& f) {
    return f.route_flags || f.next_type || f.dest_s || f.dest_text[0] || f.eta[0] || f.address[0];
}

inline bool nav_has_status(const NavVectorFields& f) { return f.status_dot || f.status_flags; }

// How close the maneuver is: far, get ready (within range_m, the bar's length), now (about to turn: the last 40 m, or
// 4 s by the phone's estimate or the car's speed). Without a distance: far.
enum NavUrgency { UrgencyFar = 0, UrgencyPrepare, UrgencyNow };
inline NavUrgency nav_urgency(const NavVectorFields& f, int range_m) {
    enum { NowM = 40, NowS = 4, NowMaxM = 200 };   // NowMaxM: a wrong estimate far out does not count
    if (!f.has(FlagStepMetres)) return UrgencyFar;
    if (f.step_m < NowM) return UrgencyNow;
    if (f.step_m <= NowMaxM) {
        if (f.has(FlagStepSeconds) && f.step_s <= NowS) return UrgencyNow;
        if ((f.route_flags & RouteSpeed) && int64_t(f.step_m) * 100 <= int64_t(f.speed) * NowS) return UrgencyNow;
    }
    return f.step_m <= range_m ? UrgencyPrepare : UrgencyFar;
}

// Encodes f into out (capacity bytes). Strings longer than their limit are cut at a character; lanes, arms and
// shields beyond their limits are dropped. Returns the payload length, 0 if it does not fit.
inline unsigned nav_vector_payload(uint8_t* out, unsigned capacity, const NavVectorFields& f) {
    const unsigned road = nav_text_len(f.road, NavTextMax), dist = nav_text_len(f.dist_text, NavDistTextMax),
                   title = nav_text_len(f.title, NavTextMax);
    const unsigned lanes = nav_cap(f.lanes, NavMaxLanes);
    unsigned lane_bytes = 0;
    for (unsigned i = 0; i < lanes; ++i)
        lane_bytes += 1 + nav_cap(f.lane[i].count, NavMaxDirections);
    unsigned ext = 0;
    const unsigned arms = nav_cap(f.junction.arms, NavMaxArms);
    if (f.junction.present) {
        ext += 4 + 12;
        for (unsigned a = 0; a < arms; ++a)
            ext += 4 + 2 * nav_cap(f.junction.arm[a].points, NavMaxArmPoints);
    }
    const unsigned shields = nav_cap(f.shields, NavMaxShields);
    if (shields) {
        ext += 4 + 1;
        for (unsigned s = 0; s < shields; ++s) ext += 1 + nav_text_len(f.shield[s], NavShieldMax);
    }
    const unsigned label = f.has_style ? nav_text_len(f.style.label, NavLabelMax) : 0;
    if (f.has_style) ext += 4 + StyleSize + 1 + label + StyleTail;
    const unsigned route_text[3] = {nav_text_len(f.dest_text, NavDistTextMax), nav_text_len(f.eta, NavDistTextMax),
                                    nav_text_len(f.address, NavTextMax)};
    const unsigned route_size = RouteSize + 3 + route_text[0] + route_text[1] + route_text[2];
    if (nav_has_route(f)) ext += 4 + route_size;
    if (nav_has_status(f)) ext += 4 + StatusSize;
    const unsigned alert_text = nav_text_len(f.alert_text, NavAlertTextMax);
    const unsigned alert_more[3] = {nav_text_len(f.alert_car, NavAlertColourMax), nav_text_len(f.alert_plate, NavAlertPlateMax),
                                    nav_text_len(f.alert_age, NavAlertAgeMax)};
    const unsigned alert_details = alert_more[0] + alert_more[1] + alert_more[2];
    const unsigned alert_size = AlertSize + 2 + alert_text + (alert_details ? 3 + alert_details : 0);
    if (f.alert_state) ext += 4 + alert_size;
    const unsigned artist = nav_text_len(f.idle_artist, NavTextMax);
    if (f.idle_view) ext += 4 + 2 + artist;
    const unsigned places = f.has_style ? nav_places(f.style) : 0;
    const bool has_places = places || (f.has_style && (f.style.grid || f.style.mark));
    if (has_places) ext += 4 + 2 + places * PlaceBytes;
    const bool has_parts = f.has_style && f.style.parts != PartsUsual;
    if (has_parts) ext += 4 + 1;
    const unsigned total = NavFixedSize + road + dist + title + lane_bytes + ext;
    if (total > capacity || total > MaxNavPayload) return 0;

    memset(out, 0, NavFixedSize);
    out[0] = NavVersion;
    out[1] = f.flags;
    nav_put16(out + 2, NavFixedSize);
    nav_put32(out + 4, f.step_seq);
    out[8] = f.aa_type;
    out[9] = f.aa_unit;
    out[10] = f.exit_number;
    out[11] = uint8_t(lanes);
    nav_put16(out + 12, uint16_t(f.exit_angle));
    out[14] = f.aa_api;
    nav_put32(out + 16, uint32_t(f.step_m));
    nav_put32(out + 20, uint32_t(f.step_s));
    nav_put32(out + 24, uint32_t(f.dest_m));
    nav_put16(out + 28, uint16_t(f.oil));
    nav_put16(out + 30, uint16_t(f.coolant));
    nav_put16(out + 32, uint16_t(f.outside));
    out[34] = uint8_t(road);
    out[35] = uint8_t(dist);
    out[36] = uint8_t(title);
    out[37] = f.flags2;
    nav_put16(out + 38, ext);
    unsigned o = NavFixedSize;
    memcpy(out + o, f.road, road); o += road;
    memcpy(out + o, f.dist_text, dist); o += dist;
    memcpy(out + o, f.title, title); o += title;
    for (unsigned i = 0; i < lanes; ++i) {
        const unsigned n = nav_cap(f.lane[i].count, NavMaxDirections);
        out[o++] = uint8_t(n);
        for (unsigned d = 0; d < n; ++d)
            out[o++] = uint8_t((f.lane[i].shape[d] & 0x7F) << 1 | (f.lane[i].highlighted[d] ? 1 : 0));
    }
    if (f.junction.present) {
        unsigned len = 12;
        for (unsigned a = 0; a < arms; ++a)
            len += 4 + 2 * nav_cap(f.junction.arm[a].points, NavMaxArmPoints);
        out[o++] = ExtJunction; out[o++] = 0; o += nav_put16(out + o, len);
        out[o++] = f.junction.source;
        out[o++] = f.junction.confidence;
        out[o++] = f.junction.kind;
        out[o++] = uint8_t(arms);
        o += nav_put32(out + o, f.junction.step_seq);
        o += nav_put32(out + o, f.junction.age_ms);
        for (unsigned a = 0; a < arms; ++a) {
            const NavArm& arm = f.junction.arm[a];
            const unsigned n = nav_cap(arm.points, NavMaxArmPoints);
            o += nav_put16(out + o, uint16_t(arm.heading));
            out[o++] = arm.role;
            out[o++] = uint8_t(n);
            for (unsigned p = 0; p < n; ++p) { out[o++] = uint8_t(arm.x[p]); out[o++] = uint8_t(arm.y[p]); }
        }
    }
    if (shields) {
        unsigned len = 1;
        for (unsigned s = 0; s < shields; ++s) len += 1 + nav_text_len(f.shield[s], NavShieldMax);
        out[o++] = ExtShields; out[o++] = 0; o += nav_put16(out + o, len);
        out[o++] = uint8_t(shields);
        for (unsigned s = 0; s < shields; ++s) {
            const unsigned n = nav_text_len(f.shield[s], NavShieldMax);
            out[o++] = uint8_t(n);
            memcpy(out + o, f.shield[s], n); o += n;
        }
    }
    if (f.has_style) {
        const NavStyle& st = f.style;
        out[o++] = ExtStyle; out[o++] = 0; o += nav_put16(out + o, StyleSize + 1 + label + StyleTail);
        out[o++] = st.show;
        out[o++] = st.cruise;
        out[o++] = st.alpha;
        out[o++] = st.line_pct;
        out[o++] = st.text_pct;
        out[o++] = st.entry;
        o += nav_put16(out + o, st.bar_m);
        const NavRgb* colours[3] = {&st.primary, &st.accent, &st.muted};
        for (int c = 0; c < 3; ++c) { out[o++] = colours[c]->r; out[o++] = colours[c]->g; out[o++] = colours[c]->b; }
        out[o++] = st.text;
        out[o++] = uint8_t(label);
        memcpy(out + o, st.label, label); o += label;
        out[o++] = st.icon_pct;
        out[o++] = st.road_y;
        out[o++] = st.jam.r; out[o++] = st.jam.g; out[o++] = st.jam.b;
        out[o++] = st.cold.r; out[o++] = st.cold.g; out[o++] = st.cold.b;
        out[o++] = st.warm_oil; out[o++] = st.hot_oil; out[o++] = st.hot_coolant;
    }
    if (nav_has_route(f)) {
        out[o++] = ExtRoute; out[o++] = 0; o += nav_put16(out + o, route_size);
        out[o++] = f.route_flags;
        out[o++] = f.next_type;
        o += nav_put16(out + o, uint16_t(f.next_angle));
        out[o++] = f.next_number;
        out[o++] = f.dest_unit;
        o += nav_put16(out + o, f.speed);
        o += nav_put32(out + o, uint32_t(f.dest_s));
        const char* const text[3] = {f.dest_text, f.eta, f.address};
        for (int i = 0; i < 3; ++i) {
            out[o++] = uint8_t(route_text[i]);
            memcpy(out + o, text[i], route_text[i]);
            o += route_text[i];
        }
    }
    if (nav_has_status(f)) {
        out[o++] = ExtStatus; out[o++] = 0; o += nav_put16(out + o, StatusSize);
        out[o++] = f.status_dot;
        out[o++] = f.status_flags;
        o += nav_put16(out + o, uint16_t(f.status_egt));
        o += nav_put16(out + o, uint16_t(f.status_hot));
        out[o++] = f.status_load;
    }
    if (f.alert_state) {
        out[o++] = ExtAlert; out[o++] = 0; o += nav_put16(out + o, uint16_t(alert_size));
        out[o++] = f.alert_state;
        out[o++] = f.alert_type;
        out[o++] = f.alert_stage;
        out[o++] = f.alert_flags;
        o += nav_put32(out + o, uint32_t(f.alert_m));
        o += nav_put16(out + o, f.alert_limit);
        o += nav_put16(out + o, f.alert_avg);
        out[o++] = uint8_t(alert_text);
        memcpy(out + o, f.alert_text, alert_text); o += alert_text;
        out[o++] = f.alert_hint;
        const char* const more[3] = {f.alert_car, f.alert_plate, f.alert_age};
        for (int i = 0; alert_details && i < 3; ++i) {
            out[o++] = uint8_t(alert_more[i]);
            memcpy(out + o, more[i], alert_more[i]); o += alert_more[i];
        }
    }
    if (f.idle_view) {
        out[o++] = ExtIdle; out[o++] = 0; o += nav_put16(out + o, 2 + artist);
        out[o++] = f.idle_view;
        out[o++] = uint8_t(artist);
        memcpy(out + o, f.idle_artist, artist); o += artist;
    }
    if (has_places) {
        out[o++] = ExtPlaces; out[o++] = 0; o += nav_put16(out + o, 2 + places * PlaceBytes);
        out[o++] = uint8_t((f.style.grid ? 1 : 0) | f.style.mark << 1);
        out[o++] = uint8_t(places);
        for (int i = 0; i < PlaceCount; ++i) {
            const NavPlace& pl = f.style.place[i];
            if (pl.usual()) continue;
            out[o++] = uint8_t(i);
            o += nav_put16(out + o, uint16_t(pl.x));
            o += nav_put16(out + o, uint16_t(pl.y));
            o += nav_put16(out + o, pl.size);
        }
    }
    if (has_parts) {
        out[o++] = ExtParts; out[o++] = 0; o += nav_put16(out + o, 1);
        out[o++] = f.style.parts;
    }
    return o;
}

inline bool nav_parse_junction(const uint8_t* p, unsigned len, NavJunction& j) {
    if (len < 12) return false;
    j.source = p[0];
    j.confidence = p[1];
    j.kind = p[2];
    j.arms = p[3];
    j.step_seq = nav_be32(p + 4);
    j.age_ms = nav_be32(p + 8);
    if (j.source > GeometryExternal || j.confidence > 100 || j.kind > JunctionMotorwaySplit || j.arms > NavMaxArms)
        return false;
    unsigned o = 12;
    for (unsigned a = 0; a < j.arms; ++a) {
        if (len - o < 4) return false;
        NavArm& arm = j.arm[a];
        arm.heading = int16_t(nav_be16(p + o));
        arm.role = p[o + 2];
        arm.points = p[o + 3];
        o += 4;
        if (arm.role > ArmExit || arm.points > NavMaxArmPoints || len - o < 2u * arm.points) return false;
        for (unsigned k = 0; k < arm.points; ++k) {
            arm.x[k] = int8_t(p[o++]);
            arm.y[k] = int8_t(p[o++]);
            if (arm.x[k] == -128 || arm.y[k] == -128) return false;
        }
    }
    if (o != len) return false;
    j.present = true;
    return true;
}

inline bool nav_parse_shields(const uint8_t* p, unsigned len, NavVectorFields& f) {
    if (len < 1 || p[0] > NavMaxShields) return false;
    f.shields = p[0];
    unsigned o = 1;
    for (unsigned s = 0; s < f.shields; ++s) {
        if (o >= len) return false;
        const unsigned n = p[o++];
        if (n > NavShieldMax || len - o < n) return false;
        memcpy(f.shield[s], p + o, n);
        f.shield[s][n] = 0;
        o += n;
    }
    return o == len;
}

inline bool nav_parse_style(const uint8_t* p, unsigned len, NavStyle& st) {
    if (len < StyleSize + 1u) return false;
    st.show = p[0];
    st.cruise = p[1];
    st.alpha = p[2];
    st.line_pct = p[3];
    st.text_pct = p[4];
    st.entry = p[5];
    st.bar_m = uint16_t(nav_be16(p + 6));
    NavRgb* colours[3] = {&st.primary, &st.accent, &st.muted};
    for (int c = 0; c < 3; ++c) {
        colours[c]->r = p[8 + 3 * c];
        colours[c]->g = p[9 + 3 * c];
        colours[c]->b = p[10 + 3 * c];
    }
    st.text = p[17];
    const unsigned n = p[StyleSize];
    if (n > NavLabelMax || len - (StyleSize + 1) < n) return false;
    if (len - (StyleSize + 1) - n >= 2) {
        st.icon_pct = p[StyleSize + 1 + n];
        st.road_y = p[StyleSize + 2 + n];
    }
    if (len - (StyleSize + 1) - n >= 5) {
        st.jam.r = p[StyleSize + 3 + n];
        st.jam.g = p[StyleSize + 4 + n];
        st.jam.b = p[StyleSize + 5 + n];
    }
    if (len - (StyleSize + 1) - n >= StyleTail) {
        const uint8_t* const t = p + StyleSize + 6 + n;
        st.cold.r = t[0]; st.cold.g = t[1]; st.cold.b = t[2];
        st.warm_oil = t[3]; st.hot_oil = t[4]; st.hot_coolant = t[5];
    }
    if (!nav_style_valid(st)) return false;
    memcpy(st.label, p + StyleSize + 1, n);
    st.label[n] = 0;
    return true;
}

inline bool nav_parse_route(const uint8_t* p, unsigned len, NavVectorFields& f) {
    if (len < RouteSize) return false;
    f.route_flags = p[0];
    f.next_type = p[1];
    f.next_angle = int16_t(nav_be16(p + 2));
    f.next_number = p[4];
    f.dest_unit = p[5];
    f.speed = uint16_t(nav_be16(p + 6));
    f.dest_s = int32_t(nav_be32(p + 8));
    if (f.dest_s < 0) return false;
    char* const text[3] = {f.dest_text, f.eta, f.address};
    const unsigned most[3] = {NavDistTextMax, NavDistTextMax, NavTextMax};
    unsigned o = RouteSize;
    for (int i = 0; i < 3; ++i) {
        if (o >= len) return false;
        const unsigned n = p[o++];
        if (n > most[i] || len - o < n) return false;
        memcpy(text[i], p + o, n);
        text[i][n] = 0;
        o += n;
    }
    return true;
}

inline bool nav_parse_status(const uint8_t* p, unsigned len, NavVectorFields& f) {
    if (len < StatusSize || p[0] > DotGreen) return false;
    f.status_dot = p[0];
    f.status_flags = p[1];
    f.status_egt = int16_t(nav_be16(p + 2));
    f.status_hot = int16_t(nav_be16(p + 4));
    f.status_load = p[6];
    return true;
}

inline bool nav_parse_alert(const uint8_t* p, unsigned len, NavVectorFields& f) {
    if (len < AlertSize + 1u || !p[0] || p[0] > AlertSection) return false;
    const unsigned n = p[AlertSize];
    if (n > NavAlertTextMax || len - (AlertSize + 1) < n) return false;
    f.alert_state = p[0];
    f.alert_type = p[1] < AlertTypes ? p[1] : uint8_t(AlertOther);
    f.alert_stage = p[2];
    f.alert_flags = p[3];
    f.alert_m = int32_t(nav_be32(p + 4));
    f.alert_limit = uint16_t(nav_be16(p + 8));
    f.alert_avg = uint16_t(nav_be16(p + 10));
    memcpy(f.alert_text, p + AlertSize + 1, n);
    f.alert_text[n] = 0;
    unsigned at = AlertSize + 1 + n;
    f.alert_hint = len > at ? p[at] : 0;
    ++at;
    char* const more[3] = {f.alert_car, f.alert_plate, f.alert_age};
    static const unsigned kMost[3] = {NavAlertColourMax, NavAlertPlateMax, NavAlertAgeMax};
    for (int i = 0; i < 3; ++i) {
        const unsigned size = len > at ? p[at++] : 0;
        if (size > kMost[i] || (size && len - at < size)) return false;
        memcpy(more[i], p + at, size);
        more[i][size] = 0;
        at += size;
    }
    return true;
}

inline bool nav_parse_idle(const uint8_t* p, unsigned len, NavVectorFields& f) {
    if (len < 2 || !p[0] || p[0] >= IdleViews || p[1] > NavTextMax || len - 2 < p[1]) return false;
    f.idle_view = p[0];
    memcpy(f.idle_artist, p + 2, p[1]);
    f.idle_artist[p[1]] = 0;
    return true;
}

inline bool nav_parse_places(const uint8_t* p, unsigned len, NavStyle& st) {
    if (len < 2 || len != 2u + p[1] * unsigned(PlaceBytes)) return false;
    if (p[0] >> 1 > StyleMarkMax) return false;
    st.grid = (p[0] & 1) != 0;
    st.mark = uint8_t(p[0] >> 1);
    for (unsigned i = 0; i < p[1]; ++i) {
        const uint8_t* const e = p + 2 + i * PlaceBytes;
        NavPlace pl;
        pl.x = int16_t(nav_be16(e + 1));
        pl.y = int16_t(nav_be16(e + 3));
        pl.size = uint16_t(nav_be16(e + 5));
        if (pl.x < -PlaceMoveMax || pl.x > PlaceMoveMax || pl.y < -PlaceMoveMax || pl.y > PlaceMoveMax ||
            pl.size < PlaceSizeMin || pl.size > PlaceSizeMax) return false;
        if (e[0] < PlaceCount) st.place[e[0]] = pl;
    }
    return true;
}

// Decodes a payload of exactly size bytes. False (and f cleared) for anything out of bounds.
inline bool parse_nav_vector(const uint8_t* p, unsigned size, NavVectorFields& f) {
    nav_clear(f);
    if (!p || size < NavFixedSize || size > MaxNavPayload || p[0] != NavVersion) return false;
    const unsigned fixed = nav_be16(p + 2);
    if (fixed < NavFixedSize || fixed > size) return false;
    f.flags = p[1];
    f.step_seq = nav_be32(p + 4);
    f.aa_type = p[8];
    f.aa_unit = p[9];
    f.exit_number = p[10];
    f.lanes = p[11];
    f.exit_angle = int16_t(nav_be16(p + 12));
    f.aa_api = p[14];
    f.step_m = int32_t(nav_be32(p + 16));
    f.step_s = int32_t(nav_be32(p + 20));
    f.dest_m = int32_t(nav_be32(p + 24));
    f.oil = int16_t(nav_be16(p + 28));
    f.coolant = int16_t(nav_be16(p + 30));
    f.outside = int16_t(nav_be16(p + 32));
    const unsigned road = p[34], dist = p[35], title = p[36];
    f.flags2 = p[37];
    const unsigned ext = nav_be16(p + 38);
    if (road > NavTextMax || dist > NavDistTextMax || title > NavTextMax || f.lanes > NavMaxLanes) {
        nav_clear(f);
        return false;
    }
    unsigned o = fixed;
    if (size - o < road + dist + title) { nav_clear(f); return false; }
    memcpy(f.road, p + o, road); f.road[road] = 0; o += road;
    memcpy(f.dist_text, p + o, dist); f.dist_text[dist] = 0; o += dist;
    memcpy(f.title, p + o, title); f.title[title] = 0; o += title;
    for (unsigned i = 0; i < f.lanes; ++i) {
        if (o >= size) { nav_clear(f); return false; }
        const unsigned n = p[o++];
        if (n > NavMaxDirections || size - o < n) { nav_clear(f); return false; }
        f.lane[i].count = uint8_t(n);
        for (unsigned d = 0; d < n; ++d) {
            f.lane[i].shape[d] = uint8_t(p[o] >> 1);
            f.lane[i].highlighted[d] = (p[o] & 1) != 0;
            ++o;
        }
    }
    if (size - o != ext) { nav_clear(f); return false; }
    bool route_seen = false, status_seen = false, alert_seen = false;
    while (o < size) {
        if (size - o < 4) { nav_clear(f); return false; }
        const unsigned type = p[o], len = nav_be16(p + o + 2);
        o += 4;
        if (size - o < len) { nav_clear(f); return false; }
        bool ok = true;
        if (type == ExtJunction) ok = !f.junction.present && nav_parse_junction(p + o, len, f.junction);
        else if (type == ExtShields) ok = !f.shields && nav_parse_shields(p + o, len, f);
        else if (type == ExtStyle) ok = !f.has_style && (f.has_style = nav_parse_style(p + o, len, f.style));
        else if (type == ExtRoute) { ok = !route_seen && nav_parse_route(p + o, len, f); route_seen = true; }
        else if (type == ExtStatus) { ok = !status_seen && nav_parse_status(p + o, len, f); status_seen = true; }
        else if (type == ExtAlert) { ok = !alert_seen && nav_parse_alert(p + o, len, f); alert_seen = true; }
        else if (type == ExtIdle) ok = !f.idle_view && nav_parse_idle(p + o, len, f);
        else if (type == ExtPlaces) ok = nav_parse_places(p + o, len, f.style);
        else if (type == ExtParts && len) f.style.parts = p[o];
        if (!ok) { nav_clear(f); return false; }
        o += len;
    }
    return true;
}

// The raw Android Auto fields of a step on one line, for comparing what Google Maps and Waze send (ShowDebug):
// "8006 t35 a270 n3 L4 u2 0,3 #12" = NavigationState, maneuver type 35, exit angle 270, exit number 3, 4 lanes,
// unit 2 (km), the phone's distance text, step 12 (with_step; the HUD leaves it out for room). "-" = not sent.
inline void nav_debug_line(const NavVectorFields& f, char* out, unsigned size, bool with_step = true) {
    const char* api = f.aa_api == NavApiState ? "8006" : f.aa_api == NavApiLegacy ? "8004" : "?";
    char angle[8] = "-", number[8] = "-";
    if (f.has(FlagExitAngle)) snprintf(angle, sizeof(angle), "%d", int(f.exit_angle));
    if (f.has(FlagExitNumber)) snprintf(number, sizeof(number), "%d", int(f.exit_number));
    const int n = snprintf(out, size, "%s t%d a%s n%s L%u u%d %s", api, int(f.aa_type), angle, number,
                           unsigned(f.lanes), int(f.aa_unit), f.dist_text[0] ? f.dist_text : "-");
    if (with_step && n > 0 && unsigned(n) < size) snprintf(out + n, size - n, " #%u", unsigned(f.step_seq % 1000));
}

// The phone's lanes in the words of hud_remote.hpp, for the log: "left straight+right* right", * = the way to take.
inline void nav_lanes_line(const NavVectorFields& f, char* out, unsigned size) {
    static const char* const kShapes[] = {"?", "straight", "slight_left", "slight_right", "left", "right", "sharp_left", "sharp_right", "uturn_left", "uturn_right"};
    unsigned n = 0;
    out[0] = 0;
    for (unsigned i = 0; i < f.lanes; ++i) {
        if (!f.lane[i].count && n + 3 < size) n += unsigned(snprintf(out + n, size - n, "%s-", i ? " " : ""));
        for (unsigned d = 0; d < f.lane[i].count; ++d) {
            const int w = snprintf(out + n, size - n, "%s%s%s", d ? "+" : i ? " " : "", kShapes[f.lane[i].shape[d] < 10 ? f.lane[i].shape[d] : 0],
                                   f.lane[i].highlighted[d] ? "*" : "");
            if (w < 0 || n + unsigned(w) >= size) return;   // cut
            n += unsigned(w);
        }
    }
}

// An alert's distance as it is shown: to 10 m, from 1 km to 100 m. -1 = not known.
inline int32_t nav_alert_metres(int32_t m) {
    return m < 0 ? -1 : m < 995 ? (m + 5) / 10 * 10 : (m + 50) / 100 * 100;
}

// Same picture: everything the renderer draws is equal (the player skips a redraw otherwise). Seconds and the speed
// count only by the urgency they give, the remaining time by its minutes.
inline bool nav_same_picture(const NavVectorFields& a, const NavVectorFields& b) {
    if (a.flags != b.flags || a.aa_type != b.aa_type || a.aa_unit != b.aa_unit || a.exit_number != b.exit_number ||
        a.exit_angle != b.exit_angle || a.lanes != b.lanes || a.oil != b.oil || a.coolant != b.coolant ||
        a.outside != b.outside || a.shields != b.shields || a.junction.present != b.junction.present ||
        a.aa_api != b.aa_api || a.step_seq != b.step_seq || !nav_same_style(nav_style_of(a), nav_style_of(b)))
        return false;
    if (a.idle_view != b.idle_view || strcmp(a.idle_artist, b.idle_artist)) return false;
    if ((a.flags & FlagStepMetres) && a.step_m != b.step_m) return false;
    if (a.status_dot != b.status_dot || a.status_flags != b.status_flags ||
        ((a.status_flags & (StatusHotOil | StatusHotCoolant)) && a.status_hot / 10 != b.status_hot / 10) ||
        ((a.status_flags & StatusRegenSoon) && a.status_load != b.status_load) ||
        ((a.status_flags & StatusRegen) && a.status_egt / 100 != b.status_egt / 100))   // shown to 10 degrees
        return false;
    if (a.alert_state != b.alert_state || a.alert_type != b.alert_type || a.alert_stage != b.alert_stage ||
        a.alert_flags != b.alert_flags || a.alert_hint != b.alert_hint ||
        nav_alert_metres(a.alert_m) != nav_alert_metres(b.alert_m) || a.alert_limit != b.alert_limit ||
        a.alert_avg != b.alert_avg || strcmp(a.alert_text, b.alert_text) || strcmp(a.alert_car, b.alert_car) ||
        strcmp(a.alert_plate, b.alert_plate) || strcmp(a.alert_age, b.alert_age))
        return false;
    if ((a.route_flags ^ b.route_flags) & (RouteNear | RouteWaits)) return false;
    if (nav_urgency(a, nav_style_of(a).bar_m) != nav_urgency(b, nav_style_of(b).bar_m)) return false;
    if (a.next_type != b.next_type || a.next_angle != b.next_angle || a.next_number != b.next_number ||
        a.dest_unit != b.dest_unit || (a.dest_s + 30) / 60 != (b.dest_s + 30) / 60 || !a.dest_s != !b.dest_s ||
        strcmp(a.dest_text, b.dest_text) || strcmp(a.eta, b.eta) || strcmp(a.address, b.address))
        return false;
    if (!a.dest_text[0] && ((a.flags2 ^ b.flags2) & Flag2DestMetres || a.dest_m / 100 != b.dest_m / 100)) return false;
    if (strcmp(a.road, b.road) || strcmp(a.dist_text, b.dist_text) || strcmp(a.title, b.title)) return false;
    for (unsigned i = 0; i < a.lanes; ++i) {
        if (a.lane[i].count != b.lane[i].count) return false;
        for (unsigned d = 0; d < a.lane[i].count; ++d)
            if (a.lane[i].shape[d] != b.lane[i].shape[d] || a.lane[i].highlighted[d] != b.lane[i].highlighted[d])
                return false;
    }
    for (unsigned s = 0; s < a.shields; ++s)
        if (strcmp(a.shield[s], b.shield[s])) return false;
    if (a.junction.present) {
        const NavJunction &x = a.junction, &y = b.junction;
        if (x.source != y.source || x.confidence != y.confidence || x.kind != y.kind || x.arms != y.arms ||
            x.step_seq != y.step_seq)
            return false;
        for (unsigned k = 0; k < x.arms; ++k) {
            const NavArm &m = x.arm[k], &n = y.arm[k];
            if (m.heading != n.heading || m.role != n.role || m.points != n.points ||
                memcmp(m.x, n.x, m.points) || memcmp(m.y, n.y, m.points))
                return false;
        }
    }
    return true;
}

} // namespace aa_cluster
