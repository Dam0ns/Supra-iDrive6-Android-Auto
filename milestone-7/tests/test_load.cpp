// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// load_meter.hpp, load_files.hpp and the test's host in load_host.hpp, with a shell script in the player's place.
#undef NDEBUG
#include <assert.h>
#include <string>
#include "load_host.hpp"
using namespace nbt::load;

static const uint64_t S = 1000000000ull;

static void test_percents() {
    Reading a, b;
    a.at_ns = 10 * S; b.at_ns = 20 * S;
    a.cpus = b.cpus = 2;
    a.idle_known = b.idle_known = true;
    a.idle_ns = 5 * S; b.idle_ns = 20 * S;                 // 15 of 20 core seconds idle
    assert(busyBetween(a, b) == 25);
    assert(busyBetween(b, a) == -1 && busyBetween(a, a) == -1);
    b.idle_ns = 26 * S;                                    // the clocks do not agree to the tick
    assert(busyBetween(a, b) == 0);
    b.idle_known = false;
    assert(busyBetween(a, b) == -1);
    assert(percentOf(S, 10 * S, 2) == 5 && percentOf(S, 0, 2) == -1 && percentOf(S, S, 0) == -1);

    const Usage before[] = {{7, S}, {8, 5 * S}, {9, 100}}, after[] = {{7, 2 * S}, {8, 5 * S}, {9, S / 2}, {12, 4 * S}, {8, 0}};
    std::vector<Share> s = sharesBetween(std::vector<Usage>(before, before + 3), std::vector<Usage>(after, after + 4), 10 * S, 2);
    assert(s.size() == 4 && s[0].id == 12 && s[0].pct == 20 && s[1].id == 7 && s[1].pct == 5 && s[3].id == 8 && s[3].pct == 0);
    s = sharesBetween(std::vector<Usage>(after, after + 1), std::vector<Usage>(before, before + 1), 10 * S, 1);
    assert(s[0].pct == 10);                                // the number was used again: a new process
}

struct Names {
    bool operator()(int id, char* out, size_t size) { snprintf(out, size, "p%d", id); return id != 7; }
};
static void test_text() {
    const Share s[] = {{12, 20}, {7, 5}, {9, 2.46}, {8, 0.01}};
    const std::vector<Share> v(s, s + 4);
    Names names;
    char t[64];
    sharesText(v, names, 5, t, sizeof(t));
    assert(!strcmp(t, "p12 20.0 %, p9 2.5 %"));
    sharesText(v, names, 1, t, sizeof(t));
    assert(!strcmp(t, "p12 20.0 %"));
    sharesText(v, names, 5, t, 16);                        // the second does not fit: left out whole
    assert(!strcmp(t, "p12 20.0 %"));
    sharesText(std::vector<Share>(), names, 5, t, sizeof(t));
    assert(!strcmp(t, "none"));
    baseName("/opt/aa/kombi-player\n", t, sizeof(t));
    assert(!strcmp(t, "kombi-player"));
    baseName("procnto-smp", t, 5);
    assert(!strcmp(t, "proc"));
    baseName("", t, 5);
    assert(!t[0]);

    Minute m;
    assert(m.most() == -1 && m.least_mb() == -1);
    m.add(40, 300); m.add(70, 280); m.add(-1, -1); m.add(10, 290);
    assert(m.most() == 70 && m.least_mb() == 280);

    LoadRow r;
    assert(loadRowParse("182|turn|HUD: strzalka|HUD: maneuver\n", r) && r.pct100 == 182 && !strcmp(r.pl, "HUD: strzalka") && !strcmp(r.en, "HUD: maneuver"));
    assert(!loadRowParse("", r) && !loadRowParse("x|a|b|c", r) && !loadRowParse("5|a|b", r));
    for (int i = 0; i < LoadStates; ++i) assert(loadStateParse((std::string(loadStateName(i)) + "\n").c_str()) == i);
    assert(loadStateParse("") == LoadIdle && loadStateParse("what") == LoadIdle);

    nameThread(3, "a"); nameThread(4, "b"); nameThread(3, "c");
    const ThreadNames n = copyThreadNames();
    assert(n.count == 2 && !strcmp(n.entry[0].name, "c"));
    for (int i = 0; i < 100; ++i) nameThread(100 + i, "x");
    assert(copyThreadNames().count == ThreadNames::Max);
}

static std::string state() {
    char t[32] = "";
    if (FILE* f = fopen(kLoadState, "r")) { t[fread(t, 1, sizeof(t) - 1, f)] = 0; fclose(f); }
    return t;
}
static std::string script(const char* body) {
    static int n = 0;
    char path[64];
    snprintf(path, sizeof(path), "/tmp/test_load_%ld_%d.sh", (long)getpid(), n++);
    FILE* f = fopen(path, "w");
    fprintf(f, "#!/bin/sh\n[ \"$1\" = --load-test ] || exit 9\n%s\n", body);
    fclose(f);
    chmod(path, 0755);
    return path;
}
static void ask() { fclose(fopen(kLoadRequest, "w")); }
static void until_over(LoadTestRun& t, const std::string& p, bool stands, uint32_t now, uint32_t step) {
    for (int i = 0; i < 200 && t.running(); ++i) { t.tick(p.c_str(), "/tmp/test_load_result", stands, 500, now += step); usleep(20000); }
    assert(!t.running());
}
static void test_run() {
    unlink(kLoadState);
    LoadTestRun t;
    const std::string good = script("echo working; echo \"$2\" > \"$2\"; exit 0"), bad = script("exit 3"),
                      ends = script("trap 'exit 4' TERM; while :; do sleep 0.02; done"), deaf = script("trap '' TERM; echo x > /tmp/aa-load-test.png; while :; do sleep 0.02; done");
    t.tick(good.c_str(), "/tmp/test_load_result", true, 500, 1000);
    assert(!t.running() && t.pid() == -1 && state().empty());               // nobody asked
    ask();
    t.tick(good.c_str(), "/tmp/test_load_result", false, 500, 1000);
    assert(!t.running() && state() == "not-parked\n" && access(kLoadRequest, F_OK));
    ask();
    t.tick(good.c_str(), "/tmp/test_load_result", true, 20, 1000);
    assert(!t.running() && state() == "failed\n");         // little memory
    ask();
    t.tick("/nothing/here", "/tmp/test_load_result", true, 500, 1000);
    until_over(t, good, true, 1000, 1);
    assert(state() == "failed\n");
    ask();
    t.tick(good.c_str(), "/tmp/test_load_result", true, -1, 1000);
    assert(state() == "running\n" || !t.running());
    until_over(t, good, true, 1000, 1);
    assert(state() == "done\n" && !access("/tmp/test_load_result", F_OK));
    ask();
    t.tick(bad.c_str(), "/tmp/test_load_result", true, 500, 1000);
    until_over(t, bad, true, 1000, 1);
    assert(state() == "failed\n");
    ask();                                                 // the car leaves P
    t.tick(ends.c_str(), "/tmp/test_load_result", true, 500, 1000);
    usleep(200000);
    until_over(t, ends, false, 1000, 1);
    assert(state() == "stopped\n");
    ask();                                                 // too long, and it does not listen
    t.tick(deaf.c_str(), "/tmp/test_load_result", true, 500, 1000);
    usleep(200000);
    assert(t.pid() > 0 && !access(kLoadPicture, F_OK));
    ask();                                                 // a second request while it runs changes nothing
    until_over(t, deaf, true, 1000 + LoadTestRun::GiveUpMs, 1000);
    assert(state() == "failed\n" && access(kLoadRequest, F_OK) && access(kLoadPicture, F_OK) && t.pid() == -1);
    ask();                                                 // nbt-aad ends
    t.tick(deaf.c_str(), "/tmp/test_load_result", true, 500, 1000);
    usleep(200000);
    assert(!access(kLoadPicture, F_OK));
    t.stop();
    assert(!t.running() && state() == "stopped\n" && access(kLoadPicture, F_OK));
    unlink(good.c_str()); unlink(bad.c_str()); unlink(ends.c_str()); unlink(deaf.c_str());
    unlink("/tmp/test_load_result");
    unlink(kLoadState);
}
static void test_size() {
    const char* const path = "/tmp/test_load_size";
    int error = 0;
    unlink(path);
    assert(sizeMb(path, error) == -1 && error == ENOENT);
    const int f = open(path, O_RDWR | O_CREAT | O_TRUNC, 0600);
    assert(f >= 0 && !ftruncate(f, off_t(3) << 30));        // more than a signed 32-bit size holds
    close(f);
    assert(sizeMb(path, error) == 3072 && error == 0);
    unlink(path);
}
static bool parked() { return true; }
static void test_thread() {
    LoadHost h;
    h.start(&parked);
    usleep(300000);
    h.stop();
    h.stop();
}

int main() {
    test_percents();
    test_text();
    test_run();
    test_size();
    test_thread();
    printf("ok\n");
    return 0;
}
