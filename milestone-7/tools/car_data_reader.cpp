// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// car-data-reader: the particulate filter and the gearbox oil for the HUD, asked rarely and only while driving, through
// the head unit's MOST tunnel. A process of its own, so that whatever happens to it costs only its values. docs/car-data.md
//   car-data-reader              says what it would ask; sends nothing
//   car-data-reader --probe      asks everything once (car parked, engine running) and prints every message in full
//   car-data-reader --run        in the background; nbt-aad starts it while the setting is on. Ends when its input closes,
//                                so it never outlives nbt-aad.
#include "../src/car/car_data_files.hpp"
#include "../src/car/car_data_link.hpp"
#include "../src/car/car_data_probe.hpp"
#include "../src/car/car_status.hpp"
#include "../src/nbt_paths.hpp"

#include <poll.h>
#include <signal.h>

using namespace nbt::car;

static volatile sig_atomic_t g_stop = 0;
static void onSignal(int) { g_stop = 1; }

static bool parentGone() {
    pollfd p = {0, POLLIN, 0};
    char c;
    return poll(&p, 1, 0) > 0 && read(0, &c, 1) <= 0;
}

static bool probeByHand(void*) { return !g_stop; }

struct Running {
    PermitWatch watch;
    PermitText permit;
    bool fresh;
    unsigned stateSeq;
    void look() {
        PermitText p;
        const bool have = readPermit(kCarPermitFile, p);
        fresh = watch.fresh(have, have ? p.seq : 0, CarDataLink::nowMs());
        if (have) permit = p;
    }
    void state(const char* s, unsigned requests) {
        char t[128];
        const int n = snprintf(t, sizeof(t), "v=1 seq=%u state=%s requests=%u\n", ++stateSeq, s, requests);
        replaceFile(kCarDataStateFile, t, size_t(n));
    }
};
static bool probeFromMenu(void* user) {
    Running& r = *static_cast<Running*>(user);
    r.look();
    r.state("probe", 0);
    return !g_stop && !parentGone() && r.fresh && r.permit.park;
}

static uint32_t rate(bool atStart) {
    char t[16];
    if (!nbt::flagText(kCarRateFile, t, sizeof(t))) return kRateNormal;
    if (!strcmp(t, "slow")) return kRateSlow;
    if (strcmp(t, "fast")) return kRateNormal;
    if (!atStart) return kRateFast;
    replaceFile(nbt::dataFile(kCarRateFile).c_str(), "normal\n", 7);   // fast is for one drive
    return kRateNormal;
}

static int run() {
    if (!inRam("/tmp")) {
        printf("/tmp is not a RAM disk here: not running, nothing is written over and over to flash or USB\n");
        return 1;
    }
    CarDataLink link;
    CarData data(link);
    Running r;
    memset(&r.permit, 0, sizeof(r.permit));
    r.fresh = false;
    r.stateSeq = 0;
    CarDataIn in;
    memset(&in, 0, sizeof(in));
    in.period = rate(true);
    uint32_t flagsAt = CarDataLink::nowMs() - 1000, writtenAt = flagsAt - 2000, seq = 0, variant = 0;
    const char* said = "";
    bool on = true;
    printf("started\n");
    while (!g_stop && !parentGone()) {
        const uint32_t now = CarDataLink::nowMs();
        r.look();
        if (uint32_t(now - flagsAt) >= 1000) {
            flagsAt = now;
            on = nbt::flagSet(kCarDataFlag);
            in.gearbox = !nbt::flagSet(kCarNoGearboxFlag);
            in.period = rate(false);
            link.setRaw(nbt::flagSet(kCarLogFlag) ? &CarProbe::raw : 0, stdout);
            const nbt::FilePath request = nbt::dataFile(kCarProbeRequest);
            // nbt-aad may only just have started this process for the request: its permit is believed at its second count
            for (int i = 0; i < 12 && !r.fresh && !g_stop && access(request.c_str(), F_OK) == 0; ++i) { usleep(500000); r.look(); }
            if (takeProbeRequest(request.c_str())) {
                if (!r.fresh || !r.permit.park) printf("probe asked for, but the car is not in P: not done\n");
                else {
                    link.setRaw(&CarProbe::raw, stdout);
                    CarProbe(link, stdout, 1000, &probeFromMenu, &r).run();
                }
                flagsAt = now - 1000;
                continue;
            }
            if (!on) break;
        }
        in.ask = r.fresh && r.permit.ask;
        in.drive = r.permit.drive;
        in.gearboxWarm = r.permit.warm;
        in.cable = false;       // no sign of a plugged-in cable is proven on the G31 yet (docs/car-data.md)
        data.step(in, now);
        if (data.variant() != variant) {
            variant = data.variant();
            printf("engine type %06X%s\n", unsigned(variant), knownDde(variant) ? "" : ": not a known one, left alone");
        }
        if (strcmp(said, data.state())) printf("%s (%u questions this drive)\n", said = data.state(), unsigned(data.requests()));
        char line[240];
        if (data.news(line, sizeof(line), now)) printf("%s\n", line);
        if (uint32_t(now - writtenAt) >= 2000) {
            writtenAt = now;
            char t[320];
            const int n = data.print(t, sizeof(t), ++seq, CarDataLink::nowMs());
            if (!replaceFile(kCarStatusFile, t, size_t(n)) && seq == 1) printf("can't write %s: %s\n", kCarStatusFile, strerror(errno));
            r.state(data.state(), data.requests());
        }
        usleep(500000);
    }
    alarm(5);                   // signing off must not keep the process
    link.close();
    unlink(kCarStatusFile);
    unlink(kCarDataStateFile);
    printf("ended\n");
    return 0;
}

int main(int argc, char** argv) {
    setvbuf(stdout, NULL, _IOLBF, 0);
    nbt::initPaths(argv[0]);
    signal(SIGPIPE, SIG_IGN);
    signal(SIGINT, onSignal);
    signal(SIGTERM, onSignal);
    signal(SIGHUP, onSignal);
    int rc = 0;
    if (argc == 2 && !strcmp(argv[1], "--run")) rc = run();
    else if (argc == 2 && !strcmp(argv[1], "--probe")) {
        CarDataLink link;
        link.setRaw(&CarProbe::raw, stdout);
        if (!link.open() || !link.ready(5000)) {
            printf("no way to the car through MOST: %s. Nothing was asked.\n", link.trouble());
            rc = 1;
        } else rc = CarProbe(link, stdout, 1000, &probeByHand, NULL).run() ? 0 : 1;
        alarm(5);
        link.close();
    } else {
        printf("car-data-reader: reads only, through the head unit's MOST tunnel. Nothing was sent. --probe would ask once:\n"
               "  engine 12:   22 F150 type; 01 00/20/40/60/80 which OBD values exist, then of those 05 7A 7B 7C 8B;\n"
               "               22 467E 5372 44EF 44BE 5371 44BF, one by one and together\n"
               "  gearbox 18:  22 F150 type, 22 DA12 oil temperature\n"
               "Car parked, engine running, no diagnostic cable or app at work.\n");
        rc = argc == 1 ? 0 : 2;
    }
    fflush(stdout);
    _exit(rc);                  // the DSI library's thread has no end of its own
}
