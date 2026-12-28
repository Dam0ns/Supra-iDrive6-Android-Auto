// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// The HUD on command: what the words mean, what goes to the player and when, and when it ends by itself.
#undef NDEBUG
#include <assert.h>
#include <string>
#include <utime.h>
#include "cluster/video/hud_remote_feed.hpp"
#include "cluster/video/hud_bmw_lanes.hpp"
using namespace aa_cluster;
using namespace aa_cluster::remote;

static const char* const kFile = "remote-test.cmd";
static const char* const kStatus = "remote-test.status";

static void put(const char* path, const std::string& text) {
    FILE* f = fopen(path, "wb");
    assert(f && fwrite(text.data(), 1, text.size(), f) == text.size());
    fclose(f);
}
static std::string status() {
    char line[300];
    hud::read_text(kStatus, line, sizeof(line));
    return line;
}
static bool begins(const std::string& s, const char* with) { return s.compare(0, strlen(with), with) == 0; }

struct Frame { unsigned method; Bytes body; };
static std::vector<Frame> frames_of(const uint8_t* p, size_t n) {
    std::vector<Frame> out;
    while (n) {
        assert(n >= 4);
        Frame f;
        f.method = p[0] << 8 | p[1];
        const size_t size = p[2] << 8 | p[3];
        assert(size >= 4 && size <= RemoteFrameMax && size <= n - 4);
        f.body.assign(p + 4, p + 4 + size);
        out.push_back(f);
        p += 4 + size;
        n -= 4 + size;
    }
    return out;
}
static bool holds(const std::vector<Frame>& frames, const char* ascii) {   // the cluster's texts are UTF-16BE
    std::string text;
    for (; *ascii; ++ascii) { text += '\0'; text += *ascii; }
    for (size_t i = 0; i < frames.size(); ++i)
        if (std::string(frames[i].body.begin(), frames[i].body.end()).find(text) != std::string::npos) return true;
    return false;
}
static const Bytes& pip(const std::vector<Frame>& frames) {
    for (size_t i = 0; i < frames.size(); ++i)
        if (kombi::pip::detail::isPipReference(frames[i].method, &frames[i].body[0], unsigned(frames[i].body.size()))) return frames[i].body;
    assert(!"the picture's frame is in every update");
    return frames[0].body;
}

static void test_words() {
    RemoteCommand c;
    assert(c.nothing() && c.read("turn = roundabout; exit = 3; angle=135; dist = 1,2 km\nroad = ul. Puławska; time = 60") == RemoteCommand::Taken);
    assert(c.page && c.f.aa_type == 35 && c.f.exit_number == 3 && c.f.exit_angle == 135 && c.f.step_m == 1200 && c.seconds == 60);
    assert(!strcmp(c.f.dist_text, "1,2") && c.f.aa_unit == 3 && !strcmp(c.f.road, "ul. Puławska") && c.f.has(FlagGuidance));
    assert(c.read("lanes = left straight+right* right*") == RemoteCommand::Taken && c.f.lanes == 3 && c.f.lane[1].count == 2 &&
           !c.f.lane[1].highlighted[0] && c.f.lane[1].highlighted[1] && c.f.exit_number == 3);   // it adds to what is there
    const char* const bad[] = {"turn", "turn = up", "colour = red", "dist = far", "dist = 5 miles", "exit = 99", "icon.x = far", "image = x.png",
                               "lanes = left,right", "time = 100000", "bmw.bar = 101", "ours = off", "look.nothing = 1"};
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i) {
        RemoteCommand d(c);
        assert(d.read((std::string("road = other; ") + bad[i]).c_str()) == RemoteCommand::Bad && d.error[0] && !strcmp(d.f.road, "ul. Puławska"));
    }
    assert(c.read("off") == RemoteCommand::Off);
    assert(c.read("reset") == RemoteCommand::Taken && c.nothing() && !c.f.road[0]);

    hud::HudOptions o;
    hud::hud_options_reset(o, 0, 255);
    NavVectorFields f;
    assert(c.read("alert = average; alert_avg = 131; alert_limit = 120; alert_dist = 2 km; all.y = 12; icon.size = 90; grid = on; look.accent = 00ff00") ==
           RemoteCommand::Taken);
    c.fields(hud::hud_active(o, 0), f);
    assert(f.alert_state == AlertSection && f.alert_m == 2000 && f.style.place[PlaceAll].y == 12 && f.style.place[PlaceIcon].size == 90 && f.style.grid);
    assert(c.read("all.y = 15") == RemoteCommand::Taken && c.looks == 4);   // the same key again takes its old place
    uint8_t wire[MaxNavPayload];
    NavVectorFields back;
    c.fields(hud::hud_active(o, 0), f);
    assert(parse_nav_vector(wire, nav_vector_payload(wire, sizeof(wire), f), back) && back.style.place[PlaceAll].y == 15 && back.style.grid);
}

static void test_bmw() {
    RemoteCommand c;
    Bytes p;
    assert(c.read("bmw = right; bmw.dist = 200 m; bmw.road = Marszalkowska; bmw.bar = 40; bmw.lanes = left right*") == RemoteCommand::Taken);
    assert(c.bmw && !c.page && c.bmw_direction == nbt::kombinav::kombiDirection(8) && c.bmw_direction && bmw_payload(c, p));
    const size_t now = p[4] << 24 | p[5] << 16 | p[6] << 8 | p[7];
    std::vector<Frame> on = frames_of(&p[RemoteHeaderSize], now), back = frames_of(&p[RemoteHeaderSize + now], p.size() - RemoteHeaderSize - now);
    assert(holds(on, "Marszalkowska") && holds(on, "200") && !holds(back, "Marszalkowska") && !back.empty());
    // Our picture stays in the graph: the resource is not the "none" that takes it out.
    assert(be32(&pip(on)[35]) != kombi::pip::detail::NoResourceId && be32(&pip(back)[35]) != kombi::pip::detail::NoResourceId);
    assert(c.read("ours = hide") == RemoteCommand::Taken && bmw_payload(c, p));
    const size_t hidden = p[4] << 24 | p[5] << 16 | p[6] << 8 | p[7];
    on = frames_of(&p[RemoteHeaderSize], hidden);
    back = frames_of(&p[RemoteHeaderSize + hidden], p.size() - RemoteHeaderSize - hidden);
    assert(be32(&pip(on)[35]) == kombi::pip::detail::NoResourceId && be32(&pip(back)[35]) != kombi::pip::detail::NoResourceId);
    assert(c.read("bmw = off") == RemoteCommand::Taken && !c.bmw && !c.hide && c.read("bmw = 17") == RemoteCommand::Taken && c.bmw_direction == 17);
}

struct Desk {
    RemoteFeed feed;
    RemoteNow n;
    hud::HudProfile look;
    uint32_t now;
    Desk() : feed(kFile, kStatus), now(5000) {
        hud::HudOptions o;
        hud::hud_options_reset(o, 0, 255);
        look = hud::hud_active(o, 0);
        n.on = n.picture = n.navigation = true;
        n.car.park = 1;
        feed.start();
    }
    // The kinds of what goes to the player in the next `ms`, one letter each: E P I U B A.
    std::string run(unsigned ms, bool* back = 0) {
        std::string out;
        Bytes p;
        for (unsigned i = 0; i < ms; i += 50) {
            now += 50;
            const bool b = feed.look(n, now);
            if (back && b) *back = true;
            while (feed.next(look, now, p)) {
                assert(p[0] == 1 && p.size() >= RemoteHeaderSize && p.size() <= MaxPayload);
                out += "EPIUBA"[p[1]];
            }
        }
        return out;
    }
    std::string say(const char* words, bool* back = 0) { put(kFile, words); return run(250, back); }
};

static void test_feed() {
    put(kFile, "turn = right");
    Desk d;
    assert(access(kFile, F_OK) != 0 && d.run(1000).empty() && !d.feed.up());   // left from before: gone

    d.n.on = false;
    assert(d.say("turn = right").empty() && begins(status(), "refused: switch it on") && access(kFile, F_OK) != 0);
    d.n.on = true;
    d.n.car.park = 0;
    assert(d.say("turn = right").empty() && begins(status(), "refused: the car"));
    d.n.car.park = 1;
    d.n.picture = false;
    assert(d.say("turn = right").empty() && begins(status(), "refused: the HUD does not"));
    d.n.picture = true;
    put(kFile, "turn = right");
    struct utimbuf old = {time(0) - 60, time(0) - 60};
    assert(!utime(kFile, &old) && d.run(300).empty() && access(kFile, F_OK) != 0);   // too old
    assert(d.say("").empty() && access(kFile, F_OK) == 0);                          // being written

    assert(d.say("turn = right; dist = 200 m; time = 5") == "P" && d.feed.covers() && begins(status(), "on for 5 s: page"));
    assert(d.run(3000) == "AAA");
    bool back = false;
    assert(d.say("turn = left") == "P" && d.run(4000) == "AAAA" && d.feed.covers());   // each command starts the time anew
    assert(d.run(2000, &back) == "E" && back && !d.feed.up() && begins(status(), "off: the time is over"));

    back = false;
    assert(d.say("turn = right") == "P");
    d.n.car.speed_heard = d.n.car.speed_fresh = true;
    d.n.car.speed_cms = 100;
    assert(d.run(50, &back) == "E" && back && begins(status(), "off: the car moves"));   // at once
    d.n.car.speed_cms = 0;

    // Look keys alone: on the real page, which is not covered.
    assert(d.say("all.y = 12; icon.size = 80") == "" && d.feed.up() && !d.feed.covers());
    NavStyle s = d.look.style;
    s.text |= TextVideoIcon;
    d.feed.style(d.look, s);
    assert(s.place[PlaceAll].y == 12 && s.place[PlaceIcon].size == 80 && (s.text & TextVideoIcon));
    d.n.navigation = false;                                 // no page of ours: an empty one shows them
    assert(d.run(100) == "P" && d.feed.covers());
    d.n.navigation = true;
    back = false;
    assert(d.run(100, &back) == "U" && back);
    assert(d.say("off") == "E" && begins(status(), "off: asked"));
    assert(d.say("off").empty() && begins(status(), "off: nothing was up"));

    // An image, then a wrong word: what is up stays.
    assert(d.say("image = /not/there.png").empty() && begins(status(), "error: image"));
    char here[200];
    assert(getcwd(here, sizeof(here) - 40));
    const std::string image = std::string("image = ") + here + "/remote-test.png";
    put("remote-test.png", "picture");
    assert(d.say(image.c_str()) == "I" && d.feed.covers() && d.say("turn = up").empty() && begins(status(), "error: 'turn'") && d.feed.covers());
    assert(d.say(image.c_str()) == "I" && d.say("turn = left") == "P" && d.say("reset; bmw = left") == "UB" && !d.feed.covers());

    // BMW's part: refused, three times in all; taken; a new player gets all of it again.
    d.feed.bmw_answer(false);
    assert(begins(status(), "on for 120 s: bmw; the car refused") && d.run(950).find('B') == 0u);
    d.feed.bmw_answer(false);
    assert(d.run(1100).find('B') != std::string::npos);
    d.feed.bmw_answer(false);
    assert(d.run(3000).find('B') == std::string::npos);
    d.feed.resend();
    assert(d.run(50) == "B");
    d.feed.bmw_answer(true);
    assert(status().find("the car took") != std::string::npos && d.run(3000).find('B') == std::string::npos);
    assert(d.say("bmw = off; turn = left") == "PB");        // taken back
    d.n.demo = true;
    assert(d.run(50) == "E" && begins(status(), "off: the HUD demo"));
    unlink(kFile);
    unlink(kStatus);
    unlink("remote-test.png");
}

// The phone's lanes in the car's own row: sent once, taken away again, and ours back when the car does not want them.
static void test_bmw_lanes() {
    BmwLanes b;
    uint32_t now = 1000;
    NavVectorFields f, none;
    nav_clear(f);
    nav_clear(none);
    char line[64];
    assert(lanes_of("left* sharp_right+uturn_left*", f));
    nav_lanes_line(f, line, sizeof(line));
    assert(!strcmp(line, "left* sharp_right+uturn_left*"));
    nav_lanes_line(f, line, 12);
    assert(strlen(line) < 12);
    nav_lanes_line(none, line, sizeof(line));
    assert(!line[0]);
    assert(lanes_of("left straight+right* straight+right", f) && b.take(f) && f.lanes == 3);
    struct Run {
        static std::string go(BmwLanes& b, uint32_t& now, unsigned ms, int answer) {   // answer: 1 taken, 0 refused, -1 none
            std::string out;
            Bytes p;
            for (unsigned i = 0; i < ms; i += 50) {
                now += 50;
                while (b.next(now, p)) {
                    out += "EPIUBA"[p[1]];
                    if (p[1] == RemoteBmw && answer >= 0) b.answer(answer != 0);
                }
            }
            return out;
        }
    };
    Bytes p;
    assert(b.next(now, p) && p[1] == RemoteBmw && !b.next(now, p));      // not again while the car has not answered
    const size_t size = p[4] << 24 | p[5] << 16 | p[6] << 8 | p[7];
    std::vector<Frame> on = frames_of(&p[RemoteHeaderSize], size), back = frames_of(&p[RemoteHeaderSize + size], p.size() - RemoteHeaderSize - size);
    const Bytes* model = 0;
    for (size_t i = 0; i < on.size(); ++i) if (on[i].method == 16) model = &on[i].body;
    for (size_t i = 0; i < back.size(); ++i) assert(back[i].method != 16);
    assert(model && be32(&pip(on)[35]) != kombi::pip::detail::NoResourceId);
    const nbt::kombinav::KombiLanes want = {nbt::kombinav::KombiLane(2, 6), nbt::kombinav::KombiLane(1, 7), nbt::kombinav::KombiLane(2, 1)};
    const Bytes expected = nbt::kombinav::encodeLaneModel(0, 0x1B000000, want, 0, 0, 0);
    assert(model->size() == expected.size() && !memcmp(&(*model)[22], &expected[22], expected.size() - 22 - 25));   // all but the way
    b.answer(true);
    assert(b.take(f) && b.next(now += 1000, p) && p[1] == RemoteBmw && !b.next(now, p));   // the position alone, each second
    on = frames_of(&p[RemoteHeaderSize], be32(&p[4]));
    assert(on.size() == 1 && on[0].method == 9 && on[0].body[8] == 17 && be32(&p[4]) <= BmwPositionMax);
    assert(nbt::kombinav::getF64(&on[0].body[22]) > 0 && frames_of(&p[RemoteHeaderSize + be32(&p[4])], back.size() ? p.size() - RemoteHeaderSize - be32(&p[4]) : 0).size() == back.size());
    b.answer(true);
    assert(Run::go(b, now, 3000, 1) == "BBB");
    assert(Run::go(b, now, 3000, 0).size() >= 3 && Run::go(b, now, 1500, 1).find('B') != std::string::npos && b.up() && b.take(f));   // refused: the lanes anew
    f.lane[1].highlighted[1] = false;
    f.lane[2].highlighted[0] = true;
    assert(b.take(f) && Run::go(b, now, 500, 1) == "B");
    b.none();
    assert(Run::go(b, now, 3000, 1) == "BE" && !b.up());                 // cleared, seen to be cleared, over

    // The demo takes the row away; afterwards the same lanes go out whole, not only their position.
    assert(b.take(f) && Run::go(b, now, 500, 1) == "B" && b.up());
    assert(b.drop(p) && p[1] == RemoteEnd && !b.up() && Run::go(b, now, 3000, 1).empty() && !b.drop(p));
    assert(b.take(f) && b.next(now, p) && p[1] == RemoteBmw && be32(&p[4]) > BmwPositionMax);
    b.answer(true);
    // The same lanes again are known at once; after none() they count anew.
    assert(b.take(f) && b.take(f));
    b.none();
    assert(b.take(f) && Run::go(b, now, 500, 1).empty());                // up already
    b.none();
    assert(Run::go(b, now, 3000, 1) == "BE" && !b.drop(p));

    // Without an arrow of the car's, or too many: ours, and nothing is sent.
    f.lane[0].shape[0] = 0;
    assert(!b.take(f) && Run::go(b, now, 3000, 1).empty());
    assert(lanes_of("left left left left left straight*", f) && b.take(f) && lanes_of("left left left left left left straight*", f) && !b.take(f));

    // Refused: three times, then ours; after two such junctions no more questions until the player starts anew.
    assert(lanes_of("left* right", f) && b.take(f) && Run::go(b, now, 4000, 0) == "BBBE" && !b.take(f) && !b.up());
    assert(lanes_of("left right*", f) && b.take(f) && Run::go(b, now, 4000, 0) == "BBBE" && !b.take(f));
    assert(lanes_of("right right*", f) && !b.take(f) && Run::go(b, now, 4000, 0).empty());
    assert(!b.drop(p) && !b.take(f));                                   // a demo does not make it ask again
    b.resend();
    assert(lanes_of("left* right*", f) && b.take(f) && Run::go(b, now, 500, 1) == "B");
    // The clearing itself refused: tried again, then ended, where the player tries once more.
    b.none();
    assert(Run::go(b, now, 4000, 0) == "BBBE" && !b.up());
    // No answer at all counts as a refusal.
    b.resend();
    assert(b.take(f) && Run::go(b, now, 25000, -1).find('E') != std::string::npos && !b.take(f));
}

int main() {
    test_bmw_lanes();
    test_words();
    test_bmw();
    test_feed();
    puts("PASS hud_remote");
}
