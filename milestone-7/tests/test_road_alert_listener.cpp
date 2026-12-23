// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// The road alerts' UDP port (src/road_alert_listener.cpp) over loopback: open only while wanted, datagrams handed on
// whole, closed at the end. The HUD's side and the packet filter are stand-ins.
#undef NDEBUG
#include "road_alert_listener.hpp"
#include "cluster/video/bridge.hpp"
#include "../tools/pf_aa.hpp"
#include <arpa/inet.h>
#include <assert.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string>
#include <sys/socket.h>
#include <unistd.h>

static volatile bool g_wanted = false;
static volatile int g_packets = 0, g_opened = 0, g_closed = 0;
static std::string g_last;

extern "C" bool idriver_cluster_alerts_wanted() { return g_wanted; }
extern "C" bool idriver_cluster_alert_packet(const char* text, size_t size) {
    g_last.assign(text, size);
    __sync_fetch_and_add(&g_packets, 1);
    return true;
}
static bool g_left = false;
bool nbt::pfaa::alertPortLeftOpen() { return g_left; }
bool nbt::pfaa::alertPort(bool wanted) { ++(wanted ? g_opened : g_closed); return true; }

static bool portFree() {
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    struct sockaddr_in a = sockaddr_in();
    a.sin_family = AF_INET; a.sin_port = htons(41955); a.sin_addr.s_addr = htonl(INADDR_ANY);
    const bool ok = bind(fd, (struct sockaddr*)&a, sizeof(a)) == 0;
    close(fd);
    return ok;
}
static void send(const char* text) {
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    struct sockaddr_in a = sockaddr_in();
    a.sin_family = AF_INET; a.sin_port = htons(41955); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    sendto(fd, text, strlen(text), 0, (struct sockaddr*)&a, sizeof(a));
    close(fd);
}
#define WAIT(c) do { for (int i = 0; i < 100 && !(c); ++i) usleep(50000); assert(c); } while (0)

int main() {
    assert(nbt::roadAlertSender(0x7F000001) && nbt::roadAlertSender(0xAC10E064) && nbt::roadAlertSender(0xAC10DE64));
    assert(!nbt::roadAlertSender(0xAC10E164) && !nbt::roadAlertSender(0x08080808) && !nbt::roadAlertSender(0));
    if (!portFree()) { printf("[SKIP] UDP 41955 is in use here\n"); return 0; }
    nbt::roadAlertsStart();
    usleep(300000);
    assert(portFree() && !g_opened);        // off by default: no port
    g_wanted = true;
    WAIT(g_opened == 1 && !portFree());
    send("{\"v\":1}");
    WAIT(g_packets == 1);
    assert(g_last == "{\"v\":1}");
    g_wanted = false;
    WAIT(g_closed == 1 && portFree());
    g_wanted = true;
    WAIT(g_opened == 2);
    nbt::roadAlertsStop();
    assert(g_closed == 2 && portFree());
    // the last run crashed with the port open: closed once, although alerts are off now
    g_wanted = false;
    g_left = true;
    nbt::roadAlertsStart();
    WAIT(g_closed == 3);
    usleep(1500000);
    nbt::roadAlertsStop();
    assert(g_closed == 3 && g_opened == 2);
    printf("test_road_alert_listener: all passed\n");
    return 0;
}
