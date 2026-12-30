// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test for the log of a session's end: who ended it, and a send that failed on the way there. Until 2026-12-30 a
// reply that went out only in part left no trace, and the phone hanging up on it read as "closed by the phone".
#include <errno.h>
#include <sys/socket.h>
#include <unistd.h>

static volatile int g_failNext = 0;   // the next send() puts out half of its bytes, the one after that fails
static ssize_t scriptedSend(int fd, const void* p, size_t n, int flags) {
    if (g_failNext == 2) { g_failNext = 1; return ::send(fd, p, n / 2, flags); }
    if (g_failNext == 1) { g_failNext = 0; errno = ENOBUFS; return -1; }
    return ::send(fd, p, n, flags);
}
#include "stub_cryptor.hpp"
#define send scriptedSend
#include "aa_session.cpp"
#undef send
#include <assert.h>
#include <signal.h>
#include <stdlib.h>

using namespace nbt;

static const char* const kLog = "/tmp/nbt_session_end.log";

static std::string slurp() {
    fflush(stdout);
    std::string s;
    FILE* f = fopen(kLog, "rb");
    char b[4096];
    size_t n;
    while (f && (n = fread(b, 1, sizeof(b), f)) > 0) s.append(b, n);
    if (f) fclose(f);
    return s;
}

static bool waitFor(const char* text, size_t from) {
    for (int i = 0; i < 400; ++i) {
        if (slurp().find(text, from) != std::string::npos) return true;
        usleep(5000);
    }
    fprintf(stderr, "missing: %s\n%s\n", text, slurp().substr(from).c_str());
    return false;
}

static bool has(const char* text, size_t from) { return slurp().find(text, from) != std::string::npos; }

static int begin(AASession& s) {
    int sv[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0);
    assert(s.start(sv[0]));
    uint8_t b[12];
    assert(recv(sv[1], b, sizeof(b), MSG_WAITALL) == 12);   // the VersionRequest
    return sv[1];
}

static void ping(int fd) {
    const uint8_t p[8] = { 0, 3, 0, 4, 0, 0x0B, 8, 1 };
    assert(write(fd, p, sizeof(p)) == (ssize_t)sizeof(p));
}

int main() {
    signal(SIGPIPE, SIG_IGN);
    assert(freopen(kLog, "w", stdout));
    AASession s;

    // The phone hangs up on a reply that went out only in part: the log has the failed send and names the phone.
    size_t from = slurp().size();
    int phone = begin(s);
    ping(phone);
    uint8_t b[8];
    assert(recv(phone, b, sizeof(b), MSG_WAITALL) == 8);
    g_failNext = 2;
    ping(phone);
    assert(waitFor("SEND FAILED at +", from));
    assert(has("ch 0 flags 0x03 msg 0x000C, 4 of 8 bytes went out: ", from));
    assert(recv(phone, b, 4, MSG_WAITALL) == 4);   // closing with bytes unread would be a reset, not an end
    close(phone);
    assert(waitFor("SESSION ENDED BY THE PHONE: it closed the connection; after ", from));
    assert(waitFor("last 2 acks (by channel) and ping replies we sent:", from));
    assert(has(" ping FAILED;", from));
    assert(has("sends this session: 2, failed 1, ", from));
    assert(has("[Link] the last 1 s, second by second", from));
    s.stop("later");   // it had ended by itself: no second line, and not our doing
    assert(!has("later", from));

    // NBT_AA_PING_ENCRYPTED=1: the same reply in an encrypted frame (the stub leaves the text as it is).
    assert(setenv("NBT_AA_PING_ENCRYPTED", "1", 1) == 0);
    phone = begin(s);
    ping(phone);
    assert(recv(phone, b, sizeof(b), MSG_WAITALL) == 8);
    const uint8_t secret[8] = { 0, 0x0B, 0, 4, 0, 0x0C, 8, 1 };
    assert(memcmp(b, secret, sizeof(secret)) == 0);
    unsetenv("NBT_AA_PING_ENCRYPTED");
    s.stop("test");
    close(phone);

    // We end it: the reason we gave, and the send that our own shutdown broke off is no failure.
    from = slurp().size();
    phone = begin(s);
    s.stop("nbt-aad is quitting");
    assert(has("SESSION ENDED BY US: nbt-aad is quitting; after ", from));
    assert(!has("SEND FAILED", from));
    close(phone);

    // A new connection replaces a session that still runs.
    from = slurp().size();
    phone = begin(s);
    const int second = begin(s);
    assert(has("SESSION ENDED BY US: a new session starts; after ", from));
    close(phone);

    // The phone says goodbye.
    const uint8_t bye[8] = { 0, 3, 0, 4, 0, 0x0F, 8, 1 };
    assert(write(second, bye, sizeof(bye)) == (ssize_t)sizeof(bye));
    assert(waitFor("SESSION ENDED BY THE PHONE: it said goodbye; after ", from));
    s.stop();
    close(second);

    unlink(kLog);
    fprintf(stderr, "session end log: ok\n");
    return 0;
}
