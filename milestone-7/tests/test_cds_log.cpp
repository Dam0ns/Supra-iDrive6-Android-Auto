// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test for rhmiapp/cds_log.hpp. The value layouts are those of an F40 with EntryNav2.
#include "../rhmiapp/cds_log.hpp"
#include <assert.h>
#include <stdio.h>

int main() {
    const uint32_t t0 = 0xFFFFFF00u;                     // the clock wraps during the test
    nbt::CdsLog log;
    log.value(0, "{\"speedDisplayed\":0}");
    assert(log.next(t0, 3, 4) == "");                    // off: silent, but remembered
    log.set_on(true, t0);
    assert(log.next(t0, 3, 4) == "driving.speedDisplayed = '{\"speedDisplayed\":0}'");
    assert(log.next(t0, 3, 4) == "gear=3 mode=4 shown=0");
    assert(log.next(t0 + 5000, 3, 4) == "");             // nothing new

    log.value(1, "{\"speedActual\":118}");
    log.value(0, "{\"speedDisplayed\":121}");
    log.value(0, "{\"speedDisplayed\":122}");
    log.value(2, "{\"error\":401}");
    log.value(3, "{\"torque\":-39}");
    log.value(4, "{\"fuel\":{\"range\":498,\"reserve\":0,\"tanklevel\":37}}");
    log.value(5, "{\"battery\":97}");
    assert(log.next(t0 + 5000, 12, -1) == "driving.speedActual = '{\"speedActual\":118}'");
    assert(log.next(t0 + 5000, 12, -1) == "engine.RPMSpeed = '{\"error\":401}'");
    for (int i = 0; i < 3; ++i) assert(log.next(t0 + 5000, 12, -1).find(" = '{") != std::string::npos);
    assert(log.next(t0 + 5000, 12, -1) ==
           "gear=12 mode=? shown=122(2) actual=118(1) rpm=error401(1) torque=-39(1) fuel=37/498(1) battery=97(1)");

    log.value(1, "{\"speedActual\":119}");
    assert(log.next(t0 + 6999, 12, 4) == "");            // at most one line in 2 s
    assert(log.next(t0 + 7000, 12, 4).find("actual=119(1)") != std::string::npos);
    log.value(2, "{\"RPMSpeed\":1500}");                 // an error that ends is shown as it came
    assert(log.next(t0 + 7100, 12, 4) == "engine.RPMSpeed = '{\"RPMSpeed\":1500}'");

    assert(log.next(t0 + 30000, 12, 4) == "no answer in 30 s: sensors.tirePressureWarning, driving.sliActualSpeedLimitInfo");
    log.next(t0 + 30000, 12, 4);
    assert(log.next(t0 + 90000, 12, 4) == "");           // said once
    log.value(6, "{\"tirePressureWarning\":{\"status\":0}}");
    log.next(t0 + 90000, 12, 4);
    assert(log.next(t0 + 90000, 12, 4).find(" tyres=0(1)") != std::string::npos);
    log.value(6, "x");                                   // not the layout we know
    assert(log.next(t0 + 95000, 12, 4).find(" tyres=?(1)") != std::string::npos);
    log.value(7, "{\"sliActualSpeedLimitInfo\":{\"actualClearingSpeedLimit\":255,\"actualSpeedLimit\":90}}");
    assert(log.next(t0 + 97000, 12, 4).find("driving.sliActualSpeedLimitInfo = '{") == 0);
    assert(log.next(t0 + 97000, 12, 4).find(" limit=90/255(1)") != std::string::npos);
    log.value(-1, "x");
    log.value(nbt::CdsLog::kCount, "x");

    log.set_on(false, t0 + 97000);
    log.value(1, "{\"speedActual\":50}");
    assert(log.next(t0 + 99000, 5, 4) == "");
    log.set_on(true, t0 + 100000);                       // again: every last answer first, no old counts
    for (int i = 0; i < nbt::CdsLog::kCount; ++i) assert(log.next(t0 + 100000, 5, 4).find(" = '") != std::string::npos);
    assert(log.next(t0 + 100000, 5, 4) == "gear=5 mode=4 shown=122 actual=50 rpm=1500 torque=-39 fuel=37/498 battery=97 tyres=? limit=90/255");
    log.value(0, std::string(5000, 'z'));
    log.set_on(false, t0 + 100000);
    log.set_on(true, t0 + 100000);
    assert(log.next(t0 + 100000, 5, 4).size() < 300);    // fits alog's buffer
    printf("test_cds_log: all passed\n");
    return 0;
}
