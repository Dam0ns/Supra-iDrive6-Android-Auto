// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Run the player loop and decoder session against deterministic renderer, Screen and socket peers.
#include <pthread.h>    // before the names below are taken; the clock is the stub's
#undef CLOCK_MONOTONIC
#include <string.h>
#define socket fake_socket
#define connect fake_connect
#define bind fake_bind
#define getsockname fake_getsockname
#define getsockopt fake_getsockopt
#define fcntl fake_fcntl
#define send fake_send
#define sendto fake_sendto
#define recv fake_recv
// Bind the socket stub locally so decoder and Screen close() methods keep their names.
extern "C" { static int close(int); }
#define poll fake_poll
#define usleep fake_usleep
#define clock_gettime fake_clock
#define listen fake_listen
#define accept fake_accept
#define signal fake_signal
#include <assert.h>
#define AA_RAW_FRAME_REQUEST "player-test.request"
#define AA_RAW_FRAME_PNG "player-test.png"
#define AA_HUD_PICTURE_REQUEST "player-hud-test.request"
#define AA_HUD_PICTURE_PNG "player-hud-test.png"
#include "cluster/video/player.cpp"
#include "cluster/video/hud_remote.hpp"
extern "C" bool sixwb_bus_open() { return false; }
extern "C" void sixwb_bus_state(unsigned, SixwbBusState*) { assert(false); }
extern "C" bool sixwb_bus_send(unsigned, unsigned, unsigned, const uint8_t*, unsigned) { return false; }
#ifdef NBT_CLUSTER_SCREEN_READBACK_TEST
#include "firmware_screen_peer.hpp"
#else
#define screen_post_window underlying_post_window
#include "fake_screen.hpp"
#undef screen_post_window
#endif

static void check(bool yes, const char *label) {
    if (!yes) {
        printf("FAIL %s\n", label);
        exit(1);
    }
}
namespace peer {
enum Role { Unassigned, Server, Client, Sink, Discovery, Guidance };
struct Socket {
    Role role;
    bool open;
    unsigned stream_size, stream_offset;
    uint8_t reply[64];
};
static Socket sockets[32];
static unsigned next_descriptor, clock_ms, subscription_count, cancellation_count, guidance_calls,
    failing_guidance_call, guidance_delay_ms;
static unsigned methods[1024], handles[1024];
static bool handle_created, stall_stream, stream_hangup, failure_injected, interrupt_during_post;
static bool initial_hud, initial_supra;
static uint8_t told_sink, bmw_answer;
static uint8_t stream[aa_cluster::MaxPayload + 1024];
static unsigned stream_size, stream_offset;
static int allocate(Role role) {
    check(next_descriptor < 32, "bounded socket fixture");
    int fd = next_descriptor++;
    sockets[fd] = {};
    sockets[fd].open = true;
    sockets[fd].role = role;
    return fd;
}
static void reset() {
    memset(sockets, 0, sizeof(sockets));
    next_descriptor = 10;
    clock_ms = subscription_count = cancellation_count = guidance_calls = failing_guidance_call =
        guidance_delay_ms = stream_size = stream_offset = 0;
    handle_created = stall_stream = stream_hangup = failure_injected = interrupt_during_post =
        false;
    *__get_errno_ptr() = 0;
    interrupted = 0;
    service_mode = false;
    discovery_session = 1;
    discovery_reboot = true;
    screen_peer::reset();
    initial_hud = initial_supra = false;
    told_sink = bmw_answer = 0;
}
static void append(const uint8_t *data, unsigned n) {
    check(stream_size + n <= sizeof(stream), "bounded input fixture");
    memcpy(stream + stream_size, data, n);
    stream_size += n;
}
static void packet(unsigned kind, unsigned epoch, const uint8_t *data = 0, unsigned n = 0) {
    uint8_t wire_header[aa_cluster::HeaderSize];
    aa_cluster::header(wire_header, kind, epoch, n, 0);
    append(wire_header, sizeof(wire_header));
    if (n) {
        append(data, n);
    }
}
static void expect_cleaned(bool with_handle, unsigned expected_posts, unsigned sessions = 1) {
    check(unsigned(screen_peer::posts) == expected_posts, "expected frame presentation count");
    check(!screen_peer::contexts && !screen_peer::windows, "no owned Screen objects remain");
    for (unsigned i = 10; i < next_descriptor; ++i) {
        check(!sockets[i].open, "every socket closed");
    }
    check(cancellation_count == (subscription_count ? sessions : 0u),
          "discovery subscription released, including renewals");
    check(handle_created == with_handle, "expected Guidance ownership");
    if (with_handle) {
        // Literal cancellation sequence; no calls from the model's start path
        // may substitute for cleanup after acquiring handle 200.
        const unsigned expected[] = {9, 9, 9, 12, 4, 9};
        check(guidance_calls >= 7, "Guidance cancellation calls made");
        for (unsigned i = 0; i < 6; ++i) {
            check(methods[guidance_calls - 6 + i] == expected[i], "Guidance cancellation order");
            check(handles[guidance_calls - 6 + i] == 200, "release the acquired handle");
        }
    }
}
} // namespace peer
#ifndef NBT_CLUSTER_SCREEN_READBACK_TEST
extern "C" int *__get_errno_ptr() {
    static int error;
    return &error;
}
extern "C" int screen_post_window(void *window, void *buffer, int count, const int *damage,
                                  int flags) {
    if (peer::interrupt_during_post) {
        on_signal(15);
        *__get_errno_ptr() = 4;
        return -1;
    }
    return underlying_post_window(window, buffer, count, damage, flags);
}
#endif
extern "C" int fake_clock(int, PipClock *p) {
    p->tv_sec = peer::clock_ms / 1000;
    p->tv_nsec = (peer::clock_ms % 1000) * 1000000;
    return 0;
}
extern "C" int fake_usleep(unsigned n) {
    peer::clock_ms += n / 1000;
    return 0;
}
extern "C" void (*fake_signal(int, void (*handler)(int)))(int) {
    return handler;
}
extern "C" int fake_socket(int, int type, int) {
    return peer::allocate(type == 2 ? peer::Discovery : peer::Unassigned);
}
extern "C" int fake_connect(int fd, const void *address, unsigned) {
    unsigned p = ((const Address *)address)->port;
    p = (p >> 8) | ((p & 255) << 8);
    check(p == 30503 || p == 30502, "only expected cluster services");
    peer::sockets[fd].role = p == 30503 ? peer::Sink : peer::Guidance;
    return 0;
}
extern "C" int fake_bind(int fd, const void *address, unsigned) {
    if (((const Address *)address)->ip == 0x0100007f) {
        peer::sockets[fd].role = peer::Server;
    }
    return 0;
}
extern "C" int fake_listen(int, int) {
    return 0;
}
extern "C" int fake_accept(int, void *, unsigned *) {
    return peer::allocate(peer::Client);
}
extern "C" int fake_getsockname(int, void *p, unsigned *) {
    ((Address *)p)->port = 0x3412;
    return 0;
}
extern "C" int fake_getsockopt(int, int, int, void *, unsigned *) {
    return 0;
}
extern "C" int fake_fcntl(int, int, ...) {
    return 0;
}
extern "C" int close(int fd) {
    if (fd > 2 && fd < 10) return fclose(fdopen(fd, "w"));   // a real file: the saved picture (raw_frame_dump.hpp)
    check(fd >= 10 && unsigned(fd) < peer::next_descriptor && peer::sockets[fd].open,
          "close only a live owned descriptor");
    peer::sockets[fd].open = false;
    return 0;
}
extern "C" int fake_poll(PollFD *p, unsigned count, int timeout) {
    check(count == 1, "one descriptor per poll");
    peer::Socket &s = peer::sockets[p->fd];
    p->revents = 0;
    check(s.open, "poll live descriptor");
    if (s.role == peer::Client && peer::stream_offset == peer::stream_size) {
        if (peer::stream_hangup) {
            p->revents = PollErrorOrHangup;
            return 1;
        }
        if (peer::stall_stream) {
            peer::clock_ms += timeout;
            return 0;
        }
        p->revents = p->events;
        return 1; // recv reports EOF
    }
    if (s.role == peer::Server || s.role == peer::Client || (p->events & PollWrite) ||
        s.stream_offset < s.stream_size) {
        p->revents = p->events;
        return 1;
    }
    peer::clock_ms += timeout;
    return 0;
}
extern "C" int fake_sendto(int, const void *data, unsigned n, int, const void *, unsigned) {
    const uint8_t *p = (const uint8_t *)data;
    check(n == 56, "SOME/IP subscription shape");
    if (!p[35]) {
        ++peer::cancellation_count;
        return n;
    }
    ++peer::subscription_count;
    for (unsigned i = 10; i < peer::next_descriptor; ++i) {
        if (peer::sockets[i].role == peer::Sink) {
            peer::Socket &s = peer::sockets[i];
            s.stream_size = 29;
            s.stream_offset = 0;
            memset(s.reply, 0, sizeof(s.reply));
            aa_cluster::put32(s.reply, 0xb0098001);
            aa_cluster::put32(s.reply + 4, 21);
            s.reply[12] = s.reply[13] = 1;
            s.reply[14] = 2;
            s.reply[16] = 0x3f; s.reply[17] = 0xf0; // scale 1.0
            put16(s.reply + 24, peer::initial_hud ? 277 : (peer::initial_supra ? 460 : 620));
            put16(s.reply + 26, peer::initial_hud ? 160 : (peer::initial_supra ? 237 : 313));
            s.reply[28] = peer::initial_hud ? 0 : 1;
        }
    }
    return n;
}
extern "C" int fake_send(int fd, const void *data, unsigned n, int) {
    peer::Socket &s = peer::sockets[fd];
    const uint8_t *p = (const uint8_t *)data;
    if (s.role == peer::Client) {
        if (n == 1 && (p[0] == BmwTaken || p[0] == BmwRefused)) {   // about a RemoteBmw
            peer::bmw_answer = p[0];
            return n;
        }
        if (n == 1) {   // where the picture goes, each time once
            check((p[0] == SinkCluster || p[0] == SinkHud) && peer::told_sink != p[0], "tell nbt-aad the sink once");
            if (!peer::told_sink) check((p[0] == SinkHud) == peer::initial_hud, "the sink the car selected");
            peer::told_sink = p[0];
            return n;
        }
        check(n == 8, "local player hello");
        return n;
    }
    if (s.role == peer::Sink) {
        check(n == 18 && p[16] == s.reply[28] && !p[17], "acknowledge selected sink");
        return n;
    }
    check(s.role == peer::Guidance && n >= 16 && peer::guidance_calls < 1024, "Guidance call shape");
    unsigned method = get16(p + 2), index = peer::guidance_calls++;
    peer::clock_ms += peer::guidance_delay_ms;
    peer::methods[index] = method;
    peer::handles[index] = n >= 20 ? get32(p + 16) : 0;
    s.stream_size = method == 1 ? 24 : 16;
    s.stream_offset = 0;
    memset(s.reply, 0, sizeof(s.reply));
    memcpy(s.reply, p, 16);
    aa_cluster::put32(s.reply + 4, s.stream_size - 8);
    s.reply[14] = 0x80;
    if (method == 1) {
        aa_cluster::put32(s.reply + 16, 200);
        peer::handle_created = true;
    }
    if (peer::failing_guidance_call && peer::guidance_calls == peer::failing_guidance_call) {
        s.reply[15] = 1;
        peer::failure_injected = true;
    }
    return n;
}
extern "C" int fake_recv(int fd, void *data, unsigned n, int) {
    peer::Socket &s = peer::sockets[fd];
    if (s.role == peer::Client) {
        unsigned left = peer::stream_size - peer::stream_offset;
        if (n > left) {
            n = left;
        }
        if (n > 137) {
            n = 137; // fragment headers and compressed access units
        }
        memcpy(data, peer::stream + peer::stream_offset, n);
        peer::stream_offset += n;
        return n;
    }
    if (n > s.stream_size - s.stream_offset) {
        n = s.stream_size - s.stream_offset;
    }
    memcpy(data, s.reply + s.stream_offset, n);
    s.stream_offset += n;
    return n;
}

static uint8_t first_frame[aa_cluster::MaxPayload];
static unsigned first_frame_size;
static void prepare_one_frame() {
    peer::reset();
    peer::packet(Reset, 3);
    peer::packet(Video, 3, first_frame, first_frame_size);
}
static void load_first_frame() {
    FILE *fixture = fopen("fixture.acp", "rb");
    check(fixture != 0, "generated H264 fixture");
    uint8_t wire_header[HeaderSize];
    check(fread(wire_header, 1, sizeof(wire_header), fixture) == sizeof(wire_header),
          "fixture reset");
    check(fread(wire_header, 1, sizeof(wire_header), fixture) == sizeof(wire_header) &&
              be32(wire_header + 4) == Video,
          "fixture video");
    first_frame_size = be32(wire_header + 12);
    check(first_frame_size <= MaxPayload, "fixture frame bound");
    check(fread(first_frame, 1, first_frame_size, fixture) == first_frame_size, "fixture frame");
    fclose(fixture);
}

static void test_service_and_trial_deadlines() {
    // More than ten seconds in total, but every individual reply is prompt.
    // A service must not inherit the old shared ten-second trial deadline.
    prepare_one_frame();
    service_mode = true;
    peer::guidance_delay_ms = 120;
    check(demo_main() == 0, "service startup survives slow total Guidance setup");
    peer::expect_cleaned(true, 1);
    check(peer::clock_ms > 10000 && peer::clock_ms < 20000, "slow startup reproduced");

    prepare_one_frame();
    service_mode = true;
    peer::interrupt_during_post = true;
    check(demo_main() == 0, "SIGTERM during Screen post is orderly cancellation");
    peer::expect_cleaned(true, 0);
    prepare_one_frame();
    peer::stall_stream = true;
    check(demo_main() == 0, "standalone trial deadline still ends idle playback");
    peer::expect_cleaned(true, 1);
    check(peer::clock_ms >= 65000 && peer::clock_ms < 66000, "standalone trial remains bounded");
}

static void test_reactivation_on_one_connection() {
    prepare_one_frame();
    service_mode = true;
    peer::guidance_delay_ms = 120;
    peer::packet(Stop, 4);
    peer::packet(Reset, 5);
    peer::packet(Video, 5, first_frame, first_frame_size);
    peer::packet(Stop, 6);
    check(demo_main() == 0, "two slow map activations share one player connection");
    peer::expect_cleaned(true, 2, 2);
}

static void test_end_of_stream() {
    prepare_one_frame();
    check(demo_main() == 0, "EOF after an active map");
    peer::expect_cleaned(true, 1);
    prepare_one_frame();
    peer::stream_hangup = true;
    check(demo_main() == 0, "socket hangup after an active map");
    peer::expect_cleaned(true, 1);
}

static void test_partial_stream_reads() {
    uint8_t wire_header[HeaderSize];
    prepare_one_frame();
    header(wire_header, Video, 3, 16, 0);
    peer::append(wire_header, 7);
    check(demo_main() == 0, "EOF inside header");
    peer::expect_cleaned(true, 1);
    prepare_one_frame();
    header(wire_header, Video, 3, 16, 0);
    peer::append(wire_header, sizeof(wire_header));
    peer::append(first_frame, 3);
    check(demo_main() != 0, "EOF inside payload");
    peer::expect_cleaned(true, 1);
    prepare_one_frame();
    header(wire_header, Video, 3, 16, 0);
    peer::append(wire_header, sizeof(wire_header));
    peer::append(first_frame, 3);
    peer::stall_stream = true;
    check(demo_main() != 0, "stalled partial payload times out");
    peer::expect_cleaned(true, 1);
    check(peer::clock_ms < 10000, "partial read has a bounded deadline");

    // The car log ended after exactly 36,832 bytes of a 42,919-byte
    // access unit. No incomplete unit may reach the decoder on recovery.
    prepare_one_frame();
    header(wire_header, Video, 3, 42919, 0);
    peer::append(wire_header, sizeof(wire_header));
    static const uint8_t truncated[36832] = {};
    peer::append(truncated, sizeof(truncated));
    peer::stall_stream = true;
    check(demo_main() != 0, "captured partial access unit fails within deadline");
    peer::expect_cleaned(true, 1);
    check(peer::clock_ms < 10000, "captured dropout cleanup is bounded");
}

static void test_invalid_stream_data() {
    uint8_t wire_header[HeaderSize];
    prepare_one_frame();
    header(wire_header, Video, 3, MaxPayload + 1, 0);
    peer::append(wire_header, sizeof(wire_header));
    check(demo_main() != 0, "oversized payload rejected before reading");
    peer::expect_cleaned(true, 1);
    prepare_one_frame();
    peer::packet(Video, 99, first_frame, first_frame_size);
    check(demo_main() != 0, "stale stream generation rejected");
    peer::expect_cleaned(true, 1);
    const uint8_t broken_slice[] = {0, 0, 0, 1, 0x65, 0xff, 0xff, 0xff};
    prepare_one_frame();
    peer::packet(Reset, 4);
    peer::packet(Video, 4, broken_slice, sizeof(broken_slice));
    check(demo_main() != 0, "new renderer session requires SPS and PPS with its IDR");
    peer::expect_cleaned(true, 1);
}

static void test_partial_setup_cleanup() {
    // These errors happen after Screen objects exist and, for the RPC failures,
    // after Guidance has allocated its handle. No frame may reach the output.
    const unsigned failures[] = {2, 8};
    for (unsigned i = 0; i < 2; ++i) {
        prepare_one_frame();
        peer::failing_guidance_call = failures[i];
        check(demo_main() != 0 && peer::failure_injected, "partial Guidance setup fails");
        peer::expect_cleaned(true, 0);
    }
    prepare_one_frame();
    screen_peer::fail_buffers = true;
    check(demo_main() != 0, "Screen allocation fails");
    peer::expect_cleaned(false, 0);
    prepare_one_frame();
    screen_peer::fail_post = true;
    check(demo_main() != 0, "Screen presentation fails");
    peer::expect_cleaned(true, 0);
}

static void test_restart_after_failures() {
    // Every failure above must permit a clean subsequent session.
    prepare_one_frame();
    peer::packet(Stop, 4);
    check(demo_main() == 0, "fresh session succeeds after failures");
    peer::expect_cleaned(true, 1);
}

static void notify_sink(Player& player, bool hud) {
    peer::Socket& socket = peer::sockets[player.control.control];
    check(socket.role == peer::Sink && socket.open, "sink subscription retained");
    socket.stream_size = 29;
    socket.stream_offset = 0;
    memset(socket.reply, 0, sizeof(socket.reply));
    aa_cluster::put32(socket.reply, 0xb0098001);
    aa_cluster::put32(socket.reply + 4, 21);
    socket.reply[12] = socket.reply[13] = 1;
    socket.reply[14] = 2;
    socket.reply[16] = 0x3f; socket.reply[17] = 0xf0;
    put16(socket.reply + 24, hud ? 277 : 620);
    put16(socket.reply + 26, hud ? 160 : 313);
    socket.reply[28] = hud ? 0 : 1;
}

static void check_hud(const Player& player, unsigned input) {
    const uint8_t* pixels = screen_peer::pixels;
    const unsigned sequence = 0x5677 + player.number;
    uint8_t row[84] = {};
    row[0] = uint8_t(sequence >> 8);
    row[1] = uint8_t(sequence);
    row[5] = row[7] = 1;
    row[18] = 0x0f;
    row[19] = 0xa1;
    check(!memcmp(row, pixels, sizeof(row)), "84-byte factory HUD metadata");
    for (unsigned y = 0; y < 480; ++y) {
        for (unsigned x = 0; x < 800; ++x) {
            if (!y && x < 21) continue;
            const uint8_t* p = pixels + (800 * y + x) * 4;
            const bool visible = y >= 1 && y <= 160 && x < 277;
            const bool image = visible && x >= 5 && x < 272;
            check(p[3] == (visible ? 255 : 0) && p[2] == (image ? input : 0),
                  "HUD active image, sidebars and cleared backing");
            if (!image) check(!p[0] && !p[1], "no previous cluster pixels outside HUD map");
        }
    }
    const uint8_t* top_left = pixels + (800 + 5) * 4;
    const uint8_t* bottom_right = pixels + (800 * 160 + 271) * 4;
    check(top_left[0] == 0 && top_left[1] == 0 &&
          bottom_right[0] == (799 % 256) && bottom_right[1] == (479 % 256),
          "all four phone picture edges survive fitting");
}

static void test_hud_route() {
    prepare_one_frame();
    service_mode = true;
    Player* player = new Player;
    uint8_t h[HeaderSize];
    header(h, Reset, 3, 0, 0);
    check(player->packet(h, 0, false), "decoder reset");
    header(h, Video, 3, first_frame_size, 0);
    check(player->packet(h, first_frame, false) && player->pump(), "initial map");
    const int sink = player->control.control, guidance = player->control.guidance;
    const unsigned calls = peer::guidance_calls;
    for (unsigned cycle = 0; cycle < 2; ++cycle) {
        const unsigned posts = screen_peer::posts;
        notify_sink(*player, true);
        check(player->pump() && unsigned(screen_peer::posts) == posts + 1, "quiet map moves to HUD");
        check_hud(*player, cycle + 1);
        notify_sink(*player, true);
        check(player->pump() && unsigned(screen_peer::posts) == posts + 1, "duplicate HUD event is idempotent");
        check(player->packet(h, first_frame, false) && player->pump(), "moving HUD picture");
        check_hud(*player, cycle + 2);
        notify_sink(*player, false);
        check(player->pump() && unsigned(screen_peer::posts) == posts + 3, "cached map returns to cluster");
        check(screen_peer::pixels[4] == 1 && screen_peer::pixels[19] == 0xa2 &&
              screen_peer::pixels[(800 * 313 + 570) * 4 + 2] == cycle + 2, "cluster plane and full extent restored");
        check(player->control.control == sink && player->control.guidance == guidance &&
              peer::guidance_calls == calls && !screen_peer::destroys && !peer::cancellation_count,
              "same Screen, Guidance and sink subscription across switches");
    }
    notify_sink(*player, true);
    check(player->pump(), "switch to HUD before stopping");
    header(h, Stop, 4, 0, 0);
    check(player->packet(h, 0, false) && !player->active && !player->have_picture, "stop clears cached HUD");
    check(player->pump() && !player->presenting, "stopped player stays idle");
    delete player;
    peer::expect_cleaned(true, 8);
}

static void test_supra_cluster_fit_for(nbt::cluster::MapProfile profile) {
    prepare_one_frame();
    service_mode = peer::initial_supra = true;
    Player* player = new Player;
    uint8_t h[HeaderSize];
    header(h, Reset, 3, 0, profile);
    check(player->packet(h, 0, false), "Supra decoder reset");
    header(h, Video, 3, first_frame_size, 0);
    check(player->packet(h, first_frame, false) && player->pump(), "Supra cluster map");
    check(peer::methods[0] == 2 && !peer::handle_created, "attach to existing Supra controller");
    const uint8_t* pixels = screen_peer::pixels;
    check(pixels[4] == 1 && pixels[19] == 0xa2, "Supra cluster metadata");
    for (unsigned y = 1; y < 480; ++y) {
        for (unsigned x = 0; x < 800; ++x) {
            const uint8_t* pixel = pixels + 4 * (800*y + x);
            const bool visible = y <= 237 && x < 460;
            const bool map = visible && x >= 32 && x < 427;
            check(pixel[3] == (visible ? 255 : 0) && pixel[2] == unsigned(map), "Supra inset bounds");
        }
    }
    for (unsigned corner = 0; corner < 4; ++corner) {
        const bool right = (corner & 1) != 0, bottom = (corner & 2) != 0;
        const uint8_t* pixel = pixels + 4 * (800*(bottom ? 237 : 1) + (right ? 426 : 32));
        check(pixel[0] == (right ? 799 % 256 : 0) && pixel[1] == (bottom ? 479 % 256 : 0),
              "Supra fitted rectangle preserves all four map corners");
    }
    check(player->stop(), "Supra cleanup");
    delete player;
}

static void test_supra_cluster_fit() {
    test_supra_cluster_fit_for(nbt::cluster::MapAutomatic);
}

static void test_start_with_hud_selected() {
    prepare_one_frame();
    service_mode = peer::initial_hud = true;
    Player* player = new Player;
    uint8_t h[HeaderSize];
    header(h, Reset, 3, 0, 0);
    check(player->packet(h, 0, false), "reset with HUD initially selected");
    header(h, Video, 3, first_frame_size, 0);
    check(player->packet(h, first_frame, false) && player->pump(), "cache map with HUD initially selected");
    check(player->active && player->presenting && peer::handle_created && screen_peer::posts == 1,
          "initial HUD posts directly to the selected plane");
    check_hud(*player, 1);
    notify_sink(*player, false);
    check(player->pump() && player->presenting && screen_peer::posts == 2,
          "initial HUD can transition directly to cached cluster map");
    check(player->stop(), "clean initial-HUD session");
    delete player;
    peer::expect_cleaned(true, 2);
}

static void test_manual_profile(nbt::cluster::MapProfile profile, bool supra, bool hud, bool accepted) {
    prepare_one_frame();
    service_mode = true;
    peer::initial_supra = supra;
    peer::initial_hud = hud;
    Player* player = new Player;
    uint8_t h[HeaderSize];
    header(h, Reset, 3, 0, profile);
    check(player->packet(h, 0, false), "manual profile reset");
    header(h, Video, 3, first_frame_size, 0);
    check(player->packet(h, first_frame, false), "queue first frame");
    check(player->pump() == accepted, "manual profile validates destination");
    if (accepted) {
        check(screen_peer::posts == 1 && peer::handle_created == (profile == nbt::cluster::MapG30),
              "initial HUD uses selected vehicle controller policy");
    } else {
        check(!peer::guidance_calls && !screen_peer::posts, "mismatch rejected before Guidance");
    }
    check(player->stop(), "manual profile cleanup");
    delete player;
}

static void test_change_map_profile() {
    using namespace nbt::cluster;
    prepare_one_frame();
    service_mode = true;
    Player* player = new Player;
    uint8_t h[HeaderSize];
    header(h, Reset, 3, 0, MapG30);
    check(player->packet(h, 0, false), "G30 reset");
    header(h, Video, 3, first_frame_size, 0);
    check(player->packet(h, first_frame, false) && player->pump(), "first profile presents");
    check(peer::handle_created && player->control.width() == 620, "G30 controller and inset");

    peer::initial_supra = true;
    header(h, Reset, 5, 0, MapJ29);
    check(player->packet(h, 0, false) && !player->presenting && peer::cancellation_count == 1,
          "profile change released the old receiver");
    const unsigned before = peer::guidance_calls;
    header(h, Video, 5, first_frame_size, 0);
    check(player->packet(h, first_frame, false) && player->pump(), "second profile presents");
    check(peer::methods[before] == 2 && player->control.width() == 460, "J29 controller and inset");
    check(player->stop(), "changed profile cleanup");
    delete player;
}


// The vector HUD: NavVector packets replace the map; on the HUD sink the maneuver is drawn at 277 x 160 and copied
// as it is (not fitted from the cluster's picture), drawn again at 620 x 313 when the car moves the picture to the
// cluster; a malformed packet is skipped; a video frame brings the map back.
static void test_vector_hud() {
    prepare_one_frame();
    service_mode = true;
    Player* player = new Player;
    uint8_t h[HeaderSize];
    header(h, Reset, 3, 0, 0);
    check(player->packet(h, 0, false), "vector: decoder reset");
    header(h, Video, 3, first_frame_size, 0);
    check(player->packet(h, first_frame, false) && player->pump(), "vector: initial map");
    notify_sink(*player, true);
    check(player->pump(), "vector: picture moves to the HUD");

    NavVectorFields f;
    nav_clear(f);
    f.flags = FlagGuidance | FlagStepMetres | FlagExitAngle | FlagExitNumber;
    f.aa_type = 35;
    f.exit_angle = 90;
    f.exit_number = 1;
    f.step_m = 180;
    strcpy(f.road, "Ząbkowska");
    strcpy(f.dist_text, "180");
    f.aa_unit = 1;
    static uint8_t payload[MaxNavPayload];
    const unsigned n = nav_vector_payload(payload, sizeof(payload), f);
    header(h, NavVector, 3, n, 0);
    const unsigned posts = screen_peer::posts;
    check(player->packet(h, payload, false) && player->nav_mode && player->nav_width == 277 &&
          player->nav_height == 160 && unsigned(screen_peer::posts) == posts + 1, "vector: drawn at the HUD's size");
    // exactly the renderer's pixels, row for row, below the metadata row
    static uint8_t expected[277 * 160 * 4];
    hud::NavState st;
    check(parse_nav_vector(payload, n, st.f), "vector: payload parses");
    st.received_ms = 0;
    hud::Canvas cv = {expected, 277, 160, 277 * 4};
    hud::render_hud(st, 0, cv, 255);
    bool same = true, lit = false;
    for (unsigned y = 0; y < 160; ++y) {
        same = same && !memcmp(screen_peer::pixels + 800 * (y + 1) * 4, expected + y * 277 * 4, 277 * 4);
        for (unsigned x = 0; x < 277 && !lit; ++x) lit = screen_peer::pixels[(800 * (y + 1) + x) * 4 + 2] > 200;
        for (unsigned x = 277; x < 800; ++x) same = same && !screen_peer::pixels[(800 * (y + 1) + x) * 4 + 3];
    }
    check(same && lit, "vector: HUD rows copied unscaled, nothing beside them");
    check(player->packet(h, payload, false) && unsigned(screen_peer::posts) == posts + 1,
          "vector: the same maneuver again is not drawn again");
    notify_sink(*player, false);
    check(player->pump() && player->nav_width == 620 && player->nav_height == 313 &&
          unsigned(screen_peer::posts) == posts + 2, "vector: drawn again at the cluster's size");
    payload[0] = 9;   // unknown version
    check(player->packet(h, payload, false) && player->nav_mode, "vector: a malformed packet is skipped");
    header(h, Video, 3, first_frame_size, 0);
    check(player->packet(h, first_frame, false) && player->pump() && !player->nav_mode, "vector: the map comes back");
    header(h, Stop, 4, 0, 0);
    check(player->packet(h, 0, false) && !player->nav_mode, "vector: stop");
    delete player;
}

// A roundabout with its real shape comes again every second: drawn once, and again only when the shape gets too old or fresh.
static void test_vector_shape() {
    prepare_one_frame();
    service_mode = true;
    Player* player = new Player;
    uint8_t h[HeaderSize];
    header(h, Reset, 3, 0, 0);
    check(player->packet(h, 0, false), "shape: decoder reset");
    header(h, Video, 3, first_frame_size, 0);
    check(player->packet(h, first_frame, false) && player->pump(), "shape: initial map");
    notify_sink(*player, true);
    check(player->pump(), "shape: on the HUD");
    NavVectorFields f;
    nav_clear(f);
    f.flags = FlagGuidance | FlagStepMetres | FlagExitAngle | FlagExitNumber;
    f.aa_type = 34;
    f.exit_angle = 90;
    f.exit_number = 1;
    f.step_m = 180;
    f.step_seq = 7;
    NavJunction& j = f.junction;
    j.present = true;
    j.source = GeometryExternal;
    j.confidence = 90;
    j.kind = JunctionRoundabout;
    j.step_seq = 7;
    j.arms = 3;
    for (int a = 0; a < 3; ++a) { j.arm[a].heading = 90 + a * 90; j.arm[a].role = a ? ArmExit : ArmEntry; }
    static uint8_t payload[MaxNavPayload];
    const unsigned first = screen_peer::posts;
    // age when sent, redrawn
    static const struct { unsigned age; bool drawn; } steps[] = {{0, true}, {0, false}, {900, false}, {hud::GeometryMaxAgeMs, true}, {hud::GeometryMaxAgeMs, false}, {0, true}, {0, false}};
    unsigned posts = first;
    for (unsigned i = 0; i < sizeof(steps) / sizeof(steps[0]); ++i) {
        j.age_ms = steps[i].age;
        header(h, NavVector, 3, nav_vector_payload(payload, sizeof(payload), f), 0);
        check(player->packet(h, payload, false) && player->nav_mode, "shape: packet taken");
        posts += steps[i].drawn;
        check(unsigned(screen_peer::posts) == posts, "shape: drawn only when the picture changes");
        check(player->nav_shape == (steps[i].age == 0 || steps[i].age == 900), "shape: the arms are in the picture while fresh");
        peer::clock_ms += 1000;
    }
    j.arm[1].heading = 200;                            // another shape
    header(h, NavVector, 3, nav_vector_payload(payload, sizeof(payload), f), 0);
    check(player->packet(h, payload, false) && unsigned(screen_peer::posts) == posts + 1, "shape: a new shape is drawn");
    header(h, Stop, 4, 0, 0);
    check(player->packet(h, 0, false), "shape: stop");
    delete player;
}

namespace aa_cluster { extern bool peer_icon_wanted, peer_icon_ready; extern VideoIcon peer_icon; }
// HUD beta: the maneuver with the phone's own icon. The map is decoded on behind it, a new icon is drawn at once, a
// lost one gives the drawn arrow, and the map comes back by itself when the packets stop (the view was changed).
static void test_hud_beta() {
    prepare_one_frame();
    service_mode = true;
    Player* player = new Player;
    uint8_t h[HeaderSize];
    header(h, Reset, 3, 0, 0);
    check(player->packet(h, 0, false), "beta: decoder reset");
    header(h, Video, 3, first_frame_size, 0);
    check(player->packet(h, first_frame, false) && player->pump(), "beta: initial map");
    notify_sink(*player, true);
    check(player->pump() && !peer_icon_wanted, "beta: the map on the HUD, no icon asked for");
    NavVectorFields f;
    nav_clear(f);
    f.flags = FlagGuidance | FlagStepMetres;
    f.aa_type = 8;
    f.step_m = 180;
    f.has_style = true;
    f.style = nav_style_default();
    f.style.text |= TextVideoIcon;
    static uint8_t payload[MaxNavPayload];
    unsigned n = nav_vector_payload(payload, sizeof(payload), f);
    header(h, NavVector, 3, n, 0);
    unsigned posts = screen_peer::posts;
    check(player->packet(h, payload, false) && player->nav_mode && peer_icon_wanted && !player->nav.icon &&
          unsigned(screen_peer::posts) == posts + 1, "beta: the drawn arrow until the icon is there");
    uint8_t video[HeaderSize];
    header(video, Video, 3, first_frame_size, 0);
    check(player->packet(video, first_frame, false) && player->pump() && player->nav_mode && peer_icon_wanted &&
          unsigned(screen_peer::posts) == posts + 1, "beta: map frames are decoded, not shown");
    peer_icon.w = peer_icon.h = 30;
    memset(peer_icon.a, 255, sizeof(peer_icon.a));
    peer_icon_ready = true;
    check(player->pump() && player->nav.icon && unsigned(screen_peer::posts) == posts + 2, "beta: the icon is drawn");
    check(screen_peer::pixels[(800 * 65 + 64) * 4 + 1] == 255, "beta: the icon's pixels are on the HUD");
    check(player->pump() && unsigned(screen_peer::posts) == posts + 2, "beta: nothing new, nothing drawn");
    // A new step: the icon may be the last turn's. It stays a second at most unless it is read again.
    for (int again = 1; again >= 0; --again) {
        ++f.step_seq;
        n = nav_vector_payload(payload, sizeof(payload), f);
        header(h, NavVector, 3, n, 0);
        check(player->packet(h, payload, false) && player->pump() && player->nav.icon, "beta: new step, last icon for now");
        peer::clock_ms += 500;
        peer_icon_ready = again != 0;
        check(player->pump() && player->nav.icon, "beta: within the second");
        peer::clock_ms += 700;
        check(player->pump() && (player->nav.icon != 0) == (again != 0), "beta: kept only when read again");
    }
    peer_icon_ready = true;
    check(player->pump() && player->nav.icon, "beta: the new step's icon");
    posts = screen_peer::posts - 2;
    peer_icon.w = peer_icon.h = 0;
    peer_icon_ready = true;
    check(player->pump() && !player->nav.icon && unsigned(screen_peer::posts) == posts + 3, "beta: icon lost, own arrow");
    peer::clock_ms += 2000;
    check(player->packet(h, payload, false) && player->pump() && player->nav_mode, "beta: repeated packets keep it");
    peer::clock_ms += 2000;
    check(player->pump() && player->nav_mode, "beta: held between packets");
    peer::clock_ms += 1000;
    check(player->pump() && !player->nav_mode && !peer_icon_wanted, "beta: no packets, the map again");
    // The vector HUD (no flag) does not read icons.
    f.style.text &= uint8_t(~TextVideoIcon);
    n = nav_vector_payload(payload, sizeof(payload), f);
    header(h, NavVector, 3, n, 0);
    check(player->packet(h, payload, false) && player->nav_mode && !peer_icon_wanted, "beta: not for the vector HUD");
    check(player->packet(video, first_frame, false) && !player->nav_mode, "beta: there a map frame brings the map");
    header(h, Stop, 4, 0, 0);
    check(player->packet(h, 0, false), "beta: stop");
    delete player;
}

// The HUD demo: covers the maneuver, plays by its own clock, and gives the maneuver back untouched.
static void test_hud_demo() {
    prepare_one_frame();
    service_mode = true;
    Player* player = new Player;
    uint8_t h[HeaderSize];
    header(h, Reset, 3, 0, 0);
    check(player->packet(h, 0, false), "demo: decoder reset");
    header(h, Video, 3, first_frame_size, 0);
    check(player->packet(h, first_frame, false) && player->pump(), "demo: initial map");
    notify_sink(*player, true);
    check(player->pump() && !peer_icon_wanted, "demo: the map on the HUD");
    NavVectorFields f;
    nav_clear(f);
    f.flags = FlagGuidance | FlagStepMetres;
    f.aa_type = 8;
    f.step_m = 300;
    f.has_style = true;
    f.style = nav_style_default();
    static uint8_t payload[MaxNavPayload];
    const unsigned n = nav_vector_payload(payload, sizeof(payload), f);
    uint8_t nav[HeaderSize], video[HeaderSize], p[DemoPayloadSize];
    header(nav, NavVector, 3, n, 0);
    header(video, Video, 3, first_frame_size, 0);
    header(h, Demo, 3, DemoPayloadSize, 0);
    check(player->packet(nav, payload, false) && player->nav_mode, "demo: a maneuver first");
    static uint8_t maneuver[277 * 160 * 4];
    memcpy(maneuver, player->pixels, sizeof(maneuver));
    // "Save this moment": the maneuver's picture at its own size, once per request, and nothing drawn again.
    unlink(AA_HUD_PICTURE_PNG);
    fclose(fopen(AA_HUD_PICTURE_REQUEST, "w"));
    peer::clock_ms += 300;
    const unsigned saved_posts = screen_peer::posts;
    check(player->pump() && access(AA_HUD_PICTURE_REQUEST, F_OK) && unsigned(screen_peer::posts) == saved_posts, "picture: taken");
    FILE* saved = fopen(AA_HUD_PICTURE_PNG, "rb");
    check(saved && !fseek(saved, 0, SEEK_END) && ftell(saved) == long(nbt::png::fileSize(277, 160)), "picture: complete");
    fclose(saved);
    unlink(AA_HUD_PICTURE_PNG);
    unsigned posts = screen_peer::posts;
    demo_payload(p, true, 30, 0, demo::AllScenes);
    check(player->packet(h, p, false) && player->play && player->pump() && unsigned(screen_peer::posts) == posts + 1, "demo: first picture");
    check(player->pump() && unsigned(screen_peer::posts) == posts + 1, "demo: not before the next one is due");
    for (int i = 1; i <= 50; ++i) {
        peer::clock_ms += 100;
        if (i % 10 == 0) { demo_payload(p, true, 30, i * 100 + 40, demo::AllScenes); player->packet(h, p, false); }
        check(player->pump(), "demo: plays");
    }
    check(unsigned(screen_peer::posts) == posts + 51 && memcmp(maneuver, player->pixels, sizeof(maneuver)), "demo: a picture each time");
    check(player->packet(video, first_frame, false) && player->play && player->nav_mode, "demo: map frames are decoded underneath");
    p[0] = 9;
    check(player->packet(h, p, false) && player->play, "demo: a malformed packet is skipped");
    demo_payload(p, false, 30, 0, 0);
    posts = screen_peer::posts;
    check(player->packet(h, p, false) && !player->play && player->nav_mode && unsigned(screen_peer::posts) == posts + 1 &&
          !memcmp(maneuver, player->pixels, sizeof(maneuver)), "demo: stopped, the maneuver is back");
    demo_payload(p, true, 30, 0, demo::AllScenes);
    check(player->packet(h, p, false) && player->play, "demo: again");
    peer::clock_ms += 3000;
    check(player->pump() && !player->play && player->nav_mode, "demo: ends without nbt-aad");
    check(player->packet(h, p, false) && player->play && player->packet(nav, payload, false) && !player->play, "demo: a maneuver ends it");
    check(player->packet(h, p, false) && player->play, "demo: once more");
    header(h, Stop, 4, 0, 0);
    check(player->packet(h, 0, false) && !player->play, "demo: stop frees it");
    delete player;
}

// The HUD on command (hud_remote.hpp): a made-up page and BMW's own part, and the maneuver back afterwards.
static void test_hud_remote() {
    prepare_one_frame();
    service_mode = true;
    Player* player = new Player;
    uint8_t h[HeaderSize];
    header(h, Reset, 3, 0, 0);
    check(player->packet(h, 0, false), "remote: decoder reset");
    remote::RemoteCommand c;
    remote::Bytes page, bmw, what;
    check(c.read("turn = roundabout; exit = 2; dist = 300 m; all.y = 10; bmw = right; bmw.dist = 200 m; bmw.road = Test") ==
          remote::RemoteCommand::Taken && remote::bmw_payload(c, bmw), "remote: command");
    header(h, Remote, 3, unsigned(bmw.size()), 0);
    check(player->packet(h, &bmw[0], false) && player->answer == BmwRefused, "remote: no graph yet, so BMW's part is refused");
    header(h, Video, 3, first_frame_size, 0);
    check(player->packet(h, first_frame, false) && player->pump(), "remote: initial map");
    notify_sink(*player, true);
    check(player->pump(), "remote: the map on the HUD");
    NavVectorFields f;
    nav_clear(f);
    f.flags = FlagGuidance | FlagStepMetres;
    f.aa_type = 8;
    f.step_m = 300;
    f.has_style = true;
    f.style = nav_style_default();
    static uint8_t payload[MaxNavPayload];
    const unsigned n = nav_vector_payload(payload, sizeof(payload), f);
    uint8_t nav[HeaderSize], alive[HeaderSize];
    header(nav, NavVector, 3, n, 0);
    header(alive, Remote, 3, RemoteHeaderSize, 0);
    check(player->packet(nav, payload, false) && player->nav_mode, "remote: a maneuver first");
    static uint8_t maneuver[277 * 160 * 4];
    memcpy(maneuver, player->pixels, sizeof(maneuver));

    hud::HudOptions o;
    hud::hud_options_reset(o, 0, 255);
    c.fields(hud::hud_active(o, 0), f);
    remote::remote_header(page, RemotePage);
    page.resize(RemoteHeaderSize + MaxNavPayload);
    page.resize(RemoteHeaderSize + nav_vector_payload(&page[RemoteHeaderSize], MaxNavPayload, f));
    unsigned posts = screen_peer::posts;
    header(h, Remote, 3, unsigned(page.size()), 0);
    check(player->packet(h, &page[0], false) && player->remote && player->remote->covers && unsigned(screen_peer::posts) == posts + 1 &&
          memcmp(maneuver, player->pixels, sizeof(maneuver)), "remote: the page covers the maneuver");
    header(h, Video, 3, first_frame_size, 0);
    check(player->packet(h, first_frame, false) && player->remote->covers && player->nav_mode, "remote: map frames are decoded underneath");

    // BMW's part: one update of the running graph, with the picture still in it.
    unsigned calls = peer::guidance_calls;
    header(h, Remote, 3, unsigned(bmw.size()), 0);
    check(player->packet(h, &bmw[0], false) && player->answer == BmwTaken && peer::guidance_calls > calls + 5, "remote: BMW's part taken");
    for (unsigned i = calls; i < peer::guidance_calls; ++i)
        check(peer::methods[i] != 1 && peer::handles[i] == 200, "remote: our own handle, no new controller");
    const unsigned update = peer::guidance_calls - calls;
    peer::told_sink = SinkCluster;
    player->tell_sink(peer::allocate(peer::Client));
    check(peer::bmw_answer == BmwTaken && !player->answer, "remote: nbt-aad is told");
    remote::remote_header(what, RemoteAlive);
    for (int i = 0; i < 5; ++i) {
        peer::clock_ms += 1000;
        check(player->packet(alive, &what[0], false) && player->pump() && player->remote, "remote: it goes on");
    }
    what[1] = RemoteUncover;
    check(player->packet(alive, &what[0], false) && player->remote && !player->remote->covers &&
          !memcmp(maneuver, player->pixels, sizeof(maneuver)), "remote: uncovered, BMW's part stays");
    check(player->packet(nav, payload, false) && player->remote, "remote: maneuvers go on beside BMW's part");
    calls = peer::guidance_calls;
    what[1] = RemoteEnd;
    check(player->packet(alive, &what[0], false) && !player->remote && peer::guidance_calls >= calls + update - 1, "remote: over, BMW's arrow taken back");

    // Malformed: skipped. Refused by the car: said, and nothing else happens. Silence: it ends by itself.
    what[0] = 9;
    check(player->packet(alive, &what[0], false) && !player->remote, "remote: unknown version");
    header(h, Remote, 3, unsigned(page.size()), 0);
    check(player->packet(h, &page[0], false) && player->remote, "remote: again");
    peer::failing_guidance_call = peer::guidance_calls + 2;
    header(h, Remote, 3, unsigned(bmw.size()), 0);
    check(player->packet(h, &bmw[0], false) && player->answer == BmwRefused && player->remote, "remote: the car says no");
    peer::failing_guidance_call = 0;
    peer::clock_ms += 3000;
    check(player->pump() && !player->remote && !memcmp(maneuver, player->pixels, sizeof(maneuver)), "remote: ends without nbt-aad");
    bmw[RemoteHeaderSize + 1] = 1;                        // a call that would make a new controller
    calls = peer::guidance_calls;
    check(player->packet(h, &bmw[0], false) && player->answer == BmwRefused && peer::guidance_calls == calls, "remote: not ours to send");
    header(h, Stop, 4, 0, 0);
    check(player->packet(h, 0, false) && !player->remote, "remote: stop frees it");
    delete player;
}

// The media card: after the map's first frame, Card packets are drawn and presented in its place (with and without
// art, both styles); a malformed Card is skipped without ending playback.
static uint8_t card_packet[aa_cluster::MaxCardPayload];
static void test_media_card() {
    prepare_one_frame();
    service_mode = true;
    unsigned n = card_payload(card_packet, sizeof(card_packet), 1, 61000, 243000, "Midnight City", "M83", "Album", 0, 0, 0);
    check(n > CardHeaderSize, "card payload built");
    peer::packet(Card, 3, card_packet, n);
    n = card_payload(card_packet, sizeof(card_packet), 2, 62000, 243000, "Midnight City", "M83", "Album", 5,
                     first_frame, 64);                   // not an image: the art is refused, the card still draws
    peer::packet(Card, 3, card_packet, n);
    card_packet[0] = 9;                                   // unknown version: skipped
    peer::packet(Card, 3, card_packet, n);
    check(demo_main() == 0, "map frame, then media cards, then a malformed one");
    peer::expect_cleaned(true, 3);                        // the map frame and the two cards
    CardFields f;
    n = card_payload(card_packet, sizeof(card_packet), 2, 1, 2, "t", "a", "l", 7, first_frame, 10);
    check(parse_card(card_packet, n, f) && f.style == 2 && f.art_id == 7 && f.art_size == 10 && !strcmp(f.album, "l"),
          "card fields round trip");
    check(!parse_card(card_packet, n - 1, f), "a cut card is refused");
}

int main() {
    using namespace nbt::cluster;
    load_first_frame();
    test_media_card();
    test_change_map_profile();
    test_supra_cluster_fit();
    test_supra_cluster_fit_for(MapJ29);
    test_manual_profile(MapJ29, false, false, false);
    test_manual_profile(MapG30, true, false, false);
    test_manual_profile(MapJ29, false, true, true);
    test_manual_profile(MapG30, false, true, true);
    test_manual_profile(MapG30, false, false, true);
    test_hud_route();
    test_vector_hud();
    test_vector_shape();
    test_hud_beta();
    test_hud_demo();
    test_hud_remote();
    test_start_with_hud_selected();
    test_service_and_trial_deadlines();
    test_reactivation_on_one_connection();
    test_end_of_stream();
    test_partial_stream_reads();
    test_invalid_stream_data();
    test_partial_setup_cleanup();
    test_restart_after_failures();
    printf("AA_PLAYER_LIFECYCLE_OK EOF, hangup, truncation, timeout, oversize, epoch, decoder, "
           "partial setup, restart\n");
}
