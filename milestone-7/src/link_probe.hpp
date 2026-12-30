// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Reads the network interface of the Android Auto link for link_recorder.hpp. Asks only the network stack; nothing is sent.
#ifndef LINK_PROBE_HPP
#define LINK_PROBE_HPP

#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <string>
#include <sys/socket.h>
#ifdef __QNXNTO__
#include <net/if_dl.h>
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
