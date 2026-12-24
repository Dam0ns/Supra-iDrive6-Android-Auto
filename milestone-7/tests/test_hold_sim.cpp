// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// The iDrive app's hold (rhmiapp/nbt_aad_app.cpp, hold_ladder.hpp) against a model of iDrive: does iDrive get onto our
// blank state 13 under the Android Auto picture, and what does the driver see when Android Auto leaves the screen?
// The harness is the one of upstream PR 443 (issue #40), without its screen gate.
//
// The app itself is compiled into this file, with its libc calls redirected into a temp directory and onto a simulated
// clock. iDrive's answer to a focus event is a setting:
//   kG31        from iDrive's own screens event 52 (state 13) is refused, 53 (our menu) is taken from the main menu only,
//               50 (main menu) is taken. A guess, not a car log: it exercises every step.
//   kRefusesAll nothing is taken from iDrive's own screens.
//   kDead       nothing is ever taken, not even from our own menu (two of nine starts, 2026-12-24).
//   kLenient    always taken.
// Every knob input is counted by where it went; "blind" = it drove an iDrive screen under the picture.
// Each scenario runs in its own process (the app keeps its state in globals).
#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <signal.h>
#include <new>
#include <sys/stat.h>
#include <spawn.h>
#include <sys/wait.h>
#include <dlfcn.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <pthread.h>
#include <dirent.h>
#include <ftw.h>
#include <map>
#include <string>
#include <utility>
#include <vector>


// ---- what the app's libc calls are redirected to ---------------------------------------------------------------------
namespace sim {

uint64_t g_ms = 100000;                  // monotonic ms (never 0, so "| 1u" stamps and 0 = "never" both work)
const time_t kWallBase = 1800000000;     // a set clock: the bootloop guard treats an unset one (1980) differently

int xclock_gettime(clockid_t, struct timespec* ts) {
    ts->tv_sec = (time_t)(g_ms / 1000);
    ts->tv_nsec = (long)(g_ms % 1000) * 1000000L;
    return 0;
}
time_t xtime(time_t* t) {
    time_t v = kWallBase + (time_t)(g_ms / 1000);
    if (t) *t = v;
    return v;
}

// The car's paths live under a temp directory.
std::string g_root;
const std::string& root() {
    if (g_root.empty()) {
        const char* tmp = getenv("TMPDIR");
        std::string tmpl = std::string(tmp && *tmp ? tmp : "/tmp") + "/nbt-hold-sim.XXXXXX";
        std::vector<char> buf(tmpl.begin(), tmpl.end());
        buf.push_back(0);
        char* d = mkdtemp(&buf[0]);
        g_root = d ? d : "/tmp";
    }
    return g_root;
}
bool carPath(const char* p) {
    static const char* const kPrefixes[] = { "/dev/shmem", "/var/opt/aa", "/opt/aa", "/opt/hmi", "/opt/sys", "/etc/nbt_",
                                             "/tmp/", "/mnt" };
    if (!p) return false;
    for (size_t i = 0; i < sizeof(kPrefixes) / sizeof(kPrefixes[0]); ++i)
        if (strncmp(p, kPrefixes[i], strlen(kPrefixes[i])) == 0) return true;
    return false;
}
std::string rp(const char* p) { return carPath(p) ? root() + p : std::string(p ? p : ""); }
void mkparents(const std::string& path) {
    for (size_t i = root().size() + 1; i < path.size(); ++i)
        if (path[i] == '/') mkdir(path.substr(0, i).c_str(), 0755);
}
FILE* xfopen(const char* p, const char* mode) {
    std::string r = rp(p);
    if (mode && mode[0] != 'r' && carPath(p)) mkparents(r);
    return fopen(r.c_str(), mode);
}
int xopen(const char* p, int flags, ...) {
    int mode = 0;
    if (flags & O_CREAT) {
        va_list ap;
        va_start(ap, flags);
        mode = va_arg(ap, int);
        va_end(ap);
    }
    std::string r = rp(p);
    if ((flags & O_CREAT) && carPath(p)) mkparents(r);
    return open(r.c_str(), flags, mode);
}
int xstat(const char* p, struct stat* st) { return stat(rp(p).c_str(), st); }
int xaccess(const char* p, int m) { return access(rp(p).c_str(), m); }
int xunlink(const char* p) { return unlink(rp(p).c_str()); }
int xmkdir(const char* p, mode_t m) {
    std::string r = rp(p);
    if (carPath(p)) mkparents(r);
    return mkdir(r.c_str(), m);
}
int xrename(const char* a, const char* b) { return rename(rp(a).c_str(), rp(b).c_str()); }

// The daemon model (below, after the app).
void daemonMessage(const char* msg, size_t n);
bool daemonAlive(int pid);
bool daemonIdentity(int pid, uint64_t& started);
void daemonSignal(int pid, int sig);
int daemonLaunch(const char* path, char* const argv[]);

ssize_t xsendto(int, const void* buf, size_t n, int, const struct sockaddr*, socklen_t) {
    daemonMessage(static_cast<const char*>(buf), n);
    return (ssize_t)n;
}
int xselect(int, fd_set*, fd_set*, fd_set*, struct timeval*) { return 0; }   // nothing answers on a real socket here
int xkill(pid_t pid, int sig) {
    if (sig == 0) {
        if (daemonAlive((int)pid)) return 0;
        errno = ESRCH;
        return -1;
    }
    daemonSignal((int)pid, sig);
    return 0;
}
int xposix_spawn(pid_t* pid, const char* path, const posix_spawn_file_actions_t*, const posix_spawnattr_t*,
                 char* const argv[], char* const[]) {
    int p = daemonLaunch(path, argv);
    if (pid) *pid = (pid_t)p;
    return p > 0 ? 0 : ENOENT;
}
pid_t xwaitpid(pid_t, int*, int) {
    errno = ECHILD;
    return -1;
}
void* xdlsym(void*, const char*) { return NULL; }   // no libCoreFramework: the app builds its Runnable vtables itself

} // namespace sim

#define fopen(p, m)          sim::xfopen((p), (m))
#define open(...)            sim::xopen(__VA_ARGS__)
#define stat(p, s)           sim::xstat((p), (s))
#define access(p, m)         sim::xaccess((p), (m))
#define unlink(p)            sim::xunlink((p))
#define mkdir(p, m)          sim::xmkdir((p), (m))
#define rename(a, b)         sim::xrename((a), (b))
#define sendto(...)          sim::xsendto(__VA_ARGS__)
#define select(...)          sim::xselect(__VA_ARGS__)
#define kill(p, s)           sim::xkill((p), (s))
#define posix_spawn(...)     sim::xposix_spawn(__VA_ARGS__)
#define waitpid(...)         sim::xwaitpid(__VA_ARGS__)
#define dlsym(h, n)          sim::xdlsym((h), (n))
#define clock_gettime(c, t)  sim::xclock_gettime((c), (t))
#define time(t)              sim::xtime((t))
// The app verifies the daemon through QNX procfs; here the simulated daemon answers for itself.
#define NBT_HOST_DAEMON_IDENTITY(pid, out) (sim::daemonIdentity((pid), (out).started) ? ((out).pid = (pid_t)(pid), true) : false)

#include "../rhmiapp/nbt_aad_app.cpp"

#undef fopen
#undef open
#undef stat
#undef access
#undef unlink
#undef mkdir
#undef rename
#undef sendto
#undef select
#undef kill
#undef posix_spawn
#undef waitpid
#undef dlsym
#undef clock_gettime
#undef time

// ---- iDrive -----------------------------------------------------------------------------------------------------------
namespace fw {
struct Posted { uint64_t due; void* runnable; };
std::vector<Posted> g_posted;
std::map<unsigned, bmw::ActionDelegate> g_actions;                          // raAction -> handler
std::map<std::pair<unsigned, unsigned>, bmw::ActionDelegate> g_notify;      // (hmiState, kind) -> handler
std::map<std::string, bmw::CdsDelegate> g_cds;                              // property -> handler
std::vector<std::pair<uint64_t, unsigned> > g_events;                       // focus events the app fired: (ms, id)
void* g_vtbl[2 + 40];
void fakeSlot(void*) {}
} // namespace fw

namespace hmi {

// iDrive contexts (ids from car logs; 1246 = the Bluetooth audio player with its control bar, F30 2026-11-05).
enum { kMain = 3, kMedia = 20, kCheckControl = 681, kCamera = 692, kPlayer = 1246, kCall = 1856 };
enum { kMap = 638 };                         // BMW's map (G31)
enum Policy { kLenient, kG31, kRefusesAll, kDead };
enum { kFocus = 1, kVisible = 11 };          // notification kinds, as the app registers them

Policy g_policy = kG31;
int g_top = kMain;                 // 10 / 12 / 13 / 14 = our states, anything else = one of iDrive's own screens
int g_under = 0;                   // the screen under a screen the car opened (camera, call, warning), 0 = none
uint64_t g_ourLostMs = 0;          // when our states last left the top
uint64_t g_userActionMs = 0;       // when the driver last pressed our entry or one of our rows
uint64_t g_refuseUntilMs = 0;      // a popup or a burst of hard keys: every focus event is refused until then
uint32_t g_showDelayMs = 400;      // an accepted focus event shows its state this much later (0.3-1.0 s in car logs)
uint32_t g_graceMs = 2000;         // kStrict: how long after our state left the top a focus event is still taken
int g_state13Ctx = 50002;          // state 13's HMI state id on this unit
struct Pending { uint64_t due; int target; };
std::vector<Pending> g_pending;
int g_taken = 0, g_refused = 0;
int g_focusIndex = 0;              // moves with the driver's knob on iDrive's own screens

bool ours(int s) { return s == 10 || s == 12 || s == 13 || s == 14; }

// What hmi.graphicalContext reports for a screen. Our states: 50000 + their order in NbtAad.xml (10, 12, 13, 11, 14).
void describe(int s, int& vc, const char*& widget, const char*& title) {
    title = "";
    switch (s) {
    case 10: vc = g_state13Ctx - 2; widget = "LT_Button_A4A"; title = "Android Auto"; return;
    case 12: vc = g_state13Ctx - 1; widget = "LT_List"; title = "About"; return;
    case 13: vc = g_state13Ctx; widget = "GFXIDENTIFIER_INVALID"; title = "Android Auto"; return;
    case 14: vc = g_state13Ctx + 2; widget = "LT_CheckBox_1Row"; title = "Settings"; return;
    case kMain: vc = kMain; widget = "LT_Table_ID6L_Pad_Title"; return;
    case kMedia: vc = kMedia; widget = "LT_Button_1Row_1CheckLeft_1IconLeft"; title = "Media/Radio"; return;
    case kPlayer: vc = kPlayer; widget = "LT_Button_Controlbar"; return;
    case kCheckControl: vc = kCheckControl; widget = "LT_ScrollLabel_CCM_Details"; return;
    case kCamera: vc = kCamera; widget = "TopViewCamera"; return;
    case kMap: vc = kMap; widget = "LT_Table_Nav_Map"; return;
    case kCall: vc = kCall; widget = "LT_Button_1Row"; title = "Phone"; return;
    default: vc = s; widget = "LT_Button_1Row"; return;
    }
}

void publishContext() {
    std::map<std::string, bmw::CdsDelegate>::iterator it = fw::g_cds.find("hmi.graphicalContext");
    if (it == fw::g_cds.end()) return;               // the app subscribes 1.5 s after its onInit
    int vc = 0;
    const char* widget = "";
    const char* title = "";
    describe(g_top, vc, widget, title);
    char json[256];
    snprintf(json, sizeof(json), "{\"graphicalContext\":{\"visibleContext\":%d,\"focusIndex\":%d,\"listIndex\":-1,"
             "\"widgetType\":\"%s\",\"menuTitle\":\"%s\"}}", vc, g_focusIndex, widget, title);
    std::vector<unsigned short> w;
    for (const char* q = json; *q; ++q) w.push_back((unsigned short)(unsigned char)*q);
    w.push_back(0);
    bmw::BasicString<unsigned short> str(&w[0]);
    it->second.stub(it->second.object, str);
}

void notify(unsigned state, unsigned kind, bool v) {
    std::map<std::pair<unsigned, unsigned>, bmw::ActionDelegate>::iterator it = fw::g_notify.find(std::make_pair(state, kind));
    if (it == fw::g_notify.end()) return;
    bmw::Parcel p(v);
    it->second.stub(it->second.object, p);
}

// Notification order as in the car logs: hmi.graphicalContext first (F30: ~1 s before the focus notification), then
// 10 -> 13 is "menu focus 0, 13 visible 1, 13 focus 1"; BACK from 13 is "13 focus 0, 13 visible 0, menu focus 1".
void setTop(int s) {
    if (s == g_top) return;
    const int old = g_top;
    g_top = s;
    g_focusIndex = 0;
    if (ours(old) && !ours(s)) g_ourLostMs = sim::g_ms;
    publishContext();
    if (old == 13) { notify(13, kFocus, false); notify(13, kVisible, false); }
    else if (old == 10 || old == 14) notify((unsigned)old, kFocus, false);
    if (s == 13) { notify(13, kVisible, true); notify(13, kFocus, true); }
    else if (s == 10 || s == 14) notify((unsigned)s, kFocus, true);
}

// The app fired a focus event: 52 = our blank state 13, 53 = our menu 10, 50 = iDrive's main menu, 51 = Media/Radio.
void onEvent(unsigned id) {
    const uint64_t now = sim::g_ms;
    const bool onTop = ours(g_top);
    const bool recent = g_ourLostMs && now - g_ourLostMs <= g_graceMs;
    const bool user = g_userActionMs && now - g_userActionMs <= 3000;
    bool ok = false;
    switch (g_policy) {
    case kLenient: ok = true; break;
    case kG31: ok = onTop || recent || user || id == 50 || (id == 53 && g_top == kMain); break;
    case kDead: break;
    case kRefusesAll: ok = onTop || recent || user; break;
    }
    if (now < g_refuseUntilMs) ok = false;
    int target = id == 52 ? 13 : id == 53 ? 10 : id == 50 ? (int)kMain : id == 51 ? (int)kMedia : 0;
    if (!ok || !target) { ++g_refused; return; }
    ++g_taken;
    Pending p = { now + g_showDelayMs, target };
    g_pending.push_back(p);
}

void tick() {
    for (size_t i = 0; i < g_pending.size();) {
        if (g_pending[i].due <= sim::g_ms) {
            const int target = g_pending[i].target;
            g_pending.erase(g_pending.begin() + (long)i);
            g_under = 0;
            setTop(target);
            i = 0;
        } else {
            ++i;
        }
    }
}

// The car opens a screen of its own over the current one (camera, call screen, a warning) and closes it again.
void carOpens(int ctx) { g_under = g_top; setTop(ctx); }
void carCloses() { if (g_under) { const int u = g_under; g_under = 0; setTop(u); } }

} // namespace hmi

// ---- the app framework (libAppFramework / libCoreFramework stand-ins for what the app declares) ----------------------
namespace bmw {
template <typename T> BasicString<T>::BasicString(const T* s) {
    size_t n = 0;
    while (s[n]) ++n;
    m_data = static_cast<T*>(malloc((n + 1) * sizeof(T)));
    memcpy(m_data, s, (n + 1) * sizeof(T));
}
template <typename T> BasicString<T>::BasicString(const BasicString& o) {
    size_t n = 0;
    while (o.m_data[n]) ++n;
    m_data = static_cast<T*>(malloc((n + 1) * sizeof(T)));
    memcpy(m_data, o.m_data, (n + 1) * sizeof(T));
}
template <typename T> BasicString<T>::~BasicString() { free(m_data); }

Parcel::Parcel(bool value) { memset(m_storage, 0, sizeof(m_storage)); m_storage[0] = value ? 1 : 0; }
Parcel::~Parcel() {}
void Parcel::readBool(bool& value) const { value = m_storage[0] != 0; }
bool Parcel::setDataPos(unsigned) { return false; }
bool Parcel::readUInt8(unsigned char&) const { return false; }
TextID::TextID(unsigned id) : m_id(id), m_type(0x28) { (void)m_id; (void)m_type; }
ImageID::ImageID(unsigned id) : m_id(id), m_type(0x2b) { (void)m_id; (void)m_type; }
Variant::~Variant() { delete m_obj; }
template <typename K, typename V> Map<K, V>::~Map() {}
template <typename K, typename V> V& Map<K, V>::operator[](const K&) { static V v; return v; }
DataTableBase::DataTableBase(Map<unsigned, Variant>*, unsigned) { memset(m_storage, 0, sizeof(m_storage)); }

PluginApp::PluginApp(IDispatcher&, BasicString<char>, unsigned, unsigned, RHMIInterfaceVersion, const Bundle&, const Bundle&) {
    memset(m_storage, 0, sizeof(m_storage));
    for (size_t i = 0; i < sizeof(fw::g_vtbl) / sizeof(fw::g_vtbl[0]); ++i) fw::g_vtbl[i] = reinterpret_cast<void*>(&fw::fakeSlot);
    *reinterpret_cast<void***>(this) = fw::g_vtbl + 2;   // the app copies this vtable and replaces three slots
}
void PluginApp::addHandler(unsigned actionId, const ActionDelegate& h) { fw::g_actions[actionId] = h; }
void PluginApp::addHandler(unsigned id, unsigned type, const ActionDelegate& h) { fw::g_notify[std::make_pair(id, type)] = h; }
void PluginApp::triggerEvent(unsigned eventId) {
    fw::g_events.push_back(std::make_pair(sim::g_ms, eventId));
    hmi::onEvent(eventId);
}
void PluginApp::post(Runnable* r, unsigned delayMs) {
    fw::Posted p = { sim::g_ms + delayMs, r };
    fw::g_posted.push_back(p);
}
void PluginApp::updateModel(unsigned, const TextID&) {}
void PluginApp::updateModel(unsigned, const ImageID&) {}
void PluginApp::updateModel(unsigned, bool) {}
void PluginApp::updateModel(unsigned, const BasicString<char>&) {}
void PluginApp::updateModel(unsigned, const DataTableBase&) {}
void PluginApp::setProperty(unsigned, unsigned, const Parcel&) {}
void PluginApp::cdsAddPropertyChangedEventHandler(BasicString<char>& prop, unsigned, const CdsDelegate& h) { fw::g_cds[prop.raw()] = h; }
bool PluginApp::onInit() { return true; }
void PluginApp::onFinalize() {}
} // namespace bmw

// ---- nbt-aad ----------------------------------------------------------------------------------------------------------
namespace dmn {

bool g_running = false;
int g_pid = 0, g_nextPid = 4242;
bool g_act = false;                // a phone session is up
bool g_userExit = false;           // the driver left Android Auto (exit icon, BACK hold, "hide")
bool g_reverse = false;
bool g_shown = false;              // the picture is up, the knob goes to the phone
uint64_t g_keyMs = 0;              // a hard key went to the phone (overlay 3 for 3 s)
uint64_t g_lastTick = 0;
int g_shows = 0, g_hides = 0;
uint64_t g_shownAt = 0, g_hiddenAt = 0;

std::string stateFile() { return sim::root() + "/dev/shmem/nbt-aad-state"; }

void write() {
    if (!g_running) return;
    const int ov = g_shown ? ((g_keyMs && sim::g_ms - g_keyMs < 3000) ? 3 : 1) : 0;
    char rec[64];
    const int n = snprintf(rec, sizeof(rec), "%-11.11s %10d %d 0 0 0\n", g_act ? "connected" : "idle", g_pid, ov);
    sim::mkparents(stateFile());
    FILE* f = fopen(stateFile().c_str(), "w");
    if (f) { fwrite(rec, 1, (size_t)n, f); fclose(f); }
}

// The main loop's screen decision (src/main.cpp).
void tick() {
    if (!g_running) return;
    const bool show = g_act && !g_userExit && !g_reverse;
    if (show != g_shown) {
        g_shown = show;
        if (show) { ++g_shows; g_shownAt = sim::g_ms; }
        else { ++g_hides; g_hiddenAt = sim::g_ms; }
    }
    write();
}

void stop() {
    g_running = false;
    g_shown = false;
    unlink(stateFile().c_str());
}

} // namespace dmn

namespace sim {
void daemonMessage(const char* msg, size_t n) {
    if (!dmn::g_running) return;
    std::string m(msg, n);
    if (m.compare(0, 4, "show") == 0) {
        dmn::g_userExit = false;
    } else if (m.compare(0, 4, "hide") == 0) {
        dmn::g_userExit = true;
    } else if (m.compare(0, 5, "gear ") == 0) {
        dmn::g_reverse = atoi(m.c_str() + 5) == 2;
    } else if (m.compare(0, 4, "quit") == 0) {
        dmn::stop();
    }
}
bool daemonAlive(int pid) { return dmn::g_running && pid == dmn::g_pid; }
bool daemonIdentity(int pid, uint64_t& started) {
    if (!daemonAlive(pid)) return false;
    started = 1000u + (uint64_t)pid;                     // one start time per simulated daemon run
    return true;
}
void daemonSignal(int pid, int) { if (daemonAlive(pid)) dmn::stop(); }
int daemonLaunch(const char* path, char* const argv[]) {
    const char* base = path ? strrchr(path, '/') : NULL;
    if (!base || strcmp(base + 1, "nbt-aad") != 0 || (argv && argv[0] && argv[1])) return 9000;   // LayerManagerControl, pf_aa
    dmn::g_running = true;
    dmn::g_pid = dmn::g_nextPid++;
    dmn::g_act = dmn::g_userExit = dmn::g_reverse = dmn::g_shown = false;
    dmn::write();
    return dmn::g_pid;
}
} // namespace sim

// ---- the driver, the clock, the checks ---------------------------------------------------------------------------------
namespace t {

struct Inputs {
    int phone;       // reached the phone (the picture was up)
    int inert;       // reached iDrive's blank state 13: does nothing
    int idrive;      // drove an iDrive screen the driver could see (no picture up)
    int blind;       // drove an iDrive screen under the picture: the bug
    int blindMenu;   // drove our own menu under the picture
} g_in = { 0, 0, 0, 0, 0 };
int g_fail = 0;

void runPosted() {
    for (size_t i = 0; i < fw::g_posted.size();) {
        if (fw::g_posted[i].due <= sim::g_ms) {
            void* r = fw::g_posted[i].runnable;
            fw::g_posted.erase(fw::g_posted.begin() + (long)i);
            (reinterpret_cast<void (*)(void*)>((*reinterpret_cast<void***>(r))[2]))(r);   // Runnable::run
            i = 0;
        } else {
            ++i;
        }
    }
}

void advance(uint32_t ms) {
    for (uint32_t done = 0; done < ms; done += 10) {
        sim::g_ms += 10;
        hmi::tick();
        if (sim::g_ms - dmn::g_lastTick >= 250) { dmn::g_lastTick = sim::g_ms; dmn::tick(); }
        runPosted();
    }
}

double nowS() { return (double)(sim::g_ms - 100000) / 1000.0; }

void check(bool ok, const char* fmt, ...) {
    char what[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(what, sizeof(what), fmt, ap);
    va_end(ap);
    printf("  %s [%6.1f s] %s\n", ok ? "ok  " : "FAIL", nowS(), what);
    if (!ok) ++g_fail;
}

// One turn or push of the knob: the phone gets it while the picture is up, and iDrive always gets its copy.
void knob() {
    if (dmn::g_shown) ++g_in.phone;
    if (hmi::g_top == 13) ++g_in.inert;
    else if (!dmn::g_shown) { ++g_in.idrive; ++hmi::g_focusIndex; hmi::publishContext(); }   // the driver uses iDrive
    else if (hmi::ours(hmi::g_top)) ++g_in.blindMenu;
    else ++g_in.blind;
}
void knobFor(uint32_t ms, uint32_t every = 500) {
    for (uint32_t done = 0; done < ms; done += every) { advance(every); knob(); }
}

void pressRow(unsigned raAction) {
    hmi::g_userActionMs = sim::g_ms;
    std::map<unsigned, bmw::ActionDelegate>::iterator it = fw::g_actions.find(raAction);
    if (it == fw::g_actions.end()) { check(false, "no handler for raAction %u", raAction); return; }
    bmw::Parcel p(true);
    it->second.stub(it->second.object, p);
}
// The Open Android Auto entry stored on a favourite key: one press, from any iDrive screen.
void favouriteKey() { pressRow(2); }
// Media/Radio > Android Auto: iDrive's own navigation into our menu.
void opensEntry() { hmi::g_userActionMs = sim::g_ms; hmi::setTop(10); }
// "Start Android Auto" / "Open Android Auto", the first row of our menu.
void pressStartRow() { if (hmi::g_top == 10) pressRow(21); else check(false, "Start row pressed, but our menu is not on top"); }
// MAP: the phone gets it while the picture is up, and iDrive opens its own map.
void mapKey() {
    if (dmn::g_shown) dmn::g_keyMs = sim::g_ms;
    dmn::write();
    hmi::setTop(hmi::kMap);
}
// MENU with "MENU key opens iDrive" ticked: iDrive goes to its main menu, nbt-aad minimizes on its next tick.
void menuKey() {
    hmi::setTop(hmi::kMain);
    dmn::g_keyMs = 0;
    dmn::g_userExit = true;
    dmn::tick();
}
// BACK, short: the phone gets it while the picture is up, and iDrive pops one state.
void backKey() {
    if (dmn::g_shown) dmn::g_keyMs = sim::g_ms;
    if (hmi::g_top == 13 || hmi::g_top == 14 || hmi::g_top == 12) hmi::setTop(10);
    else if (hmi::g_top == 10) hmi::setTop(hmi::kMedia);
}
void cds(const char* prop, const char* json) {
    std::map<std::string, bmw::CdsDelegate>::iterator it = fw::g_cds.find(prop);
    if (it == fw::g_cds.end()) { check(false, "no CDS handler for %s", prop); return; }
    std::vector<unsigned short> w;
    for (const char* p = json; *p; ++p) w.push_back((unsigned short)(unsigned char)*p);
    w.push_back(0);
    bmw::BasicString<unsigned short> s(&w[0]);
    it->second.stub(it->second.object, s);
}

size_t eventsSince(uint64_t ms, unsigned id = 0) {
    size_t n = 0;
    for (size_t i = 0; i < fw::g_events.size(); ++i)
        if (fw::g_events[i].first >= ms && (!id || fw::g_events[i].second == id)) ++n;
    return n;
}

void touch(const std::string& path) {
    sim::mkparents(path);
    FILE* f = fopen(path.c_str(), "w");
    if (f) { fputs("1\n", f); fclose(f); }
}

// The head unit boots: iDrive on its main menu, the app loaded and initialised.
void boot(hmi::Policy policy, bool startAutomatically) {
    hmi::g_policy = policy;
    touch(sim::root() + "/opt/aa/nbt-aad");
    if (startAutomatically) touch(sim::root() + "/var/opt/aa/autostart");
    static char dummy[64];
    bmw::PluginApp* app = createApp(*reinterpret_cast<bmw::IDispatcher*>(dummy), "NbtAad",
                                    *reinterpret_cast<bmw::Bundle*>(dummy), *reinterpret_cast<bmw::Bundle*>(dummy));
    if (!app) { check(false, "createApp returned NULL"); exit(1); }
    appOnInit(app);
}

// Start automatically, then the phone connects by itself while iDrive shows `screen`.
bool g_warnings = false;           // "Show iDrive warnings" ticked
uint64_t bootAndConnect(hmi::Policy policy, int screen) {
    if (g_warnings) touch(sim::root() + "/var/opt/aa/show-warnings");
    touch(sim::root() + "/var/opt/aa/menu-idrive");
    boot(policy, true);
    advance(19000);
    hmi::setTop(screen);
    hmi::publishContext();
    check(dmn::g_running, "nbt-aad started by \"Start automatically\"");
    advance(11000);
    dmn::g_act = true;
    return sim::g_ms;
}
// The screen stays what it is now for ten seconds.
void staysOn(int screen, const char* what) {
    bool ok = hmi::g_top == screen;
    for (int i = 0; i < 100 && ok; ++i) { advance(100); ok = hmi::g_top == screen && !dmn::g_shown; }
    check(ok, "%s (screen %d)", what, hmi::g_top);
}
void heldAfter(uint64_t since, uint32_t ms, const char* what) {
    while (hmi::g_top != 13 && sim::g_ms - since < 120000) advance(100);
    check(hmi::g_top == 13 && sim::g_ms - since <= ms, "%s: %u ms", what, (unsigned)(sim::g_ms - since));
    const Inputs before = g_in;
    knobFor(10000);
    check(dmn::g_shows == 1 && dmn::g_shown, "the picture stayed up all the time");
    check(g_in.inert - before.inert == 20, "20 knob inputs: iDrive did nothing with them");
}

// ---- scenarios --------------------------------------------------------------------------------------------------------

// 2026-12-24, outward: iDrive on the Media/Radio list. Then the MAP key, then MENU as the way out.
void mediaList() {
    heldAfter(bootAndConnect(hmi::kG31, hmi::kMedia), 14000, "on the blank state after the phone connected");
    uint64_t t0 = sim::g_ms;
    mapKey();
    heldAfter(t0, 9000, "back on it after MAP");
    menuKey();
    check(!dmn::g_shown, "MENU: the picture is down at once");
    staysOn(hmi::kMain, "MENU: iDrive's main menu, and it stays");
}
// iDrive on its map or player before the picture, or going there by itself right after it.
void map() { heldAfter(bootAndConnect(hmi::kG31, hmi::kMap), 14000, "on the blank state after the phone connected"); }
void player() { heldAfter(bootAndConnect(hmi::kG31, hmi::kPlayer), 14000, "on the blank state after the phone connected"); }
void otherScreen() { heldAfter(bootAndConnect(hmi::kG31, 777), 14000, "on the blank state after the phone connected"); }
void playerLater() {
    const uint64_t t0 = bootAndConnect(hmi::kRefusesAll, hmi::kMedia);
    advance(5000);
    hmi::setTop(hmi::kPlayer);
    hmi::g_policy = hmi::kG31;
    heldAfter(t0, 20000, "on the blank state after the phone connected");
}
void mainMenu() { heldAfter(bootAndConnect(hmi::kG31, hmi::kMain), 5000, "on the blank state after the phone connected"); }
void lenient() { heldAfter(bootAndConnect(hmi::kLenient, hmi::kMedia), 3500, "on the blank state after the phone connected"); }

// MENU at any moment while the app still asks for the blank state, every 100 ms: iDrive's main menu, and it stays.
// Each try is a head unit of its own.
void menuSweep(int screen, bool afterMap, int from = 0) {
    int bad = 0;
    for (int ms = from; ms <= from + 12000; ms += 100) {
        fflush(stdout);
        const pid_t pid = fork();
        if (pid == 0) {
            char sub[32];
            snprintf(sub, sizeof(sub), "/m%d", ms);
            sim::g_root += sub;
            mkdir(sim::g_root.c_str(), 0755);
            if (!freopen("/dev/null", "w", stdout)) _exit(2);
            bootAndConnect(hmi::kG31, screen);
            if (afterMap) { advance(15000); hmi::g_refuseUntilMs = sim::g_ms + 3000; mapKey(); }
            advance((uint32_t)ms);
            menuKey();
            advance(1500);
            staysOn(hmi::kMain, "main menu");
            _exit(g_fail ? 1 : 0);
        }
        int st = 0;
        if (pid < 0 || waitpid(pid, &st, 0) != pid || !WIFEXITED(st) || WEXITSTATUS(st)) { ++bad; printf("  at %d ms\n", ms); }
    }
    check(bad == 0, "MENU at 121 moments from %d ms: always iDrive's main menu (%d wrong)", from, bad);
}
void menuFromMediaList() { menuSweep(hmi::kMedia, false); }
// Not the first 2 s: the automatic start's own event 53 can still show our menu when MENU comes within 0.4 s of it. That
// is older than the ladder and the same with NBT_AA_HOLD_LADDER=0.
void menuFromMainMenu() { menuSweep(hmi::kMain, false, 2000); }
void menuAfterMap() { menuSweep(hmi::kMedia, true); }

// MENU, and the driver is on BMW's own map 0.7 s later: nothing pulls them back.
void menuThenElsewhere() {
    bootAndConnect(hmi::kRefusesAll, hmi::kMedia);
    advance(50000);
    const uint64_t menu = sim::g_ms + 1;
    menuKey();
    advance(700);
    hmi::setTop(hmi::kMap);
    advance(300);
    staysOn(hmi::kMap, "MENU, then BMW's map: it stays");
    check(eventsSince(menu) == 0, "no request after MENU");
}

// While the app still asks (`after` ms after the phone connected), the car opens a screen of its own: nothing is asked for until
// it closes (at 3 s the automatic start still sends its own fixed few, as before), then iDrive gets onto the blank state.
void carScreen(int ctx, const char* prop, const char* on, const char* off, uint32_t after = 5500) {
    bootAndConnect(hmi::kG31, hmi::kMedia);
    advance(after);
    if (prop) cds(prop, on);
    hmi::g_pending.clear();
    hmi::carOpens(ctx);
    const uint64_t opened = sim::g_ms + 1;                // the last request may be from this very millisecond
    advance(20000);
    check(hmi::g_top == ctx && eventsSince(opened) <= (after < 5000 ? 3u : 0u), "20 s on the car's screen %d: %u requests", ctx,
          (unsigned)eventsSince(opened));
    if (prop) cds(prop, off);
    hmi::carCloses();
    const uint64_t closed = sim::g_ms;
    while (hmi::g_top != 13 && sim::g_ms - closed < 60000) advance(100);
    check(hmi::g_top == 13 && dmn::g_shown, "closed: on the blank state after %u ms", (unsigned)(sim::g_ms - closed));
}
void call() {
    carScreen(hmi::kCall, "communication.callStatus0", "{\"callStatus\":{\"id\":0,\"state\":3}}",
              "{\"callStatus\":{\"id\":0,\"state\":0}}");
}
void reverse() { carScreen(hmi::kCamera, "driving.gear", "{\"gear\":2}", "{\"gear\":1}"); }
void parkAssist() { carScreen(700, "sensors.PDCStatus", "{\"PDCStatus\":1}", "{\"PDCStatus\":0}"); }
void checkControl() { carScreen(hmi::kCheckControl, NULL, NULL, NULL); }
void otherWarning() { carScreen(1577, NULL, NULL, NULL); }
void earlyWarning() { carScreen(1577, NULL, NULL, NULL, 3000); }

// A car that refuses everything: a bounded number of requests, the picture stays, and MENU still works.
void refusesAll() {
    const uint64_t connected = bootAndConnect(hmi::kRefusesAll, hmi::kMedia);
    advance(900000);
    const size_t n = eventsSince(connected);
    check(n <= 19, "15 minutes: %u requests", (unsigned)n);
    check(dmn::g_shows == 1 && dmn::g_shown, "the picture stayed up all the time");
    for (int i = 0; i < 20; ++i) { mapKey(); advance(60000); dmn::g_keyMs = sim::g_ms; dmn::write(); hmi::setTop(hmi::kMain); advance(60000); }
    check(eventsSince(connected) <= 43, "20 MAP presses later: %u requests in all", (unsigned)eventsSince(connected));
    menuKey();
    staysOn(hmi::kMain, "MENU: iDrive's main menu, and it stays");
}

// Nothing works: the entry pressed by the driver does no harm, the log says it, BACK and MENU do what iDrive does.
void dead() {
    const uint64_t connected = bootAndConnect(hmi::kDead, hmi::kMedia);
    advance(60000);
    mapKey();
    advance(20000);
    opensEntry();
    advance(60000);
    check(eventsSince(connected) <= 60, "%u requests in all", (unsigned)eventsSince(connected));
    menuKey();
    staysOn(hmi::kMain, "MENU: iDrive's main menu, and it stays");
    std::string log;
    FILE* f = fopen((sim::root() + "/tmp/nbt-aad-app.log").c_str(), "r");
    char line[512];
    while (f && fgets(line, sizeof(line), f)) log += line;
    if (f) fclose(f);
    check(log.find("none of the 6 focus events") != std::string::npos, "the log says that nothing works");
}

// The phone is lost around the time a warning opens, state 13 never shown: the warning stays. Every 50 ms from 2.5 s before
// to 2.5 s after it; each try is a head unit of its own.
void warningAtTheExit() {
    int bad = 0, late = 0;
    for (int ms = -2500; ms <= 2500; ms += 50) {
        fflush(stdout);
        const pid_t pid = fork();
        if (pid == 0) {
            char sub[32];
            snprintf(sub, sizeof(sub), "/w%d", ms + 2500);
            sim::g_root += sub;
            mkdir(sim::g_root.c_str(), 0755);
            if (!freopen("/dev/null", "w", stdout)) _exit(2);
            bootAndConnect(hmi::kG31, hmi::kMedia);
            hmi::g_refuseUntilMs = sim::g_ms + 45000;
            advance(41000);
            mapKey();
            advance(5000);
            if (ms < 0) { dmn::g_act = false; advance((uint32_t)-ms); }
            const bool sent = eventsSince(sim::g_ms - 400, 50) != 0;   // already on its way when the warning opens
            hmi::carOpens(1577);
            if (ms >= 0) { advance((uint32_t)ms); dmn::g_act = false; }
            advance(8000);
            _exit(hmi::g_top == 1577 ? 0 : sent ? 3 : 1);
        }
        int st = 0;
        if (pid < 0 || waitpid(pid, &st, 0) != pid || !WIFEXITED(st)) ++bad;
        else if (WEXITSTATUS(st) == 3) ++late;
        else if (WEXITSTATUS(st)) { ++bad; printf("  at %d ms\n", ms); }
    }
    check(bad == 0, "the warning stays on screen (%d wrong; %d where our request was on its way before the warning)", bad, late);
}

// The state never came (requests refused for a while) and MAP left BMW's map under the picture: leaving Android Auto by
// the phone's exit icon or BACK held shows the main menu, not the map.
void exitOverTheMap() {
    bootAndConnect(hmi::kG31, hmi::kMedia);
    hmi::g_refuseUntilMs = sim::g_ms + 30000;
    advance(10000);
    mapKey();
    advance(19900);
    check(hmi::g_top == hmi::kMap, "set-up: BMW's map under the picture");
    advance(200);
    hmi::g_pending.clear();
    dmn::g_userExit = true;
    advance(2500);
    staysOn(hmi::kMain, "exit: iDrive's main menu, not the map");
}

// NBT_AA_HOLD_LADDER=0: as before, six requests and no more.
void switchedOff() {
    sim::mkparents(sim::root() + "/opt/aa/nbt-aad.env");
    FILE* f = fopen((sim::root() + "/opt/aa/nbt-aad.env").c_str(), "w");
    if (f) { fputs("NBT_AA_HOLD_LADDER=0\n", f); fclose(f); }
    const uint64_t connected = bootAndConnect(hmi::kG31, hmi::kMedia);
    advance(300000);
    check(hmi::g_top == hmi::kMedia, "iDrive stays on the Media/Radio list");
    check(eventsSince(connected, 53) == 3 && eventsSince(connected, 52) == 3, "three times 53, three times 52");
    mapKey();
    advance(20000);
    dmn::g_userExit = true;
    advance(3000);
    check(hmi::g_top == hmi::kMap, "the bug as reported: the map is there after Android Auto");
}

struct Scenario { const char* name; void (*run)(); };
const Scenario kScenarios[] = {
    { "starts on the Media/Radio list; MAP; out with MENU", &mediaList },
    { "starts on the map", &map },
    { "starts on the player", &player },
    { "starts on some other screen", &otherScreen },
    { "goes to the player by itself under the picture", &playerLater },
    { "a warning just as the phone is lost", &warningAtTheExit },
    { "starts on the main menu", &mainMenu },
    { "a car that takes every request", &lenient },
    { "MENU while the app still asks, from the Media/Radio list", &menuFromMediaList },
    { "MENU while the app still asks, from the main menu", &menuFromMainMenu },
    { "MENU while the app still asks, after MAP", &menuAfterMap },
    { "MENU, then on to BMW's map at once", &menuThenElsewhere },
    { "a call while the app still asks", &call },
    { "reverse while the app still asks", &reverse },
    { "park assist while the app still asks", &parkAssist },
    { "a Check Control message while the app still asks", &checkControl },
    { "another screen the car opens while the app still asks", &otherWarning },
    { "the same, during the automatic start's own requests", &earlyWarning },
    { "a run in which no request ever works", &dead },
    { "a car that refuses every request", &refusesAll },
    { "BMW's map under the picture, then the exit icon", &exitOverTheMap },
    { "switched off", &switchedOff },
};

int rmOne(const char* path, const struct stat*, int, struct FTW*) { return remove(path); }

void printAppLog() {
    std::string p = sim::root() + "/tmp/nbt-aad-app.log";
    FILE* f = fopen(p.c_str(), "r");
    if (!f) return;
    std::vector<std::string> lines;
    char line[512];
    while (fgets(line, sizeof(line), f)) lines.push_back(line);
    fclose(f);
    printf("  ---- the iDrive app's log (last lines) ----\n");
    for (size_t i = lines.size() > 70 ? lines.size() - 70 : 0; i < lines.size(); ++i) printf("  | %s", lines[i].c_str());
}

} // namespace t

int main(int argc, char** argv) {
    setvbuf(stdout, NULL, _IOLBF, 0);
    const size_t n = sizeof(t::kScenarios) / sizeof(t::kScenarios[0]);
    const std::string base = sim::root();
    int failed = 0;
    for (size_t k = 0; k < 2 * n; ++k) {                 // without and with "Show iDrive warnings"
        const size_t i = k % n;
        t::g_warnings = k >= n;
        if (argc > 1 && (size_t)atoi(argv[1]) != i + 1) continue;
        printf("[%u%s] %s\n", (unsigned)(i + 1), t::g_warnings ? " warnings on" : "", t::kScenarios[i].name);
        fflush(stdout);
        pid_t pid = fork();
        if (pid == 0) {
            char sub[32];
            snprintf(sub, sizeof(sub), "/s%u", (unsigned)(k + 1));
            sim::g_root = base + sub;                    // a head unit of its own
            mkdir(sim::g_root.c_str(), 0755);
            t::kScenarios[i].run();
            if (t::g_fail || argc > 2) t::printAppLog();
            fflush(stdout);
            _exit(t::g_fail ? 1 : 0);
        }
        int st = 0;
        if (pid < 0 || waitpid(pid, &st, 0) != pid || !WIFEXITED(st) || WEXITSTATUS(st) != 0) {
            ++failed;
            if (pid > 0 && WIFSIGNALED(st)) printf("  FAIL: the scenario crashed (signal %d)\n", WTERMSIG(st));
        }
    }
    nftw(base.c_str(), &t::rmOne, 16, FTW_DEPTH | FTW_PHYS);
    if (failed) {
        printf("test_hold_sim: %d scenario(s) FAILED\n", failed);
        return 1;
    }
    printf("test_hold_sim OK\n");
    return 0;
}
