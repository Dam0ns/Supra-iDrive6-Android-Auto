// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Reads the head unit's CPU counters and memory (QNX 6.5). A short reading is a handful of kernel calls; a full one goes
// through /proc's names and asks for each process's CPU time, about 200 small kernel calls. No program is started
// (pidin, hogs) and nothing is changed or stopped. Elsewhere (host tests) every reading says "not known".
//   idle          the CPU time of process 1's idle threads: thread 1 of CPU 0, thread 2 of CPU 1, ...
//   free memory   the size of /proc
//   total         the "ram" entries of the system page
#pragma once
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "load_meter.hpp"
#include "load_threads.hpp"
#ifdef __QNXNTO__
#include <devctl.h>
#include <dirent.h>
#include <sys/mman.h>
#include <sys/neutrino.h>
#include <sys/procfs.h>
#include <sys/syspage.h>
#endif

namespace nbt {
namespace load {

inline uint64_t clockNs(clockid_t id) {
    timespec t;
    if (clock_gettime(id, &t)) return 0;
    return uint64_t(t.tv_sec) * 1000000000ull + uint64_t(t.tv_nsec);
}

// The size of a file in MB; -1 = not known, error says why (errno). stat64: the 32-bit off_t of plain stat() cannot hold
// 2 GB or more. Unguarded on purpose: QNX's headers offer it with our -D_QNX_SOURCE, and a build without it should fail.
inline int sizeMb(const char* path, int& error) {
    struct stat64 st;
    if (stat64(path, &st)) { error = errno; return -1; }
    error = 0;
    return int(uint64_t(st.st_size) >> 20);
}

#ifdef __QNXNTO__
// CPU time of a process (tid 0) or of one of its threads. False: it is gone.
inline bool cpuTime(int pid, int tid, uint64_t& ns) {
    const int id = ClockId(pid, tid);
    timespec t;
    if (id == -1 || clock_gettime(clockid_t(id), &t)) return false;
    ns = uint64_t(t.tv_sec) * 1000000000ull + uint64_t(t.tv_nsec);
    return true;
}
inline int totalMemoryMb() {
    const struct asinfo_entry* const as = SYSPAGE_ENTRY(asinfo);
    const char* const names = SYSPAGE_ENTRY(strings)->data;
    const unsigned n = _syspage_ptr->asinfo.entry_size / sizeof(*as);
    uint64_t sum = 0;
    for (unsigned i = 0; i < n; ++i)
        if (!strcmp(names + as[i].name, "ram")) sum += as[i].end - as[i].start + 1;
    return sum ? int(sum >> 20) : -1;
}
#endif

inline Reading readLoad(bool full, const ThreadNames& threads) {
    Reading r;
    r.at_ns = clockNs(CLOCK_MONOTONIC);
#ifdef __QNXNTO__
    r.cpus = _syspage_ptr->num_cpu;
    r.idle_known = r.cpus > 0;
    for (unsigned i = 0; i < r.cpus; ++i) {
        uint64_t ns = 0;
        if (cpuTime(1, int(i) + 1, ns)) r.idle_ns += ns;
        else r.idle_known = false;
    }
    r.free_mb = sizeMb("/proc", r.free_error);           // the free memory
    static const int total = totalMemoryMb();
    r.total_mb = total;
    if (!full) return r;
    if (DIR* d = opendir("/proc")) {
        while (struct dirent* e = readdir(d)) {
            char* end = 0;
            const long pid = strtol(e->d_name, &end, 10);
            Usage u = {int(pid), 0};
            if (pid > 1 && end && !*end && cpuTime(int(pid), 0, u.ns)) r.process.push_back(u);
        }
        closedir(d);
    }
    for (int i = 0; i < threads.count; ++i) {
        Usage u = {threads.entry[i].tid, 0};
        if (cpuTime(int(getpid()), u.id, u.ns)) r.thread.push_back(u);
    }
#else
    (void)full;
    (void)threads;
#endif
    return r;
}

// The program behind a process, "" = not known.
inline void processName(int pid, char* out, size_t size) {
    char path[64], text[512];
    out[0] = 0;
    snprintf(path, sizeof(path), "/proc/%d/exefile", pid);
    const int fd = open(path, O_RDONLY);
    if (fd < 0) return;
    const ssize_t n = read(fd, text, sizeof(text) - 1);
    close(fd);
    if (n <= 0) return;
    text[n] = 0;
    baseName(text, out, size);
}

// The memory a process has taken for its data (heap and the like, not its code or its threads' stacks), MB; -1 = not known.
inline double processMemoryMb(int pid) {
#ifdef __QNXNTO__
    char path[64];
    snprintf(path, sizeof(path), "/proc/%d/as", pid);
    const int fd = open(path, O_RDONLY);
    if (fd < 0) return -1;
    int n = 0;
    double mb = -1;
    if (devctl(fd, DCMD_PROC_MAPINFO, 0, 0, &n) == 0 && n > 0 && n < 20000) {
        n += 16;                                 // some more may come meanwhile
        const size_t size = size_t(n) * sizeof(procfs_mapinfo);
        procfs_mapinfo* const m = static_cast<procfs_mapinfo*>(malloc(size));
        int got = 0;
        if (m && devctl(fd, DCMD_PROC_MAPINFO, m, size, &got) == 0) {
            uint64_t sum = 0;
            for (int i = 0; i < got && i < n; ++i)
                if ((m[i].flags & MAP_ANON) && !(m[i].flags & (MAP_STACK | MAP_ELF))) sum += m[i].size;
            mb = double(sum) / 1048576.0;
        }
        free(m);
    }
    close(fd);
    return mb;
#else
    (void)pid;
    return -1;
#endif
}

} // namespace load
} // namespace nbt
