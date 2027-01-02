// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#include "load_threads.hpp"
#include "bridge.hpp"
#include "cluster/profiles/video.hpp"
#include "router.hpp"
#include "manifest.hpp"
#include "atomic.hpp"
#include "credits.hpp"
#include "encoded_queue.hpp"
#include <stdlib.h>
#include <string.h>
#include "native/qnx_abi.hpp"
#include "nbt_paths.hpp"
#include <pthread.h>
#include <sys/wait.h>
#include <signal.h>
#include "service_spawn.hpp"
#include "service_log.hpp"
#include "player_service.hpp"
#include "recovery.hpp"
#include "../video_settings.hpp"
#include "picture_priority.hpp"
#include "car/car_status.hpp"
#include "car/engine_temps.hpp"
#include "idrive_language.hpp"
#include "hud_options_file.hpp"
#include "hud_simulation.hpp"
#include "log_privacy.hpp"
#include "hud_settings.hpp"
#include "hud_idle.hpp"
#include "raw_frame_saver.hpp"
#include "moment.hpp"
#include "demo/gate.hpp"
#include "hud_remote_feed.hpp"
#include "hud_bmw_lanes.hpp"
#include <time.h>
#include "road_alert.hpp"
#include "ring_guide.hpp"
#include "roundabout_hold.hpp"
#include "step_distance.hpp"
#include "alert_speed.hpp"
#include <string>

using namespace aa_cluster;
using kombi::pip::detail::millis;

namespace {

static EncodedQueue queue;
// Each epoch includes its map choice in bits 1-3 and its active flag in bit 0.
static nbt::cluster::MapProfile map_profile = nbt::cluster::MapOff; // session thread only
// Router writes state on the session thread; only the worker writes connected.
static unsigned state, connected, resync_flag;
static unsigned io_timeout_ms = 3000;
static unsigned session_live, wanted;
static unsigned sessions_ended;   // counts them, for the worker
static uint32_t setting_checked;
static Credits credits;
static ClusterAck acknowledge;
static Router router;
static uint8_t manifest[16384];

// ---- media card feed (the player draws it, media_card.hpp) ----------------------------------------------------------
// Shown instead of the phone's map while: the setting is on (NBT_KOMBI_CARD, else the kombi-card flag file from
// iDrive: Settings > Cluster panel), music plays, no Android Auto route is up (or "Media card before navigation"
// is ticked), nothing ranks higher (picture_priority.hpp), and the map stream is live (the player owns the picture).
// Style: NBT_KOMBI_CARD_STYLE=minimal|square, else the kombi-card-square flag file.
struct CardFeed {
    pthread_mutex_t mu;
    char title[CardTextMax + 1], artist[CardTextMax + 1], album[CardTextMax + 1];
    unsigned state, position_s, duration_s;
    uint32_t updated, art_id, version;
    bool guidance;
    uint8_t* art;
    unsigned art_size;
};
static CardFeed card_feed = {PTHREAD_MUTEX_INITIALIZER, "", "", "", 0, 0, 0, 0, 0, 0, false, 0, 0};
static uint8_t* card_buffer;            // worker only: one Card payload

// ---- the temperatures page and the picture's priority (picture_priority.hpp) ---------------------------------------
// The values come from nbt-aad's temperature reader (car/engine_temps_observer.hpp) every 2 s; whether the page is on,
// in which unit, and whether the media card goes before navigation are read here once a second.
struct TempsFeed {
    pthread_mutex_t mu;
    int oil, coolant, outside;
    unsigned version;
};
static TempsFeed temps_feed = {PTHREAD_MUTEX_INITIALIZER, nbt::car::kTempNone, nbt::car::kTempNone, nbt::car::kTempNone, 0};
// The car's state for the HUD (car/car_status.hpp), worked out on the temperature reader's thread every 2 s: reading the
// collector's file never holds up the picture, and a reader that hangs only makes the state disappear.
struct StatusFeed {
    pthread_mutex_t mu;
    unsigned dot, flags; // StatusDot, StatusFlag
    int load;           // the filter's, %, with StatusRegenSoon
    int egt, hot;       // hot: the oil or coolant that is too hot
    unsigned at;        // when it was worked out, 0 = never
    int warm_oil, warm_gearbox, hot_oil, hot_coolant;   // what the active profile asks for; warm_oil 0 = no state wanted
};
static StatusFeed status_feed = {PTHREAD_MUTEX_INITIALIZER, 0, 0, 0, NavTempNone, NavTempNone, 0, 0, 40, 0, 0};
enum { StatusMaxAgeMs = 10000 };
// The car's wheel speed for the approach bar (car/vehicle.cpp): cm/s and when it came. The car says nothing while it
// stands, so a last 0 stays; a moving speed counts for SpeedMaxAgeMs.
static unsigned speed_cms, speed_ms;    // speed_ms 0 = never
enum { SpeedMaxAgeMs = 5000 };
// Younger than most_ms? Signed: another thread may have stored a value after this round read its clock (and millis() | 1
// is up to 1 ms ahead by itself), which is new, not 49 days old.
static bool fresh(uint32_t now, uint32_t at, int32_t most_ms) { return int32_t(now - at) < most_ms; }
static unsigned car_night;              // the car's day/night signal, 1 = night; day until it says otherwise
// The newest GPS fix (car/gps.cpp), for the roundabout the car is in.
struct FixFeed {
    pthread_mutex_t mu;
    RoundaboutHold::Fix fix;
    RingGuide::Fix place;               // the same fix with its position
};
static FixFeed fix_feed = {PTHREAD_MUTEX_INITIALIZER, {0, 0, 0}, {0, 0, 0, 0, 0, 0}};
// The roundabout base (tools/osm-roundabouts): <data dir>/roundabouts.bin, else the app dir's; read again when it changes.
static void ring_say(const char* line) { puts(line); }
static uint32_t ring_clock() {
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return uint32_t(t.tv_sec) * 1000000u + uint32_t(t.tv_nsec / 1000);
}
struct RingBase {
    bool looked;
    uint32_t checked;
    off_t size, ways_size;
    time_t mtime, ways_mtime;
    void look(RingGuide& g, uint32_t now) {      // the worker, every 10 s
        if (looked && uint32_t(now - checked) < 10000) return;
        checked = now;
        const nbt::FilePath data = nbt::dataFile("roundabouts.bin"), app = nbt::appFile("roundabouts.bin");
        struct stat st;
        const char* path = stat(data.c_str(), &st) == 0 ? data.c_str() : stat(app.c_str(), &st) == 0 ? app.c_str() : 0;
        if (!path) {
            if (!looked) printf("[AA rings] no base: roundabouts.bin is not in the car, roundabouts as before\n");
            looked = true;
            return;
        }
        const nbt::FilePath ways_file = path == data.c_str() ? nbt::dataFile("roundabout-ways.bin") : nbt::appFile("roundabout-ways.bin");
        struct stat ws;
        const bool ways = stat(ways_file.c_str(), &ws) == 0;
        if (!ways) ws.st_size = ws.st_mtime = 0;
        if (looked && st.st_size == size && st.st_mtime == mtime && ws.st_size == ways_size && ws.st_mtime == ways_mtime) return;
        looked = true;
        ways_size = ws.st_size;
        ways_mtime = ws.st_mtime;
        size = st.st_size;
        mtime = st.st_mtime;
        const uint32_t t = ring_clock();
        g.reset();
        if (g.db().load(path)) printf("[AA rings] base loaded: %u roundabouts, map of %u (%u ms)\n", unsigned(g.db().size()), unsigned(g.db().date()), unsigned((ring_clock() - t) / 1000));
        else printf("[AA rings] no base: %s is damaged or not one%s\n", path, g.db().size() ? ", the old one stays" : "");
        const uint32_t t2 = ring_clock();
        if (g.ways().load(ways_file.c_str(), g.db()))
            printf("[AA rings] roads loaded: roundabouts known from %d m away (%u cells, %u ms)\n", g.ways().reach(), unsigned(g.ways().cells()), unsigned((ring_clock() - t2) / 1000));
        else printf("[AA rings] no roads: roundabout-ways.bin %s, roundabouts known from %d m away\n", ways ? "is damaged or of another base" : "is not in the car", int(RingGuide::FromM));
    }
};
static unsigned route_ended;            // the phone said the guidance is over (nav_core.cpp); any thread
static unsigned gear_park;             // for the HUD demo: 0 not known, 1 in P, 2 another gear (car/vehicle.cpp)
static unsigned oem_active;             // the factory navigation has the cluster (nav_core.cpp); any thread

// ---- the vector HUD feed (the player draws it, hud_renderer.hpp) ----------------------------------------------------
// With NBT_KOMBI_HUD_VECTOR on, navigation's turn of the picture (tier 4) shows the next maneuver drawn by the player
// instead of the phone's map; the tiers and their order stay as they are. A NavVector goes out when what it draws
// changed, at most every NavMinGapMs, and again every NavRefreshMs (a restarted player draws it at once).
struct NavFeed {
    pthread_mutex_t mu;
    bool valid;
    unsigned version;
    NavVectorFields f;
};
static NavFeed nav_feed = {PTHREAD_MUTEX_INITIALIZER, false, 0, NavVectorFields()};
enum { NavMinGapMs = 250, NavRefreshMs = 1000 };
// Road alerts from the phone (road_alert.hpp): the listener's thread puts them in, the worker shows them.
struct AlertFeed {
    pthread_mutex_t mu;
    alert::Slot slot;
};
static AlertFeed alert_feed = {PTHREAD_MUTEX_INITIALIZER, alert::Slot()};
static unsigned alerts_wanted;          // hud-vector.conf alerts = on, and the HUD can show them
// Raw map pictures to USB (raw_frame_saver.hpp): the worker says when the phone's map is navigation's picture.
static unsigned frames_wanted;
// "Media card before navigation": NBT_KOMBI_CARD_FIRST in nbt-aad.env, else the kombi-card-first flag file.
static bool card_first_setting() {
    const char* e = getenv("NBT_KOMBI_CARD_FIRST");
    if (e && *e) return !nbt::car::envOff(e);
    return nbt::flagSet("kombi-card-first");
}

static void copy_text(char* out, const char* in) {
    unsigned n = card_text_len(in);
    memcpy(out, in ? in : "", n);
    out[n] = 0;
}
static bool card_setting(unsigned* style) {
    const char* e = getenv("NBT_KOMBI_CARD");
    bool on;
    if (e && *e) on = !(strcmp(e, "0") == 0 || strcmp(e, "off") == 0 || strcmp(e, "no") == 0 || strcmp(e, "false") == 0);
    else on = nbt::flagSet("kombi-card");
    const char* s = getenv("NBT_KOMBI_CARD_STYLE");
    if (s && *s) *style = strcmp(s, "square") == 0 ? 2u : 1u;
    else *style = nbt::flagSet("kombi-card-square") ? 2u : 1u;
    return on;
}

static unsigned load(const unsigned* value) {
    return atomic_load(value);
}

static unsigned exchange(unsigned* value, unsigned next) {
    return atomic_exchange(value, next);
}

static void store(unsigned* value, unsigned next) {
    atomic_store(value, next);
}

static bool ready() {
    return load(&connected) != 0;
}

static bool resync() {
    return exchange(&resync_flag, 0) != 0;
}

static unsigned change_state(bool active) {
    // Increment the generation even when the active bit does not change.
    unsigned next = ((load(&state) & ~15u) + 16) | (unsigned(map_profile) << 1) | unsigned(active);
    store(&state, next);
    return next;
}

static bool enqueue(unsigned epoch, const uint8_t* config, unsigned config_size,
                    const uint8_t* frame, unsigned frame_size, uint64_t pts) {
    return queue.push(epoch, config, config_size, frame, frame_size, pts);
}

// The worker alone touches the loopback socket. At most 4 MiB are queued and
// every I/O operation has a deadline; the AA receive/ACK thread cannot block.
static bool transfer(int fd, const void* data, unsigned size, bool sending) {
    // Screen/Guidance startup and a large IDR can backpressure this worker.
    // Keep the receive/ACK thread independent, but allow the same bounded
    // three-second assembly interval as the player rather than dropping a
    // partially sent access unit after only 500 ms.
    unsigned done = 0;
    uint32_t began = millis();
    IoDeadline deadline(began, io_timeout_ms);
    while (done < size && !deadline.expired(millis())) {
        PollFD pending = {fd, short(sending ? 2 : 1), 0};
        int result = poll(&pending, 1, 25);
        if (result < 0 && *__get_errno_ptr() == 4) {
            continue; // EINTR
        }
        if (result < 0 || pending.revents & 0x60) {
            break;
        }
        if (!result) {
            continue;
        }
        result = sending ? send(fd, (uint8_t*)data + done, size - done, 0)
                         : recv(fd, (uint8_t*)data + done, size - done, 0);
        if (result < 0 && (*__get_errno_ptr() == 4 || *__get_errno_ptr() == 11)) {
            continue; // EINTR/EAGAIN on QNX
        }
        if (result <= 0) {
            break;
        }
        done += unsigned(result);
        deadline.progress(millis());
    }
    unsigned elapsed = millis() - began;
    if (done != size || elapsed >= 500) {
        printf(
            "[AA cluster] local_io direction=%s bytes=%u/%u elapsed_ms=%u complete=%u errno=%d\n",
            sending ? "send" : "receive", done, size, elapsed, unsigned(done == size),
            *__get_errno_ptr());
    }
    return done == size;
}

// Return a connected, nonblocking socket only after the player handshake.
static int connect_decoder() {
    int fd = socket(2, 1, 0);
    if (fd < 0) {
        return -1;
    }
    struct {
        uint8_t length, family;
        uint16_t port;
        uint32_t address;
        uint8_t pad[8];
    } loopback = {16, 2, uint16_t((Port >> 8) | (Port << 8)), 0x0100007f, {}};
    // Loopback connect is immediate; no Ethernet destination is used.
    if (connect(fd, &loopback, sizeof(loopback)) < 0) {
        close(fd);
        return -1;
    }
    if (fcntl(fd, 4, fcntl(fd, 3, 0) | 0x80) < 0) {
        close(fd);
        return -1;
    }
    uint8_t hello[8];
    if (!transfer(fd, hello, 8, false) || be32(hello) != 0x41435031 || be32(hello + 4) != 1) {
        close(fd);
        return -1;
    }
    return fd;
}

// What the player says after its hello: where the picture goes (SinkByte). Kept when it reconnects: it says so again.
static unsigned picture_sink;   // worker only, 0 = not known yet
static remote::RemoteFeed remote_feed(remote::kRemoteFile, remote::kRemoteStatus);   // worker only
static remote::BmwLanes bmw_lanes;                                                    // likewise
static bool hear_player(int fd, int wait_ms) {
    PollFD pending = {fd, 1, 0};
    const int result = poll(&pending, 1, wait_ms);
    if (result < 0 || pending.revents & 0x60) return false;
    if (!result || !(pending.revents & 1)) return true;
    uint8_t byte;
    if (recv(fd, &byte, 1, 0) <= 0) return false;
    if (byte == BmwTaken || byte == BmwRefused) {
        if (bmw_lanes.up()) bmw_lanes.answer(byte == BmwTaken);
        else remote_feed.bmw_answer(byte == BmwTaken);
    }
    if ((byte == SinkCluster || byte == SinkHud) && byte != picture_sink) {
        picture_sink = byte;
        printf("[AA cluster] the car shows the picture on the %s\n", byte == SinkHud ? "HUD" : "cluster");
    }
    return true;
}

static bool send_frame(int fd, const EncodedQueue::Item& item, unsigned current) {
    uint8_t packet_header[HeaderSize];
    header(packet_header, Video, current, item.len, item.pts);
    unsigned first = QueueBytes - item.offset;
    if (first > item.len) {
        first = item.len;
    }
    bool ok = transfer(fd, packet_header, sizeof(packet_header), true) &&
              transfer(fd, queue.data(item.offset), first, true) &&
              (first == item.len || transfer(fd, queue.data(0), item.len - first, true));
    // Return a phone credit only after this complete access unit
    // reached the decoder socket. The session thread alone sends
    // AA/TLS messages; this worker publishes epoch-tagged credits.
    if (ok && acknowledge) {
        ok = credits.publish(item.epoch);
    }
    return ok;
}

// The last messages behind the HUD's picture (moment.hpp): several threads put them in, the saver's thread copies them.
struct MomentFeed {
    pthread_mutex_t mu;
    Moment now;
};
static MomentFeed moment_feed = {PTHREAD_MUTEX_INITIALIZER, Moment()};

// Settings > HUD > Debug > "Save this moment".
static void save_moment() {
    unlink(kMomentRequest);
    static Moment m;   // the saver's thread only
    static char conf[hud::HudMaxConfig + 1], menu[hud::HudMaxMenu + 1];
    const uint32_t now = millis();
    pthread_mutex_lock(&moment_feed.mu);
    m = moment_feed.now;
    pthread_mutex_unlock(&moment_feed.mu);
    const unsigned speed = load(&speed_cms), speed_at = load(&speed_ms);
    m.speed_cms = speed_at && (!speed || fresh(now, speed_at, SpeedMaxAgeMs)) ? int(speed) : -1;
    m.gear = int(load(&gear_park));
    char path[160];
    hud::hud_options_path(path, sizeof(path));
    conf[0] = 0;
    if (path[0]) hud::read_text(path, conf, sizeof(conf));
    hud::read_text(nbt::dataFile(hud::kHudMenuName).c_str(), menu, sizeof(menu));
    char name[64] = "";
    bool map = false, picture = false;
    const MomentResult result = moment_save(m, now, nbt::idrivePolish(), conf, menu, name, sizeof(name), map, picture);
    if (result == MomentSaved)
        printf("[AA cluster] moment saved: aa-moments/%s%s%s\n", name, map ? "" : ", without the map", picture ? "" : ", without the HUD's picture");
    else
        printf("[AA cluster] moment not saved: %s\n", moment_result_name(result));
    if (FILE* f = fopen(kMomentResult, "w")) {
        fprintf(f, "%s\n", moment_result_name(result));
        fclose(f);
    }
}

// hud-vector.conf frames = on: a raw picture of the phone's map at every maneuver, to the USB stick.
static void* frame_saver(void*) {
    nbt::load::nameThread("map pictures");
    FrameSchedule schedule;
    FrameResult logged = FrameSaved;
    uint32_t failed = 0;
    unlink(kMomentRequest);   // left from before this start
    for (;;) {
        usleep(250000);
        if (access(kMomentRequest, F_OK) == 0) save_moment();
        FrameInput in = {load(&frames_wanted) != 0, 0, 0, -1, ""};
        pthread_mutex_lock(&nav_feed.mu);
        in.route = in.route && nav_feed.valid;
        if (in.route) {
            in.step_seq = nav_feed.f.step_seq;
            in.type = nav_feed.f.aa_type;
            if (nav_feed.f.has(FlagStepMetres)) in.metres = nav_feed.f.step_m;
            nav_debug_line(nav_feed.f, in.line, sizeof(in.line));
        }
        pthread_mutex_unlock(&nav_feed.mu);
        const uint32_t now = millis();
        if (failed && uint32_t(now - failed) < FrameRetryMs) continue;
        failed = 0;
        const char* reason = schedule.due(in, now);
        if (!reason) continue;
        char name[64] = "";
        const FrameResult result = frame_save(in, reason, name, sizeof(name));
        if (result == FrameSaved) {
            printf("[AA cluster] raw picture saved: aa-frames/%s\n", name);
        } else {
            failed = millis() | 1;
            if (result != logged)
                printf("[AA cluster] raw picture not saved: %s\n",
                       result == FrameNoStick ? "no writable USB stick"
                       : result == FrameFolderFull ? "aa-frames is full (300 files)"
                       : result == FrameNoPicture ? "the player gave none" : "writing to the USB stick failed");
        }
        logged = result;
    }
    return 0;
}

static void* worker(void*) {
    nbt::load::nameThread("HUD");
    int fd = -1;
    unsigned sent_state = ~0u;
    uint32_t retry = 0;
    // Who has the picture (picture_priority.hpp), and the media card / temperatures state (this worker only).
    priority::Owner shown = priority::Map, logged_want = priority::Map;
    priority::Hold oem_hold, third_hold, route_hold;
    bool card_on = false, card_drop = false, temps_on = false, temps_f = false, card_first = false, third_seen = false;
    std::string third_who;
    unsigned card_drop_epoch = 0;
    uint32_t card_gap_since = 0;   // card shown, but the feed says "not playing" since then (0 = no gap)
    unsigned card_style = 1, card_sent_version = ~0u, card_sent_style = 0, temps_sent_version = ~0u;
    bool temps_sent_f = false;
    uint32_t card_checked = 0, scan_checked = 0, card_last_sent = 0, card_sent_art = 0, temps_last_sent = 0;
    // The vector HUD: on, its cruise distance, what was sent last and when, whether the picture is ours.
    bool frames_on = false, vector_on = false, vector_shown = false, cruising = false, far_away = false, nav_sent_any = false;
    // The HUD beta: the same packets, but the phone's map keeps going to the player too, which cuts the maneuver icon
    // out of it (banner_icon.hpp). The picture stays the map's for the rest of this loop (no keyframe needed to go back).
    bool beta_on = false, beta_shown = false;
    hud::BarRange bar_range;
    bool near_logged = false;
    hud::CruiseReason cruise_reason;
    hud::IdlePages idle_pages;
    bool idle_shown = false;
    static char idle_title[NavTextMax + 1], idle_artist[NavTextMax + 1];
    hud::Simulation simulation;
    unlink(hud::kSimulationFile);   // one left from before this start ends here
    demo::Gate demo_gate;
    bool demo_asked = false;
    unsigned demo_scenes = 0;
    uint32_t demo_sent = 0;
    unlink(demo::kDemoFile);
    remote_feed.start();
    static remote::Bytes remote_packet;
    unsigned idle_m = 0, options_generation = 0;
    uint32_t nav_logged_seq = 0;
    static StepDistance step_distance;
    static RoundaboutHold ring;
    bool ring_logged = false;
    static RingGuide rings;
    static RingBase ring_base;
    rings.on_line(&ring_say);
    rings.on_clock(&ring_clock);
    unsigned ended_seen = load(&sessions_ended);
    static hud::HudOptions options;
    int night_logged = -1;          // the colours last written to the log
    static hud::HudProfile style;   // the profile in use (hud-vector.conf), read once a second
    hud::hud_options_reset(options, 0, 255);
    style = hud::hud_active(options, 0);
    uint32_t nav_last_sent = 0;
    static NavVectorFields nav_sent, nav_next;
    static uint8_t nav_buffer[MaxNavPayload];
    card_buffer = (uint8_t*)malloc(MaxCardPayload);
    const char* path = video_environment("NBT_CLUSTER_SERVICE", "NBT_G30_CLUSTER_SERVICE");
    bool legacy = path && *path;
    // The player sits next to the daemon: /opt/aa on a hand install, the app folder on an NBTApps install.
    const nbt::FilePath default_player = nbt::appFile("kombi-player");
    if (!legacy) {
        path = video_environment("NBT_CLUSTER_PLAYER", "NBT_G30_CLUSTER_PLAYER");
        if (!path || !*path) path = default_player.c_str();
    }
    const char* external = video_environment("NBT_CLUSTER_EXTERNAL_PLAYER", "NBT_G30_CLUSTER_EXTERNAL_PLAYER");
    PlayerService service(path, legacy, external && !strcmp(external, "1"));
    unsigned transport = 0;
    for (;;) {
        const unsigned desired = load(&wanted);
        if (transport && desired && desired != transport) {
            if (fd >= 0) { close(fd); fd = -1; }
            store(&connected, 0);
            store(&resync_flag, 1);
            service.stop();
            if (service.running()) continue;
        }
        if (desired) transport = desired;
        if (!service.tick(load(&session_live), desired != 0, millis())) {
            if (fd >= 0) {
                store(&connected, 0);
                close(fd);
                fd = -1;
            }
            store(&frames_wanted, 0);
            store(&alerts_wanted, 0);
            queue.discard();
            usleep(20000);
            continue;
        }
        if (fd < 0) {
            // Old compressed packets must not survive decoder disconnection.
            queue.discard();
            if (int32_t(millis() - retry) < 0) {
                usleep(20000);
                continue;
            }
            retry = millis() + 1000;
            fd = connect_decoder();
            if (fd < 0) {
                continue;
            }
            sent_state = ~0u;
            card_sent_art = 0;                 // a new player has no art yet
            card_sent_version = ~0u;
            temps_sent_version = ~0u;
            nav_sent_any = false;
            remote_feed.resend();
            bmw_lanes.resend();
            store(&connected, 1);
            printf("[AA cluster] decoder connected on loopback:%u\n", Port);
        }
        bool ok = true;
        unsigned current = load(&state);
        uint8_t packet_header[HeaderSize];
        const uint32_t now = millis();
        // What belongs to the last session's route: the next one must not go on with its roundabout or maneuver. The
        // alerts' memories stay, for the places are the same after a short break, and they end by themselves.
        if (load(&sessions_ended) != ended_seen) {
            ended_seen = load(&sessions_ended);
            ring.reset();
            rings.reset();
            ring_logged = false;
            step_distance = StepDistance();
            nav_sent_any = false;
        }
        // The settings once a second, the cluster display's windows every 2 s.
        if (!card_checked || uint32_t(now - card_checked) >= 1000) {
            card_checked = now;
            card_on = card_setting(&card_style);
            temps_on = nbt::car::kombiTempsSetting(&temps_f);
            card_first = card_first_setting();
            unsigned generation = 0;
            hud::hud_options_now(options, &generation);
            if (generation != options_generation) {
                options_generation = generation;
                char file[160];
                hud::hud_options_path(file, sizeof(file));
                if (file[0])
                    printf("[AA cluster] vector HUD options read from %s: %u profile(s)%s%s%s\n", file,
                           options.count + 1, options.cycles ? ", taking turns" : "", options.errors ? ", skipped " : "",
                           options.errors ? options.first_error : "");
                char set[720];
                hud::hud_options_summary(options, hud::vector_setting(), set, sizeof(set));
                printf("[AA cluster] HUD settings: %s\n", set);
            }
            char wanted_state[16];
            hud::read_text(hud::kSimulationFile, wanted_state, sizeof(wanted_state));
            demo_asked = access(demo::kDemoFile, F_OK) == 0;
            const int simulated = simulation.kind();
            if (!simulation.look(hud::simulation_parse(wanted_state), now)) unlink(hud::kSimulationFile);
            if (simulation.kind() != simulated)
                printf("[AA cluster] HUD simulation: %s\n", hud::simulation_name(simulation.kind()));
            const bool vector = hud::hud_vector_on(options, hud::vector_setting());
            if (vector != vector_on)
                printf("[AA cluster] vector HUD %s\n", vector ? (options.vector == 1 ? "on (hud-vector.conf)"
                                                                                       : "on (NBT_KOMBI_HUD_VECTOR)")
                                                             : "off");
            if (options.frames != frames_on || (options.frames && vector != vector_on))
                printf("[AA cluster] raw pictures to USB %s\n", !options.frames ? "off" : vector ?
                       "wait: the vector HUD is on instead of the phone's map (vector = off)" : "on");
            const bool beta_now = hud::beta_setting();
            if (beta_now != beta_on)
                printf("[AA cluster] HUD view: %s%s\n", beta_now ? "beta (icon from the phone's map)" : "the whole map",
                       beta_now && vector ? ", but the vector HUD is on and goes first" : "");
            beta_on = beta_now;
            frames_on = options.frames;
            vector_on = vector;
            store(&alerts_wanted, unsigned(options.alerts && (vector_on || beta_on)));
            hud::HudProfile next = hud::hud_active(options, now);
            const bool car_dark = load(&car_night) != 0;
            hud::hud_night_look(next, options, car_dark);
            const int colours = options.night * 4 + (hud::hud_night_on(options, car_dark) ? 2 : 0) + (car_dark ? 1 : 0);
            if (colours != night_logged)
                printf("[AA cluster] HUD colours: %s (setting %s, the car says %s)\n", colours & 2 ? "night" : "day",
                       hud::hud_night_name(options.night), car_dark ? "night" : "day");
            night_logged = colours;
            if (strcmp(next.style.label, style.style.label) && (vector_on || beta_on))
                printf("[AA cluster] vector HUD look '%s'\n", next.style.label);
            style = next;
            idle_m = style.cruise_m;
            pthread_mutex_lock(&status_feed.mu);   // here, not where it is drawn: too hot is followed whatever has the picture
            status_feed.warm_oil = style.status ? style.style.warm_oil : 0;
            status_feed.warm_gearbox = style.style.warm_gearbox;
            status_feed.hot_oil = style.style.hot_oil;
            status_feed.hot_coolant = style.style.hot_coolant;
            pthread_mutex_unlock(&status_feed.mu);
            if (options.osm_rings) ring_base.look(rings, now);
        }
        if (!scan_checked || uint32_t(now - scan_checked) >= 2000) {
            scan_checked = now;
            std::string who;
            third_seen = (current & 1) &&
                         priority::scan_cluster_windows("/dev/screen", unsigned(nbt::cluster::VideoProfile::ScreenDisplayId),
                                                        nbt::cluster::VideoProfile::windowId(),
                                                        nbt::cluster::VideoProfile::factoryWindowId(),
                                                        getenv("NBT_KOMBI_IGNORE_WINDOWS"), who);
            if (third_seen && who != third_who)
                printf("[AA cluster] another program draws on the cluster: window %s\n", who.c_str());
            third_who = third_seen ? who : std::string();
        }
        // Who should have the picture now.
        const bool oem = oem_hold.update(load(&oem_active) != 0, now);
        const bool third = third_hold.update(third_seen, now);
        bool route = false, playing = false;
        pthread_mutex_lock(&card_feed.mu);
        route = card_feed.guidance;
        playing = card_feed.state == 2 && card_feed.title[0];
        nav_set_text(idle_title, NavTextMax, playing ? card_feed.title : "");
        nav_set_text(idle_artist, NavTextMax, playing ? card_feed.artist : "");
        pthread_mutex_unlock(&card_feed.mu);
        // A track change reports "stopped" for a few ms before "playing": keep the card through gaps under 2 s, or
        // every skip would bring the map back for a moment.
        if (playing) card_gap_since = 0;
        else if (shown == priority::Media && card_gap_holds(now, card_gap_since, 2000)) playing = true;
        // The vector HUD keeps navigation's turn through a reroute (the status says REROUTING, not ACTIVE, for a few
        // seconds), as the arrows' grace time does: without it the phone's map would flash up in between.
        // When the phone says the route is over there is nothing to wait for: an old turn must not stay up.
        if (!route && load(&route_ended)) route_hold.end();
        const bool held_route = route_hold.update(route, now, 8000);
        if (vector_on || beta_on) route = held_route;
        const bool live = (current & 1) && !nbt::cluster::mostMap(map_profile);
        // A road alert takes navigation's turn: also without a route, and before the media card. A simulation keeps the
        // picture for itself (it must say TEST).
        static alert::Packet alert_now;   // this worker only
        static alert::Fold alert_fold;
        bool alert_on = false;
        if (load(&alerts_wanted) && simulation.kind() == hud::SimNone) {
            pthread_mutex_lock(&alert_feed.mu);
            const alert::Packet* const shown_alert = alert_feed.slot.current(now);
            alert_on = shown_alert != 0;
            if (alert_on) alert_now = *shown_alert;
            pthread_mutex_unlock(&alert_feed.mu);
            static alert::Reach reach;
            alert_on = reach.next(alert_on ? &alert_now : 0, int32_t(options.alert_from_m));
        }
        const unsigned speed = load(&speed_cms), speed_at = load(&speed_ms);
        const bool known = speed_at && (!speed || fresh(now, speed_at, SpeedMaxAgeMs));
        {
            static alert::Passed passed;
            static bool passed_logged;
            const bool there = alert_on;
            alert_on = passed.next(alert_on ? &alert_now : 0, known ? int(speed) : -1, options.alert_passed_m, now);
            if (there && !alert_on && !passed_logged) printf("[AA cluster] road alert hidden: passed, now direction %d, %d m\n", int(alert_now.dir_deg), int(alert_now.metres));
            passed_logged = there && !alert_on;
        }
        const bool alert_only = alert_on && !route;
        static alert::SpeedLevel alert_level;
        static alert::SectionHint section_hint;
        uint8_t level_now = LevelNone;
        unsigned hint_now = 0;
        {
            const alert::ColourRules rules = {options.alert_colour, options.alert_amber, options.alert_red};
            level_now = alert_level.next(alert_on ? &alert_now : 0, known ? int(speed) : -1, rules);
            hint_now = section_hint.next(alert_on ? &alert_now : 0, known ? int(speed) : -1, now, options.alert_hint_gap * 1000);   // also while it is off: the way counts
            static unsigned hint_logged;
            if ((hint_now != 0) != (hint_logged != 0))
                printf("[AA cluster] average speed section: %s (limit %u, average %u, %d m left, hint %u)\n", hint_now ? "speed hint on" : "speed hint off",
                       unsigned(alert_now.limit), unsigned(alert_now.avg), int(alert_now.metres), hint_now);
            hint_logged = hint_now;
        }
        priority::Inputs in = {oem, third, temps_on, route || alert_on, card_on && card_buffer && playing, card_first && !alert_on};
        priority::Owner want = live ? priority::pick(in) : priority::Map;
        // No destination (hud_idle.hpp): where the phone's map would be on the HUD, our page, sent the way the maneuvers
        // are. The tiers stay: nothing above the map is touched, and the cluster keeps the map.
        ok = hear_player(fd, 0);
        pthread_mutex_lock(&temps_feed.mu);
        const int idle_outside = temps_feed.outside;
        pthread_mutex_unlock(&temps_feed.mu);
        idle_pages.look(now, simulation.kind() == hud::SimNone ? idle_outside : simulation.kind() == hud::SimIce ? -20 : 80, idle_title);
        const bool idle = live && want == priority::Map && (vector_on || beta_on) && style.idle != hud::HudIdleMap &&
                          picture_sink == SinkHud;
        if (idle != idle_shown) {
            printf("[AA cluster] HUD without a destination: %s\n", idle ? hud::hud_idle_name(style.idle) : "over");
            idle_shown = idle;
        }
        if (idle) want = priority::Navigation;
        if (want != logged_want) {
            printf("[AA cluster] cluster picture: %s (factory navigation %s, other program %s, temperatures %s, route %s, "
                   "music %s, media before navigation %s, road alert %s)\n", priority::owner_name(want), oem ? "yes" : "no",
                   third ? "yes" : "no", temps_on ? "on" : "off", route ? "yes" : "no", in.media ? "yes" : "no",
                   card_first ? "on" : "off", alert_on ? "yes" : "no");
            logged_want = want;
            pthread_mutex_lock(&moment_feed.mu);
            snprintf(moment_feed.now.picture, sizeof(moment_feed.now.picture), "%s", priority::owner_name(want));
            pthread_mutex_unlock(&moment_feed.mu);
        }
        // The player draws the picture itself (no phone map): the temperatures, the media card, the vector HUD.
        const bool vector = want == priority::Navigation && vector_on;
        const bool beta = want == priority::Navigation && beta_on && !vector_on;   // the map and the maneuver
        const bool own = want == priority::Diagnostics || want == priority::Media || vector;
        const bool own_shown = shown == priority::Diagnostics || shown == priority::Media ||
                               (shown == priority::Navigation && vector_shown);
        // The HUD demo covers whatever has the picture: that picture's packets wait, all else goes on underneath.
        remote::RemoteNow remote_now;
        {
            const uint32_t heard = load(&speed_ms);
            const unsigned gear = load(&gear_park);
            const demo::CarStands car = {gear == 1 ? 1 : gear ? 0 : -1, heard != 0, load(&speed_cms), heard && fresh(now, heard, SpeedMaxAgeMs)};
            remote_now.car = car;
            if (demo_asked && remote_feed.up()) {
                printf("[AA cluster] HUD demo not started: the HUD is on command\n");
                unlink(demo::kDemoFile);
                demo_asked = false;
            }
            if (demo_asked && !demo_gate.running()) {
                const time_t clock = time(0);
                const struct tm* day = localtime(&clock);
                demo_scenes = day ? demo::scenesFor(day->tm_mon + 1, day->tm_mday) : unsigned(demo::AllScenes);
            }
            const demo::Gate::Event event = demo_gate.next(demo_asked, live && want != priority::StepBack && picture_sink == SinkHud, car,
                                                           demo::showLength(demo_scenes), now);
            if (event == demo::Gate::Started) {
                printf("[AA cluster] HUD demo on: scenes %x, %u s\n", demo_scenes, demo::showLength(demo_scenes) / 1000);
                demo_sent = now - 1000;
                if (bmw_lanes.drop(remote_packet) && ok && current == sent_state) {
                    header(packet_header, Remote, current, unsigned(remote_packet.size()), 0);
                    ok = transfer(fd, packet_header, sizeof(packet_header), true) &&
                         transfer(fd, &remote_packet[0], unsigned(remote_packet.size()), true);
                }
            } else if (event != demo::Gate::Nothing) {
                printf("[AA cluster] HUD demo %s: %s\n", event == demo::Gate::Ended ? "over" : "not started", demo_gate.why());
                unlink(demo::kDemoFile);
                demo_asked = false;
                if (event == demo::Gate::Ended) {
                    card_sent_version = ~0u;       // what waited goes out now
                    temps_sent_version = ~0u;
                    nav_sent_any = false;
                }
            }
            if (ok && want != priority::StepBack && live &&
                (event == demo::Gate::Ended || (demo_gate.running() && uint32_t(now - demo_sent) >= 1000))) {
                uint8_t payload[DemoPayloadSize];
                demo_payload(payload, demo_gate.running(), options.demo_fps, demo_gate.elapsed(now), demo_scenes);
                header(packet_header, Demo, current, DemoPayloadSize, 0);
                if (current == sent_state)
                    ok = transfer(fd, packet_header, sizeof(packet_header), true) && transfer(fd, payload, DemoPayloadSize, true);
                demo_sent = now;
            }
        }
        // The HUD on command (Settings > HUD > Debug > Tests, hud_remote.hpp): in P, and covering the picture the way the demo does.
        remote_now.on = options.remote;
        remote_now.picture = live && want != priority::StepBack && picture_sink == SinkHud;
        remote_now.demo = demo_gate.running();
        remote_now.navigation = vector || beta;
        if (remote_feed.look(remote_now, now)) {
            card_sent_version = ~0u;
            temps_sent_version = ~0u;
            nav_sent_any = false;
        }
        const bool covered = demo_gate.running() || remote_feed.covers();
        if (want == priority::StepBack) {
            // Step back: the player stops, which lets go of the Guidance graph and the picture. The phone's frames are
            // still acknowledged, so its stream keeps running for when the cluster is ours again.
            if (shown != priority::StepBack) {
                if (oem) printf("[AA cluster] stepping back: the factory navigation has the cluster\n");
                else printf("[AA cluster] stepping back: another program draws on the cluster (window %s)\n",
                            third_who.empty() ? "gone, waiting 3 s" : third_who.c_str());
                shown = priority::StepBack;
                card_drop = false;
                sent_state = ~0u;
            }
            if (current != sent_state) {
                header(packet_header, Stop, current, 0, 0);
                ok = transfer(fd, packet_header, sizeof(packet_header), true);
                sent_state = current;
            }
        } else {
            if (shown == priority::StepBack) {
                // Back from a step back: the player starts again (Reset below); the map then needs a keyframe.
                printf("[AA cluster] the cluster is free again: %s\n", priority::owner_name(want));
                shown = priority::Map;
                sent_state = ~0u;
                if ((current & 1) && !own) {
                    card_drop = true;
                    card_drop_epoch = current;
                    store(&resync_flag, 1);
                }
            }
            if (current != sent_state) {
                const unsigned profile = (current >> 1) & 7u;
                header(packet_header, current & 1 ? Reset : Stop, current, 0, current & 1 ? profile : 0);
                ok = transfer(fd, packet_header, sizeof(packet_header), true);
                sent_state = current;
                remote_feed.resend();
                bmw_lanes.resend();
            }
            // One of the two at a time: the lanes are taken away before a command goes up.
            while (ok && live && !bmw_lanes.up() && remote_feed.next(style, now, remote_packet)) {
                header(packet_header, Remote, current, unsigned(remote_packet.size()), 0);
                ok = transfer(fd, packet_header, sizeof(packet_header), true) &&
                     transfer(fd, &remote_packet[0], unsigned(remote_packet.size()), true);
            }
            if (own_shown && !own) {
                const char* what = shown == priority::Diagnostics ? "temperatures"
                                   : shown == priority::Media    ? "media card" : "vector HUD";
                card_gap_since = 0;
                if (current & 1) {
                    // The stream runs on: the map needs a keyframe, which the router asks for (focus off/on).
                    card_drop = true;              // until the router starts the new stream (a new epoch)
                    card_drop_epoch = current;
                    store(&resync_flag, 1);
                    printf("[AA cluster] %s off: the map comes back with the phone's next keyframe\n", what);
                } else {
                    // The cluster stream itself stopped: its next start begins at a keyframe anyway. Asking for one
                    // here made the router cycle the focus, which stopped the stream again, every 10 s (map flashing).
                    printf("[AA cluster] %s off: the cluster stream stopped (no keyframe request)\n", what);
                }
            }
            if (own && (shown != want || vector != vector_shown)) {
                if (vector)
                    printf("[AA cluster] vector HUD on: the route's maneuvers instead of the phone's map\n");
                else if (want == priority::Media)
                    printf("[AA cluster] media card on (style %s): music plays%s\n", card_style == 2 ? "square art" : "minimal",
                           route ? " (before navigation)" : " and no route is up");
                else
                    printf("[AA cluster] temperatures on (%s)\n", temps_f ? "F" : "C");
                card_sent_version = ~0u;
                temps_sent_version = ~0u;
                nav_sent_any = false;
            }
            shown = want;
            vector_shown = vector;
        }
        if (beta && !beta_shown) nav_sent_any = false;
        beta_shown = beta;
        if (card_drop && current != card_drop_epoch) card_drop = false;
        store(&frames_wanted, unsigned(frames_on && live && route && want == priority::Navigation && !own && !card_drop));
        if (ok && (want == priority::StepBack || (card_drop && !own))) {
            // Frames of the old stream reference pictures the player never decoded (or it is stopped): acknowledge,
            // do not send.
            const EncodedQueue::Item* stale = queue.front();
            if (stale) {
                if (stale->epoch == current && acknowledge) ok = credits.publish(stale->epoch);
                queue.pop();
                continue;
            }
        }
        if (ok && !covered && want == priority::Diagnostics) {
            pthread_mutex_lock(&temps_feed.mu);
            const unsigned version = temps_feed.version;
            const int oil = temps_feed.oil, coolant = temps_feed.coolant, outside = temps_feed.outside;
            pthread_mutex_unlock(&temps_feed.mu);
            if (version != temps_sent_version || temps_f != temps_sent_f || uint32_t(now - temps_last_sent) >= 1000) {
                uint8_t payload[TempsPayloadSize];
                temps_payload(payload, temps_f, oil, coolant, outside, nbt::idrivePolish());
                header(packet_header, Temps, current, TempsPayloadSize, 0);
                ok = transfer(fd, packet_header, sizeof(packet_header), true) &&
                     transfer(fd, payload, TempsPayloadSize, true);
                temps_sent_version = version;
                temps_sent_f = temps_f;
                temps_last_sent = now;
            }
        }
        if (ok && !covered && want == priority::Media) {
            unsigned length = 0;
            pthread_mutex_lock(&card_feed.mu);
            if (card_feed.version != card_sent_version || card_style != card_sent_style ||
                uint32_t(now - card_last_sent) >= 1000) {
                unsigned position = card_feed.position_s * 1000u;
                if (card_feed.updated) {   // playing: it moves on between updates (updated is millis() | 1: may be 1 ahead)
                    const int32_t ahead = int32_t(now - card_feed.updated);
                    if (ahead > 0) position += unsigned(ahead);
                }
                const bool send_art = card_feed.art_id && card_feed.art_id != card_sent_art;
                length = card_payload(card_buffer, MaxCardPayload, card_style, position, card_feed.duration_s * 1000u,
                                      card_feed.title, card_feed.artist, card_feed.album, card_feed.art_id,
                                      send_art ? card_feed.art : 0, send_art ? card_feed.art_size : 0);
                if (length && send_art) card_sent_art = card_feed.art_id;
                card_sent_version = card_feed.version;
                card_sent_style = card_style;
            }
            pthread_mutex_unlock(&card_feed.mu);
            if (length) {
                card_last_sent = now;
                header(packet_header, Card, current, length, 0);
                ok = transfer(fd, packet_header, sizeof(packet_header), true) &&
                     transfer(fd, card_buffer, length, true);
            }
        }
        bool lanes_away = false;
        if (ok && !covered && (vector || beta)) {
            bool valid;
            pthread_mutex_lock(&nav_feed.mu);
            valid = nav_feed.valid;
            if (valid) nav_next = nav_feed.f;
            pthread_mutex_unlock(&nav_feed.mu);
            if (valid && nav_next.step_seq != nav_logged_seq) {
                // Every new step's raw fields, to compare what Google Maps and Waze send (debug = on in
                // hud-vector.conf shows the same line on the HUD).
                nav_logged_seq = nav_next.step_seq;
                char line[64];
                nav_debug_line(nav_next, line, sizeof(line));
                printf("[AA cluster] nav step: %s, %u m, road %u bytes%s%s\n", line,
                       nav_next.has(FlagStepMetres) ? unsigned(nav_next.step_m) : 0u, unsigned(strlen(nav_next.road)),
                       nbt::logVerbose() ? ": " : "", nbt::logVerbose() ? nav_next.road : "");
            }
            if (valid) {   // which lanes the phone sends, each time they change
                static char lanes_logged[256];
                char lanes[256];
                nav_lanes_line(nav_next, lanes, sizeof(lanes));
                if (strcmp(lanes, lanes_logged)) {
                    memcpy(lanes_logged, lanes, sizeof(lanes));
                    printf("[AA cluster] phone's lanes (step #%u): %s\n", unsigned(nav_next.step_seq), lanes[0] ? lanes : "none");
                }
            }
            bool real_exits = false, kept_ring = false;
            bool ring_held = false, waits = valid && step_distance.next(nav_next);
            {   // a roundabout stays until the car has left it; a new route shows at once
                pthread_mutex_lock(&fix_feed.mu);
                const RoundaboutHold::Fix fix = fix_feed.fix;
                const RingGuide::Fix place = fix_feed.place;
                pthread_mutex_unlock(&fix_feed.mu);
                if (valid && !alert_only && !idle && simulation.kind() == hud::SimNone)
                    ring_held = ring.next(nav_next, options.roundabout_hold, known ? int(speed) : -1, fix, now);
                else ring.reset();
                if (ring_held != ring_logged) {
                    if (ring_held) printf("[AA cluster] roundabout kept on the HUD (step #%u)\n", unsigned(nav_next.step_seq));
                    else printf("[AA cluster] roundabout over: %s, %d m\n", valid ? ring.why() : "new route", ring.metres());
                }
                ring_logged = ring_held;
                if (valid && !alert_only && !idle && simulation.kind() == hud::SimNone)
                    real_exits = rings.next(nav_next, place, RingGuide::Mode(options.osm_rings), now);
                else if (alert_only || idle || simulation.kind() != hud::SimNone) rings.reset();   // the next route starts afresh; a reroute (no step for a moment) keeps it
                if (ring_held) waits = false;   // its own "0"
            }
            if (alert_only || idle) {       // no route: the alert has the picture, or the page without a destination
                nav_clear(nav_next);
                waits = false;
            } else if (!valid && nav_sent_any && nav_sent.has(FlagGuidance)) {   // a reroute: the last maneuver stays up
                kept_ring = nav_sent.junction.present && (nav_sent.style.text & TextRingDrawn);
                nav_next = nav_sent;
                waits = (nav_sent.route_flags & RouteWaits) != 0;
            } else if (!valid) {            // a route without a maneuver yet: guidance on, nothing to point at
                nav_clear(nav_next);
                nav_next.flags = FlagGuidance;
            }
            nav_next.flags &= uint8_t(~(FlagCruise | FlagFahrenheit));
            nav_next.oil = nav_next.coolant = nav_next.outside = NavTempNone;
            nav_next.title[0] = 0;
            pthread_mutex_lock(&status_feed.mu);
            const bool status_known = style.status && status_feed.at && fresh(now, status_feed.at, StatusMaxAgeMs);
            nav_next.status_dot = uint8_t(status_known ? status_feed.dot : 0);
            nav_next.status_flags = uint8_t(status_known ? status_feed.flags : 0);
            nav_next.status_load = uint8_t(status_known ? status_feed.load : 0);
            nav_next.status_egt = int16_t(status_known ? status_feed.egt : NavTempNone);
            nav_next.status_hot = int16_t(status_known ? status_feed.hot : NavTempNone);
            pthread_mutex_unlock(&status_feed.mu);
            pthread_mutex_lock(&temps_feed.mu);
            int oil_now = temps_feed.oil, coolant_now = temps_feed.coolant, outside_now = temps_feed.outside;
            pthread_mutex_unlock(&temps_feed.mu);
            simulation.apply(now, nav_next, oil_now, coolant_now, outside_now);
            if (!style.dpf) nav_next.status_flags &= uint8_t(~(StatusRegen | StatusRegenDone));
            if (!style.dpf_soon) nav_next.status_flags &= uint8_t(~StatusRegenSoon);
            const bool reason = cruise_reason.next(nav_next, style.cruise_ice ? outside_now : int(NavTempNone)) || !(style.style.cruise & CruiseAuto);
            if (!alert_only && !idle) far_away = hud::cruise_next(far_away, nav_next.has(FlagStepMetres), nav_next.step_m, idle_m);
            cruising = !idle && ((far_away && reason && !alert_only) || simulation.wants_card());
            if (!style.warmup) nav_next.status_dot = DotNone;   // the warm-up stays a reason for the cruise card
            if (idle) {
                if (temps_f) nav_next.flags |= FlagFahrenheit;
                idle_pages.page(now, style.idle == hud::HudIdleInfo, style.idle_ice, style.idle_track, oil_now, coolant_now,
                                outside_now, idle_title, idle_artist, nav_next);
            }
            if (cruising) {
                nav_next.flags |= FlagCruise;
                if (temps_f) nav_next.flags |= FlagFahrenheit;   // the temperatures page's unit, read once a second
                nav_next.oil = int16_t(oil_now);
                nav_next.coolant = int16_t(coolant_now);
                nav_next.outside = int16_t(outside_now);
                pthread_mutex_lock(&card_feed.mu);
                if (card_feed.state == 2) nav_set_text(nav_next.title, NavTextMax, card_feed.title);
                pthread_mutex_unlock(&card_feed.mu);
            }
            nav_next.has_style = true;
            nav_next.style = style.style;
            if (beta) nav_next.style.text |= TextVideoIcon;
            remote_feed.style(style, nav_next.style);
            if (real_exits) rings.apply(nav_next);
            else if (kept_ring) nav_next.style.text = uint8_t((nav_next.style.text & ~TextRingPhone) | TextRingDrawn);   // as it was drawn
            nav_next.route_flags = uint8_t((known ? RouteSpeed : 0) | (ring_held ? RouteHeld : 0) | (waits ? RouteWaits : 0));
            nav_next.speed = uint16_t(known ? speed : 0);
            nav_next.style.bar_m = uint16_t(bar_range.next(nav_next.has(FlagStepMetres), nav_next.step_m,
                                                           known && style.bar_speed ? int(speed) : -1, style.style.bar_m,
                                                           nav_next.step_key));
            if (bar_range.near) nav_next.route_flags |= RouteNear;
            if (bar_range.near != near_logged) {
                near_logged = bar_range.near;
                printf("[AA cluster] HUD page: %s (step #%u, %d m, bar %d m, %d km/h)\n", near_logged ? "approach bar" : "route",
                       unsigned(nav_next.step_seq), nav_next.has(FlagStepMetres) ? int(nav_next.step_m) : -1, bar_range.range_m,
                       known ? int(speed) * 36 / 1000 : -1);
            }
            const alert::FoldRules fold = {options.alert_show_s * 1000u, options.alert_remind_s * 1000u,
                                           int32_t(options.alert_remind_m), int32_t(options.alert_quiet_m)};
            const alert::DetailRules details = {options.alert_car, options.alert_age, options.alert_dim, options.alert_car_s * 1000u,
                                                options.alert_dim_min, options.alert_dim_rating};
            static alert::Fresh alert_fresh;
            const bool fresh = alert_fresh.next(alert_on ? &alert_now : 0, details.car_ms, now);
            const bool folded = alert_fold.next(alert_on ? &alert_now : 0, nav_urgency(nav_next, nav_next.style.bar_m) != UrgencyFar,
                                                nav_next.has(FlagStepMetres) ? nav_next.step_m : -1, fold, now,
                                                alert_on && alert::doubtful(alert_now, details));
            alert::apply(alert_on ? &alert_now : 0, nav_next, folded && !alert_only && !cruising);
            alert::apply_details(alert_on ? &alert_now : 0, nav_next, details, alert_only || fresh);
            alert::apply_speed(nav_next, level_now, options.alert_hint ? hint_now : 0);
            simulation.mark(nav_next);
            lanes_away = options.lanes_bmw && picture_sink == SinkHud && !cruising && !remote_feed.up() && (style.style.show & ShowLanes) &&
                         nav_next.lanes;
            if (lanes_away) bmw_lanes.take(nav_next);   // ours stays too until the car's row is proven on the road
            const bool changed = !nav_sent_any || !nav_same_picture(nav_next, nav_sent);
            const uint32_t since = uint32_t(now - nav_last_sent);
            if ((changed && (!nav_sent_any || since >= NavMinGapMs)) || since >= NavRefreshMs) {
                const unsigned length = nav_vector_payload(nav_buffer, sizeof(nav_buffer), nav_next);
                if (length) {
                    header(packet_header, NavVector, current, length, 0);
                    ok = transfer(fd, packet_header, sizeof(packet_header), true) &&
                         transfer(fd, nav_buffer, length, true);
                    nav_sent = nav_next;
                    nav_sent_any = true;
                    nav_last_sent = now;
                    pthread_mutex_lock(&moment_feed.mu);
                    moment_feed.now.sent(nav_buffer, length, now);
                    moment_feed.now.beta = beta;
                    pthread_mutex_unlock(&moment_feed.mu);
                }
            }
        }
        if (!lanes_away) bmw_lanes.none();
        while (ok && live && want != priority::StepBack && current == sent_state && !demo_gate.running() && bmw_lanes.next(now, remote_packet)) {
            header(packet_header, Remote, current, unsigned(remote_packet.size()), 0);
            ok = transfer(fd, packet_header, sizeof(packet_header), true) &&
                 transfer(fd, &remote_packet[0], unsigned(remote_packet.size()), true);
        }
        if (ok && own) {
            // The phone's map frames: acknowledged (its stream keeps running), not drawn.
            const EncodedQueue::Item* dropped = queue.front();
            if (dropped) {
                if (dropped->epoch == current && acknowledge) ok = credits.publish(dropped->epoch);
                queue.pop();
                continue;
            }
        }
        const EncodedQueue::Item* item = own || want == priority::StepBack ? 0 : queue.front();
        if (ok && item) {
            const EncodedQueue::Item& frame = *item;
            if (frame.epoch == current && (current & 1)) {
                ok = send_frame(fd, frame, current);
            }
            // Stale epochs are discarded without returning a phone credit.
            queue.pop();
        } else if (ok) {
            // Detect EOF while idle, including after the bounded player exits.
            ok = hear_player(fd, 10);
        }
        if (!ok) {
            store(&connected, 0);
            store(&resync_flag, 1);
            close(fd);
            fd = -1;
            printf("[AA cluster] decoder disconnected; main video unaffected\n");
            // Stop the old cleanup owner before another helper can acquire its
            // lease. Retrying the socket alone cannot revive an exited player.
            service.disconnected();
        }
    }
    return 0;
}
} // namespace

extern "C" void idriver_cluster_configure_acks(ClusterAck callback) {
    if (!acknowledge) {
        acknowledge = callback;
    }
}

extern "C" unsigned idriver_cluster_ack_window() {
    return router.enabled && acknowledge ? 4 : 0;
}

extern "C" void idriver_cluster_tick(void* session) {
    if (!router.enabled) {
        return;
    }
    uint32_t now = millis();
    if (!setting_checked || uint32_t(now - setting_checked) >= 250) {
        setting_checked = now;
        const MapProfile choice = map_setting();
        if (choice != map_profile) {
            // Release the old Guidance owner and request a fresh keyframe,
            // including when switching directly between two enabled profiles.
            router.allow(session, false);
            map_profile = choice;
            store(&wanted, nbt::cluster::mostMap(choice) ? 2u : unsigned(choice != MapOff));
            router.allow(session, choice != MapOff);
        }
    }
    router.tick(session);
}

extern "C" void idriver_cluster_drain_acks(void* session) {
    if (!router.enabled || !acknowledge) {
        return;
    }
    unsigned count = credits.take(load(&state));
    while (count--) {
        acknowledge(session, 2);
    }
}

extern "C" void idriver_cluster_init(ClusterSetup setup, ClusterFocus focus) {
    map_profile = map_setting();
    router.allowed = map_profile != MapOff;
    store(&wanted, nbt::cluster::mostMap(map_profile) ? 2u : unsigned(router.allowed));
    store(&session_live, 1);
    setting_checked = 0;
    if (router.enabled) {
        return;
    }
    const char* timeout =
        video_environment("NBT_CLUSTER_LOCAL_IO_TIMEOUT_MS", "NBT_G30_LOCAL_IO_TIMEOUT_MS");
    if (timeout) {
        int ms = atoi(timeout);
        if (ms >= 500 && ms <= 15000) {
            io_timeout_ms = unsigned(ms);
        }
    }
    router.hooks = {setup, focus, ready, resync, change_state, enqueue, millis};
    pthread_t thread = 0;
    if (pthread_create(&thread, 0, worker, 0)) {
        printf("[AA cluster] worker creation failed\n");
        return;
    }
    pthread_detach(thread);
    if (!pthread_create(&thread, 0, frame_saver, 0)) pthread_detach(thread);
    else printf("[AA cluster] raw picture saver creation failed\n");
    router.enabled = true;
    printf("[AA cluster] independent display_id=2 channel=2 enabled; decoder must be ready before "
           "focus\n");
    printf("[AA cluster] local_io_timeout_ms=%u deferred_ack_window=%u\n", io_timeout_ms,
           idriver_cluster_ack_window());
}

extern "C" int idriver_cluster_receive(void* session, unsigned channel, const uint8_t* bytes,
                                       size_t size) {
    if (router.receive(session, channel, bytes, size)) {
        return 1;
    }
    return acknowledge && router.deferred ? 2 : 0;
}

extern "C" void idriver_cluster_end() {
    router.end();
    store(&session_live, 0);
    idriver_cluster_card_guidance(false);
    idriver_cluster_card_guidance_ended(false);
    idriver_cluster_nav(0);
    store(&sessions_ended, load(&sessions_ended) + 1);   // after the maneuver is gone
    idriver_cluster_card_media("", "", "", 0, 0, 0);
    idriver_cluster_card_art(0, 0);
    pthread_mutex_lock(&alert_feed.mu);
    alert_feed.slot.forget();
    pthread_mutex_unlock(&alert_feed.mu);
}

extern "C" void idriver_cluster_card_media(const char* title, const char* artist, const char* album, unsigned state,
                                           unsigned position_s, unsigned duration_s) {
    pthread_mutex_lock(&card_feed.mu);
    const bool same = !strncmp(card_feed.title, title ? title : "", CardTextMax) &&
                      !strncmp(card_feed.artist, artist ? artist : "", CardTextMax) &&
                      !strncmp(card_feed.album, album ? album : "", CardTextMax) && card_feed.state == state &&
                      card_feed.position_s == position_s && card_feed.duration_s == duration_s;
    if (!same) {
        copy_text(card_feed.title, title);
        copy_text(card_feed.artist, artist);
        copy_text(card_feed.album, album);
        card_feed.state = state;
        card_feed.position_s = position_s;
        card_feed.duration_s = duration_s;
        card_feed.updated = state == 2 ? (millis() | 1u) : 0;
        ++card_feed.version;
    }
    pthread_mutex_unlock(&card_feed.mu);
}

extern "C" void idriver_cluster_card_art(const uint8_t* bytes, size_t size) {
    pthread_mutex_lock(&card_feed.mu);
    if (!bytes || !size || size > 600 * 1024) {
        if (card_feed.art_id) { card_feed.art_id = 0; ++card_feed.version; }
    } else if (size != card_feed.art_size || !card_feed.art || memcmp(card_feed.art, bytes, size)) {
        uint8_t* copy = (uint8_t*)realloc(card_feed.art, size);
        if (copy) {
            memcpy(copy, bytes, size);
            card_feed.art = copy;
            card_feed.art_size = unsigned(size);
            static uint32_t next_id = 0;
            card_feed.art_id = ++next_id ? next_id : ++next_id;
            ++card_feed.version;
        }
    }
    pthread_mutex_unlock(&card_feed.mu);
}

extern "C" void idriver_cluster_card_guidance(bool active) {
    pthread_mutex_lock(&card_feed.mu);
    if (card_feed.guidance != active) { card_feed.guidance = active; ++card_feed.version; }
    pthread_mutex_unlock(&card_feed.mu);
}

extern "C" void idriver_cluster_card_guidance_ended(bool ended) {
    store(&route_ended, ended ? 1u : 0u);
}

extern "C" const uint8_t* idriver_cluster_manifest(const uint8_t* bytes, size_t size) {
    if (router.enabled && rewrite_cluster_video_layout(bytes, size, manifest, sizeof(manifest))) {
        printf("[AA cluster] SDR cluster=%ux%u H264, no DHU square-display margins\n",
               unsigned(nbt::cluster::VideoProfile::SourceWidth),
               unsigned(nbt::cluster::VideoProfile::SourceHeight));
        return manifest;
    }
    return bytes;
}

// The temperature reader's thread only. The state goes on being followed without a route, so that a warm-up that ends
// meanwhile is not shown later.
static void follow_car_status(int oil, int coolant) {
    static nbt::car::CarStatusFeed collector;
    static nbt::car::WarmUp warm;
    static nbt::car::TooHot oil_hot, coolant_hot;
    static nbt::car::LoadNotice near_full;
    static int dot_logged = -1, regen_logged = -1, flags_logged = -1;
    static char text[512];
    pthread_mutex_lock(&status_feed.mu);
    const int warm_oil = status_feed.warm_oil, warm_gearbox = status_feed.warm_gearbox, hot_oil = status_feed.hot_oil, hot_coolant = status_feed.hot_coolant;
    pthread_mutex_unlock(&status_feed.mu);
    if (!warm_oil) return;
    const unsigned now = millis();
    const int n = nbt::car::readCarStatusFile(nbt::car::kCarStatusFile, text, sizeof(text));
    const nbt::car::CarStatus s = collector.update(n >= 0 ? text : 0, n > 0 ? size_t(n) : 0, now);
    if (s.oil != nbt::car::kTempNone) oil = s.oil;
    const int dot = warm.next(oil, s.gearbox, warm_oil, warm_gearbox, now);
    const bool hot_o = oil_hot.next(oil, hot_oil, now), hot_c = coolant_hot.next(coolant, hot_coolant, now);
    const int soon = near_full.next(s.load, s.regen == 1 || s.regenDone != nbt::car::kCarDoneNone);
    const int flags = (s.regen == 1 ? StatusRegen : s.regenDone != nbt::car::kCarDoneNone ? StatusRegenDone : 0) | (soon >= 0 ? StatusRegenSoon : 0) | (hot_o ? StatusHotOil : 0) | (hot_c ? StatusHotCoolant : 0);
    pthread_mutex_lock(&status_feed.mu);
    status_feed.dot = unsigned(dot);
    status_feed.flags = unsigned(flags);
    status_feed.load = soon >= 0 ? soon : 0;
    status_feed.hot = (flags & StatusHotOil) ? oil : (flags & StatusHotCoolant) ? coolant : int(NavTempNone);
    status_feed.egt = s.egt;
    status_feed.at = now ? now : 1;
    pthread_mutex_unlock(&status_feed.mu);
    if (dot != dot_logged || s.regen != regen_logged || flags != flags_logged) {
        static const char* const kDots[] = {"none", "cold", "yellow", "green"};
        char gearbox[16] = "--";
        if (s.gearbox != nbt::car::kTempNone) snprintf(gearbox, sizeof(gearbox), "%d", s.gearbox / 10);
        printf("[AA cluster] car status: dot %s (oil %d C, gearbox %s), regeneration %s%s%s%s\n", kDots[dot],
               oil == nbt::car::kTempNone ? -1 : oil / 10, gearbox, s.regen < 0 ? "not known" : s.regen ? "on" : "off",
               flags & StatusRegenDone ? " (finished)" : flags & StatusRegenSoon ? " (near)" : "", hot_o ? ", OIL TOO HOT" : "", hot_c ? ", COOLANT TOO HOT" : "");
        dot_logged = dot;
        regen_logged = s.regen;
        flags_logged = flags;
    }
}

extern "C" bool idriver_cluster_alerts_wanted() { return load(&alerts_wanted) != 0; }

extern "C" bool idriver_cluster_alert_packet(const char* text, size_t size) {
    static alert::Packet p;   // the listener's thread only
    if (!alert::parse(text, size, p)) return false;
    pthread_mutex_lock(&alert_feed.mu);
    const alert::Slot::Result result = alert_feed.slot.accept(p, millis());
    pthread_mutex_unlock(&alert_feed.mu);
    pthread_mutex_lock(&moment_feed.mu);
    moment_feed.now.alerts.add(0, text, size, millis());
    pthread_mutex_unlock(&moment_feed.mu);
    static uint8_t dir;       // of the last packet
    static int metres;
    static uint32_t said;     // the last line in the log
    const bool shown = result == alert::Slot::Started || result == alert::Slot::Updated;
    bool quiet = false;
    if (result == alert::Slot::Started)
        printf("[AA cluster] road alert: type %d (%s)%s, %d m, limit %u, average %u, direction %d, id %s\n", int(p.type), p.raw[0] ? p.raw : "-",
               p.state == AlertSection ? ", average speed section" : "", int(p.metres), unsigned(p.limit), unsigned(p.avg), int(p.dir_deg), p.id);
    else if (result == alert::Slot::Updated && p.dir != dir)
        printf("[AA cluster] road alert: now direction %d, %d m\n", int(p.dir_deg), int(p.metres));
    else if (result == alert::Slot::Updated && p.state == AlertSection && uint32_t(millis() - said) >= 10000)
        printf("[AA cluster] road alert: section, %d m left, average %u, stage %d\n", int(p.metres), unsigned(p.avg), int(p.stage));
    else if (result == alert::Slot::Held)
        printf("[AA cluster] road alert: the phone dropped the section with %d m left, kept for %d ms\n", metres, int(alert::Slot::HoldMs));
    else if (result == alert::Slot::Cleared)
        printf("[AA cluster] road alert over, %d m left\n", metres);
    else quiet = true;
    if (!quiet) said = millis();
    if (shown) { dir = p.dir; metres = p.metres; }
    return true;
}

extern "C" int idriver_cluster_warm_gearbox() {
    pthread_mutex_lock(&status_feed.mu);
    const int c = status_feed.warm_gearbox;
    pthread_mutex_unlock(&status_feed.mu);
    return c;
}

extern "C" void idriver_cluster_card_temps(int oil, int coolant, int outside) {
    follow_car_status(oil, coolant);
    pthread_mutex_lock(&temps_feed.mu);
    if (temps_feed.oil != oil || temps_feed.coolant != coolant || temps_feed.outside != outside) {
        temps_feed.oil = oil;
        temps_feed.coolant = coolant;
        temps_feed.outside = outside;
        ++temps_feed.version;
    }
    pthread_mutex_unlock(&temps_feed.mu);
}

extern "C" void idriver_cluster_nav_message(unsigned id, const uint8_t* bytes, size_t size) {
    pthread_mutex_lock(&moment_feed.mu);
    moment_feed.now.message(id, bytes, bytes ? size : 0, millis());
    pthread_mutex_unlock(&moment_feed.mu);
}

void idriver_cluster_nav(const NavVectorFields* f) {
    pthread_mutex_lock(&nav_feed.mu);
    const bool valid = f != 0;
    if (valid != nav_feed.valid || (valid && !nav_same_picture(*f, nav_feed.f))) ++nav_feed.version;
    nav_feed.valid = valid;
    if (valid) {
        nav_feed.f = *f;
        // the cruise card's fields are the worker's
        nav_feed.f.flags &= uint8_t(~(FlagCruise | FlagFahrenheit));
        nav_feed.f.oil = nav_feed.f.coolant = nav_feed.f.outside = NavTempNone;
        nav_feed.f.title[0] = 0;
    }
    pthread_mutex_unlock(&nav_feed.mu);
}

extern "C" void idriver_cluster_card_speed(int speed_e3) {
    const unsigned cms = unsigned(speed_e3 < 0 ? -speed_e3 : speed_e3) / 10;   // reversing counts the same
    store(&speed_cms, cms > 65535 ? 65535u : cms);
    store(&speed_ms, millis() | 1u);
}

extern "C" void idriver_cluster_card_fix(int speed_e3, int bearing_e6) {
    pthread_mutex_lock(&fix_feed.mu);
    fix_feed.fix.at = millis() | 1u;
    fix_feed.fix.cms = unsigned(speed_e3 < 0 ? -speed_e3 : speed_e3) / 10;
    fix_feed.fix.deg = float(bearing_e6) * 1e-6f;
    pthread_mutex_unlock(&fix_feed.mu);
}

extern "C" void idriver_cluster_card_place(int lat_e7, int lon_e7, unsigned accuracy_e3) {
    pthread_mutex_lock(&fix_feed.mu);
    fix_feed.place.lat = lat_e7 * 1e-7;
    fix_feed.place.lon = lon_e7 * 1e-7;
    fix_feed.place.accuracy_m = (accuracy_e3 + 999) / 1000;
    fix_feed.place.cms = fix_feed.fix.cms;
    fix_feed.place.deg = fix_feed.fix.deg;
    fix_feed.place.at = fix_feed.fix.at;
    pthread_mutex_unlock(&fix_feed.mu);
}

extern "C" void idriver_cluster_card_park(bool park) { store(&gear_park, park ? 1u : 2u); }

extern "C" bool idriver_cluster_car_stands() {
    const uint32_t heard = load(&speed_ms);
    const unsigned gear = load(&gear_park);
    const demo::CarStands car = {gear == 1 ? 1 : gear ? 0 : -1, heard != 0, load(&speed_cms), heard && fresh(millis(), heard, SpeedMaxAgeMs)};
    return car.yes();
}

extern "C" void idriver_cluster_night(bool night) { store(&car_night, night ? 1u : 0u); }

extern "C" void idriver_cluster_card_oem(bool active) {
    store(&oem_active, active ? 1u : 0u);
}
