// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Settings > "HUD" and "Debug" in the iDrive app itself: every row pressed as iDrive would, then what the
// menu shows and what the files say, read the way nbt-aad reads them. The app is compiled into this test; of BMW's
// framework only the calls these pages make are here, the rest stays unresolved (Makefile run-test_hud_pages).
#include "../rhmiapp/nbt_aad_app.cpp"

#include <assert.h>
#include <map>
#include <string>

static std::map<unsigned, bool> g_bools;
static std::map<unsigned, std::string> g_texts;
static std::map<unsigned, unsigned> g_ids;
static std::map<unsigned, bool> g_visible;
static std::map<unsigned, bmw::ActionDelegate> g_actions;
static std::map<std::string, bmw::CdsDelegate> g_cds;

namespace bmw {
template <typename T> BasicString<T>::BasicString(const T* s) : m_data((T*)strdup((const char*)s)) {}   // char only here
template <typename T> BasicString<T>::~BasicString() { free(m_data); }
Parcel::Parcel(bool v) { m_storage[0] = v; }
Parcel::~Parcel() {}
void PluginApp::setProperty(unsigned id, unsigned property, const Parcel& v) {
    if (property == kPropVisible) g_visible[id] = *(const unsigned char*)&v != 0;
}
TextID::TextID(unsigned id) : m_id(id), m_type(0x28) {}
void PluginApp::addHandler(unsigned id, const ActionDelegate& d) {
    assert(!g_actions.count(id));                        // two handlers on one action: the last would win
    g_actions[id] = d;
}
void PluginApp::cdsAddPropertyChangedEventHandler(BasicString<char>& prop, unsigned, const CdsDelegate& d) {
    assert(!g_cds.count(prop.raw()));                    // handlers are keyed by the name: a second one takes the first's place
    g_cds[prop.raw()] = d;
}
void PluginApp::updateModel(unsigned id, bool v) { g_bools[id] = v; }
void PluginApp::updateModel(unsigned id, const BasicString<char>& t) {
    for (const char* p = t.raw(); *p; ++p) assert((unsigned char)*p < 0x80);   // the car garbles anything else here
    g_texts[id] = t.raw();
}
void PluginApp::updateModel(unsigned id, const TextID& t) { memcpy(&g_ids[id], &t, sizeof(unsigned)); }
}

static void press(unsigned action) {
    static unsigned char parcel[64];
    assert(g_actions.count(action));
    g_actions[action].stub(0, *(const bmw::Parcel*)parcel);
}
static std::string path(const char* name) { return nbt::dataFile(name).c_str(); }
static std::string content(const char* name) {
    char t[2048];
    aa_cluster::hud::read_text(path(name).c_str(), t, sizeof(t));
    return t;
}
static void put(const char* name, const char* text) {
    FILE* f = fopen(path(name).c_str(), "w");
    assert(f);
    fputs(text, f);
    fclose(f);
}
static const aa_cluster::hud::HudOptions& daemon_options() {   // nbt-aad's reader, looking again at once
    static aa_cluster::hud::HudOptions o;
    aa_cluster::hud::hud_options_cache().checked = 0;
    aa_cluster::hud::hud_options_now(o);
    return o;
}

int main() {
    static unsigned char storage[1024];
    bmw::PluginApp* app = (bmw::PluginApp*)storage;      // no member of the real class is touched here
    g_app = g_runApp = app;
    addHudPageActions(app);
    addAction(app, kActHudViewBeta, &onHudBetaToggle);
    unlink(aa_cluster::hud::kSimulationFile);

    put("hud-vector.conf", "cruise_km = 5\nlang = pl\ncomma = on\n[big]\nicon = 110\n");
    put("idrive-language", "18\n");
    showHudPages(app);
    assert(g_bools[kHudCruiseModels[1]] && !g_bools[kHudCruiseModels[3]]);   // the file's 5 km
    assert(g_texts[kDebugLine2Model] == "Testy: brak" && g_bools[kHudSimModels[0]]);
    assert(!g_bools[kHudViewBetaModel]);

    press(kActHudViewBeta);
    assert(nbt::flagSet("hud-beta") && g_bools[kHudViewBetaModel]);

    for (unsigned i = 0; i < kHudBoxCount; ++i) {        // each box, there and back, in the menu and in nbt-aad
        const bool was = g_bools[kHudBoxes[i].model];
        press(kHudBoxes[i].action);
        assert(g_bools[kHudBoxes[i].model] == !was);
        assert(aa_cluster::hud::hud_option_on(daemon_options(), kHudBoxes[i].key) == !was && !daemon_options().errors);
        press(kHudBoxes[i].action);
        assert(g_bools[kHudBoxes[i].model] == was);
        assert(aa_cluster::hud::hud_option_on(daemon_options(), kHudBoxes[i].key) == was);
    }
    for (int i = 0; i < 5; ++i) {
        press(kHudCruiseActions[i]);
        for (int k = 0; k < 5; ++k) assert(g_bools[kHudCruiseModels[k]] == (k == i));
        assert(daemon_options().base.cruise_m == kHudCruiseKm[i] * 1000u);
    }

    for (int n = 0; n < 40; ++n) press(kHudSteps[0].action);   // stops at its limit
    assert(daemon_options().base.style.icon_pct == 120 && daemon_options().profiles[0].style.icon_pct == 110);
    press(kHudSteps[6].action);                          // "higher" is a smaller road_y
    assert(daemon_options().base.style.road_y == 116);
    assert(g_texts[kHudSizesModel] == "Manewr 120 %, ulica 100 %, linie 100 %, pozycja 116");
    press(kActHudSizesReset);
    assert(daemon_options().base.style.icon_pct == 100 && daemon_options().base.style.road_y == 118);
    assert(daemon_options().base.cruise_m == 40000);     // the other rows stay

    for (int i = 1; i < 5; ++i) {
        press(kHudSimActions[i]);
        assert(hudSimulationNow() == i && g_bools[kHudSimModels[i]] && !g_bools[kHudSimModels[0]]);
    }
    for (unsigned i = 0; i < kHudBoxCount; ++i)
        if (!strcmp(kHudBoxes[i].key, "frames") || !strcmp(kHudBoxes[i].key, "vector") ||
            !strcmp(kHudBoxes[i].key, "lanes_bmw")) press(kHudBoxes[i].action);
    put(kMostLogFlag, "1\n");
    showHudPages(app);
    assert(g_texts[kDebugLine2Model] == "Testy: ruch MOST, obrazy mapy (wstrzymane), HUD rysowany, pasy pod linia, symulacja");
    press(kActTestsOff);
    assert(g_texts[kDebugLine2Model] == "Testy: brak" && !nbt::flagSet(kMostLogFlag) && hudSimulationNow() == 0);
    assert(!daemon_options().lanes_bmw && !daemon_options().frames && daemon_options().vector == 0 && daemon_options().base.cruise_m == 40000);

    // The extra car data log: nothing is subscribed before the box is ticked, and nothing twice.
    showCdsLog(app);
    serviceCdsLog();
    assert(!g_bools[kCdsLogModel] && g_cds.empty());
    press(kActCdsLog);
    serviceCdsLog();
    assert(g_bools[kCdsLogModel] && g_cds.empty());      // the app's own subscriptions go first
    g_driveModeSubAt = 0;
    serviceCdsLog();
    assert(g_cds.size() == (size_t)nbt::CdsLog::kCount && g_cds.count("driving.speedDisplayed") && g_cdsLog.on());
    assert(g_texts[kDebugLine2Model] == "Testy: dodatkowe dane auta");
    press(kActTestsOff);
    assert(!nbt::flagSet(kCdsLogFlag) && !g_bools[kCdsLogModel] && g_texts[kDebugLine2Model] == "Testy: brak");
    usleep(1100 * 1000);                                 // the app looks at the file once a second
    serviceCdsLog();
    assert(!g_cdsLog.on());
    press(kActCdsLog);
    usleep(1100 * 1000);
    serviceCdsLog();
    assert(g_cdsLog.on() && g_cds.size() == (size_t)nbt::CdsLog::kCount);
    press(kActCdsLog);

    // Car data: the files its reader looks at, and the rows that need it.
    unlink(nbt::car::kCarDataStateFile);
    assert(!g_bools[kCarDataModel] && !g_visible[kCarNeedsData[0]] && g_bools[kCarGearboxModel] && g_bools[kCarRateModels[1]]);
    assert(g_texts[kCarStateModels[0]] == "Dane z auta: nieaktywne");
    press(kActCarData);
    assert(nbt::flagSet("car-data") && g_bools[kCarDataModel] && g_visible[kCarNeedsData[0]] && g_visible[kCarNeedsData[1]]);
    assert(g_texts[kCarStateModels[1]] == "Dane z auta: brak programu car-data-reader");
    const char state[] = "v=1 seq=7 state=waiting requests=12\n";
    assert(nbt::car::replaceFile(nbt::car::kCarDataStateFile, state, sizeof(state) - 1));
    g_settingsFocused = true;
    serviceCarData(app);
    assert(g_texts[kCarStateModels[0]] == "Dane z auta: czeka na start jazdy, zapytania: 12");
    unlink(nbt::car::kCarDataStateFile);
    press(kActCarGearbox);
    assert(nbt::flagSet("car-no-gearbox") && !g_bools[kCarGearboxModel]);
    press(kCarRateActions[2]);
    press(kActCarLog);
    assert(content("car-rate") == "fast\n" && nbt::flagSet("car-log") && g_bools[kCarRateModels[2]]);
    assert(g_texts[kDebugLine2Model] == "Testy: log odpowiedzi auta, pytania co 10 s");
    press(kActTestsOff);
    assert(content("car-rate") == "normal\n" && !nbt::flagSet("car-log") && nbt::flagSet("car-data"));
    press(kActCarProbe);
    assert(!nbt::flagSet("car-probe.request") && g_ids[kCarProbeRowModel] == kTextCarProbeAgain);
    press(kActCarProbe);
    assert(nbt::car::takeProbeRequest(path("car-probe.request").c_str()) && g_ids[kCarProbeRowModel] == kTextCarProbe);
    press(kActCarData);
    assert(!nbt::flagSet("car-data") && !g_visible[kCarNeedsData[1]]);

    // Sets: the default is the minimal one. A look put together by hand is kept and comes back.
    aa_cluster::hud::HudOptions defaults;
    aa_cluster::hud::hud_options_reset(defaults, 20000, 255);
    for (unsigned i = 0; i < kHudSetKeyCount; ++i)
        assert(aa_cluster::hud::hud_option_on(defaults, kHudSetKeys[i].key) == kHudSetKeys[i].minimal);
    const char* const set_key = kHudSetKeys[0].key;
    press(kHudSetActions[SetFull]);
    assert(g_bools[kHudSetModels[SetFull]] && !g_bools[kHudSetModels[SetMine]]);
    unlink(path(kHudMineName).c_str());
    showHudPages(app);
    assert(!g_visible[kHudMineRow]);
    press(1816);                                         // route off: in no ready-made set
    assert(!strcmp(set_key, "route") && g_bools[kHudSetModels[SetMine]] && g_visible[kHudMineRow]);
    press(kHudSetActions[SetMinimal]);
    assert(g_bools[kHudSetModels[SetMinimal]] && !g_bools[kHudSetModels[SetMine]] && g_visible[kHudMineRow]);
    for (unsigned i = 0; i < kHudSetKeyCount; ++i)
        assert(aa_cluster::hud::hud_option_on(daemon_options(), kHudSetKeys[i].key) == kHudSetKeys[i].minimal);
    press(kHudSetActions[SetMine]);
    assert(g_bools[kHudSetModels[SetMine]] && !aa_cluster::hud::hud_option_on(daemon_options(), "route"));
    assert(aa_cluster::hud::hud_option_on(daemon_options(), "next") && daemon_options().base.cruise_m == 40000);
    press(kHudSetActions[SetFull]);
    assert(g_bools[kHudSetModels[SetFull]] && !daemon_options().errors);
    put(kHudMineName, "route = off\n");                  // a file from before the other rows existed: those as by default
    press(kHudSetActions[SetMine]);
    assert(!aa_cluster::hud::hud_option_on(daemon_options(), "route") && aa_cluster::hud::hud_option_on(daemon_options(), "alert_frame") &&
           aa_cluster::hud::hud_option_on(daemon_options(), "lanes"));
    press(kHudSetActions[SetFull]);

    // Rows that need another one: the alerts' colours, the long stretch card's reasons.
    assert(!daemon_options().alerts && !g_visible[2027] && !g_visible[2035]);
    press(1991);
    assert(g_visible[2027] && g_visible[2035]);
    press(2024);
    assert(g_visible[2031] && !g_visible[2051]);
    press(2024);
    press(1991);
    press(kHudCruiseActions[0]);
    assert(!g_visible[1871]);
    press(kHudCruiseActions[4]);
    assert(g_visible[1871]);

    // No destination: empty at first, one of three.
    assert(g_bools[kHudNightModels[0]] && daemon_options().night == aa_cluster::hud::HudNightAuto);
    for (unsigned n = 1; n <= 3; ++n) {
        const unsigned i = n % 3;   // day, night, back to auto
        press(kHudNightActions[i]);
        for (unsigned k = 0; k < 3; ++k) assert(g_bools[kHudNightModels[k]] == (k == i));
        assert(daemon_options().night == i && !daemon_options().errors);
    }
    assert(g_bools[kHudIdleModels[0]] && daemon_options().base.idle == aa_cluster::hud::HudIdleQuiet);
    for (unsigned i = 3; i-- > 0;) {
        press(kHudIdleActions[i]);
        for (unsigned k = 0; k < 3; ++k) assert(g_bools[kHudIdleModels[k]] == (k == i));
        assert(daemon_options().base.idle == i && !daemon_options().errors);
    }

    // Road alerts: off until the row is ticked, off again after the reset below.
    assert(!g_bools[1992]);
    press(1991);
    assert(g_bools[1992] && daemon_options().alerts);

    // The colour's limits: one of two and one of three, at first above the limit and from +10.
    assert(g_bools[kHudAlertPicks[0].model] && !g_bools[kHudAlertPicks[1].model] && g_bools[kHudAlertPicks[2].model]);
    press(kHudAlertPicks[1].action);
    press(kHudAlertPicks[4].action);
    assert(!g_bools[kHudAlertPicks[0].model] && g_bools[kHudAlertPicks[1].model] && !g_bools[kHudAlertPicks[2].model] && g_bools[kHudAlertPicks[4].model]);
    assert(daemon_options().alert_amber == 5 && daemon_options().alert_red == 20 && !daemon_options().errors);

    // A moment: the request, then what nbt-aad answered on the row, then the row's own text again.
    unlink(aa_cluster::kMomentRequest);
    press(kActMoment);
    assert(!access(aa_cluster::kMomentRequest, F_OK) && g_ids[kMomentRowModel] == kTextMoment + 1);
    unlink(aa_cluster::kMomentRequest);
    press(kActMoment);                                   // while it works: nothing more
    serviceMoment();
    assert(access(aa_cluster::kMomentRequest, F_OK) && g_ids[kMomentRowModel] == kTextMoment + 1);
    for (int r = 0; r < aa_cluster::MomentResults; ++r) {
        if (r) press(kActMoment);
        FILE* f = fopen(aa_cluster::kMomentResult, "w");
        fprintf(f, "%s\n", aa_cluster::moment_result_name(r));
        fclose(f);
        serviceMoment();
        assert(g_ids[kMomentRowModel] == kTextMoment + 2 + unsigned(r) && access(aa_cluster::kMomentResult, F_OK) && !g_momentAskedMs);
    }
    g_momentShownMs = nowMs() - 9000;
    serviceMoment();
    assert(g_ids[kMomentRowModel] == kTextMoment);
    press(kActMoment);                                   // nbt-aad does not answer
    g_momentAskedMs = nowMs() - 21000;
    serviceMoment();
    assert(g_ids[kMomentRowModel] == kTextMoment + 5 && access(aa_cluster::kMomentRequest, F_OK));

    // The load test: asked for, runs, done; then nobody answers. The page's lines in the menu's language.
    using namespace nbt::load;
    FILE* w;
    unlink(kLoadRequest); unlink(kLoadState); unlink(kLoadNow);
    refreshSettingsPage(kLoadPageState, app);
    assert(g_ids[kLoadRowModel] == kTextLoadTest && g_texts[kLoadLineModels[0]].find("brak danych") != std::string::npos && g_texts[kLoadLineModels[2]].empty());
    w = fopen(kLoadNow, "w"); fputs("431|512|1024|87|-1\n", w); fclose(w);
    press(kActLoadTest);
    assert(!access(kLoadRequest, F_OK) && g_ids[kLoadRowModel] == kTextLoadTest + LoadRunning);
    unlink(kLoadRequest);
    press(kActLoadTest);                                 // while it works: nothing more
    assert(access(kLoadRequest, F_OK));
    w = fopen(kLoadState, "w"); fputs("done\n", w); fclose(w);
    put(kLoadResultName, "182|turn|HUD: strzalka|HUD: maneuver\n5|x|Y|Z\n");
    g_settingsFocused = true;
    serviceLoad(app);
    assert(g_ids[kLoadRowModel] == kTextLoadTest + LoadDone && g_loadState == LoadDone);
    assert(g_texts[kLoadLineModels[0]] == "Radio: 43,1 %, wolne 512 z 1024 MB" && g_texts[kLoadLineModels[1]] == "Android Auto: 8,7 %, HUD: ?");
    assert(g_texts[kLoadLineModels[2]] == "HUD: strzalka: 1,8 %" && g_texts[kLoadLineModels[3]] == "Y: 0,0 %" && g_texts[kLoadLineModels[4]].empty());
    unlink(kLoadState);
    press(kActLoadTest);
    g_loadAskedMs = nowMs() - 9000;
    usleep(1100000);
    serviceLoad(app);
    assert(g_ids[kLoadRowModel] == kTextLoadTest + LoadFailed && access(kLoadRequest, F_OK) && !g_loadAskedMs);
    g_settingsFocused = false;
    unlink(kLoadNow);

    press(kActHudReset);                                 // the first press only asks
    assert(g_ids[kHudResetRowModel] == kTextHudResetAgain && !content("hud-menu.conf").empty());
    press(kActHudReset);
    assert(g_ids[kHudResetRowModel] == kTextHudReset && content("hud-menu.conf").empty());
    assert(!g_bools[1992] && !daemon_options().alerts && daemon_options().alert_red == 10 && daemon_options().alert_colour);
    assert(daemon_options().base.cruise_m == 5000 && nbt::flagSet("hud-beta"));   // the file and the beta stay
    assert(content("hud-vector.conf") == "cruise_km = 5\nlang = pl\ncomma = on\n[big]\nicon = 110\n");
    printf("hud_pages: all tests passed\n");
    return 0;
}
