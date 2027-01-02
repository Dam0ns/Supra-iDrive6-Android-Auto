// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Settings > HUD > Debug > Tests > "Load on the head unit" > test: our functions one after the other with made-up data, and what each
// would take of the whole head unit at the highest rate it really runs at (docs/load.md). `kombi-player --load-test RESULT`,
// a process of its own started by nbt-aad (load_host.hpp): a fault in it ends the test and nothing else. It draws into
// ordinary memory, never on the HUD, asks the car nothing and only reads our files.
//   gentle   below the priority of everything else, and after each piece of work it rests four times as long
//   rough    the clock goes in steps of 1 ms, so a short function runs many times for one measurement, which keeps its
//            data in the CPU's cache. The paced run beside it (one call, a pause, the next) shows the opposite case by
//            the thread's CPU clock. The higher of the two counts.
// Tests: tests/cluster_video/test_load_test.cpp.
#pragma once
#include <math.h>
#include <sched.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <algorithm>
#include <string>
#include <vector>
#ifdef __QNXNTO__
#include <sys/syspage.h>
#endif
#include "banner_icon.hpp"
#include "cluster/profiles/video.hpp"
#include "hud_options_file.hpp"
#include "hud_renderer.hpp"
#include "load_cost.hpp"
#include "load_files.hpp"
#include "media_card.hpp"
#include "nav_vector.hpp"
#include "nbt_paths.hpp"
#include "picture_priority.hpp"
#include "raw_frame_dump.hpp"
#include "ring_guide.hpp"
#include "road_alert.hpp"
#include "temps_card.hpp"

namespace aa_cluster {

inline uint64_t load_now_us() {
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return uint64_t(t.tv_sec) * 1000000u + uint64_t(t.tv_nsec) / 1000;
}

inline unsigned load_cpus() {
#ifdef __QNXNTO__
    return _syspage_ptr->num_cpu ? _syspage_ptr->num_cpu : 1;
#else
    return 1;
#endif
}

namespace loadtest {

enum Item {
    Turn = 0, Ring, Alert, Cruise, IdlePage, MediaCard, TempsPage, Packet, AlertText, IconSearch, Settings, Windows, RingNear, RingFar,
    RingLoad, MapPicture, Items
};
struct Row {
    const char* key;
    const char *pl, *en;    // no Polish letters: iDrive's own lines are drawn without them elsewhere too
    double per_s;           // the highest rate it runs at while driving
};
inline const Row& row(int i) {
    static const Row rows[Items] = {
        {"turn", "HUD: strzalka i odleglosc", "HUD: maneuver and distance", 4},                 // NavMinGapMs
        {"ring", "HUD: rondo z mapy", "HUD: roundabout from the map", 4},
        {"alert", "HUD: alert Yanosika", "HUD: road alert", 4},
        {"cruise", "HUD: karta dalekiej trasy", "HUD: long stretch card", 1},
        {"idle", "HUD: strona bez celu", "HUD: page without a destination", 1},
        {"media", "HUD: karta muzyki", "HUD: media card", 1},
        {"temps", "HUD: strona temperatur", "HUD: temperatures page", 1},
        {"packet", "HUD: pakiety nawigacji", "HUD: navigation packets", 4},
        {"alert-text", "Yanosik: odbior danych", "Road alerts: reading", 2},
        {"icon-search", "Mapa: szukanie ikony (test)", "Map: finding the icon (test)", 5},       // IconEveryUs
        {"settings", "Ustawienia: sprawdzanie", "Settings: checking", 1},
        {"windows", "Okna BMW na HUD: sprawdzanie", "BMW's HUD windows: checking", 0.5},
        {"osm-near", "Ronda z OSM: z bliska", "Roundabouts from OSM: near", 1},                  // one GPS fix a second
        {"osm-far", "Ronda z OSM: z daleka", "Roundabouts from OSM: far", 1},
        {"osm-load", "Ronda z OSM: wczytanie bazy", "Roundabouts from OSM: loading", 0},         // once at the start
        {"map-picture", "Zapis obrazu mapy (test)", "Saving a map picture (test)", 1.0 / 30},    // each maneuver, while the test is on
    };
    return rows[i];
}

// ---- the work ----
class Work {
public:
    enum { PhoneW = nbt::cluster::VideoProfile::SourceWidth, PhoneH = nbt::cluster::VideoProfile::SourceHeight,
           HudW = nbt::cluster::VideoProfile::HudWidth, HudH = nbt::cluster::VideoProfile::HudHeight, Places = 48 };
    Work() : picture_(0), phone_(0), calls_(0), now_(1000), places_(0) {}
    ~Work() { free(picture_); free(phone_); unlink(nbt::load::kLoadPicture); }

    // False = nothing to run it on here; why says what is missing.
    bool prepare(int item, const char*& why) {
        why = "";
        if (!picture_) picture_ = static_cast<uint8_t*>(malloc(PhoneW * PhoneH * 4));
        if (!picture_) { why = "no memory"; return false; }
        if (item == IconSearch || item == MapPicture) return make_phone(why);
        if (item == Settings) return true;
        if (item == Windows && access("/dev/screen", F_OK)) { why = "no /dev/screen"; return false; }
        if (item == RingLoad) return find_base(why);
        if (item == RingNear || item == RingFar) return find_base(why) && load_base(item == RingFar, why);
        make_step(item);
        return true;
    }

    void run(int item) {
        ++calls_;
        hud::Canvas cv = {picture_, HudW, HudH, HudW * 4};
        switch (item) {
        case Turn: case Ring: case Alert: case Cruise: case IdlePage:
            state_.f.step_m = 150 + int(calls_ % 90) * 10;
            snprintf(state_.f.dist_text, sizeof(state_.f.dist_text), "%d", int(state_.f.step_m));
            hud::render_hud(state_, now_ += 250, cv, 255);
            break;
        case MediaCard: {
            card::Info info;
            memset(&info, 0, sizeof(info));
            info.style = card::Minimal;
            info.position_ms = (calls_ % 200) * 1000;
            info.duration_ms = 215000;
            nav_set_text(info.title, 60, "Zażółć gęślą jaźń (Live at the Test Bench)");
            nav_set_text(info.artist, 60, "The Load Testers");
            nav_set_text(info.album, 60, "Long Way Home");
            card::render(info, 0, picture_, nbt::cluster::VideoProfile::ContentWidth * 4);
            break;
        }
        case TempsPage: {
            temps::Info info;
            info.fahrenheit = false;
            info.polish = true;
            info.oil = 900 + int(calls_ % 80);
            info.coolant = 880;
            info.outside = 35;
            temps::render(info, picture_, nbt::cluster::VideoProfile::ContentWidth * 4);
            break;
        }
        case Packet: {
            static NavVectorFields read;
            state_.f.step_m = int(calls_ % 1000);
            const unsigned n = nav_vector_payload(packet_, sizeof(packet_), state_.f);
            if (parse_nav_vector(packet_, n, read) && !nav_same_picture(read, state_.f)) ++sink_;
            break;
        }
        case AlertText: {
            char text[320];
            const int n = snprintf(text, sizeof(text), "{\"v\":1,\"state\":\"alert\",\"type\":\"SPEEDCAM\",\"id\":\"load-1\",\"dist_m\":%u,"
                                   "\"limit\":90,\"dir_deg\":10,\"age_s\":300,\"rating\":8,\"ttl_ms\":5000,\"ts\":%u}", 900 - calls_ % 800, calls_);
            alert::Packet p;
            if (alert::parse(text, size_t(n), p)) {
                slot_.accept(p, now_ += 500);
                NavVectorFields& f = state_.f;
                const alert::Packet* const shown = slot_.current(now_);
                alert::apply(shown, f, false);
            }
            break;
        }
        case IconSearch: {
            BannerBox box = {0, 0, 0, 0};
            if (reader_.read(phone_, PhoneW, PhoneH, PhoneW * 4, box, icon_)) ++sink_;
            break;
        }
        case Settings: {
            hud::HudOptionsCache& c = hud::hud_options_cache();
            c.checked = 0;                      // as in the next second
            hud::hud_options_now(options_);
            sink_ += hud::beta_setting() + nbt::flagSet("kombi-card") + nbt::flagSet("kombi-temps") + nbt::flagSet("kombi-card-first");
            break;
        }
        case Windows: {
            std::string who;
            sink_ += priority::scan_cluster_windows("/dev/screen", unsigned(nbt::cluster::VideoProfile::ScreenDisplayId),
                                                    nbt::cluster::VideoProfile::windowId(), nbt::cluster::VideoProfile::factoryWindowId(), 0, who);
            break;
        }
        case RingNear: case RingFar: {
            // Each call a step of its own: the search runs every time, as in the worst case, one a GPS fix.
            const Place& p = place_[calls_ % places_];
            now_ += 1000;
            NavVectorFields& f = state_.f;
            nav_clear(f);
            f.flags = FlagGuidance | FlagStepMetres | FlagExitNumber | FlagExitAngle;
            f.aa_type = 34;
            f.exit_number = 2;
            f.exit_angle = 180;
            f.step_seq = calls_;
            f.step_m = item == RingNear ? p.to_go : p.to_go + 400;
            const RingGuide::Fix fix = {now_ - 100, p.lat, p.lon, 0, p.heading, 5};
            if (guide_.next(f, fix, RingGuide::On, now_)) guide_.apply(f);
            break;
        }
        case RingLoad: {
            RoundaboutDb db;
            RoundaboutWays ways;
            if (db.load(base_.c_str())) sink_ += ways.load(ways_.c_str(), db);
            break;
        }
        case MapPicture:
            sink_ += raw_frame_write(phone_, PhoneW, PhoneH, PhoneW * 4, nbt::load::kLoadPicture);
            break;
        }
    }
    void done(int item) { if (item == MapPicture) unlink(nbt::load::kLoadPicture); }    // it lies in RAM
    unsigned places() const { return places_; }

private:
    struct Place { double lat, lon; float heading; int to_go; };
    uint8_t *picture_, *phone_;
    unsigned calls_;
    uint32_t now_;
    hud::NavState state_;
    uint8_t packet_[MaxNavPayload];
    alert::Slot slot_;
    CardReader reader_;
    VideoIcon icon_;
    hud::HudOptions options_;
    RingGuide guide_;           // its own: the live one keeps a state and writes the drive's log lines
    std::string base_, ways_;
    Place place_[Places];
    unsigned places_;
    volatile unsigned sink_;
    Work(const Work&);
    Work& operator=(const Work&);

    void make_step(int item) {
        NavVectorFields& f = state_.f;
        nav_clear(f);
        state_.icon = 0;
        f.flags = FlagGuidance | FlagStepMetres;
        f.aa_type = 8;          // a right turn
        f.aa_unit = 1;
        f.step_m = 400;
        f.dest_m = 23000;
        f.dest_s = 1500;
        nav_set_text(f.dist_text, NavDistTextMax, "400");
        nav_set_text(f.dest_text, NavDistTextMax, "23");
        nav_set_text(f.eta, NavDistTextMax, "15:31");
        nav_set_text(f.road, NavTextMax, "S10 DK91 ul. Grudziądzka");
        f.status_dot = DotYellow;
        f.has_style = true;
        f.style = nav_style_default();
        f.style.text |= TextComma | TextPolish;
        for (f.lanes = 0; f.lanes < 4; ++f.lanes) {
            NavLane& l = f.lane[f.lanes];
            l.count = 1;
            l.shape[0] = uint8_t(f.lanes < 2 ? 1 : 5);
            l.highlighted[0] = f.lanes > 1;
        }
        if (item == Ring) {
            f.aa_type = 34;
            f.lanes = 0;
            f.flags |= FlagExitNumber | FlagExitAngle;
            f.exit_number = 3;
            f.exit_angle = 270;
            f.style.text |= TextRingDrawn;
        } else if (item == Alert) {
            f.alert_state = AlertAhead;
            f.alert_type = AlertUnmarked;
            f.alert_m = 700;
            f.alert_limit = 90;
            nav_set_text(f.alert_text, NavAlertTextMax, "Nieozn. Skoda");
        } else if (item == Cruise) {
            f.flags |= FlagCruise;
            f.oil = 950;
            f.coolant = 900;
            f.outside = 35;
            nav_set_text(f.title, NavTextMax, "Zażółć gęślą jaźń");
        } else if (item == IdlePage) {
            f.flags = 0;
            f.idle_view = 1;
            f.oil = 950;
            f.coolant = 900;
            f.outside = 35;
        }
    }

    // A phone picture with a green maneuver card where Google Maps puts it.
    void fill(int x0, int y0, int w, int h, int r, int g, int b) {
        for (int y = y0; y < y0 + h && y < PhoneH; ++y)
            for (int x = x0; x < x0 + w && x < PhoneW; ++x) {
                uint8_t* const p = phone_ + (y * PhoneW + x) * 4;
                p[0] = uint8_t(b); p[1] = uint8_t(g); p[2] = uint8_t(r); p[3] = 255;
            }
    }
    bool make_phone(const char*& why) {
        if (phone_) return true;
        phone_ = static_cast<uint8_t*>(malloc(PhoneW * PhoneH * 4));
        if (!phone_) { why = "no memory"; return false; }
        fill(0, 0, PhoneW, PhoneH, 233, 236, 239);
        fill(0, 0, 300, 140, 195, 236, 207);
        fill(200, 60, 22, 420, 15, 83, 255);
        fill(331, 94, 425, 175, 0, 109, 111);
        fill(331, 269, 425, 70, 255, 255, 255);
        fill(380, 136, 8, 37, 255, 255, 255);
        fill(380, 136, 32, 8, 255, 255, 255);
        fill(404, 126, 8, 28, 255, 255, 255);
        for (int k = 0; k < 14; ++k) fill(450 + k * 20, 116, 12, 30, 255, 255, 255);
        for (int k = 0; k < 6; ++k) fill(352 + k * 16, 292, 10, 20, 26, 102, 51);
        for (int k = 0; k < 8; ++k) fill(470 + k * 16, 292, 10, 20, 71, 71, 71);
        return true;
    }

    bool find_base(const char*& why) {
        const nbt::FilePath data = nbt::dataFile("roundabouts.bin"), app = nbt::appFile("roundabouts.bin");
        const bool in_data = access(data.c_str(), R_OK) == 0;
        if (!in_data && access(app.c_str(), R_OK)) { why = "roundabouts.bin is not in the car"; return false; }
        base_ = in_data ? data.c_str() : app.c_str();
        ways_ = in_data ? nbt::dataFile("roundabout-ways.bin").c_str() : nbt::appFile("roundabout-ways.bin").c_str();
        return true;
    }
    // Places on the way in to roundabouts all over the base, 100 m before them.
    bool load_base(bool far, const char*& why) {
        RoundaboutDb& db = guide_.db();
        if (!db.size() && !db.load(base_.c_str())) { why = "roundabouts.bin is damaged"; return false; }
        if (far && !guide_.ways().cells() && !guide_.ways().load(ways_.c_str(), db)) { why = "roundabout-ways.bin is not in the car"; return false; }
        if (places_) return true;
        for (unsigned k = 0; k < Places * 4 && places_ < Places; ++k) {
            const RbRing* r = 0;
            const RbArm* a = 0;
            const uint32_t n = uint32_t(uint64_t(db.all_arms()) * (k * 37 % (Places * 4)) / (Places * 4));
            if (!db.by_number(n, r, a) || !(a->flags & RoundaboutDb::In)) continue;
            const float fx = a->far_x * 2.f, fy = a->far_y * 2.f, ux = fx - a->near_x * 2.f, uy = fy - a->near_y * 2.f, l = sqrtf(ux * ux + uy * uy);
            if (l < 1) continue;
            Place& p = place_[places_++];
            const float x = fx + ux / l * 60, y = fy + uy / l * 60;
            p.lat = r->lat_e6 * 1e-6 + y / 111195.0;
            p.lon = r->lon_e6 * 1e-6 + x / (111195.0 * cos(r->lat_e6 * 1e-6 * 0.017453292519943295));
            p.heading = atan2f(-ux, -uy) * 57.29578f;
            if (p.heading < 0) p.heading += 360;
            p.to_go = int(sqrtf(x * x + y * y) - RoundaboutDb::radius(*r));
        }
        if (!places_) why = "the base has no way in";
        return places_ != 0;
    }
};

// ---- the measuring ----
struct Pace {                   // the tests make it shorter
    unsigned batch_ms, batches, paced;
    unsigned rest_ms(unsigned worked_ms) const { return std::max(worked_ms * 4, batch_ms); }
};
inline Pace usual_pace() { const Pace p = {15, 9, 12}; return p; }

struct Result {
    bool ran;
    const char* why;
    unsigned calls;
    double us, worst_us, paced_us;    // one call: the middle batch, the worst batch, the paced run (< 0 = not measured)
    double counted_us() const { return paced_us > us ? paced_us : us; }
    double pct(double per_s, unsigned cpus) const { return counted_us() * per_s / 1e4 / (cpus ? cpus : 1); }
};

inline uint64_t thread_us() {
    timespec t;
    return clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t) ? 0 : uint64_t(t.tv_sec) * 1000000u + uint64_t(t.tv_nsec) / 1000;
}

inline Result measure_item(Work& work, int item, const Pace& pace, const volatile bool& stop) {
    Result r = {false, "", 0, 0, 0, -1};
    if (!work.prepare(item, r.why)) return r;
    unsigned n = 1;
    uint64_t us = 0;
    // How many calls fill one batch; the first ones only warm up.
    for (;;) {
        const uint64_t t = load_now_us();
        for (unsigned i = 0; i < n; ++i) work.run(item);
        us = load_now_us() - t;
        r.calls += n;
        usleep(pace.rest_ms(unsigned(us / 1000)) * 1000);
        if (stop) { r.why = "stopped"; return r; }
        if (us >= pace.batch_ms * 1000u || n >= 1u << 20) break;
        n = us < pace.batch_ms * 100u ? n * 8 : unsigned(double(n) * pace.batch_ms * 1000 / us) + 1;
    }
    const unsigned batches = us > pace.batch_ms * 4000u ? 3 : pace.batches;    // slow ones: fewer
    std::vector<double> each;
    for (unsigned b = 0; b < batches; ++b) {
        const uint64_t t = load_now_us();
        for (unsigned i = 0; i < n; ++i) work.run(item);
        us = load_now_us() - t;
        r.calls += n;
        each.push_back(double(us) / n);
        usleep(pace.rest_ms(unsigned(us / 1000)) * 1000);
        if (stop) { r.why = "stopped"; return r; }
    }
    std::sort(each.begin(), each.end());
    r.us = each[each.size() / 2];
    r.worst_us = each.back();
    if (r.us < pace.batch_ms * 1000 && row(item).per_s > 0) {
        uint64_t sum = 0;
        for (unsigned i = 0; i < pace.paced && !stop; ++i) {
            usleep(50000);
            const uint64_t t = thread_us();
            work.run(item);
            sum += thread_us() - t;
        }
        r.paced_us = pace.paced ? double(sum) / pace.paced : -1;
        r.calls += pace.paced;
    }
    if (stop) { r.why = "stopped"; return r; }
    r.ran = true;
    return r;
}
inline Result measure(Work& work, int item, const Pace& pace, const volatile bool& stop) {
    const Result r = measure_item(work, item, pace, stop);
    work.done(item);
    return r;
}

// Whether the CPU clocks can be trusted for short pieces of work: 40 pieces of about 0.4 ms, each right after a rest,
// against the same work in one go. About 100 % = yes.
inline void check_clock(const Pace& pace) {
    struct Spin { static unsigned go(unsigned n) { volatile unsigned v = 1; while (n--) v = v * 1103515245u + 12345u; return v; } };
    unsigned n = 20000;
    uint64_t us = 0;
    for (;;) {
        const uint64_t t = load_now_us();
        Spin::go(n);
        us = load_now_us() - t;
        if (us >= pace.batch_ms * 1000u || n > 1u << 30) break;
        n *= 2;
    }
    const unsigned piece = unsigned(double(n) * 400 / us) + 1, pieces = 40;
    const uint64_t whole = thread_us();
    Spin::go(piece * pieces);
    const uint64_t expected = thread_us() - whole;
    uint64_t sum = 0;
    for (unsigned i = 0; i < pieces; ++i) {
        usleep(2000);
        const uint64_t t = thread_us();
        Spin::go(piece);
        sum += thread_us() - t;
    }
    timespec step = {0, 0};
    clock_getres(CLOCK_MONOTONIC, &step);
    printf("AA_LOAD clock: step %ld us, short work counted %u of %u us by the CPU clock\n", long(step.tv_nsec / 1000), unsigned(sum), unsigned(expected));
}

inline bool more_pct(const nbt::load::LoadRow& a, const nbt::load::LoadRow& b) { return a.pct100 > b.pct100; }
inline void print_rows(const std::vector<nbt::load::LoadRow>& rows, std::string& out) {
    for (size_t i = 0; i < rows.size(); ++i) {
        char line[160];
        snprintf(line, sizeof(line), "%d|%s|%s|%s\n", rows[i].pct100, rows[i].key, rows[i].pl, rows[i].en);
        out += line;
    }
}

inline volatile bool& stopped() { static volatile bool stop = false; return stop; }
inline void on_stop(int) { stopped() = true; }

} // namespace loadtest

// result: written when the test went through to its end, the greatest load first. player_rows: load_cost.hpp's.
inline int load_test(const char* result, const char* player_rows, const loadtest::Pace& pace, unsigned cpus) {
    using namespace loadtest;
    printf("AA_LOAD test started: %d functions, %u cores; percents are of the whole head unit\n", int(Items), cpus);
    check_clock(pace);
    std::vector<nbt::load::LoadRow> rows;
    // On the heap: about 1 MB of state, more than a stack may hold.
    Work* const work = new Work;
    for (int i = 0; i < Items && !stopped(); ++i) {
        const Row& what = row(i);
        const Result r = measure(*work, i, pace, stopped());
        if (!r.ran) {
            printf("AA_LOAD %s: not tested: %s\n", what.key, r.why);
        } else if (what.per_s <= 0) {
            printf("AA_LOAD %s (%s): %.1f ms, once at the start\n", what.key, what.en, r.us / 1000);
        } else {
            const double pct = r.pct(what.per_s, cpus);
            printf("AA_LOAD %s (%s): %.3f ms a call (worst %.3f, paced %.3f), at most %.2f a second = %.2f %%\n", what.key, what.en,
                   r.us / 1000, r.worst_us / 1000, r.paced_us / 1000, what.per_s, pct);
            nbt::load::LoadRow out;
            memset(&out, 0, sizeof(out));
            out.pct100 = int(pct * 100 + 0.5);
            snprintf(out.key, sizeof(out.key), "%s", what.key);
            snprintf(out.pl, sizeof(out.pl), "%s", what.pl);
            snprintf(out.en, sizeof(out.en), "%s", what.en);
            rows.push_back(out);
        }
        fflush(stdout);
    }
    delete work;
    if (stopped()) { printf("AA_LOAD test stopped before its end\n"); fflush(stdout); return 4; }
    // What the player measured itself while it last worked: with the graphics chip, which this test cannot use.
    if (FILE* f = fopen(player_rows, "r")) {
        char line[200];
        nbt::load::LoadRow r;
        while (fgets(line, sizeof(line), f))
            if (nbt::load::loadRowParse(line, r)) {
                printf("AA_LOAD live %s (%s): %d.%02d %%\n", r.key, r.en, r.pct100 / 100, r.pct100 % 100);
                for (size_t i = rows.size(); !strcmp(r.key, "icon") && i--;)      // the real one instead of the one tried out here
                    if (!strcmp(rows[i].key, row(IconSearch).key)) rows.erase(rows.begin() + long(i));
                rows.push_back(r);
            }
        fclose(f);
    }
    std::stable_sort(rows.begin(), rows.end(), &more_pct);
    std::string text;
    print_rows(rows, text);
    const std::string next = std::string(result) + ".tmp";
    FILE* const f = fopen(next.c_str(), "w");
    bool ok = f && fwrite(text.data(), 1, text.size(), f) == text.size();
    if (f && fclose(f)) ok = false;
    ok = ok && rename(next.c_str(), result) == 0;
    if (!ok) unlink(next.c_str());
    printf("AA_LOAD test finished%s\n", ok ? "" : ", but its result could not be written");
    fflush(stdout);
    return ok ? 0 : 3;
}

inline int load_test_main(const char* program, const char* result) {
    signal(SIGTERM, &loadtest::on_stop);
    signal(SIGINT, &loadtest::on_stop);
    signal(SIGHUP, &loadtest::on_stop);
    signal(SIGPIPE, SIG_IGN);
#ifdef __QNXNTO__
    // Below the 10 that nbt-aad, iDrive and most of the head unit run at.
    struct sched_param p;
    memset(&p, 0, sizeof(p));
    p.sched_priority = 7;
    if (pthread_setschedparam(pthread_self(), SCHED_RR, &p)) {
        printf("AA_LOAD test not started: cannot lower its priority\n");
        return 5;
    }
#endif
    nbt::initPaths(program);
    return load_test(result, nbt::load::kLoadPlayer, loadtest::usual_pace(), load_cpus());
}

} // namespace aa_cluster
