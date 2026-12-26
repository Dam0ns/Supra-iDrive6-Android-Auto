// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// The firmware-independent source on the PC: a "driver" and a "phone" on the two ends of a socket, rghook.c in between,
// ftojke's decoder and worker behind it. Run as: NBT_CARPLAY_HUD=1 test_link iap2_wifi
#include "../build/src/hook/cp_bridge.h"
#include "../build/src/tests/iap2_build.hpp"
#include <dlfcn.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include <string>
#include <vector>

static int fails = 0;
#define EQ(a, b) do { const long x_ = long(a), y_ = long(b); if (x_ != y_) { ++fails; \
    printf("FAIL %s:%d %s = %ld, wanted %ld\n", __FILE__, __LINE__, #a, x_, y_); } } while (0)
typedef std::vector<uint8_t> Bytes;

// rghook.c looks its libc up by QNX's name and opens files with QNX's flags.
extern "C" void* h_dlopen(const char*, int) { return dlopen("libc.so.6", RTLD_NOW); }
static int h_open(const char* p, int f, ...) { return f ? open(p, O_WRONLY | O_CREAT | O_TRUNC, 0644) : open(p, O_RDONLY); }
extern "C" void* h_dlsym(void* h, const char* n) { return strcmp(n, "open") ? dlsym(h, n) : (void*)h_open; }

// What the worker sends on (hook/cp_kombi.cpp in the car).
static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;
static cp_maneuver_t g_man;
static int g_sent = 0, g_cleared = 0;
extern "C" int cp_kombi_open(void) { return 1; }
extern "C" int cp_kombi_poll_bmw_nav(int) { return 0; }
extern "C" void cp_kombi_send(const cp_maneuver_t* m) { pthread_mutex_lock(&g_mu); g_man = *m; ++g_sent; pthread_mutex_unlock(&g_mu); }
extern "C" void cp_kombi_yield(void) {}
extern "C" void cp_kombi_clear(void) { ++g_cleared; }
extern "C" void cp_kombi_close(void) {}

static uint8_t sum(const uint8_t* p, size_t n) { unsigned s = 0; while (n--) s += *p++; return uint8_t(0x100 - (s & 255)); }
static Bytes packet(int ctl, int seq, int ack, int sess, const Bytes& body) {
    Bytes b(9);
    const size_t n = 9 + (body.empty() ? 0 : body.size() + 1);
    b[0] = 0xff; b[1] = 0x5a; b[2] = uint8_t(n >> 8); b[3] = uint8_t(n); b[4] = uint8_t(ctl);
    b[5] = uint8_t(seq); b[6] = uint8_t(ack); b[7] = uint8_t(sess); b[8] = sum(&b[0], 8);
    if (!body.empty()) { b.insert(b.end(), body.begin(), body.end()); b.push_back(sum(&body[0], body.size())); }
    return b;
}
static Bytes control(int id, const Bytes& p) {
    Bytes b;
    b.push_back(0x40); b.push_back(0x40);
    cp::iap2::wrBE16(b, uint16_t(6 + p.size())); cp::iap2::wrBE16(b, uint16_t(id));
    b.insert(b.end(), p.begin(), p.end());
    return b;
}
static int g_fd[2];   // 0 = the driver's end (hooked), 1 = the phone's
static void driver_writes(const Bytes& b) { EQ(write(g_fd[0], &b[0], b.size()), b.size()); }
static void phone_sends(const Bytes& b) { EQ(send(g_fd[1], &b[0], b.size(), 0), b.size()); }
static Bytes driver_reads() { Bytes b(4096); const long n = read(g_fd[0], &b[0], b.size()); b.resize(n > 0 ? n : 0); return b; }
static Bytes phone_gets() {
    Bytes b(4096);
    struct pollfd p = {g_fd[1], POLLIN, 0};
    if (poll(&p, 1, 0) <= 0) return Bytes();
    const long n = recv(g_fd[1], &b[0], b.size(), 0);
    b.resize(n > 0 ? n : 0);
    return b;
}
static int id_of(const Bytes& b) { return b.size() > 15 ? b[13] << 8 | b[14] : -1; }
static bool has(const Bytes& b, int hi, int lo) {
    for (size_t i = 15; i + 1 < b.size(); ++i) if (b[i] == hi && b[i + 1] == lo) return true;
    return false;
}
static const int ACKED = 0x40, SESS = 1;
static void start_link() {
    const uint8_t syn[] = {1, 5, 0x10, 0, 4, 0, 0, 10, 3, 3, SESS, 0, 1};
    driver_writes(packet(0x80, 10, 0, 0, Bytes(syn, syn + sizeof(syn))));
    phone_gets();
}
static Bytes identify(int seq) {
    Bytes p, l;
    t::str(p, 0, "BMW");
    cp::iap2::wrBE16(l, 0x4E09); cp::iap2::putTlv(p, 6, &l[0], l.size());
    l.clear(); cp::iap2::wrBE16(l, 0x4E0D); cp::iap2::putTlv(p, 7, &l[0], l.size());
    return packet(ACKED, seq, 1, SESS, control(0x1D01, p));
}

int main() {
    unlink(CP_REJECTED);
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, g_fd)) return 1;
    start_link();
    const Bytes plain = identify(11);
    driver_writes(plain);
    Bytes got = phone_gets();
    EQ(id_of(got), 0x1D01); EQ(got.size() > plain.size(), 1); EQ(has(got, 0x52, 0x01), 1); EQ(has(got, 0x52, 0x04), 1);
    EQ(sum(&got[9], got.size() - 9), 0);

    // Accepted alone is not enough; after the authentication guidance is asked for, once.
    phone_sends(packet(ACKED, 50, 11, SESS, control(0x1D02, Bytes()))); driver_reads();
    EQ(phone_gets().size(), 0);
    phone_sends(packet(ACKED, 51, 11, SESS, control(0xAA05, Bytes()))); driver_reads();
    got = phone_gets();
    EQ(id_of(got), 0x5200); EQ(got[5], 12);
    // The driver never knows: its next packet moves up one, the phone's acknowledgement of it moves back.
    driver_writes(packet(ACKED, 12, 51, SESS, control(0x4E09, Bytes(4, 1))));
    got = phone_gets();
    EQ(got[5], 13); EQ(sum(&got[0], 9), 0);
    phone_sends(packet(ACKED, 52, 13, SESS, control(0xAE00, Bytes(4, 1))));
    got = driver_reads();
    EQ(got[6], 12); EQ(sum(&got[0], 9), 0); EQ(id_of(got), 0xAE00);

    // A route: reaches the worker; the driver sees only a harmless message with the same number.
    Bytes m, u, l;
    t::u16(m, cp::iap2::RGM_INDEX, 0); t::u8(m, cp::iap2::RGM_TYPE, 2); t::str(m, cp::iap2::RGM_AFTER_ROAD, "Prosta");
    phone_sends(packet(ACKED, 53, 13, SESS, control(0x5202, m)));
    got = driver_reads();
    EQ(got.size(), 16); EQ(got[5], 53); EQ(id_of(got), 0xAE01);
    t::u8(u, cp::iap2::RGU_ROUTE_STATE, 1); t::u8(u, cp::iap2::RGU_SOURCE_SUPPORTS, 1); t::u32(u, cp::iap2::RGU_DIST_MANEUVER, 450);
    cp::iap2::wrBE16(l, 0); cp::iap2::putTlv(u, cp::iap2::RGU_MANEUVER_LIST, &l[0], l.size());
    phone_sends(packet(ACKED, 54, 13, SESS, control(0x5201, u)));
    driver_reads();
    for (int i = 0; i < 30 && !g_sent; ++i) usleep(100000);
    pthread_mutex_lock(&g_mu);
    EQ(g_man.valid, 1); EQ(g_man.distance_m, 450); EQ(strcmp(g_man.road, "Prosta"), 0); EQ(g_man.has_iap2, 1); EQ(g_man.iap2_type, 2);
    pthread_mutex_unlock(&g_mu);

    // The link starts again: the old route goes, guidance is asked for again.
    start_link();
    for (int i = 0; i < 30 && !g_cleared; ++i) usleep(100000);
    EQ(g_cleared > 0, 1);
    driver_writes(identify(11)); phone_gets();
    phone_sends(packet(ACKED, 50, 11, SESS, control(0x1D02, Bytes()))); driver_reads();
    phone_sends(packet(ACKED, 51, 11, SESS, control(0xAA05, Bytes()))); driver_reads();
    EQ(id_of(phone_gets()), 0x5200);

    // The phone refuses our addition: from then on the head unit's own identification goes out untouched.
    start_link();
    driver_writes(identify(11)); phone_gets();
    phone_sends(packet(ACKED, 50, 11, SESS, control(0x1D03, Bytes()))); driver_reads();
    start_link();
    driver_writes(plain);
    EQ(phone_gets() == plain, 1);
    unlink(CP_REJECTED);
    printf(fails ? "%d FAILED\n" : "link: all passed\n", fails);
    fflush(stdout);
    _exit(fails != 0);
}
