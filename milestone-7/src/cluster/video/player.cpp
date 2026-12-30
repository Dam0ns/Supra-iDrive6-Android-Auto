// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// The only component allowed to own the physical PiP session. Control,
// ScreenOutput, the selected resource profile and row-0 metadata preserve the protocol and
// pixel layout verified by the standalone demo in the car.
#include "hardware_decoder.hpp"
#include "protocol.hpp"
#include "sixwb_hud.hpp"
#include "recovery.hpp"
#include "native/screen_output.hpp"
#include "native/control.hpp"
#include "media_card.hpp"
#include "temps_card.hpp"
#include "hud_renderer.hpp"
#include "hud_settings.hpp"
#include "demo/show.hpp"
#include "raw_frame_dump.hpp"
#include "load_cost.hpp"
#include <new>
#ifndef NBT_CLUSTER_HOST_TEST
#include <signal.h>
#include "../video_settings.hpp"
#include "supervisor.hpp"
#include "load_test.hpp"
#include "car/car_data_files.hpp"
#endif

using namespace aa_cluster;

namespace {

static bool most_service;

static uint64_t micros() {
    PipClock now = {};
    clock_gettime(CLOCK_MONOTONIC, &now);
    return uint64_t(now.tv_sec) * 1000000u + uint64_t(now.tv_nsec) / 1000;
}
// Adds the time until it goes out of scope.
struct LoadSpan {
    LoadPart part;
    uint64_t began;
    explicit LoadSpan(LoadPart p) : part(p), began(micros()) {}
    ~LoadSpan() { load_costs().add(part, micros() - began); }
};

// The HUD demo while it plays (demo/show.hpp): made when it starts and freed when it ends, about 3 MB.
struct DemoPlay {
    enum { SilenceMs = 2500 };        // nbt-aad repeats the packet every second
    demo::Show show;
    uint8_t before[nbt::cluster::VideoProfile::ContentWidth * nbt::cluster::VideoProfile::ContentHeight * 4];   // the picture it covers
    DemoFields f;
    unsigned received, began, next;   // next: when the next picture is due
    struct Cost { unsigned pictures, draw_ms, worst_ms, post_ms; } cost[demo::SceneCount];
    DemoPlay() : received(0), began(0), next(0) { memset(cost, 0, sizeof(cost)); }
};

// The HUD on command (hud_remote.hpp) while it is up.
struct RemoteShow {
    enum { SilenceMs = 2500 };        // nbt-aad says every second that it goes on
    uint8_t* before;                  // the picture it covers, made by cover(): the car's lane row alone covers none
    uint8_t back[RemoteMaxBack];      // takes our arrow out of the cluster's graph
    unsigned back_size, received;
    bool covers;
    Control::Sink sink;
    RemoteShow() : before(0), back_size(0), received(0), covers(false), sink(Control::UnknownSink) {}
    ~RemoteShow() { free(before); }

private:
    RemoteShow(const RemoteShow&);
    RemoteShow& operator=(const RemoteShow&);
};

struct Player {
    kombi::pip::screen::ScreenOutput output;
    Control control;
    sixwb::Hud most_hud;
    HardwareDecoder decoder;
    bool active, marked, cancelled, presenting, have_picture;
    unsigned number, epoch, last_present;
    uint8_t pixels[nbt::cluster::VideoProfile::ContentWidth *
                   nbt::cluster::VideoProfile::ContentHeight * 4];
    card::Art art;            // the media card's decoded album art (media_card.hpp)
    unsigned cards, temps_pictures;
    // The vector HUD (hud_renderer.hpp): the last maneuver, whether it is the picture, the size it was drawn at.
    hud::NavState nav;
    bool nav_mode;
    unsigned nav_pictures, nav_width, nav_height;
    bool nav_shape;      // drawn with the junction's real shape (hud::geometry_usable)
    uint8_t hud_alpha;
    // HUD beta (TextVideoIcon): the map is decoded on behind the maneuver, for the icon on it.
    enum { VideoIconHoldMs = 2500, VideoIconStepMs = 1000 };   // nbt-aad repeats the packet every second: silence means the map is wanted
    VideoIcon icon;
    bool icon_mode;
    // A new step: the last icon may be the turn just made. It stays at most VideoIconStepMs unless it is read again.
    bool icon_old;
    unsigned icon_step_ms;
    RingIcon ring_icon;  // a roundabout the car is in
    DemoPlay* play;      // 0 = no demo
    RemoteShow* remote;  // 0 = none
    uint8_t answer;      // the SinkByte for nbt-aad about the last RemoteBmw, 0 = none
    RawFrameRequest picture_request;
    uint8_t told_sink;   // the SinkByte nbt-aad has, 0 = none yet

    Player()
        : output{}, control{-1, -1, -1, 0, 1, 0, 0}, active(false), marked(false), cancelled(false),
          presenting(false), have_picture(false), number(0), epoch(0), last_present(0), cards(0), temps_pictures(0),
          nav_mode(false), nav_pictures(0), nav_width(0), nav_height(0), nav_shape(false), hud_alpha(hud::background_alpha()),
          icon_mode(false), icon_old(false), icon_step_ms(0), play(0), remote(0), answer(0), picture_request(AA_HUD_PICTURE_REQUEST), told_sink(0) {
        nav_clear(nav.f);
    }
    ~Player() { delete play; delete remote; }

    bool held() const { return (nav.f.route_flags & RouteHeld) != 0; }
    void video_icon(bool on) {
        if (on == icon_mode) return;
        icon_mode = on;
        icon_old = false;
        icon.clear();
        decoder.want_icon(on);
        printf("AA_CLUSTER_HUD_BETA icon_from_video=%d\n", int(on));
        fflush(0);
    }
    // Something else than the maneuver is the picture from now on.
    void leave_nav() {
        nav_mode = false;
        video_icon(false);
    }

    void clear_marker(bool cleaned) {
#ifndef NBT_CLUSTER_HOST_TEST
        if (marked && cleaned) {
            unlink(ActiveMarker);
            marked = false;
        }
#endif
    }

    // The demo's picture at the HUD's own size, in the middle of a larger one.
    void draw_demo(unsigned at) {
        const unsigned w = control.width(), h = control.height();
        memset(pixels, 0, w * h * 4);
        for (unsigned i = 3; i < w * h * 4; i += 4) pixels[i] = 255;
        if (w < unsigned(demo::W) || h < unsigned(demo::H)) return;
        play->show.frame(play->f.scenes, at, pixels + (((h - demo::H) / 2) * w + (w - demo::W) / 2) * 4, w * 4);
    }
    bool demo_picture(const uint8_t* payload, unsigned size) {
        DemoFields f;
        if (!parse_demo(payload, size, f)) {
            printf("AA_CLUSTER_DEMO_INVALID bytes=%u\n", size);
            return true;                                  // skipped, never fatal
        }
        if (!f.on) return end_demo("asked to stop");
        if (!presenting || control.selected_sink != Control::HudSink) return true;   // nothing to draw on yet
        const unsigned now = millis();
        if (!play) {
            play = new (std::nothrow) DemoPlay;
            if (!play) { printf("AA_CLUSTER_DEMO no memory\n"); return true; }
            memcpy(play->before, pixels, sizeof(pixels));
            play->next = now;
            printf("AA_CLUSTER_DEMO start scenes=%x fps=%u bytes=%u\n", f.scenes, f.fps, unsigned(sizeof(DemoPlay)));
            fflush(0);
        }
        // The first packet sets the clock; later ones only when it is far off (a lost connection).
        const int off = int(f.at_ms) - int(now - play->began);
        if (!play->received || off > 500 || off < -500) play->began = now - f.at_ms;
        play->f = f;
        play->received = now;
        return true;
    }
    // The picture under the demo comes back; packets that changed it meanwhile were held back by nbt-aad and follow.
    bool end_demo(const char* why) {
        if (!play) return true;
        for (int s = 0; s < demo::SceneCount; ++s) {
            const DemoPlay::Cost& c = play->cost[s];
            if (c.pictures) printf("AA_CLUSTER_DEMO scene=%d pictures=%u fps=%.1f draw_ms=%.1f worst_ms=%u post_ms=%.1f\n", s, c.pictures,
                                   c.pictures / demo::sceneSeconds(s), c.draw_ms / float(c.pictures), c.worst_ms, c.post_ms / float(c.pictures));
        }
        printf("AA_CLUSTER_DEMO end reason=%s\n", why);
        fflush(0);
        memcpy(pixels, play->before, sizeof(pixels));
        delete play;
        play = 0;
        nav.received_ms = millis();   // it was waiting, not silent
        if (nav_mode && (nav_width != control.width() || nav_height != control.height())) render_nav();
        return !presenting || present_picture();
    }
    // ---- on command ----
    bool cover() {
        if (remote->covers) return true;
        if (!remote->before) remote->before = (uint8_t*)malloc(sizeof(pixels));
        if (!remote->before) { printf("AA_CLUSTER_REMOTE no memory\n"); return false; }   // the picture stays as it is
        if (nav_mode || have_picture) memcpy(remote->before, pixels, sizeof(pixels));
        else memset(remote->before, 0, sizeof(pixels));
        remote->covers = true;
        remote->sink = control.selected_sink;
        return true;
    }
    bool uncover() {
        if (!remote->covers) return true;
        remote->covers = false;
        memcpy(pixels, remote->before, sizeof(pixels));
        nav.received_ms = millis();   // it was waiting, not silent
        if (nav_mode && (nav_width != control.width() || nav_height != control.height())) render_nav();
        return !presenting || present_picture();
    }
    bool bmw_update(const uint8_t* frames, unsigned size) {
        bool refused = control.guidance < 0 || !presenting;
        const bool ok = refused || control.guidance_update(control.guidance, control.handle, control.rpc_session, frames, size, refused);
        answer = uint8_t(ok && !refused ? BmwTaken : BmwRefused);
        if (size > BmwPositionMax || !ok || refused) {   // not each repeated position
            printf("AA_CLUSTER_REMOTE bmw frames_bytes=%u ok=%d refused=%d\n", size, int(ok), int(refused));
            fflush(0);
        }
        return ok;
    }
    bool end_remote(const char* why) {
        if (!remote) return true;
        printf("AA_CLUSTER_REMOTE end reason=%s\n", why);
        fflush(0);
        const bool ok = (!remote->back_size || bmw_update(remote->back, remote->back_size)) && uncover();
        answer = 0;
        delete remote;
        remote = 0;
        return ok;
    }
    bool remote_picture(const uint8_t* payload, unsigned size) {
        const unsigned what = payload[1];
        const uint8_t* const data = payload + RemoteHeaderSize;
        const unsigned length = size - RemoteHeaderSize;
        if (payload[0] != 1 || what > RemoteAlive) {
            printf("AA_CLUSTER_REMOTE_INVALID bytes=%u\n", size);
            return true;                                  // skipped, never fatal
        }
        if (what == RemoteEnd) return end_remote("asked to stop");
        if (what == RemoteAlive) { if (remote) remote->received = millis(); return true; }
        if (nbt::cluster::mostMap(control.map_profile)) return true;
        if (play && !end_demo("another picture")) return false;
        if (!remote) remote = new (std::nothrow) RemoteShow;
        if (!remote) { printf("AA_CLUSTER_REMOTE no memory\n"); return true; }
        remote->received = millis();
        if (what == RemoteUncover) return uncover();
        if (what == RemoteBmw) {
            const unsigned now = be32(payload + 4);
            if (now > length || length - now > RemoteMaxBack) return true;
            remote->back_size = length - now;
            memcpy(remote->back, data + now, remote->back_size);
            const bool ok = bmw_update(data, now);
            if (remote) remote->received = millis();
            return ok;
        }
        const int w = int(control.width()), h = int(control.height());
        if (what == RemotePage) {
            hud::NavState page;
            if (!parse_nav_vector(data, length, page.f)) return true;
            page.received_ms = millis();
            if (!cover()) return true;
            hud::Canvas cv = {pixels, w, h, unsigned(w) * 4};
            hud::render_hud(page, millis(), cv, hud_alpha);
        } else {
            int iw = 0, ih = 0, parts = 0;
            unsigned char* const img = stbi_info_from_memory(data, int(length), &iw, &ih, &parts) && iw <= w && ih <= h
                                       ? stbi_load_from_memory(data, int(length), &iw, &ih, &parts, 3) : 0;
            if (!img) { printf("AA_CLUSTER_REMOTE image not readable, or larger than %dx%d\n", w, h); return true; }
            if (!cover()) { stbi_image_free(img); return true; }
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x) {
                    uint8_t* const p = pixels + (y * w + x) * 4;
                    const uint8_t* const q = x < iw && y < ih ? img + (y * iw + x) * 3 : 0;
                    p[0] = q ? q[2] : 0; p[1] = q ? q[1] : 0; p[2] = q ? q[0] : 0; p[3] = 255;
                }
            stbi_image_free(img);
        }
        return decoded_picture(0);
    }

    // Called often; draws when a picture is due.
    bool play_demo() {
        const unsigned now = millis();
        if (now - play->received > unsigned(DemoPlay::SilenceMs)) return end_demo("no word from nbt-aad");
        if (control.selected_sink != Control::HudSink) return end_demo("the picture left the HUD");
        if (int(now - play->next) < 0) return true;
        unsigned began = 0;
        const unsigned at = now - play->began;
        const int scene = demo::Show::at(play->f.scenes, at, &began);
        draw_demo(at);
        const unsigned drawn = millis();
        if (!present_picture()) return false;
        const unsigned done = millis();
        if (scene >= 0) {
            DemoPlay::Cost& c = play->cost[scene];
            ++c.pictures;
            c.draw_ms += drawn - now;
            c.post_ms += done - drawn;
            if (drawn - now > c.worst_ms) c.worst_ms = drawn - now;
        }
        play->next = done + demo::pauseAfter(done - now, play->f.fps);
        return true;
    }

    bool stop() {
        delete play;
        play = 0;
        delete remote;   // the cluster's graph is cancelled as a whole below
        remote = 0;
        answer = 0;
        bool ok = most_hud.close();
        ok = control.close() && ok;
        ok = output.close() && ok;
        decoder.close();
        active = presenting = have_picture = nav_mode = icon_mode = false;
        clear_marker(ok);
        output = {};
        control = {-1, -1, -1, 0, 1, 0, 0};
        return ok;
    }

    bool present_picture() {
        typedef nbt::cluster::VideoProfile Profile;
        const bool hud = control.selected_sink == Control::HudSink;
        // A Rolls-Royce may initially request its instrument panel while the HUD comes up.
        if (control.map_profile == nbt::cluster::MapRollsHud && !hud) return true;
        const unsigned profile = hud ? Profile::MetadataHudMap : Profile::MetadataMap;
        const bool switched = !output.posts || output.metadata_profile != profile ||
                              output.inset_width != control.width();
        output.metadata_profile = profile;
        output.inset_width = control.width();
        output.inset_height = control.height();
        output.packed_inset = play || (remote && remote->covers) || (nav_mode && nav_width == control.width() && nav_height == control.height() &&
                                       nav_width != nbt::cluster::VideoProfile::ContentWidth);
        const unsigned began = millis();
        const LoadSpan cost(PartPost);
        if (!output.present(pixels, (0x5678u + number) & 65535, false)) {
            const int error = *__get_errno_ptr();
            cancelled = interrupted && error == 4;
            printf("%s frames=%u errno=%d interrupted=%d\n",
                   cancelled ? "AA_CLUSTER_PRESENT_CANCELLED" : "AA_CLUSTER_PRESENT_FAILED",
                   number, error, int(interrupted));
            return false;
        }
        if (millis() - began >= 250)
            printf("AA_CLUSTER_SLOW stage=present elapsed_ms=%u\n", millis() - began);
        if (switched) {
            printf("AA_CLUSTER_DESTINATION sink=%s content=%ux%u plane=%u\n", hud ? "hud" : "cluster",
                   control.width(),
                   control.height(), unsigned(!hud));
            fflush(0);
        }
        ++number;
        last_present = millis();
        return true;
    }

    bool pump() {
        if (expired()) return false;
        const Control::Sink previous = control.selected_sink;
        if (!most_hud.poll(pixels, have_picture, millis())) return false;
        if (active) {
            const unsigned began = millis();
            if (!control.pump()) return false;
            if (millis() - began >= 250)
                printf("AA_CLUSTER_SLOW stage=control elapsed_ms=%u\n", millis() - began);
        }
        load_report();
        if (picture_request.take(uint64_t(millis()) * 1000 + 1)) save_picture();
        if (play) return play_demo();
        if (remote && millis() - remote->received > unsigned(RemoteShow::SilenceMs) && !end_remote("no word from nbt-aad")) return false;
        if (remote && remote->covers) return control.selected_sink == remote->sink || !active || end_remote("the picture moved");
        // If a fresh hardware picture arrives with a selection, post it only once.
        if (nav_mode && icon_mode && millis() - nav.received_ms > VideoIconHoldMs) leave_nav();   // back to the map
        if (nav_mode) {   // the vector HUD: no decoded pictures; a new destination gets the maneuver at its size
            const int fresh = icon_mode ? decoder.poll_icon(icon) : 0;
            if (fresh < 0) return false;
            if (fresh) {
                icon_old = false;
                if (!held()) ring_icon.read(icon, nav.f.step_seq, millis());
            }
            const bool expired_icon = icon_old && millis() - icon_step_ms > VideoIconStepMs;
            if (expired_icon) {
                icon_old = false;
                icon.w = icon.h = icon.next.w = icon.next.h = 0;
            }
            if (!presenting || (!fresh && !expired_icon && previous == control.selected_sink)) return true;
            render_nav();
            return present_picture();
        }
        const int decoded = decoder.poll_picture(pixels);
        if (decoded < 0) return false;
        if (decoded) return decoded_picture(0);
        return !presenting || previous == control.selected_sink || present_picture();
    }

    // What the last minute took, for the log and the load test (load_cost.hpp).
    void load_report() {
#ifndef NBT_CLUSTER_HOST_TEST
        char line[320], rows[320];
        if (!load_costs().report(millis(), load_cpus(), line, sizeof(line), rows, sizeof(rows))) return;
        printf("%s\n", line);
        fflush(0);
        nbt::car::replaceFile(nbt::load::kLoadPlayer, rows, strlen(rows));
#endif
    }

    // "Save this moment" (moment.hpp): the picture as it is shown, the maneuver at the HUD's own size.
    void save_picture() {
        if (!have_picture || play) return;
        const bool own = remote && remote->covers;
        const int w = own ? int(control.width()) : nav_mode ? int(nav_width) : int(nbt::cluster::VideoProfile::ContentWidth);
        const int h = own ? int(control.height()) : nav_mode ? int(nav_height) : int(nbt::cluster::VideoProfile::ContentHeight);
        const bool ok = raw_frame_write(pixels, w, h, w * 4, AA_HUD_PICTURE_PNG ".part") &&
                        rename(AA_HUD_PICTURE_PNG ".part", AA_HUD_PICTURE_PNG) == 0;
        printf("AA_CLUSTER_PICTURE_SAVED size=%dx%d ok=%d\n", w, h, int(ok));
    }

    // Tells nbt-aad where the car shows the picture: without a destination the HUD gets a page of ours, the cluster its map.
    void tell_sink(int fd) {
        if (answer && send(fd, &answer, 1, 0) == 1) answer = 0;
        if (control.selected_sink == Control::UnknownSink) return;
        const uint8_t sink = control.selected_sink == Control::HudSink ? SinkHud : SinkCluster;
        if (sink != told_sink && send(fd, &sink, 1, 0) == 1) told_sink = sink;
    }

    enum ReadResult { ReadComplete, ReadClosed, ReadPlaybackError };

    ReadResult read(int fd, uint8_t* destination, unsigned size) {
        unsigned done = 0;
        // Silence before a packet is allowed. Once a partial packet stalls,
        // enforce the original three-second assembly deadline.
        IoDeadline deadline(millis(), 3000);
        while (done < size && !expired()) {
            if (done && deadline.expired(millis())) {
                printf("AA_CLUSTER_READ_STOP reason=partial_timeout bytes=%u/%u\n", done, size);
                return ReadClosed;
            }
            if (!pump()) {
                printf("AA_CLUSTER_READ_STOP reason=playback bytes=%u/%u\n", done, size);
                return ReadPlaybackError;
            }
            tell_sink(fd);
            PollFD pollfd = {fd, PollRead, 0};
            int wait = 20;
            if (play) {
                const int due = int(play->next - millis());
                wait = due < 1 ? 1 : due < 20 ? due : 20;
            }
            int result = poll(&pollfd, 1, wait);
            if (result < 0 && *__get_errno_ptr() == 4) {
                continue;
            }
            if (result < 0 || pollfd.revents & PollErrorOrHangup) {
                printf("AA_CLUSTER_READ_STOP reason=poll bytes=%u/%u events=%d errno=%d\n", done,
                       size, pollfd.revents, *__get_errno_ptr());
                return ReadClosed;
            }
            if (!result) {
                if (done && deadline.expired(millis())) {
                    printf("AA_CLUSTER_READ_STOP reason=partial_timeout bytes=%u/%u\n", done, size);
                    return ReadClosed;
                }
                continue;
            }
            result = recv(fd, destination + done, size - done, 0);
            if (result < 0 && *__get_errno_ptr() == 4) {
                continue;
            }
            if (result <= 0) {
                printf("AA_CLUSTER_READ_STOP reason=transport bytes=%u/%u rc=%d errno=%d\n", done,
                       size, result, *__get_errno_ptr());
                return ReadClosed;
            }
            // Start the assembly budget at the first byte, not before an
            // arbitrarily long unchanged-map silence.
            if (!done) deadline = IoDeadline(millis(), 3000);
            done += unsigned(result);
            deadline.progress(millis());
        }
        if (done != size) {
            printf("AA_CLUSTER_READ_STOP reason=trial_end bytes=%u/%u\n", done, size);
        }
        return done == size ? ReadComplete : ReadClosed;
    }

    bool start_output() {
#ifndef NBT_CLUSTER_HOST_TEST
        // The arrow renderer uses the same Guidance handle. Its normal
        // worker clears the arrow when the map preference becomes enabled.
        unsigned wait_started = millis();
        while (access("/dev/shmem/nbt-aad-kombi-nav.shown", F_OK) == 0) {
            if (expired() || millis() - wait_started > 4000) {
                return false;
            }
            usleep(20000);
        }
        int marker = open(ActiveMarker, O_WRONLY | O_CREAT | O_TRUNC, 0600);
        if (marker < 0) {
            return false;
        }
        char owner[32];
        int owner_size = snprintf(owner, sizeof(owner), "%ld\n", (long)getpid());
        bool saved = write(marker, owner, owner_size) == owner_size;
        close(marker);
        marked = true;
        if (!saved) {
            return false;
        }
#endif
        unsigned began = millis();
        if (!output.inspect(nbt::cluster::VideoProfile::ScreenContextFlags) || !output.create()) {
            printf("AA_CLUSTER_OUTPUT_START_FAILED stage=screen elapsed_ms=%u errno=%d "
                   "interrupted=%d\n",
                   millis() - began, *__get_errno_ptr(), int(interrupted));
            return false;
        }
        printf("AA_CLUSTER_SCREEN_READY elapsed_ms=%u\n", millis() - began);
        fflush(0);
        if (!control.start_guidance()) {
            printf("AA_CLUSTER_OUTPUT_START_FAILED stage=guidance elapsed_ms=%u interrupted=%d\n",
                   millis() - began, int(interrupted));
            return false;
        }
        presenting = true;
        return true;
    }

    bool packet(const uint8_t* packet_header, const uint8_t* payload, bool backlog) {
        const unsigned kind = be32(packet_header + 4);
        const unsigned packet_epoch = be32(packet_header + 8);
        const unsigned payload_size = be32(packet_header + 12);
        if (kind == Stop) {
            epoch = packet_epoch;
            return stop();
        }
        if (kind == Reset) {
            if (!stop()) {
                return false;
            }
            const uint64_t choice = be64(packet_header + 16);
            if (!nbt::cluster::activeMapProfile(choice)) return false;
            control.map_profile = static_cast<nbt::cluster::MapProfile>(choice);
            if (service_mode && most_service != nbt::cluster::mostMap(control.map_profile)) return false;
            epoch = packet_epoch;
            return decoder.open() && (!nbt::cluster::mostMap(control.map_profile) ||
                                      most_hud.open(control.map_profile));
        }
        if (packet_epoch != epoch) {
            printf("AA_CLUSTER_EPOCH_ERROR received=%u expected=%u\n", packet_epoch, epoch);
            return false;
        }
        if (kind == Demo) return demo_picture(payload, payload_size);
        if (kind == Remote) return remote_picture(payload, payload_size);
        if (play && kind != Video && !end_demo("another picture")) return false;
        if (remote && remote->covers && kind != Video && !end_remote("another picture")) return false;
        if (kind == Card) return card_picture(payload, payload_size);
        if (kind == Temps) return temps_picture(payload, payload_size);
        if (kind == NavVector) return nav_picture(payload, payload_size);
        const bool behind = play || (remote && remote->covers) || (nav_mode && icon_mode);   // HUD beta: decoded for its icon, the maneuver stays
        if (!behind) leave_nav();
        // Decode every reference frame while draining backlog, but limit
        // presentation work to one frame per 200 ms until caught up.
        bool present = !have_picture || !backlog || millis() - last_present >= 200;
        const unsigned decode_began = millis();
        int status;
        {
            const LoadSpan cost(PartDecode);
            status = decoder.decode(payload, payload_size, be64(packet_header + 16), pixels, present);
        }
        if (millis() - decode_began >= 250)
            printf("AA_CLUSTER_SLOW stage=decode elapsed_ms=%u bytes=%u\n",
                   millis() - decode_began, payload_size);
        if (status < 0) {
            printf("AA_CLUSTER_DECODE_ERROR await_new_IDR\n");
            return false;
        }
        if (!status || behind) {
            return true;
        }
        return decoded_picture(be64(packet_header + 16));
    }

    // The media card instead of the map: nbt-aad stops sending the phone's map while it sends cards, and starts a
    // new stream (Reset, then an IDR) when the map comes back.
    bool card_picture(const uint8_t* payload, unsigned size) {
        typedef nbt::cluster::VideoProfile P;
        CardFields f;
        if (!parse_card(payload, size, f)) {
            printf("AA_CLUSTER_CARD_INVALID bytes=%u\n", size);
            return true;                                  // skipped, never fatal
        }
        if (!f.art_id) art.clear();
        else if (f.art_size && f.art_id != art.id) {
            const unsigned began = millis();
            const bool ok = art.load(f.art, f.art_size, f.art_id);
            printf("AA_CLUSTER_CARD_ART id=%u bytes=%u decoded=%d elapsed_ms=%u\n", unsigned(f.art_id), f.art_size,
                   int(ok), millis() - began);
        }
        card::Info info;
        info.style = f.style;
        info.position_ms = f.position_ms;
        info.duration_ms = f.duration_ms;
        memcpy(info.title, f.title, sizeof(f.title));
        memcpy(info.artist, f.artist, sizeof(f.artist));
        memcpy(info.album, f.album, sizeof(f.album));
        leave_nav();
        memset(pixels, 0, sizeof(pixels));
        card::render(info, art.valid && art.id == f.art_id ? &art : 0, pixels + P::PaddingX * 4, P::ContentWidth * 4);
        for (unsigned i = 0; i < P::ContentWidth * P::ContentHeight; ++i) pixels[i * 4 + 3] = 255;
        if (!cards++) printf("AA_CLUSTER_CARD style=%u art=%u\n", f.style, unsigned(art.valid));
        return decoded_picture(0);
    }

    // The temperatures page instead of the map (temps_card.hpp): drawn and shown like the media card.
    bool temps_picture(const uint8_t* payload, unsigned size) {
        typedef nbt::cluster::VideoProfile P;
        TempsFields f;
        if (!parse_temps(payload, size, f)) {
            printf("AA_CLUSTER_TEMPS_INVALID bytes=%u\n", size);
            return true;                                  // skipped, never fatal
        }
        temps::Info info;
        info.fahrenheit = f.fahrenheit;
        info.polish = f.polish;
        info.oil = f.oil;
        info.coolant = f.coolant;
        info.outside = f.outside;
        leave_nav();
        memset(pixels, 0, sizeof(pixels));
        temps::render(info, pixels + P::PaddingX * 4, P::ContentWidth * 4);
        for (unsigned i = 0; i < P::ContentWidth * P::ContentHeight; ++i) pixels[i * 4 + 3] = 255;
        if (!temps_pictures++) printf("AA_CLUSTER_TEMPS unit=%c\n", f.fahrenheit ? 'F' : 'C');
        return decoded_picture(0);
    }

    // The vector HUD instead of the map (hud_renderer.hpp): drawn at the selected destination's own size (the HUD's
    // 277 x 160, the Supra's 460 x 237) and copied as it is, or at the cluster's 620 x 313. Drawn again only when
    // what it shows changed (nbt-aad also repeats the packet once a second).
    void render_nav() {
        typedef nbt::cluster::VideoProfile P;
        const bool most = nbt::cluster::mostMap(control.map_profile);
        const unsigned w = most ? unsigned(P::ContentWidth) : control.width();
        const unsigned h = most ? unsigned(P::ContentHeight) : control.height();
        hud::Canvas cv = {pixels, int(w), int(h), w * 4};
        nav.icon = !icon_mode ? 0 : held() ? ring_icon.held(icon, nav.f.step_seq, millis()) : icon.w || icon.time.w ? &icon : 0;
        const unsigned began = millis();
        const LoadSpan cost(PartDraw);
        const unsigned at = millis();
        const char* used = hud::render_hud(nav, at, cv, hud_alpha);
        nav_shape = hud::geometry_usable(nav, at);
        nav_width = w;
        nav_height = h;
        if (!nav_pictures++ || millis() - began >= 100)
            printf("AA_CLUSTER_NAV renderer=%s size=%ux%u type=%u elapsed_ms=%u\n", used, w, h, unsigned(nav.f.aa_type),
                   millis() - began);
    }

    bool nav_picture(const uint8_t* payload, unsigned size) {
        hud::NavState next;
        if (!parse_nav_vector(payload, size, next.f)) {
            printf("AA_CLUSTER_NAV_INVALID bytes=%u\n", size);
            return true;                                  // skipped, never fatal
        }
        next.received_ms = millis();
        const bool same = nav_mode && have_picture && nav_same_picture(next.f, nav.f) && nav_width == control.width() &&
                          nav_height == control.height() && hud::geometry_usable(next, next.received_ms) == nav_shape;
        if (icon_mode && next.f.step_seq != nav.f.step_seq) {
            decoder.want_icon(true);
            icon_old = icon.w > 0;
            icon_step_ms = millis();
        }
        const bool was_held = held();
        nav = next;
        if (held() && !was_held) ring_icon.stop();
        if (same) return true;                           // nothing new to draw
        nav_mode = true;
        decoder.fast_card((nav_style_of(nav.f).text & TextFastCard) != 0);
        video_icon((nav_style_of(nav.f).text & TextVideoIcon) != 0);
        render_nav();
        return decoded_picture(0);
    }

    bool decoded_picture(uint64_t pts) {
        have_picture = true;
        if (nbt::cluster::mostMap(control.map_profile)) {
            last_present = millis();
            most_hud.changed();
            return most_hud.poll(pixels, true, millis());
        }
        if (!active) {
            if (!control.connect_sink()) return false;
            active = true;
            if (remote) remote->sink = control.selected_sink;
        }
        if (!presenting && !start_output()) return false;
        if (!present_picture()) return false;
        if (number == 1 || number % 30 == 0) {
            printf("AA_CLUSTER_POST frames=%u pts=%llu source=%ux%u content=%ux%u\n", number,
                   (unsigned long long)pts,
                   unsigned(nbt::cluster::VideoProfile::SourceWidth),
                   unsigned(nbt::cluster::VideoProfile::SourceHeight),
                   control.width(),
                   control.height());
            fflush(0);
        }
        return true;
    }
};
} // namespace

extern "C" int demo_main() {
    signal(1, on_signal);
    signal(2, on_signal);
    signal(15, on_signal);
    signal(13, (void (*)(int))1); // SIGPIPE cannot prevent normal cleanup.
    end_time = millis() + 65000;
    Player* player = new Player;
    uint8_t* payload = (uint8_t*)malloc(MaxCardPayload);   // >= MaxPayload
    int server = socket(2, 1, 0), client = -1, result = 1;
    Address local = {
        16, 2, uint16_t((aa_cluster::Port >> 8) | (aa_cluster::Port << 8)), 0x0100007f, {}};
    if (!payload || server < 0 || bind(server, &local, sizeof(local)) < 0 ||
        listen(server, 1) < 0) {
        goto done;
    }
    printf("AA_CLUSTER_READY loopback_port=%u deadline_seconds=%u\n", aa_cluster::Port,
           service_mode ? 0 : 65);
    fflush(0);
    while (!expired()) {
        PollFD pending_connection = {server, PollRead, 0};
        int poll_result = poll(&pending_connection, 1, 100);
        if (poll_result < 0 || pending_connection.revents & PollErrorOrHangup) {
            goto done;
        }
        if (poll_result > 0) {
            client = accept(server, 0, 0);
            break;
        }
    }
    if (client < 0) {
        goto done;
    }
    {
        uint8_t hello[8];
        aa_cluster::put32(hello, 0x41435031);
        aa_cluster::put32(hello + 4, 1);
        if (send(client, hello, 8, 0) != 8) {
            goto done;
        }
        uint8_t packet_header[HeaderSize];
        while (!expired()) {
            Player::ReadResult header_result = player->read(client, packet_header, sizeof(packet_header));
            if (header_result == Player::ReadClosed) break;
            if (header_result == Player::ReadPlaybackError) {
                if (player->cancelled || expired()) result = 0;
                goto done;
            }
            if (!valid_header(packet_header)) {
                printf("AA_CLUSTER_INVALID_HEADER\n");
                goto done;
            }
            unsigned payload_size = be32(packet_header + 12);
            if (payload_size && player->read(client, payload, payload_size) != Player::ReadComplete) {
                if (player->cancelled || expired()) {
                    result = 0;
                }
                goto done;
            }
            PollFD pending = {client, PollRead, 0};
            bool backlog = poll(&pending, 1, 0) > 0 && (pending.revents & PollRead);
            if (!player->packet(packet_header, payload, backlog)) {
                if (player->cancelled) {
                    result = 0;
                }
                goto done;
            }
        }
        result = 0;
    }
done:
    // All exits share PiP cleanup, including signal interruption and partial setup.
    if (client >= 0) {
        close(client);
    }
    if (server >= 0) {
        close(server);
    }
    if (!player->stop()) {
        result = 3;
    }
    printf("AA_CLUSTER_DONE status=%d frames=%u unchanged=%u coalesced=%u\n", result,
           player->number, player->decoder.unchanged(), player->decoder.coalesced());
    fflush(0);
    delete player;
    free(payload);
    return result;
}

#ifndef NBT_CLUSTER_HOST_TEST
int main(int argc, char** argv) {
    setvbuf(stdout, 0, _IOLBF, 0);
    setvbuf(stderr, 0, _IONBF, 0);
    if (argc == 3 && !strcmp(argv[1], "--cleanup-renderer"))
        return HardwareDecoder::cleanup_owner(argv[2]);
    if (argc == 3 && !strcmp(argv[1], "--supervise")) {
        return supervise_player(argv[0], argv[2]);
    }
    if (argc == 3 && !strcmp(argv[1], "--load-test")) return load_test_main(argv[0], argv[2]);
    if (argc == 2 && !strcmp(argv[1], "--inspect")) {
        kombi::pip::screen::ScreenOutput output = {};
        bool ok = output.inspect();
        bool closed = output.close();
        if (ok && closed) {
            printf("SCREEN_INSPECT_OK secondary=%ux%u\n",
                   unsigned(nbt::cluster::VideoProfile::BackingWidth),
                   unsigned(nbt::cluster::VideoProfile::BackingHeight));
        }
        return ok && closed ? 0 : 1;
    }
    if (argc == 2 && (!strcmp(argv[1], "--service") || !strcmp(argv[1], "--most-service"))) {
        most_service = !strcmp(argv[1], "--most-service");
        service_mode = true;
    } else if (argc != 1) {
        return 2;
    }
    return demo_main();
}
#endif
