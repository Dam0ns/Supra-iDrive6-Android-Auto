// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// The HUD demo (show.hpp) as nbt-aad sees it: iDrive's Settings > HUD & car data > "Demo on the HUD (in P)" writes
// kDemoFile (in RAM), and nbt-aad looks once a second. The show starts only while the car stands and ends at its end, on
// a second press, as soon as the car moves or leaves P, and when the HUD's picture is not ours any more. nbt-aad removes the file
// each time, and when it starts. The player draws; it gets the show's time once a second (protocol.hpp Demo).
// Standing: the gear is P and the car does not move. While the gear is not known, a wheel speed of 0. Neither known: no show.
// Pure: tests/cluster_video/test_hud_demo.cpp.
#pragma once
#include <stdint.h>

namespace aa_cluster {
namespace demo {

static const char* const kDemoFile = "/tmp/aa-hud-demo";

enum Scene { Spark, Car, Engine, Dash, Grid, Flight, Lidar, Jump, HoleScene, Swarm, Finale, Christmas, SceneCount };
enum { AllScenes = (1 << SceneCount) - 1, WaitMs = 10000 };

inline float sceneSeconds(int s) {
    static const float d[SceneCount] = {10, 12, 11, 15, 12, 13, 12, 8, 14, 14.5f, 14, 13};
    return d[s];
}
inline unsigned showLength(unsigned mask) {
    unsigned ms = 0;
    for (int i = 0; i < SceneCount; ++i) if (mask >> i & 1) ms += unsigned(sceneSeconds(i) * 1000);
    return ms;
}
// Christmas from 1 December to 6 January only. month 1..12.
inline unsigned scenesFor(int month, int day) {
    return month == 12 || (month == 1 && day <= 6) ? unsigned(AllScenes) : unsigned(AllScenes & ~(1 << Christmas));
}

struct CarStands {
    int park;            // 1 in P, 0 another gear, -1 not known
    bool speed_heard;    // the car has said a speed at all; it says nothing while it stands, so the last one counts
    unsigned speed_cms;
    bool speed_fresh;    // said within the last seconds
    bool yes() const {
        if (park == 1) return !(speed_heard && speed_fresh && speed_cms);
        return park < 0 && speed_heard && !speed_cms;
    }
};

class Gate {
public:
    enum Event { Nothing, Started, Ended, Refused };   // after Ended and Refused: remove the file
    Gate() : phase_(Idle), since_(0), length_(0), why_("") {}
    bool running() const { return phase_ == Running; }
    uint32_t elapsed(uint32_t now) const { return uint32_t(now - since_); }
    const char* why() const { return why_; }

    // asked: the file is there. picture: the HUD shows our picture and nothing ranks above it.
    Event next(bool asked, bool picture, const CarStands& car, unsigned length_ms, uint32_t now) {
        if (phase_ == Running) {
            why_ = !asked ? "stopped in the menu" : !car.yes() ? "the car moves or is not in P" : !picture ? "the HUD is not ours" :
                   elapsed(now) >= length_ ? "over" : 0;
            if (!why_) return Nothing;
            phase_ = Idle;
            return Ended;
        }
        if (!asked) { phase_ = Idle; return Nothing; }
        if (phase_ == Idle) { phase_ = Waiting; since_ = now; }
        if (car.yes() && picture) {
            phase_ = Running;
            since_ = now;
            length_ = length_ms;
            return Started;
        }
        if (elapsed(now) < uint32_t(WaitMs)) return Nothing;
        why_ = car.yes() ? "the HUD does not show our picture" : "the car is not in P, or nothing is known about gear and speed";
        phase_ = Idle;
        return Refused;
    }

private:
    enum Phase { Idle, Waiting, Running } phase_;
    uint32_t since_;
    unsigned length_;
    const char* why_;
};

// The player's pace: at most fps pictures a second, and a pause as long as the drawing took, so that a slow head unit
// spends no more than about half of one core on the show and skips pictures instead.
inline unsigned pauseAfter(unsigned took_ms, unsigned fps) {
    const unsigned step = 1000 / (fps < 5 ? 5 : fps > 60 ? 60 : fps), rest = took_ms < step ? step - took_ms : 0;
    const unsigned pause = rest > took_ms ? rest : took_ms;
    return pause > 400 ? 400 : pause;
}

}  // namespace demo
}  // namespace aa_cluster
