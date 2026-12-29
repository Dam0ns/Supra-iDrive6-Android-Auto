// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Settings > HUD > Debug > Tests > HUD simulation: a made-up car state on the HUD, to see each picture without a cold engine or a
// particulate filter that happens to burn. Nothing is asked of the car. The iDrive app writes the state's name to
// kSimulationFile (in RAM); nbt-aad looks once a second, removes the file when it starts and after 5 minutes, so a
// forgotten simulation ends by itself. The bottom line says TEST all the while: a made-up warning must never pass for a real one.
// Needs a route on the HUD. Pure: test_hud_options.cpp.
#pragma once
#include <stdint.h>
#include <string.h>
#include "nav_vector.hpp"

namespace aa_cluster {
namespace hud {

static const char* const kSimulationFile = "/tmp/aa-hud-simulate";
enum SimulationKind { SimNone = 0, SimCold, SimDpf, SimHot, SimIce, SimKinds };
enum { SimulationMs = 5 * 60 * 1000, SimWarmUpMs = 40000 };

inline const char* simulation_name(int kind) {
    static const char* const kNames[] = {"off", "cold", "dpf", "hot", "ice"};
    return kind > SimNone && kind < SimKinds ? kNames[kind] : kNames[0];
}
// The file's text (its first word); 0 or anything unknown = none.
inline int simulation_parse(const char* text) {
    if (!text) return SimNone;
    const size_t n = strcspn(text, " \r\n");
    for (int k = SimCold; k < SimKinds; ++k)
        if (strlen(simulation_name(k)) == n && !strncmp(text, simulation_name(k), n)) return k;
    return SimNone;
}

class Simulation {
public:
    Simulation() : kind_(SimNone), since_(0) {}
    // What the file asks for now. False once it has run its time: remove the file.
    bool look(int kind, uint32_t now) {
        if (kind != kind_) { kind_ = kind; since_ = now; }
        if (kind_ != SimNone && uint32_t(now - since_) >= uint32_t(SimulationMs)) { kind_ = SimNone; return false; }
        return true;
    }
    int kind() const { return kind_; }

    // The car's state in f, and what the cruise card shows, as if it were so. Cold: a warm-up in 40 s (blue, yellow,
    // green, nothing), over and over.
    void apply(uint32_t now, NavVectorFields& f, int& oil, int& coolant, int& outside) const {
        if (kind_ == SimNone) return;
        f.status_dot = 0;
        f.status_flags = 0;
        f.status_egt = f.status_hot = NavTempNone;
        oil = 950;
        coolant = 900;
        outside = 80;
        if (kind_ == SimCold) {
            const uint32_t t = uint32_t(now - since_) % uint32_t(SimWarmUpMs);
            f.status_dot = uint8_t(t < 12000 ? DotCold : t < 24000 ? DotYellow : t < 34000 ? DotGreen : DotNone);
            oil = t < 24000 ? 200 + int(t / 24000.0f * 600) : 850;
            coolant = oil < 800 ? oil + 100 : 900;
        } else if (kind_ == SimDpf) {
            f.status_flags = StatusRegen;
            f.status_egt = 6100;
        } else if (kind_ == SimHot) {
            f.status_flags = StatusHotOil;
            f.status_hot = 1320;
            oil = 1320;
        } else {
            outside = -20;
        }
    }
    // Ice has no picture but the cruise card's: it shows at once.
    bool wants_card() const { return kind_ == SimIce; }

    // TEST in the place of the road or the track.
    void mark(NavVectorFields& f) const {
        if (kind_ == SimNone) return;
        nav_set_text(f.road, NavTextMax, "TEST");
        nav_set_text(f.title, NavTextMax, "TEST");
        f.address[0] = 0;
        f.style.show = uint8_t((f.style.show | ShowRoad) & ~ShowDebug);
        f.style.cruise = uint8_t((f.style.cruise | CruiseTitle) & ~CruiseAuto);
    }

private:
    int kind_;
    uint32_t since_;
};

} // namespace hud
} // namespace aa_cluster
