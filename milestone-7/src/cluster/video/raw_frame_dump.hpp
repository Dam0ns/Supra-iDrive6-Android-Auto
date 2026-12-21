// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// One unscaled picture of the phone's cluster map on request, for measuring it on a PC:
//   touch /tmp/aa-cluster-raw.request   ->   /tmp/aa-cluster-raw.png (800x480)
// Diagnostics only: a failure is logged and never stops the map. Used by the capture worker (hardware_session.hpp).
#pragma once
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "screenshot_png.hpp"

#ifndef AA_RAW_FRAME_REQUEST   // the host tests use their own directory
#define AA_RAW_FRAME_REQUEST "/tmp/aa-cluster-raw.request"
#define AA_RAW_FRAME_PNG "/tmp/aa-cluster-raw.png"
#endif

namespace aa_cluster {

// True once per request file, looked for at most once a second. The file is removed before the work starts, so a
// dump that goes wrong is not repeated; a file that cannot be removed turns the dump off.
class RawFrameRequest {
    uint64_t checked_us_;
    bool off_;
public:
    RawFrameRequest() : checked_us_(0), off_(false) {}
    bool take(uint64_t now_us) {
        if (off_ || (checked_us_ && now_us - checked_us_ < 1000000)) return false;
        checked_us_ = now_us;
        if (access(AA_RAW_FRAME_REQUEST, F_OK)) return false;
        if (!unlink(AA_RAW_FRAME_REQUEST)) return true;
        printf("AA_HW_RAW_FRAME_FAILED stage=remove_request errno=%d\n", errno);
        off_ = true;
        return false;
    }
};

inline bool raw_frame_put(void* context, const uint8_t* data, size_t size) {
    const int fd = *static_cast<int*>(context);
    while (size) {
        const ssize_t n = ::write(fd, data, size);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return false;
        data += n;
        size -= size_t(n);
    }
    return true;
}

// bgra: rows `stride` bytes apart. A partly written file is removed.
inline bool raw_frame_write(const uint8_t* bgra, int width, int height, int stride) {
    uint8_t* rows = static_cast<uint8_t*>(malloc(nbt::png::rawSize(width, height)));
    if (!rows) return false;
    nbt::png::packRows(bgra, width, height, stride, rows);
    int fd = ::open(AA_RAW_FRAME_PNG, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    bool ok = fd >= 0 && nbt::png::write(raw_frame_put, &fd, rows, width, height);
    if (fd >= 0) {
        ok = ::close(fd) == 0 && ok;
        if (!ok) unlink(AA_RAW_FRAME_PNG);
    }
    free(rows);
    return ok;
}
} // namespace aa_cluster
