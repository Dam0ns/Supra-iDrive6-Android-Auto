// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Road alerts from an app on the phone (docs/road-alerts.md): one UDP datagram is one flat JSON object, protocol
// version 1. This reads a datagram, decides what is shown now (one alert at a time, as the sender works) and puts it
// into the HUD packet (nav_vector.hpp, extension Alert). The socket is road_alert_listener.cpp's.
//
// The datagrams come from outside, so a broken one is refused whole: another version, a text without its end, a missing
// key. What a later sender may add is skipped: unknown keys with any value; an unknown type is a general warning.
// Pure: tests/test_road_alert.cpp.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "nav_vector.hpp"

namespace aa_cluster {
namespace alert {

enum {
    IdMax = 31, RawMax = 47,
    DatagramMax = 512,
    TtlMinMs = 1000, TtlMaxMs = 10000,   // a sender that asks for more would leave a dead alert on the HUD
    ReorderMs = 30000                    // older than the last one by less than this: overtaken on the way
};
enum Action { Show, Clear };

struct Packet {
    Action action;
    uint8_t state, type, stage;   // AlertState, AlertType, 1..3 in a section
    char id[IdMax + 1], raw[RawMax + 1];
    uint8_t dir;                  // where it lies: 1..7 eighths of a turn clockwise from ahead, 0 = ahead or not known
    int16_t dir_deg;              // the same in degrees, -1 = not known
    int32_t metres;               // -1 = not known
    uint16_t limit, avg;          // km/h, 0 = not known
    uint32_t ttl_ms;
    char model[NavAlertTextMax + 1], colour[NavAlertColourMax + 1], plate[NavAlertPlateMax + 1];   // an unmarked car
    int32_t age_s;                // how old the report is, -1 = not known
    int8_t rating;                // what other drivers think of it, 0..10, -1 = not known
    int64_t ts;                   // the phone's clock: only for the order of datagrams
};

// One key of a JSON object at a time. Other: a value that is no text and no plain number (null, an object, 1e5): skipped.
class Json {
public:
    enum Kind { End, Bad, Text, Number, Other };
    Json(const char* p, size_t n) : p_(p), e_(p + n), first_(true), open_(false) {}
    Kind next(char* key, size_t key_size, char* text, size_t text_size, int64_t& number) {
        space();
        if (!open_) {
            if (!take('{')) return Bad;
            open_ = true;
            space();
        }
        if (take('}')) {
            space();
            return p_ == e_ ? End : Bad;
        }
        if (!first_ && !take(',')) return Bad;
        first_ = false;
        space();
        if (!string(key, key_size)) return Bad;
        space();
        if (!take(':')) return Bad;
        space();
        if (p_ < e_ && *p_ == '"') return string(text, text_size) ? Text : Bad;
        if (word("null") || word("true") || word("false")) return Other;
        if (p_ < e_ && (*p_ == '{' || *p_ == '[')) return nested() ? Other : Bad;
        return plain_number(number);
    }

private:
    const char *p_, *e_;
    bool first_, open_;
    void space() { while (p_ < e_ && (*p_ == ' ' || *p_ == '\t' || *p_ == '\r' || *p_ == '\n')) ++p_; }
    bool take(char c) { if (p_ >= e_ || *p_ != c) return false; ++p_; return true; }
    bool word(const char* w) {
        const size_t n = strlen(w);
        if (size_t(e_ - p_) < n || memcmp(p_, w, n)) return false;
        p_ += n;
        return true;
    }
    // Longer than its place: cut. Escapes other than \" \\ \/ become '?': none of the values needs them.
    bool string(char* out, size_t size) {
        size_t n = 0;
        if (!take('"')) return false;
        while (p_ < e_ && *p_ != '"') {
            char c = *p_++;
            if ((unsigned char)c < 0x20) return false;
            if (c == '\\') {
                if (p_ >= e_) return false;
                c = *p_++;
                if (c != '"' && c != '\\' && c != '/') c = '?';
            }
            if (n + 1 < size) out[n++] = c;
        }
        out[n] = 0;
        return take('"');
    }
    // An object or array, brackets inside its texts not counted.
    bool nested() {
        int depth = 0;
        char skipped[2];
        while (p_ < e_) {
            if (*p_ == '"') {
                if (!string(skipped, sizeof(skipped))) return false;
                continue;
            }
            const char c = *p_++;
            if (c == '{' || c == '[') ++depth;
            else if ((c == '}' || c == ']') && --depth == 0) return true;
        }
        return false;
    }
    int digits(int64_t& v) {
        int n = 0;
        for (; p_ < e_ && *p_ >= '0' && *p_ <= '9'; ++p_, ++n)
            if (n < 18) v = v * 10 + (*p_ - '0');
        return n;
    }
    // A fraction is cut off. With an exponent or more digits than fit: Other.
    Kind plain_number(int64_t& out) {
        const bool minus = take('-');
        int64_t v = 0, unused = 0;
        const int n = digits(v);
        if (!n || (take('.') && !digits(unused))) return Bad;
        bool exponent = false;
        if (take('e') || take('E')) {
            exponent = true;
            if (!take('+')) take('-');
            if (!digits(unused)) return Bad;
        }
        if (exponent || n > 18) return Other;
        out = minus ? -v : v;
        return Number;
    }
};

inline uint8_t type_of(const char* s) {
    static const struct { const char* name; uint8_t type; } kTypes[] = {
        {"POLICE", AlertPolice}, {"UNMARKED", AlertUnmarked}, {"SPEEDCAM", AlertSpeedCamera}, {"REDLIGHT", AlertRedLight},
        {"OPP", AlertAverageSpeed}, {"ACCIDENT", AlertAccident}, {"ROADWORK", AlertRoadwork}, {"HAZARD", AlertHazard}};
    for (size_t i = 0; i < sizeof(kTypes) / sizeof(kTypes[0]); ++i)
        if (!strcmp(s, kTypes[i].name)) return kTypes[i].type;
    return AlertOther;
}

inline int64_t within(int64_t v, int64_t low, int64_t high) { return v < low ? low : v > high ? high : v; }

inline uint8_t eighth(int degrees) { return degrees < 0 ? 0 : uint8_t((degrees + 22) / 45 % 8); }

// False: not a datagram of this protocol; out is then not to be used.
inline bool parse(const char* text, size_t len, Packet& out) {
    memset(&out, 0, sizeof(out));
    out.metres = out.dir_deg = -1;
    out.age_s = out.rating = -1;
    if (!text || len > DatagramMax) return false;
    enum { SawV = 1, SawState = 2, SawType = 4, SawId = 8, SawTs = 16 };
    unsigned saw = 0;
    int64_t ttl = 0;
    Json json(text, len);
    for (;;) {
        char key[16], value[64];
        int64_t n = 0;
        const Json::Kind kind = json.next(key, sizeof(key), value, sizeof(value), n);
        if (kind == Json::End) break;
        if (kind == Json::Bad) return false;
        if (kind == Json::Number) {
            if (!strcmp(key, "v")) { if (n != 1) return false; saw |= SawV; }
            else if (!strcmp(key, "dist_m")) out.metres = int32_t(within(n, -1, 999999));
            else if (!strcmp(key, "limit")) out.limit = uint16_t(n > 0 && n <= 200 ? n : 0);
            else if (!strcmp(key, "avg_kmh")) out.avg = uint16_t(within(n, 0, 400));
            else if (!strcmp(key, "opp_stage")) out.stage = uint8_t(n >= 1 && n <= 3 ? n : 0);
            else if (!strcmp(key, "dir_deg")) out.dir_deg = int16_t(n >= 0 && n < 360 ? n : -1);
            else if (!strcmp(key, "age_s")) out.age_s = int32_t(within(n, -1, 999999));
            else if (!strcmp(key, "rating")) out.rating = int8_t(n >= 0 && n <= 10 ? n : -1);
            else if (!strcmp(key, "ttl_ms")) ttl = n;
            else if (!strcmp(key, "ts")) { out.ts = n; saw |= SawTs; }
        } else if (kind == Json::Text) {
            if (!strcmp(key, "state")) {
                if (!strcmp(value, "clear")) out.action = Clear;
                else if (!strcmp(value, "alert")) out.state = AlertAhead;
                else if (!strcmp(value, "opp")) out.state = AlertSection;
                else return false;
                saw |= SawState;
            } else if (!strcmp(key, "type")) {
                out.type = type_of(value);
                saw |= SawType;
            } else if (!strcmp(key, "id")) {
                if (strlen(value) > IdMax) return false;   // cut, two alerts could look like one
                memcpy(out.id, value, strlen(value) + 1);
                saw |= SawId;
            } else if (!strcmp(key, "raw_type")) {
                snprintf(out.raw, sizeof(out.raw), "%.*s", int(RawMax), value);
            } else if (!strcmp(key, "model")) {
                nav_set_text(out.model, NavAlertTextMax, value);
            } else if (!strcmp(key, "color")) {
                nav_set_text(out.colour, NavAlertColourMax, value);
            } else if (!strcmp(key, "plate")) {
                if (strlen(value) <= NavAlertPlateMax) nav_set_text(out.plate, NavAlertPlateMax, value);   // half a plate is a wrong one
            }
        }
    }
    const unsigned need = SawV | SawState | SawId | SawTs | (out.action == Clear ? 0u : unsigned(SawType));
    if ((saw & need) != need) return false;
    if (out.state == AlertSection) out.type = AlertAverageSpeed;
    out.dir = eighth(out.dir_deg);
    out.ttl_ms = uint32_t(within(ttl, TtlMinMs, TtlMaxMs));
    return true;
}

// The alert on the HUD. All times are this side's own clock (milliseconds, may wrap).
class Slot {
public:
    enum Result { Ignored, Late, Started, Updated, Cleared, Held };
    // The phone may drop a section on the way and have it back two seconds later (seen on the road, 2026-12-24). Far from
    // its end a clear therefore takes effect only after HoldMs.
    enum { HoldMs = 3000, HoldMetres = 300 };
    Slot() : active_(false), held_(false), heard_(false), last_ts_(0), until_(0) { memset(&now_, 0, sizeof(now_)); }

    Result accept(const Packet& p, uint32_t now) {
        if (heard_ && p.ts < last_ts_ && last_ts_ - p.ts < ReorderMs) return Late;
        heard_ = true;
        last_ts_ = p.ts;
        const bool running = current(now) != 0;
        if (p.action == Clear) {
            if (!running || (p.id[0] && strcmp(p.id, now_.id))) return Ignored;
            if (held_) return Ignored;   // the repeated clear
            if (now_.state == AlertSection && now_.metres > HoldMetres) {
                if (int32_t(until_ - now) > HoldMs) until_ = now + HoldMs;
                held_ = true;
                return Held;
            }
            active_ = false;
            return Cleared;
        }
        const bool same = running && !strcmp(p.id, now_.id) && p.state == now_.state;
        const uint8_t before = now_.dir;
        const bool knew = now_.dir_deg >= 0;
        now_ = p;
        if (same && knew && p.dir_deg >= 0) {   // on the edge between two directions the arrow would flicker
            const int off = (p.dir_deg - 45 * before + 540) % 360 - 180;
            if (off > -30 && off < 30) now_.dir = before;
        }
        until_ = now + p.ttl_ms;
        held_ = false;
        active_ = true;
        return same ? Updated : Started;
    }
    // What to show, 0 = nothing. An alert nobody renews ends by itself.
    const Packet* current(uint32_t now) {
        if (active_ && int32_t(now - until_) >= 0) active_ = false;
        return active_ ? &now_ : 0;
    }
    void forget() { active_ = heard_ = held_ = false; }

private:
    bool active_, held_, heard_;
    int64_t last_ts_;
    uint32_t until_;
    Packet now_;
};

// An alert far ahead can wait. Off by default: Yanosik reports an unmarked car once, from 7 km and for 15 s, so waiting
// would hide it for good. Once shown an alert stays, also when the distance grows again. A section, and an alert without a distance, never wait.
class Reach {
public:
    Reach() { id_[0] = 0; seen_ = false; }
    // Shown now? from_m: from this distance on, 0 = from any.
    bool next(const Packet* p, int32_t from_m) {
        if (!p) return seen_ = false;
        const bool same = seen_ && !strcmp(p->id, id_);
        if (!same && from_m > 0 && p->state == AlertAhead && p->metres > from_m) return seen_ = false;
        seen_ = true;
        memcpy(id_, p->id, sizeof(id_));
        return true;
    }

private:
    bool seen_;
    char id_[IdMax + 1];
};

// An alert whose place is behind the car is over for the driver: shown for some metres more, then hidden, however long the
// phone keeps sending it. Back only when the place lies ahead again and comes nearer (turned round). A section is never
// hidden: one drives in it, and Yanosik does not refresh its direction. Nor is an unmarked car: it may be driving behind.
class Passed {
public:
    enum { Places = 4, ForgetMs = 300000, StepMs = 5000, BlindMs = 10000, NearerM = 30 };
    Passed() : last_(0), any_(false) { memset(place_, 0, sizeof(place_)); }
    // Shown now? speed_cms: the car's, -1 = not known; after_m: metres driven since it is behind, 0 = never hidden.
    bool next(const Packet* p, int speed_cms, unsigned after_m, uint32_t now) {
        const uint32_t dt = any_ ? now - last_ : 0;
        any_ = true;
        last_ = now;
        // Every place passed is behind by what the car drives, also while another alert has the picture.
        if (speed_cms > 0 && dt <= uint32_t(StepMs))
            for (int i = 0; i < Places; ++i) if (place_[i].behind) place_[i].driven += speed_cms * 1e-5 * dt;   // cm/s and ms to metres
        if (!p || !after_m || p->state != AlertAhead || p->type == AlertAverageSpeed || p->type == AlertUnmarked) return p != 0;
        Place& a = place_[find(p->id, now)];
        a.heard = now;
        const bool known = p->dir_deg >= 0;   // below 10 km/h it is not: nothing changes
        const bool behind = known && p->dir >= 3 && p->dir <= 5, ahead = known && (p->dir <= 1 || p->dir == 7);
        if (behind && !a.behind) {
            a.behind = true;
            a.driven = 0;
            a.since = now;
            a.first_m = p->metres;
        } else if (ahead && a.behind && (!a.hidden || (p->metres >= 0 && p->metres + NearerM <= a.far_m))) {
            a.behind = a.hidden = false;
        }
        if (!a.behind) return true;
        if (!a.hidden) {
            a.far_m = p->metres;
            // Without the car's speed the phone's distance tells, without both the time.
            a.hidden = a.driven >= after_m || (p->metres >= 0 && a.first_m >= 0 && p->metres - a.first_m >= int32_t(after_m)) ||
                       (speed_cms < 0 && p->metres < 0 && now - a.since >= uint32_t(BlindMs));
        } else if (p->metres > a.far_m) {
            a.far_m = p->metres;
        }
        return !a.hidden;
    }

private:
    struct Place {
        bool used, behind, hidden;
        char id[IdMax + 1];
        uint32_t heard, since;
        double driven;
        int32_t first_m, far_m;   // the phone's distance: when it came to lie behind; the largest since it is hidden
    };
    Place place_[Places];
    uint32_t last_;
    bool any_;
    int find(const char* id, uint32_t now) {
        int oldest = 0;
        for (int i = 0; i < Places; ++i) {
            if (place_[i].used && now - place_[i].heard >= uint32_t(ForgetMs)) place_[i].used = place_[i].behind = false;
            if (place_[i].used && !strcmp(place_[i].id, id)) return i;
            if (!place_[i].used || (place_[oldest].used && now - place_[i].heard > now - place_[oldest].heard)) oldest = i;
        }
        memset(&place_[oldest], 0, sizeof(Place));
        place_[oldest].used = true;
        memcpy(place_[oldest].id, id, strlen(id) + 1);
        return oldest;
    }
};

// Near a maneuver the road name matters, so an alert has its whole line only for a moment and is then folded: a small
// icon with the distance beside the name. A camera or a patrol comes back once, shortly before it, unless the maneuver is
// too close by then. Far from a maneuver the alert keeps the line.
struct FoldRules {
    uint32_t show_ms, remind_ms;
    int32_t remind_m, quiet_m;   // 0 = no reminder; no reminder this close to the maneuver
};
class Fold {
public:
    enum { ForgetMs = 60000, NoDistanceMs = 3000 };
    Fold() : seen_(false), reminded_(false), near_(false), state_(0), started_(0), last_(0), remind_until_(0), known_(0) { id_[0] = 0; }

    // step_m: metres to the maneuver, -1 = not known; near: close enough for the bar to count down.
    // doubtful: not worth the reminder. True: folded.
    bool next(const Packet* p, bool near, int32_t step_m, const FoldRules& r, uint32_t now, bool doubtful = false) {
        // A new step comes a moment before its distance: no reason to unfold.
        if (step_m >= 0) { near_ = near; known_ = now; }
        else if (now - known_ >= NoDistanceMs) near_ = false;
        if (!p) return false;
        // The same alert after a short silence (lost datagrams) is not a new one.
        if (!seen_ || strcmp(p->id, id_) || p->state != state_ || now - last_ >= ForgetMs) {
            seen_ = true;
            memcpy(id_, p->id, sizeof(id_));
            state_ = p->state;
            started_ = remind_until_ = now;
            reminded_ = p->metres >= 0 && p->metres <= r.remind_m;   // it starts this close: shown just now
        }
        last_ = now;
        if (!reminded_ && !doubtful && reminds(*p) && p->metres >= 0 && p->metres <= r.remind_m) {
            reminded_ = true;
            if (!near_ || step_m < 0 || step_m >= r.quiet_m) remind_until_ = now + r.remind_ms;
        }
        return near_ && now - started_ >= r.show_ms && int32_t(now - remind_until_) >= 0;
    }

private:
    bool seen_, reminded_, near_;
    uint8_t state_;
    char id_[IdMax + 1];
    uint32_t started_, last_, remind_until_, known_;
    static bool reminds(const Packet& p) {
        return p.state == AlertAhead && (p.type == AlertPolice || p.type == AlertUnmarked || p.type == AlertSpeedCamera ||
                                         p.type == AlertRedLight || p.type == AlertAverageSpeed);
    }
};

// What else the phone may know of a report (docs/road-alerts.md): which unmarked car it is, how old the report is and what
// other drivers think of it.
struct DetailRules {
    bool car, age, dim;
    uint32_t car_ms;             // on a route: a new alert has the car's plate in place of the distance this long
    unsigned dim_min, dim_rating;   // dimmed from this age on (minutes), and at this rating or below
};
inline bool doubtful(const Packet& p, const DetailRules& r) {
    return r.dim && p.state == AlertAhead && ((p.age_s >= 0 && uint32_t(p.age_s) >= r.dim_min * 60) || (p.rating >= 0 && unsigned(p.rating) <= r.dim_rating));
}

// The first seconds of an alert. A short silence (lost datagrams) does not start them again.
class Fresh {
public:
    enum { ForgetMs = 60000 };
    Fresh() : seen_(false), started_(0), last_(0) { id_[0] = 0; }
    bool next(const Packet* p, uint32_t for_ms, uint32_t now) {
        if (!p) return false;
        if (!seen_ || strcmp(p->id, id_) || now - last_ >= uint32_t(ForgetMs)) {
            seen_ = true;
            memcpy(id_, p->id, sizeof(id_));
            started_ = now;
        }
        last_ = now;
        if (now - started_ < for_ms) return true;
        started_ = now - for_ms;   // over for good, also when the clock wraps
        return false;
    }

private:
    bool seen_;
    char id_[IdMax + 1];
    uint32_t started_, last_;
};

// "3 min", "2 h"; "" when not known.
inline void age_text(int32_t age_s, char* out, size_t size) {
    out[0] = 0;
    if (age_s < 0) return;
    const int minutes = (age_s + 30) / 60;
    if (minutes < 60) snprintf(out, size, "%d min", minutes < 1 ? 1 : minutes);
    else if (minutes < 99 * 60) snprintf(out, size, "%d h", (minutes + 30) / 60);
    else snprintf(out, size, ">99 h");
}

// What the alert is, in words short enough for the place after the distance. The app's own class name says more than the type for some.
inline void describe(const Packet& p, bool polish, char* out, size_t size) {
    static const char* const kTypes[][2] = {
        {"Warning", "Uwaga"}, {"Police", "Policja"}, {"Unmarked", "Nieoznakowany"}, {"Speed camera", "Fotoradar"},
        {"Red light", "\xC5\x9Awiat\xC5\x82" "a"}, {"Section", "Odcinkowy"},
        {"Accident", "Wypadek"}, {"Roadworks", "Roboty drogowe"}, {"Hazard", "Zagro\xC5\xBC" "enie"}};
    static const struct { const char* raw; const char* text[2]; } kRaw[] = {
        {"RailroadCrossingCamera", {"Crossing", "Przejazd"}},
        {"DynamicInspection", {"Inspection", "Kontrola"}},
        {"DynamicStoppedVehicle", {"Stopped vehicle", "Stoj\xC4\x85" "cy pojazd"}},
        {"DynamicAnimals", {"Animals", "Zwierz\xC4\x99ta"}},
        {"DynamicTrafficJam", {"Traffic jam", "Korek"}},
        {"UndercoverDrone", {"Police drone", "Dron policji"}},
        {"UndercoverMotocycle", {"Unmarked bike", "Nieozn. motocykl"}},
        {"UndercoverOther", {"Unmarked", "Nieoznakowany"}}};
    const int l = polish ? 1 : 0;
    static const char kUndercover[] = "Undercover";
    const size_t n = sizeof(kUndercover) - 1;
    for (size_t i = 0; i < sizeof(kRaw) / sizeof(kRaw[0]); ++i)
        if (!strcmp(p.raw, kRaw[i].raw)) { snprintf(out, size, "%s", kRaw[i].text[l]); return; }
    if (p.type == AlertUnmarked && !strncmp(p.raw, kUndercover, n) && p.raw[n] && strlen(p.raw) <= n + 12) {
        const char* make = p.raw + n;   // "UndercoverSkoda": the make
        snprintf(out, size, "%s %s", polish ? "Nieozn." : "Unmarked", !strcmp(make, "Bmw") ? "BMW" : make);
        return;
    }
    snprintf(out, size, "%s", kTypes[p.type < AlertTypes ? p.type : 0][l]);
}

// Into the HUD packet; 0 = no alert.
inline void apply(const Packet* p, NavVectorFields& f, bool folded = false) {
    f.alert_state = f.alert_type = f.alert_stage = f.alert_flags = f.alert_hint = 0;
    f.alert_m = -1;
    f.alert_limit = f.alert_avg = 0;
    f.alert_text[0] = f.alert_car[0] = f.alert_plate[0] = f.alert_age[0] = 0;
    if (!p) return;
    f.alert_state = p->state;
    f.alert_type = p->type;
    f.alert_stage = p->stage;
    f.alert_flags = uint8_t(folded ? AlertFolded : 0);
    // Yanosik sets a section's direction once and keeps it through the bends: no arrow for one.
    if (p->type != AlertAverageSpeed) f.alert_flags |= uint8_t(p->dir << AlertDirShift);
    f.alert_m = p->metres;
    f.alert_limit = p->limit;
    f.alert_avg = p->avg;
    char text[64];
    describe(*p, (nav_style_of(f).text & TextPolish) != 0, text, sizeof(text));
    nav_set_text(f.alert_text, NavAlertTextMax, text);
}

// After apply(): the details into the HUD packet. show_car: the plate now (always without a route, else while Fresh).
inline void apply_details(const Packet* p, NavVectorFields& f, const DetailRules& r, bool show_car) {
    if (!p || !f.alert_state || p->state != AlertAhead) return;
    if (r.car && p->type == AlertUnmarked) {
        // Yanosik knows only the make or kind ("Skoda", "Dron"): alone it would not say that this is a police car, so the
        // usual words stay. The general ones take it in.
        const bool polish = (nav_style_of(f).text & TextPolish) != 0;
        if (p->model[0] && (p->plate[0] || p->colour[0])) {
            nav_set_text(f.alert_text, NavAlertTextMax, p->model);
        } else if (p->model[0] && !strcmp(f.alert_text, polish ? "Nieoznakowany" : "Unmarked")) {
            char text[64];
            snprintf(text, sizeof(text), "%s %s", polish ? "Nieozn." : "Unmarked", p->model);
            nav_set_text(f.alert_text, NavAlertTextMax, text);
        }
        if (show_car) nav_set_text(f.alert_plate, NavAlertPlateMax, p->plate);
        // Once the plate had its turn the line is the distance's, with the model alone.
        if (show_car || !p->plate[0]) nav_set_text(f.alert_car, NavAlertColourMax, p->colour);
    }
    if (r.age) {
        char age[16];
        age_text(p->age_s, age, sizeof(age));
        nav_set_text(f.alert_age, NavAlertAgeMax, age);
        if (age[0] && p->type == AlertRoadwork && (nav_style_of(f).text & TextPolish) && !strcmp(f.alert_text, "Roboty drogowe"))
            nav_set_text(f.alert_text, NavAlertTextMax, "Roboty");
    }
    if (doubtful(*p, r)) f.alert_flags |= AlertDim;
}

} // namespace alert
} // namespace aa_cluster
