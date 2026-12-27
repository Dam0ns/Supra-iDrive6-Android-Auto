// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef NBT_CDS_LOG_HPP
#define NBT_CDS_LOG_HPP

// Debug > "Log extra car data (test)", off by default: which of the CDS properties below does this car report, and what do they
// say? They are known from other cars only (bimmergestalt.github.io/BMWConnectedAnalysis/cds, a scan of an F40 with
// EntryNav2). The iDrive app subscribes when the box is first ticked, and only listens: it asks the car nothing.
// The speed limit is there to compare with MOST C0/01 fkt C1A (second byte * 5 km/h, as it seems) in the MOST traffic log.
// Lines: the first answer of each property as it came, also when it turns into an error or back; then all the last values
// in one line, at most every 2 s; and once the names that said nothing. Host test: tests/test_cds_log.cpp.

#include <stdint.h>
#include <stdio.h>
#include <string>

#include "cds_parse.hpp"

namespace nbt {

class CdsLog {
public:
    enum { kCount = 8, kLineMs = 2000, kSilentMs = 30000, kRawChars = 160 };

    CdsLog() : on_(false), changed_(false), silent_done_(false), since_(0), line_at_(0) {}

    static const char* property(int i) {
        static const char* const k[kCount] = { "driving.speedDisplayed", "driving.speedActual", "engine.RPMSpeed",
            "engine.torque", "sensors.fuel", "sensors.battery", "sensors.tirePressureWarning",
            "driving.sliActualSpeedLimitInfo" };
        return k[i];
    }

    // Ticked again: a new recording, starting with what the car said last (it reports changes only).
    void set_on(bool on, uint32_t now) {
        if (on == on_) return;
        on_ = on;
        changed_ = silent_done_ = false;
        since_ = now;
        line_at_ = now - kLineMs;
        for (int i = 0; i < kCount; ++i) {
            p_[i].raw_due = !p_[i].text.empty();
            p_[i].values = 0;
        }
    }
    bool on() const { return on_; }

    void value(int i, const std::string& text) {   // off: only remembered
        if (i < 0 || i >= kCount || text.empty()) return;
        One& p = p_[i];
        if (p.text.empty() || is_error(p.text) != is_error(text)) p.raw_due = true;
        p.text = text;
        ++p.values;
        changed_ = true;
    }

    // The next line to log, "" = none now. Call until "". gear, mode: what the app knows already, < 0 = nothing.
    std::string next(uint32_t now, int gear, int mode) {
        if (!on_) return "";
        for (int i = 0; i < kCount; ++i) {
            if (!p_[i].raw_due) continue;
            p_[i].raw_due = false;
            changed_ = true;
            return std::string(property(i)) + " = '" + p_[i].text.substr(0, kRawChars) + "'";
        }
        if (!silent_done_ && uint32_t(now - since_) >= uint32_t(kSilentMs)) {
            silent_done_ = true;
            std::string names;
            for (int i = 0; i < kCount; ++i)
                if (p_[i].text.empty()) names += std::string(names.empty() ? "" : ", ") + property(i);
            if (!names.empty()) return "no answer in 30 s: " + names;
        }
        if (!changed_ || uint32_t(now - line_at_) < uint32_t(kLineMs)) return "";
        changed_ = false;
        line_at_ = now;
        std::string line = "gear=" + number(gear, gear >= 0) + " mode=" + number(mode, mode >= 0);
        for (int i = 0; i < kCount; ++i) {
            if (p_[i].text.empty()) continue;
            line += std::string(" ") + label(i) + "=" + shown(i);
            if (p_[i].values) line += "(" + number(int(p_[i].values), true) + ")";   // values since the last line
            p_[i].values = 0;
        }
        return line;
    }

private:
    struct One {
        One() : raw_due(false), values(0) {}
        std::string text;
        bool raw_due;
        unsigned values;
    };
    static const char* label(int i) {
        static const char* const k[kCount] = { "shown", "actual", "rpm", "torque", "fuel", "battery", "tyres", "limit" };
        return k[i];
    }
    static bool is_error(const std::string& t) { return cdsValueAt(t.c_str(), "error") != NULL; }
    static std::string number(int v, bool known) {
        char b[16];
        snprintf(b, sizeof(b), "%d", v);
        return known ? b : "?";
    }
    static std::string field(const std::string& t, const char* key) {
        const int none = -1000000;
        const int v = cdsIntField(t.c_str(), key, none);
        return number(v, v != none);
    }
    std::string shown(int i) const {
        static const char* const k[kCount] = { "speedDisplayed", "speedActual", "RPMSpeed", "torque", "tanklevel", "battery",
                                               "status", "actualSpeedLimit" };
        const std::string& t = p_[i].text;
        if (is_error(t)) return "error" + field(t, "error");
        const char* const second = i == 4 ? "range" : i == 7 ? "actualClearingSpeedLimit" : NULL;   // fuel: litres / km
        return field(t, k[i]) + (second ? "/" + field(t, second) : "");
    }

    One p_[kCount];
    bool on_, changed_, silent_done_;
    uint32_t since_, line_at_;
};

} // namespace nbt

#endif
