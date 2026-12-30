// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef CAR_CAR_DATA_PROBE_HPP
#define CAR_CAR_DATA_PROBE_HPP

// The one-shot probe: every question the car data reader knows, once, about one a second, with every message to and from
// the tunnel in full (CarDataLink::setRaw), to be compared with BimmerLink or ISTA. It asks both sets: the standard OBD
// values DPFDeck uses and BMW's own numbers the Diesel app uses. About 20 questions, none of them twice.

#include "car/car_data_schedule.hpp"
#include "car/diag_read.hpp"

#include <stdio.h>
#include <unistd.h>

namespace nbt {
namespace car {

class CarProbe {
public:
    typedef bool (*GoOn)(void* user);       // asked before every question; false ends the probe
    CarProbe(Asker& asker, FILE* out, int gapMs, GoOn goOn, void* user)
        : asker_(asker), out_(out), gapMs_(gapMs), goOn_(goOn), user_(user), asked_(0), silent_(0), over_(false) {}

    // True when it went through to the end.
    bool run() {
        Answer a;
        char text[128];
        if (ask(kEcuEngine, "22 F150", "engine type", a)) variant(a, "engine");

        uint8_t maps[5][4];
        memset(maps, 0, sizeof(maps));
        for (int b = 0; b < 5; ++b) {
            if (b && !(maps[b - 1][3] & 1)) break;                   // the last bit says whether there is a next list
            const uint8_t q[2] = {0x01, uint8_t(b * 0x20)};
            if (!ask(kEcuEngine, q, 2, "OBD values, list", a) || a.n != 6 || a.data[0] != 0x41) break;
            memcpy(maps[b], a.data + 2, 4);
        }
        static const struct { int pid; const char* name; } kPids[] = {
            {0x05, "coolant"}, {0x7A, "filter pressure"}, {0x7B, "filter pressure, bank 2"},
            {0x7C, "filter temperature"}, {0x8B, "filter regeneration"}};
        for (size_t i = 0; i < sizeof(kPids) / sizeof(kPids[0]) && !over_ && silent_ < 2; ++i) {
            const int b = (kPids[i].pid - 1) / 0x20;
            if (!diag::pid_listed(maps[b], b * 0x20, kPids[i].pid)) {
                fprintf(out_, "12: 01 %02X  %s: not in the engine's list, not asked\n", kPids[i].pid, kPids[i].name);
                continue;
            }
            const uint8_t q[2] = {0x01, uint8_t(kPids[i].pid)};
            if (ask(kEcuEngine, q, 2, kPids[i].name, a) && a.n > 2 && a.data[0] == 0x41) {
                diag::describe(kPids[i].pid, a.data + 2, int(a.n) - 2, text, sizeof(text));
                fprintf(out_, "    = %s\n", text);
            }
        }

        for (int i = 0; i <= kEngineDids; ++i) {                     // one by one, then all together
            uint8_t q[1 + 2 * kEngineDids];
            size_t n = 1;
            q[0] = 0x22;
            for (int k = 0; k < kEngineDids; ++k)
                if (k == i || i == kEngineDids) {
                    q[n++] = uint8_t(engineDid(k).did >> 8);
                    q[n++] = uint8_t(engineDid(k).did & 0xFF);
                }
            EngineRaw r;
            if (ask(kEcuEngine, q, n, i < kEngineDids ? engineDid(i).name : "all six at once", a) && readEngine(a.data, a.n, r)) values(r);
        }

        silent_ = 0;
        if (ask(kEcuGearbox, "22 F150", "gearbox type", a)) variant(a, "gearbox");
        if (ask(kEcuGearbox, "22 DA12", "gearbox oil", a)) {
            const int16_t t = gearboxTenths(a.data, a.n);
            if (t != kTempNone) fprintf(out_, "    = %d C, if it is coded as in other cars\n", t / 10);
        }
        fprintf(out_, over_ ? "probe ended early, %d questions\n" : "probe done, %d questions\n", asked_);
        fflush(out_);
        return !over_;
    }
    int asked() const { return asked_; }

    static void raw(const char* way, int ms, const uint8_t* p, size_t n, void* out) {
        FILE* const f = static_cast<FILE*>(out);
        fprintf(f, "    %s", way);
        if (ms) fprintf(f, " +%d ms", ms);
        for (size_t i = 0; i < n; ++i) fprintf(f, " %02X", p[i]);
        fputc('\n', f);
        fflush(f);
    }

private:
    bool ask(int ecu, const char* hex, const char* name, Answer& a) {
        uint8_t q[3];
        unsigned s, d;
        sscanf(hex, "%x %x", &s, &d);
        q[0] = uint8_t(s);
        q[1] = uint8_t(d >> 8);
        q[2] = uint8_t(d);
        return ask(ecu, q, 3, name, a);
    }
    bool ask(int ecu, const uint8_t* q, size_t n, const char* name, Answer& a) {
        a = Answer();
        if (over_ || silent_ >= 2) return false;                     // an ECU that says nothing twice is left alone
        usleep(useconds_t(gapMs_) * 1000);
        if (!goOn_(user_)) {
            over_ = true;
            fprintf(out_, "stopped: not in P any more, or by hand\n");
            return false;
        }
        ++asked_;
        fprintf(out_, "%02X:", ecu);
        for (size_t i = 0; i < n; ++i) fprintf(out_, " %02X", q[i]);
        fprintf(out_, "  %s\n", name);
        fflush(out_);
        const Outcome o = asker_.ask(ecu, q, n, a);
        silent_ = o == kSilence ? silent_ + 1 : 0;
        if (o == kAnswered && a.data[0] != 0x7F) return true;
        if (o == kAnswered) fprintf(out_, "    refused, code %02X%s\n", a.code, a.code == 0x31 ? " (not known here)" : "");
        else if (o == kSilence) fprintf(out_, "    no answer\n");
        else if (o == kStillPending) fprintf(out_, "    still \"wait\" after 5 s\n");
        else if (o == kNotPassedOn) fprintf(out_, "    the head unit's tunnel refused, code %02X\n", a.code);
        else {
            fprintf(out_, o == kOccupied ? "    busy: somebody else is asking\n" : "    no way to the car\n");
            over_ = true;
        }
        return false;
    }
    void variant(const Answer& a, const char* what) {
        const uint32_t v = readVariant(a.data, a.n);
        if (v) fprintf(out_, "    = %s type %06X%s\n", what, unsigned(v), a.n && knownDde(v) ? ", DDE 8.3: the numbers below fit" : "");
    }
    void values(const EngineRaw& r) {
        fprintf(out_, "    =");
        if (r.has[kDidMode]) fprintf(out_, " regeneration bit %u;", unsigned(r.raw[kDidMode] >> 1 & 1));
        if (r.has[kDidState]) fprintf(out_, " regenerating %u, active %u;", unsigned(r.raw[kDidState] & 1), unsigned(r.raw[kDidState] >> 1 & 1));
        if (r.has[kDidEgt]) {
            const int16_t t = egtTenths(r.raw[kDidEgt]);
            if (t == kTempNone) fprintf(out_, " exhaust ?;");
            else fprintf(out_, " exhaust %d C;", t / 10);
        }
        if (r.has[kDidSoot]) fprintf(out_, " soot %.1f g;", sootGrams(r.raw[kDidSoot]));
        if (r.has[kDidLoad]) fprintf(out_, " load %.0f %%;", loadPercent(r.raw[kDidLoad]));
        if (r.has[kDidSince]) fprintf(out_, " %.0f km since the last one;", sinceKm(r.raw[kDidSince]));
        fputc('\n', out_);
    }

    Asker& asker_;
    FILE* out_;
    int gapMs_;
    GoOn goOn_;
    void* user_;
    int asked_, silent_;
    bool over_;
    CarProbe(const CarProbe&);
    CarProbe& operator=(const CarProbe&);
};

} // namespace car
} // namespace nbt

#endif
