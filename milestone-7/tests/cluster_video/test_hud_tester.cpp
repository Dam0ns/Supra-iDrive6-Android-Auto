// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// tools/hud-tester's interface, built natively: it draws what the player draws, and keeps the car's rules between frames.
// With an argument it only prints tester_selfcheck(), for tools/hud-tester/pack.py.
#include "tools/hud-tester/hud_tester.cpp"
#include <stdlib.h>

#define CHECK(x) do { if (!(x)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)

static unsigned now_ms = 1000;
static int options(const char* s) { snprintf(tester_text(), TextSize, "%s", s); return tester_options(); }
static void say(int which, const char* s) { snprintf(tester_text(), TextSize, "%s", s); tester_words(which); }
static void after(unsigned ms) { now_ms += ms; CHECK(tester_frame(now_ms) >= 0); }
static void oil(int degrees) { tester_car(degrees, 80, 10, -1000, -1, -1000, 50); }

int main(int argc, char**) {
    if (argc > 1) { printf("%u\n", tester_selfcheck()); return 0; }

    tester_reset();
    CHECK(options("lang = pl\ncomma = on\n") == 0);
    CHECK(options("icon = 500\nlang = pl\n") == 1 && strstr(tester_text(), "icon"));
    options("lang = pl\ncruise_km = 5\n");

    // the same pixels as the renderer called directly
    tester_view(ViewVector);
    tester_step(1, 8, 250, 18, 1, 0, 0);
    say(0, "250");
    say(1, "631 Fabryczna");
    after(100);
    static uint8_t direct[W * H * 4];
    hud::Canvas cv = {direct, W, H, W * 4};
    hud::render_hud(t.shown, now_ms, cv, 255);
    for (int i = 0; i < W * H; ++i)
        CHECK(direct[i * 4] == tester_pixels()[i * 4 + 2] && direct[i * 4 + 1] == tester_pixels()[i * 4 + 1] &&
              direct[i * 4 + 2] == tester_pixels()[i * 4]);
    now_ms += 10;
    CHECK(tester_frame(now_ms) == 0);   // nothing new

    // the icon comes from the made-up phone picture, only in the beta
    snprintf(tester_text(), TextSize, "12 min\n20 km\n15:31");
    CHECK(tester_draw_phone(1, 1, 8, 0, 7) == 1 && icon.next.w > 0 && icon.traffic == TrafficGreen);
    after(100);
    CHECK(!t.shown.icon);
    tester_view(ViewBeta);
    after(100);
    CHECK(t.shown.icon == &icon && tester_fact(13) == ViewBeta);
    options("vector = on\nlang = pl\ncruise_km = 5\n");
    after(100);
    CHECK(tester_fact(13) == ViewVector && !t.shown.icon);
    options("lang = pl\ncruise_km = 5\n");
    tester_no_card();
    after(100);
    CHECK(!t.shown.icon);

    // the warm-up dot
    oil(20); after(1000); CHECK(tester_fact(0) == DotCold);
    oil(70); after(1000); CHECK(tester_fact(0) == DotYellow);
    oil(85); after(1000); CHECK(tester_fact(0) == DotGreen);
    after(11000); CHECK(tester_fact(0) == DotNone);

    // too hot: after 16 s; far away with that reason: the cruise card, back at 90 %
    oil(134); after(1000); CHECK(!(tester_fact(1) & StatusHotOil));
    tester_step(2, 24, 6000, 200, 3, 0, 0);
    after(1000); CHECK(!tester_fact(2));
    after(16000); CHECK((tester_fact(1) & StatusHotOil) && tester_fact(2));
    tester_step(2, 24, 4600, 150, 3, 0, 0); after(1000); CHECK(tester_fact(2));
    tester_step(2, 24, 4400, 150, 3, 0, 0); after(1000); CHECK(!tester_fact(2));
    tester_restart(); after(1000); CHECK(!tester_fact(1));

    // a saved moment: the car's packet, drawn as the car did with the same options, and back
    options("lang = pl\nicon = 90\n");
    NavVectorFields car;
    nav_clear(car);
    car.flags = FlagGuidance | FlagStepMetres;
    car.aa_type = 7; car.step_m = 180; car.has_style = true; car.style = hud::hud_active(t.options, now_ms).style; car.style.bar_m = 600;
    nav_set_text(car.road, NavTextMax, "S8 Bia\xC5\x82ystok");
    car.alert_state = AlertSection; car.alert_type = AlertAverageSpeed; car.alert_m = 3400; car.alert_limit = 120; car.alert_avg = 124;
    car.alert_flags = LevelOver << AlertLevelShift; car.alert_hint = 112;
    const unsigned size = nav_vector_payload(tester_saved_packet(), MaxNavPayload, car);
    CHECK(size && !tester_replay(int(size) - 1) && tester_replay(int(size)));
    tester_view(ViewVector);
    after(100);
    hud::NavState st;
    st.f = car; st.icon = 0; st.received_ms = now_ms;
    hud::render_hud(st, now_ms, cv, 255);
    for (int i = 0; i < W * H; ++i) CHECK(direct[i * 4] == tester_pixels()[i * 4 + 2] && direct[i * 4 + 2] == tester_pixels()[i * 4]);
    CHECK(!tester_replay(0));
    after(100);
    CHECK(t.shown.f.aa_type != 7 && !t.shown.f.alert_state);

    CHECK(tester_selfcheck() == tester_selfcheck());
    printf("PASS hud tester\n");
    return 0;
}
