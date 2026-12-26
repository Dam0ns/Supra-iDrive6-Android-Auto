// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// The patched cphud-hg on the PC, against a stand-in cluster (TCP) and a stand-in libscreen: our look stays up at any
// distance, the original one still works as before, and a refusal ends in the car's own arrow.
#include <dlfcn.h>
#include <pthread.h>
#include <stdarg.h>
#include <map>
#include <string>
#include <vector>
#include <sstream>
static void* fake_dlopen(const char*, int);
static void* fake_dlsym(void*, const char*);
#define dlopen fake_dlopen
#define dlsym fake_dlsym
#define private public
#define main daemon_main
#include "../build/src/src/hg_daemon.cpp"
#undef main
#undef private

static int fails = 0;
#define EQ(a, b) do { const long x_ = long(a), y_ = long(b); if (x_ != y_) { ++fails; \
    printf("FAIL %s:%d %s = %ld, wanted %ld\n", __FILE__, __LINE__, #a, x_, y_); } } while (0)

// ---- the screen: one window, one buffer, properties kept as set
static uint8_t g_px[800 * 480 * 4];
static int g_posts = 0;
static bool g_post_fails = false;
static std::map<int, std::vector<int> > g_iv;
static int g_ctx, g_win, g_buf, g_disp[2];
static int s_create(void** o, int) { *o = &g_ctx; return 0; }
static int s_ok1(void*) { return 0; }
static int s_ctx_iv(void*, int, int* v) { *v = 2; return 0; }
static int s_ctx_pv(void*, int, void** v) { v[0] = &g_disp[0]; v[1] = &g_disp[1]; return 0; }
static int s_size(void*, int p, int* v) {
    if (p == 44) v[0] = 800 * 4;
    else if (p == 14) v[0] = 8;
    else { v[0] = 800; v[1] = 480; }
    return 0;
}
static int s_win(void** o, void*) { *o = &g_win; return 0; }
static int s_set_iv(void*, int p, const int* v) {
    const int n = p == 5 || p == 40 || p == 42 || p == 35 ? 2 : 1;
    g_iv[p] = std::vector<int>(v, v + n);
    return 0;
}
static int s_set_pv(void*, int, void**) { return 0; }
static int s_set_cv(void*, int, int, const char*) { return 0; }
static int s_get_iv(void*, int p, int* v) {
    if (p == 53) { *v = 1; return 0; }
    for (size_t i = 0; i < g_iv[p].size(); ++i) v[i] = g_iv[p][i];
    return 0;
}
static int s_get_pv(void*, int p, void** v) { *v = p == 37 ? (void*)&g_buf : (void*)&g_disp[1]; return 0; }
static int s_bufs(void*, int) { return 0; }
static int s_buf_pv(void*, int, void** v) { *v = g_px; return 0; }
static int s_post(void*, void*, int, const int*, int) { ++g_posts; return g_post_fails ? -1 : 0; }
static int s_flush(void*, int) { return 0; }
static void* fake_dlopen(const char*, int) { return &g_ctx; }
static void* fake_dlsym(void*, const char* n) {
    const std::string s(n);
#define F(name, f) if (s == name) return (void*)f
    F("screen_create_context", s_create); F("screen_destroy_context", s_ok1); F("screen_get_context_property_iv", s_ctx_iv);
    F("screen_get_context_property_pv", s_ctx_pv); F("screen_get_display_property_iv", s_size); F("screen_create_window", s_win);
    F("screen_destroy_window", s_ok1); F("screen_set_window_property_iv", s_set_iv); F("screen_set_window_property_pv", s_set_pv);
    F("screen_set_window_property_cv", s_set_cv); F("screen_get_window_property_iv", s_get_iv);
    F("screen_get_window_property_pv", s_get_pv); F("screen_create_window_buffers", s_bufs);
    F("screen_get_buffer_property_iv", s_size); F("screen_get_buffer_property_pv", s_buf_pv);
    F("screen_post_window", s_post); F("screen_flush_context", s_flush);
    return 0;
}

// ---- the cluster: answers E_OK (or an error) and keeps what it was sent
struct Got { int method; std::vector<uint8_t> body; };
static std::vector<Got> g_got;
static volatile bool g_refuse = false;
static bool rd(int fd, uint8_t* p, size_t n) {
    while (n) { const ssize_t r = recv(fd, p, n, 0); if (r <= 0) return false; p += r; n -= size_t(r); }
    return true;
}
static void* client(void* a) {
    const int fd = int(long(a));
    uint8_t h[16];
    while (rd(fd, h, 16)) {
        Got g;
        g.method = h[2] << 8 | h[3];
        g.body.resize((h[4] << 24 | h[5] << 16 | h[6] << 8 | h[7]) - 8 + 1);
        if (!rd(fd, &g.body[0], g.body.size() - 1)) break;
        g.body.pop_back();
        g_got.push_back(g);
        h[4] = h[5] = h[6] = 0; h[7] = 8;
        h[14] = 0x80; h[15] = g_refuse ? 1 : 0;
        if (send(fd, h, 16, 0) != 16) break;
    }
    ::close(fd);
    return 0;
}
static void* server(void* a) {
    for (;;) {
        const int fd = accept(int(long(a)), 0, 0);
        if (fd < 0) return 0;
        pthread_t t;
        pthread_create(&t, 0, client, (void*)long(fd));
        pthread_detach(t);
    }
}
static int attached() {
    int n = 0;
    for (size_t i = 0; i < g_got.size(); ++i) {
        const std::vector<uint8_t>& b = g_got[i].body;
        if (g_got[i].method == 11 && b.size() == 71 && b[8] == 7 && cp::hg::getBE32(&b[35]) == 0x02000000u) ++n;
    }
    return n;
}
static int lit() {   // bright pixels in the HUD's picture, below the row that carries the metadata
    int n = 0;
    for (int y = 1; y < 160; ++y) for (int x = 0; x < 277; ++x) { const uint8_t* p = g_px + (y * 800 + x) * 4; n += p[0] > 60 || p[2] > 60; }
    return n;
}
static cp_hg_state_t at(int m, const char* road, int type, int dir) {
    cp_hg_state_t s;
    memset(&s, 0, sizeof(s));
    s.active = 1; s.has_distance = 1; s.distance_m = m; s.direction = dir; s.has_iap2 = 1; s.iap2_type = uint8_t(type);
    std::string t; int u = cp::kombi::U_M;
    cp::kombi::metricDisplay(m, t, u);
    s.unit = u;
    snprintf(s.dist_text, sizeof(s.dist_text), "%s", t.c_str());
    snprintf(s.road, sizeof(s.road), "%s", road);
    return s;
}
// The pipeline as openPipPipeline() leaves it, without the car's network interface.
static int g_peer = -1;
static void up(HgRuntime& rt) {
    int sv[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sv)) abort();
    if (g_peer >= 0) ::close(g_peer);
    g_peer = sv[1];
    rt.sink_.tcp_fd_ = sv[0];
    rt.sink_.last_renew_ms_ = mono_ms();
    rt.sink_.sink_.kind = cp::hg::SINK_HUD; rt.sink_.sink_.width = 277; rt.sink_.sink_.height = 160;
    EQ(rt.screen_.open("/dev/null"), 1);
    rt.pip_ready_ = true;
}

int main() {
    signal(SIGPIPE, SIG_IGN);
    const int ls = socket(AF_INET, SOCK_STREAM, 0);
    int one = 1;
    setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    struct sockaddr_in a;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET; a.sin_port = htons(30502); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(ls, (struct sockaddr*)&a, sizeof(a)) || listen(ls, 4)) { perror("bind"); return 1; }
    pthread_t t;
    pthread_create(&t, 0, server, (void*)long(ls));

    HgRuntime rt("127.0.0.1", "/dev/null", 220);
    const int right = cp::kombi::DIR_RIGHT, left = cp::kombi::DIR_LEFT;

    // Ours: up at 12 km already, and neither distance nor the next maneuver touches the graph.
    rt.setOurs(true);
    up(rt);
    rt.stepManeuver(at(12400, "A2", 2, right));
    EQ(rt.route_shown_, 1); EQ(attached(), 1); EQ(lit() > 300, 1);
    size_t sent = g_got.size();
    int posts = g_posts;
    rt.stepManeuver(at(12400, "A2", 2, right));
    EQ(g_posts, posts);                              // nothing new, nothing drawn
    rt.stepManeuver(at(800, "A2", 2, right));
    rt.stepManeuver(at(0, "A2", 2, right));
    rt.stepManeuver(at(900, "Prosta", 1, left));
    EQ(g_posts, posts + 3); EQ(g_got.size(), sent);
    rt.last_b006_dist_ms_ -= 6000;                   // 6 s later: the hold is refreshed
    rt.stepManeuver(at(900, "Prosta", 1, left));
    EQ(g_got.size() > sent, 1); EQ(rt.route_shown_, 1);
    // The cluster goes away and comes back: a whole graph again.
    rt.client_.close();
    rt.last_b006_dist_ms_ -= 6000;
    rt.stepManeuver(at(850, "Prosta", 1, left));
    EQ(rt.route_shown_, 1);

    // The switch to the original: route taken off, then ftojke's way (own arrow far away, their picture near).
    g_got.clear();
    rt.setOurs(false);
    EQ(rt.route_shown_, 0); EQ(g_got.empty(), 0); EQ(rt.pip_ready_, 0);
    up(rt);
    g_got.clear();
    rt.stepManeuver(at(800, "Prosta", 1, left));
    EQ(rt.route_shown_, 1); EQ(attached(), 0);
    rt.stepManeuver(at(200, "Prosta", 1, left));
    EQ(attached(), 1);
    rt.clearRoute();

    // The cluster refuses our graph: the car's own arrow for the rest of this route.
    rt.setOurs(true);
    up(rt);
    g_refuse = true;
    rt.stepManeuver(at(700, "Prosta", 1, left));
    EQ(rt.pip_failed_route_, 1); EQ(rt.pip_ready_, 0);
    g_refuse = false;
    g_got.clear();
    rt.stepManeuver(at(690, "Prosta", 1, left));
    EQ(rt.route_shown_, 1); EQ(attached(), 0);
    rt.clearRoute();

    // The screen refuses: the same.
    up(rt);
    g_post_fails = true;
    g_got.clear();
    rt.stepManeuver(at(700, "Prosta", 1, left));
    EQ(rt.pip_failed_route_, 1); EQ(rt.route_shown_, 1); EQ(attached(), 0);
    g_post_fails = false;

    // BMW's own navigation starts: everything let go, not one message to the cluster's guidance.
    rt.clearRoute();
    up(rt);
    rt.stepManeuver(at(700, "Prosta", 1, left));
    g_got.clear();
    rt.yieldRoute();
    EQ(g_got.size(), 0); EQ(rt.pip_ready_, 0); EQ(rt.route_shown_, 0);
    printf(fails ? "%d FAILED\n" : "daemon: all passed\n", fails);
    fflush(stdout);
    _exit(fails != 0);
}
