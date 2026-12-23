// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef CAR_CAR_DATA_HPP
#define CAR_CAR_DATA_HPP

// What the car data reader (tools/car_data_reader.cpp) may ask, how a question travels through the head unit's MOST
// tunnel, and what the answers mean. Pure: tests/test_car_data.cpp. The whole picture is in docs/car-data.md.
//
// The tunnel is function 050 of function block 06/F0. It takes RoutineControl start of routine 0F0B with one ordinary
// diagnostic request inside:
//   to the car    63 F0  31 01 0F 0B  <ecu> <length:2> <request>
//   back          F0 63  71 01 0F 0B  <ecu> <length:2> <answer>      or  F0 63  7F 31 <code>: the tunnel itself refuses
// Its bytes are from iDriveDeck (source/native/src/common/most, MIT License, Copyright (c) 2026 ID6 Apps contributors),
// which also shows that a request is complete in itself: nothing is started that would have to be stopped.
//
// Only what allowedRead() lists can be wrapped, all of it reading: no session change, no tester present, no write, no
// other routine, no fault clearing, and never the VIN.
//
// The numbers of the engine's values are facts from BMW's public diagnostic descriptions, found through the Diesel app of
// Hubert-Rybak/bmw-apps, whose author checked them on a G05 40d; no code of that app is used. Not checked on a G31 yet.

#include "car/engine_temps.hpp"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace nbt {
namespace car {

enum { kEcuEngine = 0x12, kEcuGearbox = 0x18 };
const uint8_t kTunnelFBlock = 0x06, kTunnelInst = 0xF0, kTunnelTester = 0x63;
const uint16_t kTunnelFkt = 0x050, kTunnelRoutine = 0x0F0B;
enum { kInnerMax = 16, kTunnelHead = 9, kAnswerMax = 256 };

// The engine's values, all of them in one request (13 bytes).
enum EngineDid { kDidMode, kDidState, kDidEgt, kDidSoot, kDidLoad, kDidSince, kEngineDids };
struct DidInfo { uint16_t did; uint8_t bytes; const char* name; };
inline const DidInfo& engineDid(int i) {
    static const DidInfo k[kEngineDids] = {
        {0x467E, 4, "engine mode"},            // bit 1: regeneration
        {0x5372, 1, "filter state"},           // bit 0: regenerating
        {0x44EF, 2, "exhaust before filter"},
        {0x44BE, 2, "soot"},
        {0x5371, 2, "filter load"},
        {0x44BF, 4, "since regeneration"}};
    return k[i];
}
const uint16_t kDidVariant = 0xF150, kDidGearboxOil = 0xDA12;

inline bool allowedRead(int ecu, const uint8_t* q, size_t n) {
    if (!q || n < 2 || n > kInnerMax) return false;
    if (q[0] == 0x01) {                                            // OBD, show current data
        static const uint8_t kPids[] = {0x00, 0x20, 0x40, 0x60, 0x80, 0x05, 0x7A, 0x7B, 0x7C, 0x8B};
        return ecu == kEcuEngine && n == 2 && memchr(kPids, q[1], sizeof(kPids)) != 0;
    }
    if (q[0] != 0x22 || n % 2 != 1) return false;                  // UDS, read data by identifier
    for (size_t i = 1; i < n; i += 2) {
        const uint16_t did = uint16_t(q[i] << 8 | q[i + 1]);
        bool ok = did == kDidVariant && n == 3 && (ecu == kEcuEngine || ecu == kEcuGearbox);
        ok = ok || (ecu == kEcuGearbox && did == kDidGearboxOil && n == 3);
        for (int k = 0; ecu == kEcuEngine && !ok && k < kEngineDids; ++k) ok = engineDid(k).did == did;
        if (!ok) return false;
    }
    return true;
}

// The message for the tunnel; 0 for anything allowedRead() does not list.
inline size_t buildTunnel(int ecu, const uint8_t* q, size_t n, uint8_t out[kTunnelHead + kInnerMax]) {
    if (!allowedRead(ecu, q, n)) return 0;
    const uint8_t head[kTunnelHead] = {kTunnelTester, kTunnelInst, 0x31, 0x01, uint8_t(kTunnelRoutine >> 8),
                                       uint8_t(kTunnelRoutine & 0xFF), uint8_t(ecu), 0, uint8_t(n)};
    memcpy(out, head, kTunnelHead);
    memcpy(out + kTunnelHead, q, n);
    return kTunnelHead + n;
}

enum Report {
    kForeign,        // the answer to something else
    kPending,        // 78: received, still working on it
    kBusy,           // 21, from the tunnel or from the ECU: somebody else is being served
    kRefused,        // the tunnel does not pass this request on (code)
    kAnswer          // the ECU's last word: data, or 7F with its code
};
// One report of function 050, against the request that waits. code: the refusal of kBusy, kRefused and a negative kAnswer.
inline Report readReport(const uint8_t* p, size_t n, int ecu, const uint8_t* q, size_t qn, const uint8_t*& inner,
                         size_t& innerLen, int& code) {
    inner = 0;
    innerLen = 0;
    code = 0;
    if (!p || !q || n < 5 || qn < 2) return kForeign;
    p += 2;
    n -= 2;
    if (p[0] == 0x7F && p[1] == 0x31) {
        code = p[2];
        return code == 0x78 ? kPending : code == 0x21 ? kBusy : kRefused;
    }
    if (n < 8 || p[0] != 0x71 || p[1] != 0x01 || (p[2] << 8 | p[3]) != kTunnelRoutine || p[4] != ecu) return kForeign;
    const size_t len = size_t(p[5]) << 8 | p[6];
    if (len > n - 7 || len > kAnswerMax) return kForeign;
    const uint8_t* const a = p + 7;
    if (len >= 3 && a[0] == 0x7F && a[1] == q[0]) {
        code = a[2];
        if (code == 0x78) return kPending;
        if (code == 0x21) return kBusy;
    } else {
        // Positive: the same service, and the same first identifier. A list may come back without those the ECU does not
        // have, so any of the asked ones may be the first.
        if (len < 2 || a[0] != q[0] + 0x40) return kForeign;
        bool same = q[0] == 0x01 && a[1] == q[1];
        for (size_t i = 1; q[0] == 0x22 && len >= 3 && i + 1 < qn; i += 2) same = same || (a[1] == q[i] && a[2] == q[i + 1]);
        if (!same) return kForeign;
    }
    inner = a;
    innerLen = len;
    return kAnswer;
}

// The engine types whose layout the numbers above belong to (DDE 8.3, the G series' B47 and B57), by the answer to 22 F150.
inline bool knownDde(uint32_t variant) {
    static const uint32_t k[] = {0x0F1FE8, 0x0F1FF0, 0x0F1FF4, 0x0F1FF8, 0x0F2670, 0x0F2674, 0x0F2678, 0x0F267C};
    for (size_t i = 0; i < sizeof(k) / sizeof(k[0]); ++i)
        if (k[i] == variant) return true;
    return false;
}
// "62 F1 50 0F 26 70" -> 0F2670; 0 when it is not such an answer.
inline uint32_t readVariant(const uint8_t* a, size_t n) {
    return n == 6 && a[0] == 0x62 && a[1] == 0xF1 && a[2] == 0x50 ? uint32_t(a[3]) << 16 | uint32_t(a[4]) << 8 | a[5] : 0;
}

struct EngineRaw {
    bool has[kEngineDids];
    uint32_t raw[kEngineDids];
    EngineRaw() { memset(this, 0, sizeof(*this)); }
};
// The answer to a request for one or more of the engine's values. False when it does not add up.
inline bool readEngine(const uint8_t* a, size_t n, EngineRaw& out) {
    EngineRaw r;
    if (n < 4 || a[0] != 0x62) return false;
    size_t at = 1;
    while (at < n) {
        int k = 0;
        if (n - at < 3) return false;
        while (k < kEngineDids && engineDid(k).did != (a[at] << 8 | a[at + 1])) ++k;
        if (k == kEngineDids || n - at - 2 < engineDid(k).bytes) return false;
        at += 2;
        uint32_t v = 0;
        for (int b = 0; b < engineDid(k).bytes; ++b) v = v << 8 | a[at++];
        r.has[k] = true;
        r.raw[k] = v;
    }
    out = r;
    return true;
}

// Tenths of a degree C, kTempNone when the value can't be one.
inline int16_t egtTenths(uint32_t raw) {
    const double c = raw * 0.03128099 - 50;
    return c < -45 || c > 1100 ? kTempNone : int16_t(c * 10);
}
inline double sootGrams(uint32_t raw) { return raw * 0.01525902; }
inline double loadPercent(uint32_t raw) { return raw * 0.392156 - 12849.77565206; }    // 100: a regeneration is due
inline double sinceKm(uint32_t raw) { return raw * 0.001; }
// The answer to 22 DA12: one or two bytes, C + 48.
inline int16_t gearboxTenths(const uint8_t* a, size_t n) {
    if ((n != 4 && n != 5) || a[0] != 0x62 || a[1] != 0xDA || a[2] != 0x12) return kTempNone;
    const int c = (n == 5 ? a[3] << 8 | a[4] : a[3]) - 48;
    return c < -48 || c > 180 ? kTempNone : int16_t(c * 10);
}

} // namespace car
} // namespace nbt

#endif
