// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef AUDIO_DEVICE_PACE_HPP
#define AUDIO_DEVICE_PACE_HPP

#include <stdint.h>

namespace nbt {

// Keeps the mixer in step with the A2I input (Entertainment source). The mixer writes a fixed lead ahead of
// CLOCK_MONOTONIC, but the input plays on the car's audio clock. Where that one is a little faster nothing ever blocks
// the mixer, the queue between the two shrinks, and once it is empty the A2I worker puts in one buffer of silence each
// time a whole one is missing: car log 2026-12-24, 47 ppm, 5.8 ms of silence every 123 s from the 18th minute on, with
// the phone's queue full. The media drift loop can't see it: it compares the phone with the mixer.
//
// step() gets the queue level at the same point of every paced round. It learns the level for kLearnMs, then says when to
// move the pacing by one millisecond, at most one per kStepMs (1000 ppm). The delay to the speakers stays what it was.
class DevicePace {
public:
    enum { kSettleMs = 2000, kLearnMs = 10000, kStepMs = 1000 };

    DevicePace() { reset(); }
    void reset() {   // the device opened, or the pacing was anchored afresh
        started_ = holding_ = false;
        start_ms_ = last_ms_ = step_ms_ = 0;
        level_ = target_ = 0;
        shift_ = 0;
    }
    // Returns how much sooner to write from now on, ms: 1, 0 or -1.
    int step(double queued_ms, uint64_t now) {
        if (!started_) { started_ = true; start_ms_ = last_ms_ = now; level_ = queued_ms; return 0; }
        if (now <= last_ms_) return 0;
        const double dt = (double)(now - last_ms_);
        last_ms_ = now;
        if (now - start_ms_ < (uint64_t)kSettleMs) { level_ = queued_ms; return 0; }
        level_ += (queued_ms - level_) * dt / (2000.0 + dt);   // the worker takes 5.8 ms at a time
        if (!holding_) {
            if (now - start_ms_ < (uint64_t)kLearnMs) return 0;
            holding_ = true;
            target_ = level_ < kLowMs ? kLowMs : (level_ > kHighMs ? kHighMs : level_);
            step_ms_ = now;
        }
        if (now - step_ms_ < (uint64_t)kStepMs) return 0;
        const int d = level_ < target_ - kSlackMs ? 1 : (level_ > target_ + kSlackMs ? -1 : 0);
        if (d) { step_ms_ = now; shift_ += d; }
        return d;
    }
    bool holding() const { return holding_; }
    double level() const { return level_; }
    double target() const { return target_; }
    int shift() const { return shift_; }   // ms since reset(); positive = the input's clock is the faster one

private:
    static const int kLowMs = 40, kHighMs = 100, kSlackMs = 2;   // the queue holds 139 ms, a block is 23 ms

    bool started_, holding_;
    uint64_t start_ms_, last_ms_, step_ms_;
    double level_, target_;
    int shift_;
};

} // namespace nbt

#endif // AUDIO_DEVICE_PACE_HPP
