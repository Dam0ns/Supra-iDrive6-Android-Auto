// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Raw map pictures saved while driving (frames = on in hud-vector.conf, off by default): nbt-aad asks the player for
// one (raw_frame_dump.hpp) and moves it to aa-frames/ on the USB stick the logs go to (usb_log.hpp). Its own thread
// in nbt-aad, so a slow or pulled stick holds up neither the map nor the phone.
#pragma once
#include <dirent.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include "raw_frame_dump.hpp"
#include "usb_log.hpp"

namespace aa_cluster {

enum {
    FrameSettleMs = 1500,      // after a new step: the banner has changed by then
    FrameMinGapMs = 3000,
    FramePeriodMs = 60000,
    FrameNearM = 200,          // once per step within this distance
    FrameRetryMs = 15000,      // after a failure
    FrameWaitMs = 5000,        // for the player's picture
    FrameMaxFiles = 300        // in the folder, about 1.2 MB each
};

// What the route shows now.
struct FrameInput {
    bool route;                // an Android Auto route is up and the phone's map is the picture
    uint32_t step_seq;         // changes with every new step (nav_msg.hpp)
    int type;                  // Maneuver TYPE_*
    int32_t metres;            // to the maneuver, -1 = not known
    char line[64];             // nav_debug_line: the raw fields, without the road name
};

// When to take a picture: after a new step, once close to it, and every minute.
class FrameSchedule {
    bool any_step_, step_due_, near_done_, taken_;
    uint32_t seq_, changed_, last_;
public:
    FrameSchedule() : any_step_(false), step_due_(false), near_done_(false), taken_(false), seq_(0), changed_(0), last_(0) {}
    // "step", "near", "time", or 0 for nothing now. A reason given counts as done.
    const char* due(const FrameInput& in, uint32_t now) {
        if (!in.route) { any_step_ = false; return 0; }
        if (!any_step_ || in.step_seq != seq_) {
            any_step_ = step_due_ = true;
            near_done_ = false;
            seq_ = in.step_seq;
            changed_ = now;
        }
        if (uint32_t(now - changed_) < FrameSettleMs || (taken_ && uint32_t(now - last_) < FrameMinGapMs)) return 0;
        const bool near = in.metres >= 0 && in.metres <= FrameNearM;
        const char* reason = step_due_ ? "step" : near && !near_done_ ? "near"
                           : uint32_t(now - last_) >= FramePeriodMs ? "time" : 0;
        if (!reason) return 0;
        step_due_ = false;
        if (near) near_done_ = true;
        taken_ = true;
        last_ = now;
        return reason;
    }
};

// The number of pictures in dir and the highest number used ("0012-t34-near.png" is 12).
inline void frame_count(const char* dir, unsigned& files, unsigned& highest) {
    files = highest = 0;
    DIR* d = opendir(dir);
    if (!d) return;
    while (struct dirent* e = readdir(d)) {
        const size_t n = strlen(e->d_name);
        if (n < 5 || strcmp(e->d_name + n - 4, ".png")) continue;
        ++files;
        const unsigned number = unsigned(strtoul(e->d_name, 0, 10));
        if (number > highest) highest = number;
    }
    closedir(d);
}

// Asks the player for a picture and waits until AA_RAW_FRAME_PNG is complete (its size is known).
inline bool frame_request() {
    unlink(AA_RAW_FRAME_PNG);
    const int fd = ::open(AA_RAW_FRAME_REQUEST, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) return false;
    ::close(fd);
    for (unsigned waited = 0; waited < FrameWaitMs; waited += 50) {
        struct stat st;
        if (!stat(AA_RAW_FRAME_PNG, &st) && uint32_t(st.st_size) == nbt::png::fileSize(800, 480)) return true;
        usleep(50000);
    }
    unlink(AA_RAW_FRAME_REQUEST);   // nobody took it
    return false;
}

// Under a temporary name first: a .png on the stick is always complete.
inline bool frame_copy(const char* from, const char* to) {
    char part[256];
    snprintf(part, sizeof(part), "%s.part", to);
    const int in = ::open(from, O_RDONLY);
    if (in < 0) return false;
    int out = ::open(part, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    bool ok = out >= 0;
    static uint8_t buffer[32768];   // the saver thread only
    while (ok) {
        const ssize_t n = ::read(in, buffer, sizeof(buffer));
        if (n < 0 && errno == EINTR) continue;
        if (n == 0) break;
        ok = n > 0 && raw_frame_put(&out, buffer, size_t(n));
    }
    ::close(in);
    if (out >= 0) {
        ok = ::close(out) == 0 && ok;
        ok = ok && rename(part, to) == 0;
        if (!ok) unlink(part);
    }
    return ok;
}

enum FrameResult { FrameSaved, FrameNoStick, FrameFolderFull, FrameNoPicture, FrameNotWritten };

// One picture to <stick>/aa-frames/NNNN-t<type>-<reason>.png and a line about it in frames.csv there.
// root: where the sticks are mounted (host tests pass their own directory).
inline FrameResult frame_save(const FrameInput& in, const char* reason, char* name, size_t name_size,
                              const char* root = "/mnt") {
    char stick[128], dir[160], path[224];
    if (!nbt::usblog::findStick(stick, sizeof(stick), root)) return FrameNoStick;
    snprintf(dir, sizeof(dir), "%s/aa-frames", stick);
    mkdir(dir, 0777);
    unsigned files, highest;
    frame_count(dir, files, highest);
    if (files >= FrameMaxFiles) return FrameFolderFull;
    if (!frame_request()) return FrameNoPicture;
    snprintf(name, name_size, "%04u-t%d-%s.png", highest + 1, in.type, reason);
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    const bool ok = frame_copy(AA_RAW_FRAME_PNG, path);
    unlink(AA_RAW_FRAME_PNG);
    if (!ok) return FrameNotWritten;
    snprintf(path, sizeof(path), "%s/frames.csv", dir);
    if (FILE* f = fopen(path, "a")) {
        char when[32] = "";
        const time_t now = time(0);
        struct tm local;
        if (localtime_r(&now, &local)) strftime(when, sizeof(when), "%Y-%m-%d %H:%M:%S", &local);
        fprintf(f, "%s;%s;%s;%d;%s\n", name, when, reason, int(in.metres), in.line);
        fclose(f);
    }
    return FrameSaved;
}
} // namespace aa_cluster
