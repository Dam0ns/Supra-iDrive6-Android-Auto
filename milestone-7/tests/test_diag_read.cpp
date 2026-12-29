// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// The read-only diagnostic probe (src/car/diag_read.hpp): what may be sent, the answers, and when it gives up. The car
// is a thread at the other end of a socket pair.
#undef NDEBUG
#include "../src/car/diag_read.hpp"
#include <assert.h>
#include <pthread.h>
#include <stdlib.h>
#include <string>
#include <vector>

using namespace diag;

// Every service and length to every address: only the two reads make a frame.
static void test_only_reads() {
    uint8_t out[16];
    int made = 0;
    for (int ecu = 0; ecu < 256; ++ecu)
        for (int sid = 0; sid < 256; ++sid)
            for (int n = 0; n <= 8; ++n) {
                const uint8_t uds[8] = {uint8_t(sid), 0xDA, 0x12, 0, 0, 0, 0, 0};
                const int size = build_read(ecu, uds, n, out);
                const bool read = (sid == 0x01 && n == 2 && ecu == 0x12) || (sid == 0x22 && n == 3 && (ecu == 0x12 || ecu == 0x18));
                assert(size == (read ? 8 + n : 0));
                made += size > 0;
            }
    assert(made == 3);
    const uint8_t oil[3] = {0x22, 0xDA, 0x12}, want[11] = {0, 0, 0, 5, 0, 1, 0xF4, 0x18, 0x22, 0xDA, 0x12};
    assert(build_read(Gearbox, oil, 3, out) == 11 && !memcmp(out, want, 11));
}

enum Mood { Normal, NoList, Hangup, OtherTester, GatewayRefuses, Mute, HalfFrame };
struct Car { int fd; Mood mood; std::vector<std::string> asked; };

static void put(int fd, int control, const std::string& body) {
    std::string f(6, '\0');
    f[3] = char(body.size());
    f[5] = char(control);
    f += body;
    assert(write(fd, f.data(), f.size()) == ssize_t(f.size()));
}
static std::string bytes(const char* hex) {
    std::string s;
    for (; hex[0] && hex[1]; hex += hex[2] == ' ' ? 3 : 2) s += char(strtol(std::string(hex, 2).c_str(), 0, 16));
    return s;
}
static void* car_main(void* arg) {
    Car& c = *static_cast<Car*>(arg);
    static const char* const kAnswers[][2] = {
        {"01 00", "41 00 08 00 00 01"}, {"01 20", "41 20 00 00 00 01"}, {"01 40", "41 40 04 00 00 11"},
        {"01 60", "41 60 00 00 01 51"}, {"01 80", "41 80 00 20 00 00"}, {"01 05", "41 05 7B"}, {"01 46", "41 46 2B"},
        {"01 5C", "41 5C 82"}, {"01 78", "41 78 03 0F A0 13 88 00 00 00 00"}, {"01 7A", "41 7A 01 00 7B 00 00 00 00"},
        {"01 7C", "41 7C 03 0F A0 19 64 00 00 00 00"}, {"01 8B", "41 8B 07 03 40 00 00 00 00"},
        {"22 DA 12", "62 DA 12 00 78"}};
    uint8_t f[64];
    for (;;) {
        if (recv(c.fd, f, 6, MSG_WAITALL) != 6) return 0;
        const int n = f[3];
        assert(!f[0] && !f[1] && !f[2] && !f[4] && n < 40 && recv(c.fd, f + 6, n, MSG_WAITALL) == n);
        if (f[5] == 0x13) { c.asked.push_back("alive"); continue; }
        assert(f[5] == 1 && f[6] == 0xF4);
        const std::string uds(reinterpret_cast<char*>(f) + 8, n - 2), from = std::string(1, char(f[7])) + '\xF4';
        c.asked.push_back(uds);
        put(c.fd, 2, std::string("\xF4", 1) + char(f[7]) + uds);   // the gateway's echo
        const int count = int(c.asked.size());
        if (c.mood == Mute) continue;
        if (c.mood == NoList) { put(c.fd, 1, from + "\x7F" + uds[0] + "\x11"); continue; }
        if (count == 3) {
            if (c.mood == Hangup) { shutdown(c.fd, SHUT_RDWR); return 0; }
            if (c.mood == OtherTester) { put(c.fd, 1, std::string("\x12\xF1", 2) + bytes("41 05 7B")); continue; }
            if (c.mood == GatewayRefuses) { put(c.fd, 0x40, ""); continue; }
            if (c.mood == HalfFrame) { assert(write(c.fd, "\0\0\0", 3) == 3); continue; }
            put(c.fd, 0x12, "");                                   // alive?
            put(c.fd, 1, from + bytes("7F 01 78"));                // still working
            put(c.fd, 1, from + bytes("41 20 FF FF FF FF"));       // a late answer to another read
        }
        for (size_t i = 0; i < sizeof(kAnswers) / sizeof(kAnswers[0]); ++i)
            if (uds == bytes(kAnswers[i][0])) put(c.fd, 1, from + bytes(kAnswers[i][1]));
    }
}

static int probe(Mood mood, std::string& text, std::vector<std::string>& asked, const volatile bool* stop = 0) {
    int fd[2];
    assert(!socketpair(AF_UNIX, SOCK_STREAM, 0, fd));
    Car car;
    car.fd = fd[1];
    car.mood = mood;
    pthread_t t;
    assert(!pthread_create(&t, 0, car_main, &car));
    FILE* out = tmpfile();
    assert(out);
    const Pace fast = {1, 60, 200};
    int rc;
    { Link link(fd[0]); rc = Probe(link, out, fast, stop).run(); }
    close(fd[0]);
    pthread_join(t, 0);
    close(fd[1]);
    text.clear();
    rewind(out);
    for (int c; (c = fgetc(out)) != EOF;) text += char(c);
    fclose(out);
    asked = car.asked;
    return rc;
}
static bool has(const std::string& t, const char* s) { return t.find(s) != std::string::npos; }

static void test_runs() {
    std::string t;
    std::vector<std::string> asked;
    assert(probe(Normal, t, asked) == 0);
    assert(has(t, "83 C") && has(t, "3 C") && has(t, "90 C") && has(t, "sensor 1: 360 C, 2: 610 C") && has(t, "1230 Pa"));
    assert(has(t, "regeneration RUNNING, type active, 25% to the next") && has(t, "= 72 C") && has(t, "done, 13 requests"));
    assert(asked.size() == 14);                                    // and one "alive"
    assert(probe(NoList, t, asked) == 0);                          // the list is refused: only the gearbox is still asked
    assert(asked.size() == 2 && has(t, "refused, code 11") && has(t, "not listed"));
    assert(probe(Mute, t, asked) == 0 && asked.size() == 2 && has(t, "no answer"));
    static const Mood kEnd[] = {Hangup, OtherTester, GatewayRefuses, HalfFrame};
    for (int i = 0; i < 4; ++i)
        assert(probe(kEnd[i], t, asked) == 1 && asked.size() == 3 && has(t, "ended early"));
    volatile bool stop = true;
    assert(probe(Normal, t, asked, &stop) == 1 && asked.empty() && has(t, "stopped by hand"));
}

static void test_values() {
    char s[64];
    const uint8_t map[4] = {0x80, 0, 0, 1}, short_one[2] = {1, 2};
    assert(pid_listed(map, 0x60, 0x61) && !pid_listed(map, 0x60, 0x62) && pid_listed(map, 0x60, 0x80) && !pid_listed(map, 0x60, 0x81));
    static const int kPids[] = {0x05, 0x78, 0x7A, 0x7C, 0x8B, 0x99};
    for (int i = 0; i < 6; ++i) { describe(kPids[i], short_one, 2, s, sizeof(s)); assert(!strcmp(s, "?")); }
    const uint8_t cold[1] = {0}, off[7] = {1, 0, 0, 0, 0, 0, 0}, none[7] = {0, 1, 0, 0, 0, 0, 0};
    describe(0x05, cold, 1, s, sizeof(s)); assert(!strcmp(s, "-40 C"));
    describe(0x8B, off, 7, s, sizeof(s)); assert(!strcmp(s, "regeneration off"));
    describe(0x8B, none, 7, s, sizeof(s)); assert(!strcmp(s, "no regeneration state"));
}

int main() {
    test_only_reads();
    test_values();
    test_runs();
    printf("diag_read: all passed\n");
    return 0;
}
