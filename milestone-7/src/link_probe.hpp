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
#include <dlfcn.h>
#include <fcntl.h>
#include <net/if_dl.h>
#include <netinet/in_systm.h>
#include <netinet/ip.h>
#include <netinet/tcp_timer.h>
#include <netinet/tcp_var.h>
#include <nlist.h>
#include <sys/ioctl.h>
#include <sys/param.h>
#include <sys/sockio.h>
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
struct TcpCounts { uint32_t timeouts, resent, persist, dup_acks; };

// Read the way netstat reads them (kvm_* in libsocket; this stack has no sysctl for them). Looked up by name: a radio
// without them must not keep nbt-aad from starting. One thread only. False = not known, and not asked again.
inline bool tcpCounts(TcpCounts* out) {
#ifdef __QNXNTO__
    typedef void* (*Open)(const char*, const char*, const char*, int, char*);
    typedef int (*List)(void*, struct nlist*);
    typedef ssize_t (*Read)(void*, unsigned long, void*, size_t);
    static Read read_fn = NULL;
    static void* kd = NULL;
    static unsigned long where = 0;
    static bool asked = false;
    if (!asked) {
        asked = true;
        Open open_fn = NULL;
        List list_fn = NULL;
        *(void**)&open_fn = dlsym(RTLD_DEFAULT, "kvm_openfiles");
        *(void**)&list_fn = dlsym(RTLD_DEFAULT, "kvm_nlist");
        *(void**)&read_fn = dlsym(RTLD_DEFAULT, "kvm_read");
        static char name[] = "_tcpstat", none[] = "";
        struct nlist nl[2];
        memset(nl, 0, sizeof(nl));
        nl[0].n_name = name;
        nl[1].n_name = none;
        char err[2048];
        if (open_fn && list_fn && read_fn) kd = open_fn(NULL, NULL, NULL, O_RDONLY, err);
        if (kd && list_fn(kd, nl) >= 0) where = nl[0].n_value;
        printf("[Link] TCP counters: %s\n", where ? "read every second" : "not known on this head unit");
    }
    struct tcpstat s;
    if (!where) return false;
    if (read_fn(kd, where, &s, sizeof(s)) != (ssize_t)sizeof(s)) {
        where = 0;
        printf("[Link] TCP counters: reading failed, not asked again\n");
        return false;
    }
    out->timeouts = (uint32_t)s.tcps_rexmttimeo;
    out->resent = (uint32_t)s.tcps_sndrexmitpack;
    out->persist = (uint32_t)s.tcps_persisttimeo;
    out->dup_acks = (uint32_t)s.tcps_rcvdupack;
    return true;
#else
    (void)out;
    return false;
#endif
}

// A line for every second in which something was resent or a retransmit timer ran out.
class TcpNotes {
public:
    TcpNotes() : have_(false), lines_(0) {}
    void sample(const TcpCounts& c) {
        if (have_ && (c.timeouts != last_.timeouts || c.resent != last_.resent || c.persist != last_.persist) &&
            ++lines_ <= 1000)
            printf("[Link] TCP in the last second: %u retransmit timeouts, %u resent, %u duplicate acks, %u persist (since "
                   "the radio started: %u, %u, %u, %u)\n", (unsigned)(c.timeouts - last_.timeouts),
                   (unsigned)(c.resent - last_.resent), (unsigned)(c.dup_acks - last_.dup_acks),
                   (unsigned)(c.persist - last_.persist), (unsigned)c.timeouts, (unsigned)c.resent, (unsigned)c.dup_acks,
                   (unsigned)c.persist);
        last_ = c;
        have_ = true;
    }

private:
    bool have_;
    uint32_t lines_;
    TcpCounts last_;
};

// The stack's own settings, read only. -1 = not known.
inline int tcpSetting(const char* name) {
#ifdef __QNXNTO__
    typedef int (*Get)(const char*, void*, size_t*, void*, size_t);
    Get get = NULL;
    *(void**)&get = dlsym(RTLD_DEFAULT, "sysctlbyname");
    int v = 0;
    size_t len = sizeof(v);
    return get && get(name, &v, &len, NULL, 0) == 0 && len == sizeof(v) ? v : -1;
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
    static TcpNotes tcp;
    TcpCounts t;
    if (tcpCounts(&t)) tcp.sample(t);
}

} // namespace nbt

#endif // LINK_PROBE_HPP
