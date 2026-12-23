// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef CAR_CAR_DATA_FILES_HPP
#define CAR_CAR_DATA_FILES_HPP

// The small files between nbt-aad, the car data reader and the iDrive menu. The ones that are written over and over live in
// /tmp, a RAM disk on the head unit, and are written under another name and renamed, so a reader sees the old or the new
// text and never half of one. (/dev/shmem would not do: QNX has no rename() there.)
//   /tmp/aa-car-permit        nbt-aad -> reader, every 2 s   v=1 seq=N ask=0|1 park=0|1 drive=N warm=C
//   /tmp/aa-car-status        reader -> HUD (car_status.hpp)
//   /tmp/aa-car-data-status   reader -> menu                 v=1 seq=N state=S requests=N
// The settings, in the data dir, change only when somebody presses something. All of them are looked at once a second:
//   car-data (exists = on), car-no-gearbox (exists = the gearbox is left alone), car-rate (slow | normal | fast),
//   car-log (exists = every message in the log), car-probe.request (the menu makes it, the reader takes it away)

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

namespace nbt {
namespace car {

const char* const kCarPermitFile = "/tmp/aa-car-permit";
const char* const kCarDataStateFile = "/tmp/aa-car-data-status";
const char* const kCarDataFlag = "car-data";
const char* const kCarNoGearboxFlag = "car-no-gearbox";
const char* const kCarRateFile = "car-rate";
const char* const kCarLogFlag = "car-log";
const char* const kCarProbeRequest = "car-probe.request";
const char* const kCarDataProgram = "car-data-reader";      // not "car-data": a flag may also lie beside the programs
const uint32_t kPermitStaleMs = 7000;

// True when files in dir go to RAM: what it really is must not be the unit's flash or a USB stick.
inline bool inRam(const char* dir) {
    char real[PATH_MAX + 1];
    if (!realpath(dir, real)) return false;
    return !strcmp(real, "/tmp") || !strncmp(real, "/fs/ram", 7);
}

inline bool replaceFile(const char* path, const char* text, size_t n) {
    char next[128];
    if (snprintf(next, sizeof(next), "%s.tmp", path) >= int(sizeof(next))) return false;
    const int fd = open(next, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) return false;
    const bool ok = write(fd, text, n) == ssize_t(n);
    if ((close(fd) == 0) && ok && rename(next, path) == 0) return true;
    unlink(next);
    return false;
}

struct PermitText { unsigned seq, drive; int ask, park, warm; };
inline int printPermit(char* out, size_t size, const PermitText& p) {
    return snprintf(out, size, "v=1 seq=%u ask=%d park=%d drive=%u warm=%d\n", p.seq, p.ask, p.park, p.drive, p.warm);
}
inline bool readPermit(const char* path, PermitText& p) {
    char t[128];
    const int fd = open(path, O_RDONLY | O_NONBLOCK);
    if (fd < 0) return false;
    const ssize_t n = read(fd, t, sizeof(t) - 1);
    close(fd);
    if (n <= 0) return false;
    t[n] = 0;
    return sscanf(t, "v=1 seq=%u ask=%d park=%d drive=%u warm=%d", &p.seq, &p.ask, &p.park, &p.drive, &p.warm) == 5;
}

// Whether nbt-aad is still there, by the permit's count: one that stands still says no.
class PermitWatch {
public:
    PermitWatch() : seen_(false), alive_(false), seq_(0), at_(0) {}
    bool fresh(bool have, unsigned seq, uint32_t now) {
        if (!have) { seen_ = alive_ = false; return false; }
        if (seen_ && seq != seq_) { alive_ = true; at_ = now; }
        seen_ = true;
        seq_ = seq;
        if (alive_ && uint32_t(now - at_) >= kPermitStaleMs) alive_ = false;
        return alive_;
    }
private:
    bool seen_, alive_;
    unsigned seq_;
    uint32_t at_;
};

// Takes the menu's request away. True when it was made just now: one that lay there longer is not carried out.
inline bool takeProbeRequest(const char* path) {
    struct stat st;
    if (stat(path, &st) != 0) return false;
    if (unlink(path) != 0) return false;                             // it could never be taken away: not again and again
    const time_t now = time(NULL);
    return st.st_mtime <= now && now - st.st_mtime <= 10;
}

} // namespace car
} // namespace nbt

#endif
