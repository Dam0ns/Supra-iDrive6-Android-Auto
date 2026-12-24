// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// The HUD at a desk: the car's own renderer, option parser, icon cutter and warm-up rules behind a small C interface,
// built to WebAssembly for page.html (README.md here). Nothing is redrawn for the page: every HUD pixel comes from
// src/cluster/video.
//
// Not the car's code: the order of the steps in tester_frame(). It follows the worker in src/cluster/video/bridge.cpp
// ("if (ok && (vector || beta))") and follow_car_status() there; when those change, this must too.
// Checked natively by tests/cluster_video/test_hud_tester.cpp.
#include "car/car_status.hpp"
#include "cluster/video/alert_speed.hpp"
#include "cluster/video/hud_idle.hpp"
#include "cluster/video/hud_options.hpp"
#include "cluster/video/hud_renderer.hpp"
#include "cluster/video/hud_settings.hpp"
#include "cluster/video/road_alert.hpp"
#include "tests/cluster_video/phone_card.hpp"

#ifdef __wasm__
#define TESTER_API extern "C" __attribute__((visibility("default")))
#else
#define TESTER_API extern "C"
#endif
using namespace aa_cluster;

namespace {
enum { W = 277, H = 160, PhoneW = banner_picture::W, PhoneH = banner_picture::H, TextSize = 16384 };
enum View { ViewMap = 0, ViewBeta = 1, ViewVector = 2 };

struct Tester {
    hud::HudOptions options;
    NavVectorFields nav;          // what the phone says
    int oil, coolant, outside, gearbox, egt, regen, speed_kmh;
    int view, drawn_view;
    bool icon_found;
    // what follows from it, as in the car
    nbt::car::WarmUp warm;
    nbt::car::TooHot oil_hot, coolant_hot;
    hud::BarRange bar;
    hud::CruiseReason reason;
    bool far_away;
    hud::NavState shown;
    unsigned packet_bytes;
    bool replay;                  // a saved moment (moment.hpp): the car's own packet instead of nav and the car's state
    NavVectorFields saved;
    // the phone's road alert, and no destination
    bool route, alert_on;
    alert::Packet alert;
    unsigned alert_at;            // the last datagram's time
    char artist[NavTextMax + 1];
    alert::Reach reach;
    alert::Fold fold;
    alert::SpeedLevel level;
    alert::SectionHint hint;
    hud::IdlePages idle_pages;
};
Tester t;
VideoIcon icon;
BannerBox card_box;
char text[TextSize];
uint8_t phone[PhoneW * PhoneH * 4], hud_bgra[W * H * 4], hud_rgba[W * H * 4], packet[MaxNavPayload], saved_packet[MaxNavPayload];

void forget() {
    t.warm = nbt::car::WarmUp();
    t.oil_hot = t.coolant_hot = nbt::car::TooHot();
    t.bar = hud::BarRange();
    t.reason = hud::CruiseReason();
    t.far_away = false;
    t.reach = alert::Reach();
    t.fold = alert::Fold();
    t.level = alert::SpeedLevel();
    t.hint = alert::SectionHint();
    t.idle_pages = hud::IdlePages();
}
void find_icon() { t.icon_found = read_banner_icon(phone, PhoneW, PhoneH, PhoneW * 4, card_box, icon); }
} // namespace

// Texts go through this buffer, UTF-8, ending with 0.
TESTER_API char* tester_text() { return text; }
TESTER_API int tester_text_size() { return TextSize; }
TESTER_API uint8_t* tester_phone() { return phone; }     // 800 x 480 BGRA
TESTER_API uint8_t* tester_pixels() { return hud_rgba; } // 277 x 160 RGBA

TESTER_API void tester_reset() {
    hud::hud_options_reset(t.options, 20000, 255);
    nav_clear(t.nav);
    t.oil = t.coolant = t.outside = t.gearbox = t.egt = NavTempNone;
    t.regen = -1;
    t.speed_kmh = -1;
    t.view = ViewBeta;
    t.icon_found = false;
    t.replay = t.alert_on = false;
    t.route = true;
    t.artist[0] = 0;
    memset(&t.alert, 0, sizeof(t.alert));
    icon.clear();
    forget();
}
// Start again without the memory of what was (warm-up, bar, cruise card), options and inputs kept.
TESTER_API void tester_restart() { forget(); }

// The text buffer as hud-vector.conf. Returns the number of lines not understood; the first is then in the buffer.
TESTER_API int tester_options() {
    text[TextSize - 1] = 0;
    static hud::HudOptions next;
    hud::hud_options_reset(next, 20000, 255);
    hud::hud_options_parse(next, text, strlen(text));
    t.options = next;
    snprintf(text, sizeof(text), "%s", next.first_error);
    return int(next.errors);
}
TESTER_API void tester_view(int view) { t.view = view; }

// metres, seconds, angle, number: below 0 (angle, number: below 1) = the phone did not send it.
TESTER_API void tester_step(int seq, int type, int metres, int seconds, int unit, int angle, int number) {
    NavVectorFields& f = t.nav;
    f.flags = FlagGuidance;
    f.aa_api = NavApiState;
    f.step_seq = uint32_t(seq);
    f.aa_type = uint8_t(type);
    f.aa_unit = uint8_t(unit);
    f.step_m = f.step_s = 0;
    f.exit_angle = 0;
    f.exit_number = 0;
    if (metres >= 0) { f.flags |= FlagStepMetres; f.step_m = metres; }
    if (seconds >= 0) { f.flags |= FlagStepSeconds; f.step_s = seconds; }
    if (angle >= 1 && angle <= 360) { f.flags |= FlagExitAngle; f.exit_angle = int16_t(angle); }
    if (number >= 1 && number <= 255) { f.flags |= FlagExitNumber; f.exit_number = uint8_t(number); }
}
TESTER_API void tester_next(int type, int angle) {
    t.nav.next_type = uint8_t(type);
    t.nav.next_angle = int16_t(angle >= 1 && angle <= 360 ? angle : 0);
}
TESTER_API void tester_destination(int seconds, int metres) {
    t.nav.dest_s = seconds > 0 ? seconds : 0;
    t.nav.dest_m = metres > 0 ? metres : 0;
    t.nav.flags2 = uint8_t(metres > 0 ? Flag2DestMetres : 0);
}
// which: 0 distance to the maneuver, 1 road, 2 arrival time, 3 destination's address, 4 track, 5 its artist
TESTER_API void tester_words(int which) {
    NavVectorFields& f = t.nav;
    text[TextSize - 1] = 0;
    if (which == 0) nav_set_text(f.dist_text, NavDistTextMax, text);
    else if (which == 1) nav_set_text(f.road, NavTextMax, text);
    else if (which == 2) nav_set_text(f.eta, NavDistTextMax, text);
    else if (which == 3) nav_set_text(f.address, NavTextMax, text);
    else if (which == 4) nav_set_text(f.title, NavTextMax, text);
    else if (which == 5) nav_set_text(t.artist, NavTextMax, text);
}
// Is there a destination? Without one: a road alert has the picture, else the page of `idle` in hud-vector.conf.
TESTER_API void tester_route(int on) { t.route = on != 0; }
// The phone's road alert (road_alert.hpp). state: 0 none, 1 ahead, 2 inside an average speed section. The text buffer: the app's
// own class ("UndercoverSkoda") or nothing. id: another number, another alert. dir_deg: below 0 = not known. The page has no
// datagrams: a change is one, and without a change there is one a second.
TESTER_API void tester_alert(int state, int type, int id, int metres, int limit, int average, int stage, int dir_deg) {
    text[TextSize - 1] = 0;
    t.alert_on = state == AlertAhead || state == AlertSection;
    if (!t.alert_on) return;
    alert::Packet p;
    memset(&p, 0, sizeof(p));
    snprintf(p.id, sizeof(p.id), "%d", id);
    snprintf(p.raw, sizeof(p.raw), "%.*s", int(sizeof(p.raw)) - 1, text);
    p.state = uint8_t(state);
    p.type = uint8_t(type >= 0 && type < AlertTypes ? type : int(AlertOther));
    p.metres = metres;
    p.dir_deg = dir_deg;
    p.dir = alert::eighth(dir_deg);
    p.limit = uint16_t(limit);
    p.avg = uint16_t(average);
    p.stage = uint8_t(stage);
    p.ts = t.alert.ts;
    if (memcmp(&p, &t.alert, sizeof(p))) { ++p.ts; t.alert_at = 0; }
    t.alert = p;
}
TESTER_API void tester_no_lanes() { t.nav.lanes = 0; memset(t.nav.lane, 0, sizeof(t.nav.lane)); }
// One direction of lane i (from the left); further calls for the same lane add directions.
TESTER_API void tester_lane(int i, int shape, int take) {
    if (i < 0 || i >= NavMaxLanes) return;
    NavLane& l = t.nav.lane[i];
    if (l.count >= NavMaxDirections) return;
    l.shape[l.count] = uint8_t(shape);
    l.highlighted[l.count++] = take != 0;
    if (t.nav.lanes < i + 1) t.nav.lanes = uint8_t(i + 1);
}
// Whole degrees C; -1000 = not known. regen: 1, 0, -1 not known. speed: below 0 = not known.
TESTER_API void tester_car(int oil, int coolant, int outside, int gearbox, int regen, int egt, int speed_kmh) {
    const int none = -1000;
    t.oil = oil == none ? int(NavTempNone) : oil * 10;
    t.coolant = coolant == none ? int(NavTempNone) : coolant * 10;
    t.outside = outside == none ? int(NavTempNone) : outside * 10;
    t.gearbox = gearbox == none ? int(NavTempNone) : gearbox * 10;
    t.egt = egt == none ? int(NavTempNone) : egt * 10;
    t.regen = regen;
    t.speed_kmh = speed_kmh;
}

// A saved moment's hud_packet goes into tester_saved_packet(), then its size here; 0 = back to the inputs above. Returns 0 for
// bytes that are no packet. The look comes from the options (the moment has the car's own hud-vector.conf); the phone's
// picture goes into tester_phone() as usual.
TESTER_API uint8_t* tester_saved_packet() { return saved_packet; }
TESTER_API int tester_replay(int size) {
    t.replay = size > 0 && size <= int(sizeof(saved_packet)) && parse_nav_vector(saved_packet, unsigned(size), t.saved);
    return t.replay;
}

// The phone's picture: a made-up one from the text buffer ("time\ndistance\nclock"), or one that the page has put in
// tester_phone(). Returns whether the icon was found on its card.
TESTER_API int tester_draw_phone(int night, int traffic, int type, int angle, int next) {
    text[TextSize - 1] = 0;
    char empty[1] = {0};
    char* part[3] = {text, empty, empty};
    for (int i = 1; i < 3 && part[i - 1][0]; ++i)
        if (char* nl = strchr(part[i - 1], '\n')) { *nl = 0; part[i] = nl + 1; }
    const banner_picture::Card c = {night != 0, traffic < 0 || traffic > 3 ? 0 : traffic, type, angle > 0 ? angle : 0,
                                    next, part[0], part[1], part[2]};
    banner_picture::draw_card(phone, c);
    find_icon();
    return t.icon_found;
}
TESTER_API int tester_read_phone() { find_icon(); return t.icon_found; }
// Waze and other apps without Google Maps' green card.
TESTER_API void tester_no_card() { t.icon_found = false; icon.clear(); }

// One pass at now_ms (any clock that only goes forward). Returns 1 when the picture changed.
TESTER_API int tester_frame(unsigned now) {
    static NavVectorFields next;
    static bool any;
    const hud::HudProfile look = hud::hud_active(t.options, now);
    const int speed = t.speed_kmh >= 0 ? t.speed_kmh * 1000 / 36 : -1;   // cm/s
    if (!t.alert_at) t.alert_at = now;
    else if (now - t.alert_at >= 1000) { ++t.alert.ts; t.alert_at = now; }
    const alert::Packet* const warned = t.reach.next(t.alert_on ? &t.alert : 0, int32_t(t.options.alert_from_m)) ? &t.alert : 0;
    const alert::ColourRules rules = {t.options.alert_colour, t.options.alert_amber, t.options.alert_red};
    const uint8_t level = t.level.next(warned, speed, rules);
    const unsigned hint = t.hint.next(warned, speed, now, t.options.alert_hint_gap * 1000);
    t.idle_pages.look(now, t.outside, t.nav.title);
    const bool alert_only = warned && !t.route, idle = !warned && !t.route;
    next = t.nav;
    if (!t.route) nav_clear(next);
    int dot = 0, flags = 0;
    if (look.status) {
        dot = t.warm.next(t.oil, t.gearbox, look.style.warm_oil, look.style.warm_gearbox, now);
        const bool hot_o = t.oil_hot.next(t.oil, look.style.hot_oil, now),
                   hot_c = t.coolant_hot.next(t.coolant, look.style.hot_coolant, now);
        flags = (t.regen == 1 ? StatusRegen : 0) | (hot_o ? StatusHotOil : 0) | (hot_c ? StatusHotCoolant : 0);
    }
    next.status_dot = uint8_t(dot);
    next.status_flags = uint8_t(flags);
    next.status_egt = int16_t(look.status ? t.egt : int(NavTempNone));
    next.status_hot = int16_t((flags & StatusHotOil) ? t.oil : (flags & StatusHotCoolant) ? t.coolant : int(NavTempNone));
    if (!look.dpf) next.status_flags &= uint8_t(~StatusRegen);
    const bool reason = t.reason.next(next, look.cruise_ice ? t.outside : int(NavTempNone)) || !(look.style.cruise & CruiseAuto);
    if (t.route) t.far_away = hud::cruise_next(t.far_away, next.has(FlagStepMetres), next.step_m, look.cruise_m);
    if (!look.warmup) next.status_dot = DotNone;   // the warm-up stays a reason for the cruise card
    const bool cruising = t.route && t.far_away && reason;
    if (idle)
        t.idle_pages.page(now, look.idle == hud::HudIdleInfo, look.idle_ice, look.idle_track, t.oil, t.coolant, t.outside, t.nav.title,
                          t.artist, next);
    else if (cruising) {
        next.flags |= FlagCruise;
        next.oil = int16_t(t.oil);
        next.coolant = int16_t(t.coolant);
        next.outside = int16_t(t.outside);
    } else {
        next.title[0] = 0;
    }
    next.has_style = true;
    next.style = look.style;
    t.drawn_view = hud::hud_vector_on(t.options, false) ? int(ViewVector) : t.view;   // vector = on goes first
    if (idle && look.idle == hud::HudIdleMap && !t.replay) t.drawn_view = ViewMap;
    if (t.drawn_view == ViewBeta) next.style.text |= TextVideoIcon;
    next.route_flags = t.speed_kmh >= 0 ? RouteSpeed : 0;
    next.speed = uint16_t(speed >= 0 ? speed : 0);
    next.style.bar_m = uint16_t(t.bar.next(next.has(FlagStepMetres), next.step_m,
                                           t.speed_kmh >= 0 && look.bar_speed ? int(next.speed) : -1, look.style.bar_m));
    const alert::FoldRules fold = {t.options.alert_show_s * 1000u, t.options.alert_remind_s * 1000u, int32_t(t.options.alert_remind_m),
                                   int32_t(t.options.alert_quiet_m)};
    const bool folded = t.fold.next(warned, nav_urgency(next, next.style.bar_m) != UrgencyFar, next.has(FlagStepMetres) ? next.step_m : -1,
                                    fold, now);
    alert::apply(warned, next, folded && !alert_only && !cruising);
    alert::apply_speed(next, level, t.options.alert_hint ? hint : 0);
    if (t.replay) {
        next = t.saved;
        const uint16_t range = next.style.bar_m;
        next.style = look.style;
        next.has_style = true;
        next.style.bar_m = range;       // it came from the car's speed
        if (t.drawn_view == ViewBeta) next.style.text |= TextVideoIcon;
    }
    // Through the packet and back, as from nbt-aad to kombi-player.
    t.packet_bytes = nav_vector_payload(packet, sizeof(packet), next);
    static hud::NavState st;
    if (!t.packet_bytes || !parse_nav_vector(packet, t.packet_bytes, st.f)) return -1;
    st.icon = t.drawn_view == ViewBeta && t.icon_found ? &icon : 0;
    st.received_ms = now;
    t.shown = st;
    static uint8_t before[W * H * 4];
    memcpy(before, hud_bgra, sizeof(before));
    hud::Canvas cv = {hud_bgra, W, H, W * 4};
    hud::render_hud(st, now, cv, 255);
    for (int i = 0; i < W * H * 4; i += 4) {
        hud_rgba[i] = hud_bgra[i + 2];
        hud_rgba[i + 1] = hud_bgra[i + 1];
        hud_rgba[i + 2] = hud_bgra[i];
        hud_rgba[i + 3] = 255;
    }
    const bool changed = !any || memcmp(before, hud_bgra, sizeof(before)) != 0;
    any = true;
    return changed;
}
// What the last frame was made of. 0 dot, 1 status flags, 2 cruise card, 3 the bar's range in metres, 4 urgency,
// 5 icon found, 6 packet bytes, 7..10 the card's box in the phone's picture, 11 icon's width, 12 height,
// 13 the view (View; the page draws the whole map itself), 14 the page without a destination (IdleView), 15 the alert's state,
// 16 folded, 17 its level (AlertLevel), 18 the section's speed hint
TESTER_API int tester_fact(int which) {
    const NavVectorFields& f = t.shown.f;
    switch (which) {
    case 0: return f.status_dot;
    case 1: return f.status_flags;
    case 2: return f.has(FlagCruise);
    case 3: return f.style.bar_m;
    case 4: return nav_urgency(f, f.style.bar_m);
    case 5: return t.icon_found;
    case 6: return int(t.packet_bytes);
    case 7: return card_box.x0;
    case 8: return card_box.y0;
    case 9: return card_box.x1;
    case 10: return card_box.y1;
    case 11: return icon.w;
    case 12: return icon.h;
    case 13: return t.drawn_view;
    case 14: return f.idle_view;
    case 15: return f.alert_state;
    case 16: return f.alert_flags & AlertFolded;
    case 17: return (f.alert_flags & AlertLevelMask) >> AlertLevelShift;
    case 18: return f.alert_hint;
    }
    return 0;
}

// A fixed little drive, as one number: the same from the native build and from WebAssembly, or the page does not show
// what the car's code draws (pack.py compares them).
TESTER_API unsigned tester_selfcheck() {
    unsigned sum = 2166136261u;
    tester_reset();
    snprintf(text, sizeof(text), "lang = pl\ncomma = on\ncruise_km = 5\nicon = 90\n");
    tester_options();
    static const int kTypes[] = {7, 8, 22, 34, 35, 39, 36};
    for (int i = 0; i < 28; ++i) {
        const int type = kTypes[i % 7], metres = i == 13 ? 26000 : 20 + i * 37;
        tester_view(i % 4 == 3 ? int(ViewVector) : int(ViewBeta));
        tester_step(i, type, metres, metres / 14, 1, type == 35 ? 270 : 0, type >= 34 && type < 36 ? 3 : 0);
        snprintf(text, sizeof(text), "%d", metres);
        tester_words(0);
        snprintf(text, sizeof(text), "%s", i % 2 ? "S8 Bia\xC5\x82ystok" : "Aleja Marsza\xC5\x82ka J\xC3\xB3zefa Pi\xC5\x82sudskiego");
        tester_words(1);
        tester_no_lanes();
        for (int k = 0; k < i % 6; ++k) tester_lane(k, k % 5 + 1, k > 1);
        tester_destination(600 + i * 200, 9000 + i * 900);
        tester_car(i * 5, 80, i - 5, -1000, i % 5 == 0, 610, 50 + i * 3);
        snprintf(text, sizeof(text), "%d min\n20 km\n15:31", 12 + i);
        tester_draw_phone(i & 1, i % 4, type, 270, i % 3 ? 0 : 8);
        tester_route(i % 9 != 5);
        snprintf(text, sizeof(text), "%s", i % 5 == 2 ? "UndercoverSkoda" : "");
        tester_alert(i % 5 > 2 ? 0 : i % 5 == 1 ? 2 : 1, i % 5 == 1 ? int(AlertAverageSpeed) : i % 9, i, 200 + i * 300, 90, i % 5 == 1 ? 96 : 0, 1, i * 40 - 100);
        tester_frame(1000u + unsigned(i) * 4000u);
        for (int k = 0; k < W * H * 4; ++k) sum = (sum ^ hud_rgba[k]) * 16777619u;
    }
    tester_reset();
    return sum;
}
