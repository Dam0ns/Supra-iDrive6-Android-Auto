// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// The car data reader: what may be asked, the tunnel's bytes, whole drives against a made-up engine and gearbox, the way
// through the (fake) MOST server, the probe's text and the files.
#include "car/car_data_files.hpp"
#include "car/car_data_link.hpp"
#include "car/car_data_probe.hpp"
#include "car/car_status.hpp"
#include "fake_dsi_client.hpp"

#undef NDEBUG
#include <assert.h>
#include <string>
#include <vector>
#include <utime.h>

using namespace nbt::car;
typedef std::vector<uint8_t> Bytes;

static Bytes hex(const char* t) {
    Bytes b;
    unsigned v;
    int n;
    while (sscanf(t, "%x%n", &v, &n) == 1) { b.push_back(uint8_t(v)); t += n; }
    return b;
}
static bool allowed(int ecu, const char* t) { const Bytes b = hex(t); return allowedRead(ecu, &b[0], b.size()); }

static void test_only_reads() {
    assert(allowed(0x12, "22 F1 50") && allowed(0x18, "22 F1 50") && allowed(0x18, "22 DA 12"));
    assert(allowed(0x12, "22 46 7E 53 72 44 EF 44 BE 53 71 44 BF") && allowed(0x12, "01 8B"));
    static const char* const kNo[] = {
        "10 03", "11 01", "14 FF FF FF", "19 02 0C", "27 01", "28 03", "2C 01 F3 01", "2E 46 7E 00", "2F 01 00", "31 01 0F 0B", "31 01 F0 30",
        "34 00", "3E 00", "3E 80", "85 02", "01 02", "01 05 7A", "22 F1 90", "22 F1 50 F1 90", "22 46 7E F1 90", "22 46 7E 53", "22", "22 DA 12", ""};
    uint8_t out[kTunnelHead + kInnerMax];
    for (size_t i = 0; i < sizeof(kNo) / sizeof(kNo[0]); ++i) {
        Bytes b = hex(kNo[i]);
        const size_t n = b.size();
        b.push_back(0);
        assert(!allowedRead(0x12, &b[0], n) && !buildTunnel(0x12, &b[0], n, out));
    }
    // every other service and every other ECU
    for (int s = 0; s < 256; ++s) {
        const uint8_t q[3] = {uint8_t(s), 0xF1, 0x50};
        assert(allowedRead(0x12, q, 3) == (s == 0x22));
        const uint8_t v[3] = {0x22, 0xF1, 0x50};
        assert(allowedRead(s, v, 3) == (s == 0x12 || s == 0x18));
    }
    assert(!allowed(0x18, "01 05") && !allowed(0x18, "22 46 7E"));
    const Bytes q = hex("22 44 EF"), want = hex("63 F0 31 01 0F 0B 12 00 03 22 44 EF");
    assert(buildTunnel(0x12, &q[0], 3, out) == want.size() && !memcmp(out, &want[0], want.size()));
}

static Report report(const char* t, const char* q, int* code = 0, std::string* data = 0) {
    const Bytes p = hex(t), r = hex(q);
    const uint8_t* in;
    size_t n;
    int c;
    const Report k = readReport(&p[0], p.size(), 0x12, &r[0], r.size(), in, n, c);
    if (code) *code = c;
    if (data) data->assign(in ? reinterpret_cast<const char*>(in) : "", n);
    return k;
}
static void test_reports() {
    int code;
    std::string d;
    assert(report("F0 63 71 01 0F 0B 12 00 05 62 44 EF 4E 20", "22 44 EF", &code, &d) == kAnswer && d.size() == 5 && !code);
    assert(report("F0 63 7F 31 78", "22 44 EF") == kPending);
    assert(report("F0 63 71 01 0F 0B 12 00 03 7F 22 78", "22 44 EF") == kPending);
    assert(report("F0 63 7F 31 21", "22 44 EF") == kBusy && report("F0 63 71 01 0F 0B 12 00 03 7F 22 21", "22 44 EF") == kBusy);
    assert(report("F0 63 7F 31 31", "22 44 EF", &code) == kRefused && code == 0x31);
    assert(report("F0 63 71 01 0F 0B 12 00 03 7F 22 31", "22 44 EF", &code) == kAnswer && code == 0x31);
    // another ECU, another value, another service, cut short, our own request coming back
    assert(report("F0 63 71 01 0F 0B 18 00 05 62 44 EF 4E 20", "22 44 EF") == kForeign);
    assert(report("F0 63 71 01 0F 0B 12 00 05 62 44 BE 4E 20", "22 44 EF") == kForeign);
    assert(report("F0 63 71 01 0F 0B 12 00 03 7F 19 31", "22 44 EF") == kForeign);
    assert(report("F0 63 71 01 0F 0B 12 00 09 62 44 EF 4E 20", "22 44 EF") == kForeign);
    assert(report("63 F0 31 01 0F 0B 12 00 03 22 44 EF", "22 44 EF") == kForeign);
    assert(report("F0 63", "22 44 EF") == kForeign && report("F0 63 71 01 0F 0B 12 00 00", "22 44 EF") == kForeign);
    assert(report("F0 63 71 01 0F 0B 12 00 03 41 05 7B", "01 05") == kAnswer && report("F0 63 71 01 0F 0B 12 00 03 41 7A 7B", "01 05") == kForeign);
}

static void test_values() {
    assert(egtTenths(21099) == 6099 && egtTenths(0xFFFF) == kTempNone);
    assert(int(loadPercent(32767)) == 0 && int(loadPercent(33022) + 0.5) == 100 && int(sootGrams(1966) + 0.5) == 30);
    const Bytes one = hex("62 DA 12 58"), two = hex("62 DA 12 00 58"), no = hex("7F 22 31");
    assert(gearboxTenths(&one[0], 4) == 400 && gearboxTenths(&two[0], 5) == 400 && gearboxTenths(&no[0], 3) == kTempNone);
    EngineRaw r;
    const Bytes cut = hex("62 46 7E 00 00 00"), strange = hex("62 12 34 00"), some = hex("62 53 72 03 44 EF 52 6B");
    assert(!readEngine(&cut[0], cut.size(), r) && !readEngine(&strange[0], strange.size(), r));
    assert(readEngine(&some[0], some.size(), r) && r.has[kDidState] && r.raw[kDidEgt] == 0x526B && !r.has[kDidMode]);
}

// ---- drives ---------------------------------------------------------------------------------------------------------
struct Car : Asker {
    enum Mood { Fine, Mute, Busy, Slow, Gone };
    Mood engine, box;
    uint32_t type;
    bool boxKnows, turnsListDown, regen, stuck;
    int missing;                 // an engine value this car does not have, -1 none
    int boxC, egtC;
    double soot;                 // g
    uint32_t metres;             // since the last regeneration
    uint32_t now;
    struct Q { uint32_t at; int ecu; std::string bytes; };
    std::vector<Q> log;
    Car() : engine(Fine), box(Fine), type(0x0F2678), boxKnows(true), turnsListDown(false), regen(false), stuck(false), missing(-1), boxC(5), egtC(300), soot(30), metres(312000), now(0) {}

    static void put(Answer& a, uint32_t v, int bytes) { while (bytes--) a.data[a.n++] = uint8_t(v >> 8 * bytes); }
    static Outcome no(Answer& a, int code) { a.n = 0; put(a, 0x7F2200 | code, 3); a.code = code; return kAnswered; }
    virtual Outcome ask(int ecu, const uint8_t* q, size_t n, Answer& a) {
        assert(allowedRead(ecu, q, n));
        Q e = {now, ecu, std::string(reinterpret_cast<const char*>(q), n)};
        log.push_back(e);
        const Mood m = ecu == kEcuEngine ? engine : box;
        if (m == Mute) return kSilence;
        if (m == Busy) return kOccupied;
        if (m == Slow) return kStillPending;
        if (m == Gone) return kNoLink;
        if (q[0] == 0x01) return no(a, 0x11);
        put(a, 0x62, 1);
        if (q[1] == 0xF1) { put(a, 0xF150, 2); put(a, ecu == kEcuEngine ? type : 0x0F21D0, 3); return kAnswered; }
        if (ecu == kEcuGearbox) {
            if (!boxKnows) return no(a, 0x31);
            put(a, 0xDA12, 2);
            put(a, uint32_t(boxC + 48), 1);
            return kAnswered;
        }
        if (n > 3 && turnsListDown) return no(a, 0x31);
        for (size_t i = 1; i < n; i += 2) {
            const int did = q[i] << 8 | q[i + 1];
            int k = 0;
            while (engineDid(k).did != did) ++k;
            if (k == missing) return no(a, 0x31);
            const uint32_t v[kEngineDids] = {uint32_t(regen || stuck ? 2 : 0), uint32_t(regen || stuck ? 3 : 0), uint32_t((egtC + 50) / 0.03128099 + 0.5),
                                             uint32_t(soot / 0.01525902 + 0.5), 32900, metres};
            put(a, uint32_t(did), 2);
            put(a, v[k], engineDid(k).bytes);
        }
        return kAnswered;
    }
    int asked(int ecu, uint32_t from, uint32_t to) const {
        int c = 0;
        for (size_t i = 0; i < log.size(); ++i) c += log[i].ecu == ecu && log[i].at >= from && log[i].at < to;
        return c;
    }
};

// Both processes with their files left out: the gate every 2 s, the reader twice a second.
struct Drive {
    Car car;
    DriveGate gate;
    DriveGate::Permit permit;
    CarData data;
    CarDataIn in;
    CarStatusFeed hud;
    CarStatus shown;
    uint32_t now, seq;
    bool alive;                  // the reader's process
    explicit Drive(uint32_t start = 1000) : data(car), now(start), seq(0), alive(true) {
        memset(&permit, 0, sizeof(permit));
        memset(&in, 0, sizeof(in));
        in.gearbox = true;
        in.gearboxWarm = 40;
        in.period = kRateNormal;
    }
    char text[320];
    void run(int seconds) {
        for (int i = 0; i < seconds * 2; ++i, now += 500) {
            car.now = now;
            if (now % 2000 == 0) permit = gate.next(true, now);
            if (alive) {
                in.ask = permit.ask;
                in.drive = permit.drive;
                data.step(in, now);
            }
            if (now % 2000 == 0) {
                if (alive) data.print(text, sizeof(text), ++seq, now);
                shown = hud.update(text, strlen(text), now);
            }
        }
    }
    void setOff() { gate.gear(DriveGate::kOther, now); gate.speed(true); }
    void park() { gate.speed(false); gate.gear(DriveGate::kPark, now); }
    bool is(const char* s) const { return !strcmp(data.state(), s); }
};

static void test_quiet_unless_driving() {
    Drive d;
    d.run(60);                                                       // the gear is not known
    d.park();
    d.run(120);
    d.gate.gear(DriveGate::kOther, d.now);                           // D, but standing: the engine may be starting
    d.run(120);
    assert(d.car.log.empty() && d.is("waiting"));
    d.setOff();
    const uint32_t off = d.now;
    d.run(300);
    assert(d.car.log[0].at >= off + 60000 && d.car.log[0].at < off + 65000 && d.is("asking"));
    d.gate.speed(false);                                             // a red light, Start-Stop: still D
    const uint32_t red = d.now;
    d.run(180);
    assert(d.car.asked(kEcuEngine, red, d.now) == 6);
    d.park();
    const uint32_t p = d.now;
    d.run(30);                                                       // P for a moment does not end the drive
    d.setOff();
    d.run(30);
    assert(d.car.asked(kEcuEngine, p, d.now) == 2);
    d.park();
    d.run(62);
    const size_t n = d.car.log.size();
    d.run(3600);
    assert(d.car.log.size() == n && d.is("waiting") && d.shown.egt == kTempNone);
    d.setOff();
    const uint32_t again = d.now;
    d.run(90);
    assert(d.car.log[n].at >= again + 60000 && d.data.requests() < 6);
    // the gear can't be believed, or nbt-aad is gone
    assert(!d.gate.next(false, d.now).ask);
}

static void test_counts() {
    Drive d;
    d.setOff();
    d.run(120);
    uint32_t t = d.now;
    d.run(300);                                                      // cold: both, every 30 s
    assert(d.car.asked(kEcuEngine, t, d.now) == 10 && d.car.asked(kEcuGearbox, t, d.now) == 10 && d.shown.gearbox == 50 && !d.shown.regen);
    d.car.boxC = 41;
    d.run(60);
    assert(d.shown.gearbox == 410);
    d.car.boxC = 42;
    d.run(60);
    t = d.now;
    d.run(600);                                                      // warm: the gearbox is left alone
    assert(d.car.asked(kEcuEngine, t, d.now) == 20 && d.car.asked(kEcuGearbox, t, d.now) == 0 && d.shown.gearbox == kTempNone);
    d.car.regen = true;
    d.car.egtC = 610;
    d.run(40);
    assert(d.shown.regen == 1 && (d.shown.egt == 6090 || d.shown.egt == 6100));
    t = d.now;
    d.run(300);
    assert(d.car.asked(kEcuEngine, t, d.now) == 30);
    d.car.regen = false;
    d.run(12);
    assert(d.shown.regen == 0);
    t = d.now;
    d.run(300);
    assert(d.car.asked(kEcuEngine, t, d.now) <= 11);
    // never closer than 2 s, and never one that repeats the last too soon
    for (size_t i = 1; i < d.car.log.size(); ++i) assert(d.car.log[i].at - d.car.log[i - 1].at >= kGapMs);
    d.in.gearbox = false;
    d.park(); d.run(70); d.setOff();
    t = d.now;
    d.run(300);
    assert(d.car.asked(kEcuGearbox, t, d.now) == 0);
    d.in.cable = true;
    t = d.now;
    d.run(100);
    assert(d.car.asked(kEcuEngine, t, d.now) == 0 && d.is("cable") && d.shown.regen == -1);
}

static void test_each_on_its_own() {
    {                                                                // the gearbox does not know DA12: one question, the engine goes on
        Drive d;
        d.car.boxKnows = false;
        d.setOff();
        d.run(660);
        assert(d.car.asked(kEcuGearbox, 0, d.now) == 1 && d.car.asked(kEcuEngine, 0, d.now) >= 19 && d.shown.regen == 0 && d.is("asking"));
        d.park(); d.run(70); d.setOff();
        d.run(120);
        assert(d.car.asked(kEcuGearbox, 0, d.now) == 2);             // once more on the next drive
    }
    {                                                                // the gearbox is silent: three times
        Drive d;
        d.car.box = Car::Mute;
        d.setOff();
        d.run(660);
        assert(d.car.asked(kEcuGearbox, 0, d.now) == 3 && d.car.asked(kEcuEngine, 0, d.now) >= 19);
    }
    {                                                                // the engine is silent: the gearbox goes on
        Drive d;
        d.car.engine = Car::Mute;
        d.setOff();
        d.run(660);
        assert(d.car.asked(kEcuEngine, 0, d.now) == 3 && d.car.asked(kEcuGearbox, 0, d.now) >= 19 && d.shown.gearbox == 50 && d.is("asking"));
        d.car.boxC = 50;
        d.run(60);
        assert(d.is("silent"));
    }
    {                                                                // "wait" for ever is no miss
        Drive d;
        d.car.engine = Car::Slow;
        d.setOff();
        d.run(660);
        assert(d.car.asked(kEcuEngine, 0, d.now) == 20);
        d.car.engine = Car::Fine;
        d.run(70);
        assert(d.shown.regen == 0);
    }
    {                                                                // busy: five minutes for everybody, and no miss either
        Drive d;
        d.setOff();
        d.run(200);
        d.car.engine = Car::Busy;
        d.run(40);
        assert(d.is("busy"));
        const size_t n = d.car.log.size();
        const uint32_t at = d.car.log[n - 1].at;
        for (int i = 0; i < 5; ++i) d.run(300);
        for (size_t i = n; i < d.car.log.size(); ++i) assert(d.car.log[i].at - at >= kBusyPauseMs);
        assert(d.car.log.size() - n <= 10 && d.car.log.size() > n);
        d.car.engine = Car::Fine;
        d.run(400);
        assert(d.is("asking") && d.shown.regen == 0);
    }
    {                                                                // no server
        Drive d;
        d.car.engine = d.car.box = Car::Gone;
        d.setOff();
        d.run(1200);
        assert(d.car.log.size() == 3 && d.is("silent"));
    }
    {                                                                // another engine: its type only
        Drive d;
        d.car.type = 0x0F1F70;
        d.setOff();
        d.run(300);
        d.car.boxC = 60;
        d.run(60);
        assert(d.car.asked(kEcuEngine, 0, d.now) == 1 && d.is("unsupported") && d.shown.regen == -1);
        d.park(); d.run(70); d.setOff(); d.run(300);
        assert(d.car.asked(kEcuEngine, 0, d.now) == 1);
    }
}

static void test_missing_value() {
    Drive d;
    d.car.missing = kDidLoad;
    d.setOff();
    d.run(180);
    assert(d.shown.regen == 0 && d.shown.egt != kTempNone);          // type, all, six one by one, five together
    const std::string last = d.car.log.back().ecu == kEcuEngine ? d.car.log.back().bytes : d.car.log[d.car.log.size() - 2].bytes;
    assert(last.size() == 11);
    const uint32_t t = d.now;
    d.run(300);
    assert(d.car.asked(kEcuEngine, t, d.now) == 10);
    Drive e;                                                         // it takes one at a time only
    e.car.turnsListDown = true;
    e.setOff();
    e.run(900);
    assert(e.car.asked(kEcuEngine, 0, e.now) == 1 + 1 + 6 + 3);      // the list again, three misses, then silence
}

static void test_nothing_old_on_the_hud() {
    Drive d;
    d.setOff();
    d.run(120);
    d.car.regen = true;
    d.car.egtC = 610;
    d.run(60);
    assert(d.shown.regen == 1);
    d.car.engine = Car::Slow;                                        // the reader lives, the engine says nothing new
    d.run(24);
    assert(d.shown.regen == 1);
    d.run(14);
    assert(d.shown.regen == -1 && d.shown.egt == kTempNone);
    d.car.engine = Car::Fine;
    d.run(40);
    assert(d.shown.regen == 1);
    d.alive = false;                                                 // the reader hangs or dies: its file stays as it is
    d.run(12);
    assert(d.shown.regen == -1 && d.shown.gearbox == kTempNone);
    // a flag that is always 1 is believed only with a hot exhaust
    Drive s;
    s.car.stuck = true;
    s.setOff();
    s.run(300);
    assert(s.shown.regen == 0);
    s.car.egtC = 580;
    s.run(40);
    assert(s.shown.regen == 1);
    // the clock goes over its end in the middle of a drive
    Drive w(0xFFFFFFFFu - 200000u + 1);
    w.now -= w.now % 1000;
    w.setOff();
    w.run(600);
    assert(w.is("asking") && w.shown.regen == 0 && w.car.log.size() < 45);
}

// The G31's own regeneration of 30.12.2026 (soot in centigrams, seconds after 18:00:39), then made-up endings.
static void test_regeneration() {
    static const struct { int at, flag, egt, soot, km; } kSeen[] = {
        {0, 1, 536, 2640, 628}, {14, 1, 609, 2580, 628}, {40, 1, 622, 2530, 629}, {49, 0, 606, 2490, 629}, {63, 0, 596, 2460, 629},
        {100, 0, 536, 2360, 629}, {130, 0, 644, 2270, 630}, {154, 0, 600, 2190, 630}, {184, 0, 551, 2080, 630}, {214, 0, 589, 2000, 630},
        {244, 0, 620, 1920, 630}, {274, 0, 612, 1840, 631}, {304, 0, 669, 1770, 631}, {334, 0, 674, 1670, 632}};
    Regeneration seen;
    for (size_t i = 0; i < sizeof(kSeen) / sizeof(kSeen[0]); ++i) {
        seen.take(kSeen[i].flag, kSeen[i].egt * 10, kSeen[i].soot, kSeen[i].km * 1000, uint32_t(kSeen[i].at) * 1000);
        assert(seen.burning() && !seen.done());
    }
    const uint32_t t = 334000;
    {   // the counter starts again: finished, once a second answer says so
        Regeneration r = seen;
        r.take(0, 5000, 600, 100, t + 10000);
        assert(!r.done() && r.soon());
        r.take(0, 4800, 600, 300, t + 20000);
        assert(r.done() && !r.burning() && !r.soon() && r.doneFor(t + 23000) == 3000);
        r.take(0, 4800, 600, 500, t + 30000);
        assert(r.done() && r.doneFor(t + 30000) == 10000);
        r.reset();
        assert(!r.done());
    }
    {   // the same regeneration's end, as the car said it: 632 km became 2
        Regeneration r = seen;
        r.take(0, 3930, 790, 2000, 717000);
        assert(!r.done());
        r.take(0, 3630, 790, 3000, 747000);
        assert(r.done() && !r.burning());
    }
    {   // one odd answer, or one that can't be a distance, does not
        Regeneration r = seen;
        r.take(0, 6000, 1600, 0, t + 10000);
        r.take(0, 6000, 1550, 632000, t + 20000);
        r.take(0, 6000, 1500, 0, t + 30000);
        r.take(0, 6000, 1450, 632000, t + 40000);
        r.take(0, 6000, 1400, 0x7FFFFFFE, t + 50000);
        r.take(0, 6000, 1350, 632000, t + 60000);
        r.take(0, 6000, 1300, Regeneration::kNone, t + 70000);
        assert(r.burning() && !r.done());
    }
    {   // the flag still on when the counter starts again: finished only when it goes off, however far that is
        Regeneration r = seen;
        for (int i = 1; i < 60; ++i) { r.take(1, 6000, 500, i * 200, t + uint32_t(i) * 10000); assert(r.burning() && !r.done()); }
        r.take(0, 5000, 500, 12000, t + 600000);
        assert(r.done() && !r.burning());
        r.take(1, 6000, 500, 12000, t + 610000);                     // and a new one takes it back
        assert(!r.done() && r.burning());
    }
    {   // the soot stops falling: gone within 90 s, without "finished"; the counter may still say it later
        Regeneration r = seen;
        for (uint32_t s = 10; s < 90; s += 10) { r.take(0, 6000, 1660, 632000, t + s * 1000); assert(r.burning()); }
        r.take(0, 6000, 1660, 632000, t + 90000);
        assert(!r.burning() && !r.done());
        r.take(0, 6000, 1500, 632000, t + 100000);                   // soot and heat alone start nothing
        assert(!r.burning());
        r.take(0, 5000, 600, 100, t + 110000);
        r.take(0, 5000, 600, 200, t + 120000);
        assert(r.done());
    }
    {   // the exhaust cools: a short dip is nothing
        Regeneration r = seen;
        r.take(0, 4000, 1620, 632000, t + 10000);
        r.take(0, 4000, 1570, 632000, t + 20000);
        r.take(0, 5000, 1500, 632000, t + 30000);
        for (uint32_t s = 40; s < 75; s += 10) { r.take(0, 4000, 1500 - int(s), 632000, t + s * 1000); assert(r.burning()); }
        r.take(0, 4000, 1380, 632000, t + 75000);
        assert(!r.burning() && !r.done());
    }
    {   // without the soot only the flag counts; and no regeneration seen, nothing finishes
        Regeneration r;
        r.take(1, 6000, Regeneration::kNone, Regeneration::kNone, 0);
        assert(r.burning());
        r.take(0, 6000, Regeneration::kNone, Regeneration::kNone, 10000);
        assert(!r.burning());
        Regeneration q;
        q.take(0, 6000, 2000, 600000, 0);
        q.take(0, 6000, 1900, 100, 10000);
        q.take(0, 6000, 1800, 200, 20000);
        assert(!q.burning() && !q.done());
    }
    // the whole way, from the engine's answers to what the HUD is told
    Drive d;
    d.setOff();
    d.run(120);
    d.car.regen = true;
    d.car.egtC = 610;
    d.run(60);
    assert(d.shown.regen == 1 && strstr(d.text, "regen_flag=1"));
    d.car.regen = false;
    uint32_t from = d.now;
    char line[240];
    int lines = 0;
    for (int i = 0; i < 60; ++i) {
        d.car.soot -= 0.18;
        d.run(6);
        lines += d.data.news(line, sizeof(line), d.now);
        assert(d.shown.regen == 1 && d.shown.regenDone == kCarDoneNone);
    }
    assert(strstr(d.text, "regen=1\nregen_flag=0"));
    assert(d.car.asked(kEcuEngine, from, d.now) == 36);
    assert(lines >= 9 && lines <= 13 && strstr(line, "filter: load 52.") && strstr(line, "312 km since") && strstr(line, "BURNING, engine's flags off (467E 00000000, 5372 00)"));
    assert(d.shown.load == 52);
    d.car.metres = 150;
    int told = 0;
    for (int i = 0; i < 60; ++i) {
        d.run(1);
        if (d.shown.regenDone != kCarDoneNone) { ++told; assert(d.shown.regen == 0); }
    }
    assert(told >= 13 && told <= 16);
    assert(d.shown.regen == 0 && d.shown.regenDone == kCarDoneNone);
    from = d.now;
    d.run(300);
    assert(d.car.asked(kEcuEngine, from, d.now) <= 11);
}

// ---- the way through the MOST server ----------------------------------------------------------------------------------
struct Server { std::string mode; std::vector<Bytes> asked; std::string raw; };
static Bytes messageBytes(const Bytes& data, uint32_t flag) {
    nbt::most::Msg m;
    m.txType = flag >= 19 ? 1 : 0;
    m.varTag = 2;
    m.varVal = flag;
    m.dst = 0x5555;
    m.src = 0x0155;
    m.fblock = 0x06;
    m.inst = 0xF0;
    m.fkt = 0x050;
    m.opType = 0xC;
    m.hdrTag = 7;
    m.data = data;
    return nbt::most::buildMessage(m);
}
static void say(const char* t, uint32_t flag = 0) {
    const Bytes b = messageBytes(hex(t), flag);
    fake_dsi::data(nbt::most::kInfoMessage, &b[0], uint32_t(b.size()));
}
static void* answerLater(void* t) {
    usleep(20000);
    say(static_cast<const char*>(t));
    return NULL;
}
static bool onRequest(uint32_t id, const Bytes& p, void* user) {
    Server& s = *static_cast<Server*>(user);
    if (id == nbt::most::kReqProcessMessage) {
        nbt::most::View m;
        assert(nbt::most::parseView(&p[4], p.size() - 4, m));
        assert(m.dst == 0x0155 && m.src == 0x5555 && m.fblock == 0x06 && m.inst == 0xF0 && m.fkt == 0x050 && m.op == 0);
        assert(m.data[0] == 0x63 && m.data[1] == 0xF0 && m.data[2] == 0x31 && m.data[3] == 0x01 && m.data[4] == 0x0F && m.data[5] == 0x0B);
        s.asked.push_back(Bytes(m.data, m.data + m.len));
        pthread_t t;
        if (s.mode == "answer") {
            say("F0 63 71 01 0F 0B 12 00 06 62 F1 50 0F 26 78", 5);  // a transmission status is no answer
            say("F0 63 71 01 0F 0B 12 00 05 62 44 EF 01 01");        // late, to an earlier question
            say("F0 63 7F 31 78");
            assert(!pthread_create(&t, NULL, answerLater, const_cast<char*>("F0 63 71 01 0F 0B 12 00 06 62 F1 50 0F 26 78")));
            pthread_detach(t);
        } else if (s.mode == "pieces") {
            say("F0 63 71 01 0F 0B 12", 19);
            say("00 06 62 F1 50", 20);
            say("0F 26 78", 21);
        } else if (s.mode == "busy") say("F0 63 7F 31 21");
        else if (s.mode == "refused") say("F0 63 7F 31 22");
        else if (s.mode == "leaves") fake_dsi::detach();
    }
    return true;
}
static void raw(const char* way, int, const uint8_t* p, size_t n, void* user) {
    std::string& s = *static_cast<std::string*>(user);
    char t[4];
    s += way;
    for (size_t i = 0; i < n; ++i) { snprintf(t, sizeof(t), " %02X", p[i]); s += t; }
    s += "\n";
}
static void serverUp() {
    fake_dsi::attach();
    const uint8_t client[6] = {0x21, 0x43, 0, 0, 0x55, 0x55};
    fake_dsi::data(nbt::most::kInfoClientResponse, client, 6);
    const uint8_t device[8] = {1, 0, 0, 0, 0x55, 0x01, 0xF0, 0x06};
    fake_dsi::data(nbt::most::kInfoConnect, device, 8);
}
static void test_link() {
    fake_dsi::reset();
    Server s;
    CarDataLink link;
    link.setRaw(&raw, &s.raw);
    fake_dsi::setRequestHook(&onRequest, &s);
    assert(link.open() && !link.ready(10) && !strcmp(link.trouble(), "no answer to the registration"));
    serverUp();
    assert(link.ready(10));
    const Bytes q = hex("22 F1 50"), write = hex("2E F1 50");
    Answer a;
    assert(link.ask(0x12, &write[0], 3, a) == kForbidden && s.asked.empty());
    s.mode = "answer";
    assert(link.ask(0x12, &q[0], 3, a) == kAnswered && readVariant(a.data, a.n) == 0x0F2678);
    assert(s.raw == "tx 63 F0 31 01 0F 0B 12 00 03 22 F1 50\nrx F0 63 71 01 0F 0B 12 00 05 62 44 EF 01 01\nrx F0 63 7F 31 78\n"
                    "rx F0 63 71 01 0F 0B 12 00 06 62 F1 50 0F 26 78\n");
    s.mode = "pieces";
    assert(link.ask(0x12, &q[0], 3, a) == kAnswered && readVariant(a.data, a.n) == 0x0F2678);
    s.mode = "busy";
    assert(link.ask(0x12, &q[0], 3, a) == kOccupied);
    s.mode = "refused";
    assert(link.ask(0x12, &q[0], 3, a) == kNotPassedOn && a.code == 0x22);
    s.mode = "nothing";
    const uint32_t t = CarDataLink::nowMs();
    assert(link.ask(0x12, &q[0], 3, a) == kSilence && CarDataLink::nowMs() - t >= 1900 && CarDataLink::nowMs() - t < 3000);
    say("F0 63 71 01 0F 0B 12 00 06 62 F1 50 0F 26 78");             // nobody waits for it any more
    s.mode = "leaves";
    assert(link.ask(0x12, &q[0], 3, a) == kNoLink);
    s.mode = "pieces";
    serverUp();                                                      // the server is back
    assert(link.ask(0x12, &q[0], 3, a) == kAnswered);
    link.close();
    const std::vector<fake_dsi::Call> c = fake_dsi::snapshot();
    assert(c[c.size() - 2].id == 0x5 && c[c.size() - 1].id == 0x10 && s.asked.size() == 7);
    fake_dsi::reset();
}

// ---- the probe --------------------------------------------------------------------------------------------------------
struct ProbeCar : Car {
    virtual Outcome ask(int ecu, const uint8_t* q, size_t n, Answer& a) {
        if (q[0] != 0x01 || engine != Fine) return Car::ask(ecu, q, n, a);
        Q e = {0, ecu, std::string(reinterpret_cast<const char*>(q), n)};
        log.push_back(e);
        const char* t = q[1] == 0x00 ? "41 00 18 00 00 01" : q[1] == 0x20 ? "41 20 00 00 00 01" : q[1] == 0x40 ? "41 40 00 00 00 01"
            : q[1] == 0x60 ? "41 60 00 00 00 51" : q[1] == 0x80 ? "41 80 00 20 00 00" : q[1] == 0x05 ? "41 05 7B"
            : q[1] == 0x7A ? "41 7A 01 00 7B 00 00 00 00" : q[1] == 0x7C ? "41 7C 03 0F A0 19 64 00 00 00 00" : "41 8B 07 03 40 00 00 00 00";
        const Bytes b = hex(t);
        a.n = b.size();
        memcpy(a.data, &b[0], b.size());
        return kAnswered;
    }
};
static bool goOn(void* left) { return !left || (*static_cast<int*>(left))-- > 0; }
static std::string probe(ProbeCar& car, int* left, bool& whole) {
    FILE* f = tmpfile();
    assert(f);
    whole = CarProbe(car, f, 0, &goOn, left).run();
    std::string t;
    rewind(f);
    for (int c; (c = fgetc(f)) != EOF;) t += char(c);
    fclose(f);
    return t;
}
static bool has(const std::string& t, const char* s) { return t.find(s) != std::string::npos; }
static void test_probe() {
    bool whole;
    ProbeCar car;
    car.regen = true;
    car.egtC = 610;
    const std::string t = probe(car, 0, whole);
    assert(whole && car.log.size() == 19 && has(t, "probe done, 19 questions"));
    assert(has(t, "engine type 0F2678, DDE 8.3") && has(t, "gearbox type 0F21D0") && has(t, "all six at once") && has(t, "= 5 C"));
    assert(has(t, "regeneration bit 1; regenerating 1, active 1; exhaust 6") && has(t, "soot 30.0 g") && has(t, "312 km") && has(t, "01 7B  filter pressure, bank 2: not in"));
    assert(has(t, "RUNNING"));
    for (size_t i = 0; i < car.log.size(); ++i)
        for (size_t k = i + 1; k < car.log.size(); ++k) assert(car.log[i].ecu != car.log[k].ecu || car.log[i].bytes != car.log[k].bytes);
    ProbeCar mute;
    mute.engine = Car::Mute;
    assert(has(probe(mute, 0, whole), "no answer") && whole && mute.log.size() == 4);      // twice, then the gearbox
    ProbeCar busy;
    busy.engine = Car::Busy;
    assert(has(probe(busy, 0, whole), "somebody else") && !whole && busy.log.size() == 1);
    ProbeCar left;
    int n = 5;
    assert(has(probe(left, &n, whole), "not in P") && !whole && left.log.size() == 5);
}

static void test_files() {
    char dir[] = "/tmp/nbt_car_data_XXXXXX";
    assert(mkdtemp(dir) && chdir(dir) == 0);
    PermitText p = {7, 3, 1, 0, 40}, q;
    char t[128];
    printPermit(t, sizeof(t), p);
    assert(replaceFile("permit", t, strlen(t)) && access("permit.tmp", F_OK) != 0 && readPermit("permit", q));
    assert(q.seq == 7 && q.drive == 3 && q.ask == 1 && q.park == 0 && q.warm == 40);
    assert(replaceFile("permit", "v=1 seq=7 ask=1", 15) && !readPermit("permit", q) && !readPermit("nothing", q));
    assert(!replaceFile("no/such/dir", t, 3));
    PermitWatch w;
    assert(!w.fresh(true, 1, 0) && w.fresh(true, 2, 2000) && w.fresh(true, 2, 8999) && !w.fresh(true, 2, 9000) && w.fresh(true, 3, 9500) && !w.fresh(false, 0, 9600));
    assert(!w.fresh(true, 3, 9700));
    assert(!takeProbeRequest("probe"));
    assert(replaceFile("probe", "", 0) && takeProbeRequest("probe") && access("probe", F_OK) != 0);
    const time_t off[2] = {time(NULL) - 60, time(NULL) + 3600};      // left over, and from before the clock was set
    for (int i = 0; i < 2; ++i) {
        utimbuf u = {off[i], off[i]};
        assert(replaceFile("probe", "", 0) && utime("probe", &u) == 0 && !takeProbeRequest("probe") && access("probe", F_OK) != 0);
    }
    assert(inRam("/tmp") && !inRam("/var") && !inRam("/nothing/here"));
    assert(symlink("/var", "link") == 0 && !inRam("link"));
    unlink("link");
    unlink("permit");
    assert(chdir("/") == 0 && rmdir(dir) == 0);
}

int main() {
    test_only_reads();
    test_reports();
    test_values();
    test_quiet_unless_driving();
    test_counts();
    test_each_on_its_own();
    test_missing_value();
    test_nothing_old_on_the_hud();
    test_regeneration();
    test_link();
    test_probe();
    test_files();
    printf("ok\n");
    return 0;
}
