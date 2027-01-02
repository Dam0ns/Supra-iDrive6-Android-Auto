// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Reads the network interface of the Android Auto link for link_recorder.hpp. Asks only the network stack; nothing is sent.
#ifndef LINK_PROBE_HPP
#define LINK_PROBE_HPP

#include <arpa/inet.h>
#include <errno.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <string>
#include <sys/socket.h>
#include <netinet/tcp.h>
#ifdef __QNXNTO__
#include <net/if_dl.h>
#include <netinet/in_systm.h>
#include <netinet/ip.h>
#include <netinet/tcp_timer.h>
#include <netinet/tcp_var.h>
#include <sys/ioctl.h>
#include <sys/param.h>
#include <sys/sockio.h>
#include <sys/sysctl.h>
#endif
#include "link_recorder.hpp"

namespace nbt {

// The interface that has the local address of this connection; "" = none (the USB bridge's socket pair).
inline std::string linkInterface(int fd) {
    std::string name;
    struct sockaddr_in local;   // another family's address is cut to this size, and its family still read
    socklen_t len = sizeof(local);
    memset(&local, 0, sizeof(local));
    if (getsockname(fd, (struct sockaddr*)&local, &len) != 0 || local.sin_family != AF_INET) return name;
    const uint32_t ip = local.sin_addr.s_addr;
    struct ifaddrs* all = NULL;
    if (getifaddrs(&all) != 0) return name;
    for (const struct ifaddrs* p = all; p && name.empty(); p = p->ifa_next)
        if (p->ifa_addr && p->ifa_name && p->ifa_addr->sa_family == AF_INET &&
            ((const struct sockaddr_in*)p->ifa_addr)->sin_addr.s_addr == ip) name = p->ifa_name;
    freeifaddrs(all);
    return name;
}

inline bool linkCounters(const char* ifname, WifiNotes::Counters* out) {
#ifdef __QNXNTO__
    bool found = false;
    struct ifaddrs* all = NULL;
    if (getifaddrs(&all) != 0) return false;
    for (const struct ifaddrs* p = all; p && !found; p = p->ifa_next) {
        if (!p->ifa_addr || !p->ifa_name || !p->ifa_data || p->ifa_addr->sa_family != AF_LINK || strcmp(p->ifa_name, ifname)) continue;
        const struct if_data* const d = (const struct if_data*)p->ifa_data;
        out->in_packets = (uint32_t)d->ifi_ipackets;
        out->in_errors = (uint32_t)d->ifi_ierrors;
        out->in_drops = (uint32_t)d->ifi_iqdrops;
        out->out_packets = (uint32_t)d->ifi_opackets;
        out->out_errors = (uint32_t)d->ifi_oerrors;
        out->collisions = (uint32_t)d->ifi_collisions;
        found = true;
    }
    freeifaddrs(all);
    return found;
#else
    (void)ifname;
    (void)out;
    return false;
#endif
}

// What we sent and the phone's TCP has not acknowledged; -1 = not known.
inline int unackedBytes(int fd) {
#ifdef __QNXNTO__
    int n = 0;
    return ioctl(fd, FIONWRITE, &n) == 0 ? n : -1;
#else
    (void)fd;
    return -1;
#endif
}

// The head unit's TCP counters, of all its connections together.
struct TcpCounts { bool known; uint32_t timeouts, resent, persist, dup_acks, no_buffer; };
inline TcpCounts tcpCounts() {
    TcpCounts c = { false, 0, 0, 0, 0, 0 };
#ifdef __QNXNTO__
    struct tcpstat s;
    size_t len = sizeof(s);
    if (sysctlbyname("net.inet.tcp.stats", &s, &len, NULL, 0) != 0 || len != sizeof(s)) return c;
    c.known = true;
    c.timeouts = (uint32_t)s.tcps_rexmttimeo;
    c.resent = (uint32_t)s.tcps_sndrexmitpack;
    c.persist = (uint32_t)s.tcps_persisttimeo;
    c.dup_acks = (uint32_t)s.tcps_rcvdupack;
    c.no_buffer = (uint32_t)s.tcps_selfquench;
#endif
    return c;
}

// The stack's own settings, read only. -1 = not known.
inline int tcpSetting(const char* name) {
#ifdef __QNXNTO__
    int v = 0;
    size_t len = sizeof(v);
    return sysctlbyname(name, &v, &len, NULL, 0) == 0 && len == sizeof(v) ? v : -1;
#else
    (void)name;
    return -1;
#endif
}

// Small segments on the way to the phone, for this connection only. With selective acknowledgements this TCP (NetBSD 4's)
// resends a lost packet at once only when more than three full segments (about 4.3 KB) behind it have arrived. We send
// some 3 KB of small acks a second, so that point is never reached before the retransmit timer: 1 s, then 2 s and 4 s
// more if the resent packet is lost too, while the phone hears nothing and closes after about 8 s. With segments of 256
// bytes the point is reached after 0.3 s, and a resent packet is as small as the ones that get through.
// NBT_AA_MAXSEG, 0 = leave it alone.
inline void limitSegments(int fd, int bytes) {
    int before = 0, after = 0, err = 0;
    socklen_t len = sizeof(before);
    if (getsockopt(fd, IPPROTO_TCP, TCP_MAXSEG, &before, &len) != 0) return;   // no TCP (the USB bridge's socket pair)
    if (bytes > 0 && bytes < before && setsockopt(fd, IPPROTO_TCP, TCP_MAXSEG, &bytes, sizeof(bytes)) != 0) err = errno;
    len = sizeof(after);
    if (getsockopt(fd, IPPROTO_TCP, TCP_MAXSEG, &after, &len) != 0) after = -1;
    printf("[Feature] tcp_maxseg=%d, was %d%s%s (NBT_AA_MAXSEG); the stack: sack %d, timestamps %d, send queue %d\n", after,
           before, err ? ", refused: " : "", err ? strerror(err) : "", tcpSetting("net.inet.tcp.sack.enable"),
           tcpSetting("net.inet.tcp.timestamps"), tcpSetting("net.inet.tcp.sendspace"));
}

// About once a second, on a thread of low priority.
inline void linkTick() {
    char ifname[16];
    WifiNotes::Counters c = {0, 0, 0, 0, 0, 0};
    const uint32_t now = linkMs();
    if (wifiNotes().sampleDue(now, ifname, sizeof(ifname)) && linkCounters(ifname, &c)) wifiNotes().sample(now, c);
    wifiNotes().tick(now);
}

} // namespace nbt

#endif // LINK_PROBE_HPP
