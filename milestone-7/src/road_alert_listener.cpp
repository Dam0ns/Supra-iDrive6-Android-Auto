// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#include "load_threads.hpp"
#include "road_alert_listener.hpp"
#include "cluster/video/bridge.hpp"
#include "../tools/pf_aa.hpp"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

namespace nbt {
namespace {

enum { Port = 41955, BufferSize = 1024, FilterTries = 3, FilterRetryS = 20, BindRetryS = 10 };
#ifdef NBT_HOST_TEST
enum { CloseAfterS = 2 };
#else
enum { CloseAfterS = 30 };
#endif
pthread_t g_thread;
bool g_running = false;
volatile bool g_stop = false;

int openPort() {
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return -1;
    fcntl(fd, F_SETFD, FD_CLOEXEC);   // helpers must not inherit it (tcp_server.cpp noInherit)
    fcntl(fd, F_SETFL, O_NONBLOCK);
    struct sockaddr_in at;
    memset(&at, 0, sizeof(at));
    at.sin_family = AF_INET;
    at.sin_addr.s_addr = htonl(INADDR_ANY);   // the Wi-Fi networks come and go
    at.sin_port = htons(Port);
    if (bind(fd, (struct sockaddr*)&at, sizeof(at)) == 0) return fd;
    const int e = errno;
    close(fd);
    errno = e;
    return -1;
}

// Everything that waits in the socket. The counters keep the log short: the first of a kind only.
void receive(int fd, unsigned& good, unsigned& bad) {
    for (int i = 0; i < 32; ++i) {
        char data[BufferSize];
        struct sockaddr_in from;
        memset(&from, 0, sizeof(from));
        socklen_t size = sizeof(from);
        const ssize_t n = recvfrom(fd, data, sizeof(data), 0, (struct sockaddr*)&from, &size);
        if (n < 0) return;
        const uint32_t ip = ntohl(from.sin_addr.s_addr);
        const bool known = roadAlertSender(ip);
        const bool ok = known && idriver_cluster_alert_packet(data, size_t(n));
        if (ok ? good++ == 0 : bad++ == 0)
            printf("[Alerts] first %s datagram from %u.%u.%u.%u, %d bytes%s\n", ok ? "good" : "refused", unsigned(ip >> 24),
                   unsigned(ip >> 16 & 255), unsigned(ip >> 8 & 255), unsigned(ip & 255), int(n),
                   known ? "" : ": not from the car's Wi-Fi");
    }
}

uint32_t seconds() {
    struct timespec t = {0, 0};
    clock_gettime(CLOCK_MONOTONIC, &t);
    return uint32_t(t.tv_sec);
}

void* loop(void*) {
    nbt::load::nameThread("road alerts");
    int fd = -1, filter_tries = 0;
    uint32_t next_try = seconds(), wanted_at = next_try;
    unsigned good = 0, bad = 0;
    const uint32_t started = next_try;
    bool leftover = pfaa::alertPortLeftOpen();   // the last nbt-aad crashed with the port open
    while (!g_stop) {
        const uint32_t now = seconds();
        const bool asked = idriver_cluster_alerts_wanted();
        if (asked) wanted_at = now;
        // The phone reconnecting or the player starting again is no reason to load the filter twice.
        const bool wanted = asked || (fd >= 0 && now - wanted_at < CloseAfterS);
        if (!wanted) {
            if (fd >= 0) {
                close(fd);
                fd = -1;
                pfaa::alertPort(false);
                printf("[Alerts] off (%u datagrams, %u refused)\n", good + bad, bad);
                next_try = now;
                leftover = false;
            }
            // Time for the alerts to come back first: they need the same rules.
            if (leftover && now - started >= CloseAfterS) {
                leftover = false;
                printf("[Alerts] the port was left open by the last run\n");
                pfaa::alertPort(false);
            }
            sleep(1);
            continue;
        }
        const bool due = int32_t(now - next_try) >= 0;
        if (fd < 0) {
            if (due) fd = openPort();
            if (fd < 0) {
                if (due) {
                    printf("[Alerts] cannot listen on UDP %d: %s\n", int(Port), strerror(errno));
                    next_try = now + BindRetryS;
                }
                sleep(1);
                continue;
            }
            good = bad = 0;
            filter_tries = FilterTries;
            printf("[Alerts] listening on UDP %d\n", int(Port));
        }
        if (filter_tries > 0 && due) {
            filter_tries = pfaa::alertPort(true) ? 0 : filter_tries - 1;
            next_try = now + FilterRetryS;
        }
        fd_set set;
        FD_ZERO(&set);
        FD_SET(fd, &set);
        struct timeval limit = {1, 0};
        if (select(fd + 1, &set, NULL, NULL, &limit) > 0) receive(fd, good, bad);
    }
    if (fd >= 0) {
        close(fd);
        pfaa::alertPort(false);
    }
    return NULL;
}

} // namespace

void roadAlertsStart() {
    if (g_running) return;
    g_stop = false;
    g_running = pthread_create(&g_thread, NULL, &loop, NULL) == 0;
}

void roadAlertsStop() {
    if (!g_running) return;
    g_stop = true;
    pthread_join(g_thread, NULL);
    g_running = false;
}

} // namespace nbt
