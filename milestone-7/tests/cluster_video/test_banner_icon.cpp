// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// HUD beta: the maneuver icon found and cut out of the phone's picture (banner_icon.hpp), its scaling on the HUD
// (hud_renderer.hpp), and the capture session that reads it (hardware_session.hpp).
#define AA_RAW_FRAME_REQUEST "icon-test.request"
#define AA_RAW_FRAME_PNG "icon-test.png"
#include "hardware_peer.hpp"
#include <math.h>
#include "banner_picture.hpp"
#include "cluster/video/hud_renderer.hpp"

using namespace aa_cluster;
namespace pic = banner_picture;

enum { Stride = pic::W * 4 + 64 };
static uint8_t px[Stride * pic::H];

static void ring_icon(VideoIcon& icon, float cx, float cy, int w, int h, float heading, int dim);

static bool read(const pic::Look& l, VideoIcon& icon) {
    pic::draw(px, Stride, l);
    BannerBox box;
    return read_banner_icon(px, pic::W, pic::H, Stride, box, icon);
}

static void test_cut() {
    VideoIcon icon;
    pic::Look l = pic::usual();
    assert(read(l, icon) && icon.w == 34 && icon.h == 49);          // 32 x 47 and one pixel round it
    // Every pixel is the icon's opacity: the stem full, the other road half, the card nothing.
    assert(icon.a[20 * icon.w + 3] == 255 && icon.a[0] == 0 && icon.a[40 * icon.w + 28] == 0);
    const int half = icon.a[40 * icon.w + 16];
    assert(half > 80 && half < 130);
    // The same cut wherever the card is, with the video's noise, and without the "then" row.
    static const int kAt[][2] = {{331, 94}, {8, 0}, {20, 230}, {375, 235}, {330, 95}, {333, 97}};
    for (unsigned k = 0; k < sizeof(kAt) / sizeof(kAt[0]); ++k)
        for (int noise = 0; noise < 4; ++noise) {
            pic::Look m = l;
            m.night = noise == 3;
            m.card_x = kAt[k][0]; m.card_y = kAt[k][1]; m.noise = noise; m.then_row = noise != 2;
            VideoIcon other;
            assert(read(m, other) && same_icon(icon, other));
        }
    pic::Look dark = l;                                                // stray green up to the card, a label beside it
    dark.night = true;
    VideoIcon night;
    assert(read(dark, night) && same_icon(icon, night));
    BannerBox dark_box;
    assert(find_banner(px, pic::W, pic::H, Stride, dark_box) && abs(dark_box.x0 - 331) <= 4 && abs(dark_box.y0 - 94) <= 4);
    pic::Look left = l;
    left.bend = -1;
    VideoIcon other;
    assert(read(left, other) && other.w == icon.w && !same_icon(icon, other));
    // Nothing to cut: no card, no icon on it (the "then" row is not taken for one), a cut-off picture.
    pic::Look none = l; none.card = false;
    assert(!read(none, other) && !other.w);
    none = l; none.icon = false;
    assert(!read(none, other) && !other.w);
    none.traffic = 1;                                                // the bar under it is still read, with its colour
    assert(!read(none, other) && !other.w && other.time.w && other.distance.w && other.traffic == TrafficGreen);
    memset(px, 0, sizeof(px));
    BannerBox box;
    assert(!read_banner_icon(px, pic::W, pic::H, Stride, box, other));
    for (int y = 0; y < pic::H; ++y) for (int x = 0; x < pic::W; ++x) {   // green everywhere: a card, no icon
        px[y * Stride + x * 4] = 111; px[y * Stride + x * 4 + 1] = 109;
    }
    assert(!read_banner_icon(px, pic::W, pic::H, Stride, box, other));
}

// The reader for slow memory gives the same cut, wherever the card goes from one picture to the next.
static void test_reader() {
    static CardReader reader;
    static const int kAt[][2] = {{331, 94}, {331, 94}, {331, 98}, {333, 97}, {331, 122}, {8, 0}, {8, 0}, {20, 230}, {375, 235}, {331, 300}, {331, 94}};
    for (int round = 0; round < 3; ++round)
        for (unsigned k = 0; k < sizeof(kAt) / sizeof(kAt[0]); ++k)
            for (int look = 0; look < 6; ++look) {
                pic::Look l = pic::usual();
                l.card_x = kAt[k][0]; l.card_y = kAt[k][1];
                l.noise = round; l.night = look == 1; l.then_row = look != 2; l.card = look != 3; l.icon = look != 4;
                l.traffic = look % 4; l.minutes = look == 5 ? 0 : 1 + round;
                pic::draw(px, Stride, l);
                BannerBox a, b;
                static VideoIcon x, y;
                const bool found = read_banner_icon(px, pic::W, pic::H, Stride, a, x);
                assert(reader.read(px, pic::W, pic::H, Stride, b, y) == found);
                if (!found) { assert(!y.w); continue; }
                assert(same_card(a, b) && x.w == y.w && x.h == y.h && x.bottom == y.bottom && !memcmp(x.a, y.a, size_t(x.w * x.h)));
                assert(same_rest(x, y) && x.digit_top == y.digit_top && x.digit_h == y.digit_h);
            }
    // Next to the old place the card has grown: the whole of it is found, not the old part.
    memset(px, 0, sizeof(px));
    for (int step = 0; step < 2; ++step) {
        for (int y = 100; y < (step ? 420 : 200); ++y)
            for (int x = 100; x < 500; ++x) { uint8_t* p = px + y * Stride + x * 4; p[0] = 111; p[1] = 109; p[2] = 0; }
        for (int y = 130; y < 160; ++y) for (int x = 130; x < 160; ++x) memset(px + y * Stride + x * 4, 255, 4);
        BannerBox a, b;
        static VideoIcon x, y;
        assert(read_banner_icon(px, pic::W, pic::H, Stride, a, x) && reader.read(px, pic::W, pic::H, Stride, b, y));
        assert(!memcmp(&a, &b, sizeof(a)) && b.y1 > (step ? 410 : 190) && same_icon(x, y));
    }
}

// The remaining time: its letters up to the dot, its colour, by day and at night, with noise.
static void test_eta() {
    for (int night = 0; night < 2; ++night)
        for (int traffic = 0; traffic < 4; ++traffic)
            for (int noise = 0; noise < 3; ++noise) {
                pic::Look l = pic::usual();
                l.night = night != 0; l.traffic = traffic; l.noise = noise; l.minutes = 1 + noise;
                VideoIcon icon;
                assert(read(l, icon) && icon.time.w == 14 * l.minutes + 5 + 35 + 2 && icon.time.h == 22);
                assert(icon.traffic == traffic);
                assert(icon.time.a[10 * icon.time.w + 5] > 215 && icon.time.a[2 * icon.time.w + 14 * l.minutes + 8] < 60);
                assert(icon.distance.w == 59 && icon.clock.w == 62 && icon.digit_top == 1 && icon.digit_h == 20);
                assert(icon.next.w == 27 && icon.next.h == 23 && icon.next.a[5 * 27 + 12] > 215);
            }
    pic::Look l = pic::usual();
    VideoIcon a, b;
    l.minutes = 0;                                                     // no dot: another text
    assert(read(l, a) && a.w && !a.time.w && !a.clock.w && a.next.w);
    l.minutes = 2;
    assert(read(l, a));
    l.traffic = 3;
    assert(read(l, b) && same_icon(a, b) && !same_rest(a, b));          // only the colour changed
    l.then_row = false;                                                // no "then" row: none, though the icon is there
    assert(read(l, b) && b.w && !b.next.w);
    l.card_y = 300;                                                    // the bar is below the picture
    assert(read(l, b) && b.w && !b.time.w);
}

// Over an hour, as text: the full stop in "godz." is not one of the dots between the parts.
static void test_long_time() {
    static const char* const kTime[] = {"1 godz. 25 min", "12 godz. 5 min", "1 h 25 min", "2 godz.", "36 min"};
    const hud::Rgb green = {26, 102, 51}, grey = {71, 71, 71};
    for (int i = 0; i < 5; ++i) {
        pic::Look l = pic::usual();
        pic::draw(px, pic::W * 4, l);
        pic::fill(px, pic::W * 4, l.card_x, l.card_y + 175, 425, 70, 255, 255, 255);
        hud::Canvas cv = {px, pic::W, pic::H, pic::W * 4};
        static hud::Mask mk;
        mk.begin(cv.w, cv.h);
        const float line = float(l.card_y + 175 + 43), w = hud::text_width(card::kRegular22, kTime[i], 1.0f);
        float at = l.card_x + 21 + hud::draw_text(cv, card::kRegular22, float(l.card_x + 21), line, 250, kTime[i], 1.0f, green);
        const char* const rest[] = {"85 km", "15:31"};
        for (int k = 0; k < 2; ++k) {
            hud::disc(mk, at + 10, line - 9, 2);
            hud::paint(cv, mk, grey);
            at += 20 + hud::draw_text(cv, card::kRegular22, at + 20, line, 120, rest[k], 1.0f, grey);
        }
        BannerBox box;
        VideoIcon icon;
        assert(read_banner_icon(px, pic::W, pic::H, pic::W * 4, box, icon));
        assert(icon.time.w > w - 6 && icon.time.w < w + 6 && icon.traffic == TrafficGreen && icon.distance.w > 40 && icon.clock.w > 40);
    }
}

// Drawn whole and centred in the icon's box, in one colour, only with the beta's flag; else the drawn arrow.
static void test_draw() {
    VideoIcon icon;
    assert(read(pic::usual(), icon));
    static uint8_t with[277 * 160 * 4], without[277 * 160 * 4], plain[277 * 160 * 4];
    hud::NavState st;
    nav_clear(st.f);
    st.f.flags = FlagGuidance | FlagStepMetres | FlagExitNumber;
    st.f.aa_type = 34;
    st.f.exit_number = 2;
    st.f.step_m = 200;
    st.f.has_style = true;
    st.f.style = nav_style_default();
    hud::Canvas cv = {with, 277, 160, 277 * 4}, cn = {without, 277, 160, 277 * 4}, cp = {plain, 277, 160, 277 * 4};
    hud::render_hud(st, 0, cp, 255);
    st.icon = &icon;
    hud::render_hud(st, 0, cn, 255);
    assert(!memcmp(plain, without, sizeof(plain)));                  // no flag: the icon is not used
    st.f.style.text |= TextVideoIcon;
    hud::render_hud(st, 0, cv, 255);
    int x0 = 277, y0 = 160, x1 = -1, y1 = -1;
    for (int y = 0; y < 95; ++y) for (int x = 0; x < 95; ++x) {
        const uint8_t* p = with + (y * 277 + x) * 4;
        assert(p[0] == p[1] && p[1] == p[2]);                         // white and its shades: no amber, no green
        if (p[2] < 128) continue;
        if (x < x0) x0 = x;
        if (x > x1) x1 = x;
        if (y < y0) y0 = y;
        if (y > y1) y1 = y;
    }
    assert(x0 >= hud::IconX && y0 >= hud::IconY && x1 < 88 && y1 < 82);
    assert(y1 - y0 > 62 && x1 - x0 > 42);                             // as large as the box allows
    assert(abs((x0 + x1) / 2 - 52) <= 2 && abs((y0 + y1) / 2 - 46) <= 2);
    // The maneuver after this one, from the card; the time has its place when there is none.
    unsigned strip[2] = {0, 0};
    for (int k = 0; k < 2; ++k) {
        VideoIcon some = icon;
        if (k) some.next.w = 0;
        st.icon = &some;
        hud::render_hud(st, 0, cv, 255);
        for (int y = hud::StripY; y < hud::StripY + hud::StripH; ++y)
            for (int x = hud::ColX + 48; x < 200; ++x) strip[k] += with[(y * 277 + x) * 4 + 1] > 230;
    }
    assert(strip[0] > 60 && strip[1]);
    // The time under the bar, in red; not beside lanes, and not with eta = off.
    VideoIcon jam = icon;
    jam.traffic = TrafficRed;
    jam.next.w = 0;
    st.icon = &jam;
    static uint8_t other[277 * 160 * 4];
    hud::Canvas co = {other, 277, 160, 277 * 4};
    for (int k = 0; k < 3; ++k) {
        st.f.style.text = uint8_t(k == 1 ? st.f.style.text & ~TextEta : st.f.style.text | TextEta);
        st.f.lanes = k == 2;
        hud::render_hud(st, 0, co, 255);
        unsigned red = 0;
        for (int i = 0; i < 277 * 160; ++i) red += other[i * 4 + 2] > 200 && other[i * 4 + 1] < 90;
        assert(k ? !red : red > 200);
    }
    st.f.lanes = 0;
    assert(!memcmp(with + 277 * 4 * 95, plain + 277 * 4 * 95, 277 * 4 * 65));   // the road name as before
    st.icon = 0;                                                     // no icon on the map: the drawn arrow
    hud::render_hud(st, 0, cv, 255);
    unsigned drawn[2] = {0, 0};                                      // a little bolder than without the beta
    for (int i = 0; i < 277 * 160; ++i) { drawn[0] += plain[i * 4 + 1] > 128; drawn[1] += with[i * 4 + 1] > 128; }
    assert(drawn[1] > drawn[0] && drawn[1] < drawn[0] * 3 / 2);
}

// The scaled icon and the ring's middle are kept: a picture drawn after others is the one drawn first.
static void test_kept() {
    static uint8_t first[4][277 * 160 * 4], again[620 * 313 * 4];
    static VideoIcon icons[2];
    ring_icon(icons[0], 39.5f, 16, 60, 46, 270, 90);
    ring_icon(icons[1], 39.5f, 16, 60, 46, 250, 90);
    for (int round = 0; round < 3; ++round)
        for (int k = 0; k < 4; ++k) {
            hud::NavState st;
            memset(&st, 0, sizeof(st));
            nav_clear(st.f);
            st.icon = &icons[k & 1];
            st.f.aa_type = 35;
            st.f.flags |= FlagExitNumber;
            st.f.exit_number = 2;
            st.f.has_style = true;
            st.f.style = nav_style_default();
            st.f.style.text |= TextVideoIcon;
            st.f.style.icon_pct = uint8_t(k & 2 ? 80 : 100);
            hud::Canvas cv = {round ? again : first[k], 277, 160, 277 * 4};
            hud::render_hud(st, 0, cv, 255);
            if (round) assert(!memcmp(again, first[k], sizeof(first[k])));
            for (int i = 0; i < k; ++i) assert(memcmp(first[i], first[k], sizeof(first[k])));
            hud::Canvas big = {again, 620, 313, 620 * 4};
            if (k == 1) hud::render_hud(st, 0, big, 255);
        }
}

// The second, full-size pixmap; the first stays with HardwarePeer, which insists on 522x313.
struct IconPeer : HardwarePeer {
    void *first, *full;
    bool no_pixmap, no_read;
    pic::Look look;
    unsigned icon_reads;
    IconPeer() : first(0), full(0), no_pixmap(false), no_read(false), look(pic::usual()), icon_reads(0) {}
    static void* full_buffer() { return (void*)12; }
    int screen_create_pixmap(void** out, void* context) {
        if (first && no_pixmap) return -1;
        const int rc = HardwarePeer::screen_create_pixmap(out, context);
        if (!first) first = *out; else full = *out;
        return rc;
    }
    int screen_set_pixmap_property_iv(void* p, int property, const int* value) {
        if (p != full) return HardwarePeer::screen_set_pixmap_property_iv(p, property, value);
        if (property == hardware::BufferSize) assert(value[0] == 800 && value[1] == 480);
        return 0;
    }
    int screen_create_pixmap_buffer(void* p) { return p == full ? 0 : HardwarePeer::screen_create_pixmap_buffer(p); }
    int screen_get_pixmap_property_pv(void* p, int property, void** out) {
        if (p != full) return HardwarePeer::screen_get_pixmap_property_pv(p, property, out);
        *out = full_buffer(); return 0;
    }
    int screen_get_buffer_property_pv(void* b, int property, void** out) {
        if (b != full_buffer()) return HardwarePeer::screen_get_buffer_property_pv(b, property, out);
        *out = px; return 0;
    }
    int screen_get_buffer_property_iv(void* b, int property, int* out) {
        if (b != full_buffer()) return HardwarePeer::screen_get_buffer_property_iv(b, property, out);
        if (property == hardware::Stride) *out = Stride;
        else if (property == hardware::Format) *out = 8;
        else { out[0] = 800; out[1] = 480; }
        return 0;
    }
    int read_picture(void* window, void* buffer) {
        if (buffer != full_buffer()) return HardwarePeer::read_picture(window, buffer);
        ++icon_reads;
        if (no_read) return -1;
        pic::draw(px, Stride, look);
        return 0;
    }
};
static const uint8_t access_unit[] = {0,0,0,1,0x67,1,2,0,0,1,0x68,3,4,0,0,0,1,0x65,5,6};

static void test_session(bool fast) {
    typedef hardware::Session<IconPeer> S;
    typedef HardwarePeer::P P;
    std::vector<uint8_t> out(P::ContentWidth * P::ContentHeight * 4);
    unlink(AA_RAW_FRAME_REQUEST); unlink(AA_RAW_FRAME_PNG);
    IconPeer peer;
    S s(peer);
    assert(s.open() && !s.decode(access_unit, sizeof(access_unit), 0, &out[0], true));
    peer.clock += 100000; assert(s.poll(&out[0]) == S::PollPicture && !peer.icon_reads);
    const unsigned maps = peer.reads;
    s.fast_card(fast);
    s.want_icon(true);
    peer.clock += 1000; assert(!s.poll(&out[0]) && peer.icon_reads == 1);
    peer.clock += 100000; assert(!s.poll(&out[0]) && peer.icon_reads == 1);        // at most 5 a second
    peer.clock += 100000; assert(s.poll(&out[0]) == S::PollIcon && s.icon().w == 34 && peer.icon_reads == 2);
    s.want_icon(true);                                               // a new step: the same icon is reported again
    peer.clock += 1000; assert(!s.poll(&out[0]) && peer.icon_reads == 3);
    peer.clock += 200000; assert(s.poll(&out[0]) == S::PollIcon && peer.icon_reads == 4);
    peer.look.traffic = 2;                                           // a jam: said once it is read twice
    peer.clock += 200000; assert(!s.poll(&out[0]));
    peer.clock += 200000; assert(s.poll(&out[0]) == S::PollIcon && s.icon().traffic == TrafficOrange);
    assert(!s.decode(access_unit, sizeof(access_unit), 0, &out[0], true));
    peer.look.noise = 1;
    peer.clock += 200000; assert(!s.poll(&out[0]) && peer.icon_reads == 7);        // the same icon
    // Google Maps lays the card out again: it slides, its icon is half there. The last icon stays all the while.
    for (int k = 0; k < 4; ++k) {
        peer.look.card_y += 12; peer.look.bend = k & 1 ? 1 : -1;
        assert(!s.decode(access_unit, sizeof(access_unit), 0, &out[0], true));
        peer.clock += 200000; assert(!s.poll(&out[0]));
    }
    peer.look.card_y = pic::usual().card_y; peer.look.bend = -1;
    peer.clock += 200000; assert(!s.poll(&out[0]));                                // still again, seen once
    peer.clock += 200000; assert(s.poll(&out[0]) == S::PollIcon);                  // and twice: the new maneuver
    // The raw picture on request works meanwhile (the USB pictures of a test drive).
    FILE* f = fopen(AA_RAW_FRAME_REQUEST, "w"); assert(f); fclose(f);
    peer.clock += 1100000; s.poll(&out[0]);
    assert(!access(AA_RAW_FRAME_PNG, F_OK) && access(AA_RAW_FRAME_REQUEST, F_OK));
    unlink(AA_RAW_FRAME_PNG);
    // No new input for a second: nothing is read.
    peer.clock += 2000000; s.poll(&out[0]);
    const unsigned before = peer.icon_reads;
    peer.clock += 2000000; assert(!s.poll(&out[0]) && peer.icon_reads == before);
    // A long stretch: the card stays without an icon. The last icon has its time, then the bar goes on alone, with its
    // colour; a jam is said there too, and the next icon comes back.
    peer.look.icon = false; peer.look.traffic = 1;
    unsigned bars = 0, at = 0;
    for (unsigned k = 1; k <= 12; ++k) {
        assert(!s.decode(access_unit, sizeof(access_unit), 0, &out[0], true));
        peer.clock += 210000;
        const int r = s.poll(&out[0]);
        assert(!r || r == S::PollIcon);
        if (r) { ++bars; at = k; assert(!s.icon().w && s.icon().time.w && s.icon().traffic == TrafficGreen); }
    }
    assert(bars == 1 && at == 8);
    peer.look.traffic = 2;
    assert(!s.decode(access_unit, sizeof(access_unit), 0, &out[0], true));
    peer.clock += 210000; assert(!s.poll(&out[0]));
    peer.clock += 210000; assert(s.poll(&out[0]) == S::PollIcon && !s.icon().w && s.icon().traffic == TrafficOrange);
    peer.look.icon = true;
    assert(!s.decode(access_unit, sizeof(access_unit), 0, &out[0], true));
    peer.clock += 210000; assert(!s.poll(&out[0]));
    peer.clock += 210000; assert(s.poll(&out[0]) == S::PollIcon && s.icon().w && s.icon().time.w);
    // The card goes: said once, after about two seconds, even when the phone then sends nothing more.
    peer.look.card = false;
    assert(!s.decode(access_unit, sizeof(access_unit), 0, &out[0], true));
    unsigned gone = 0, after = 0;
    for (unsigned k = 1; k <= 20; ++k) {
        peer.clock += 210000;
        const int r = s.poll(&out[0]);
        assert(!r || r == S::PollNoIcon);
        if (r) { ++gone; after = k; }
    }
    assert(gone == 1 && after == 8);
    assert(peer.reads == maps);                                      // no scaled map was read all that time
    // Back to the map: its picture comes even though it did not change.
    s.want_icon(false);
    peer.clock += 1000; assert(s.poll(&out[0]) == S::PollPicture);
    peer.clock += 100000; assert(!s.poll(&out[0]));
    s.close(); assert(peer.objects.empty());

    // The full picture fails: no icon, but the map still works.
    for (int k = 0; k < 2; ++k) {
        IconPeer broken;
        broken.no_pixmap = !k; broken.no_read = k == 1;
        S b(broken);
        assert(b.open() && !b.decode(access_unit, sizeof(access_unit), 0, &out[0], true));
        b.want_icon(true);
        for (unsigned n = 0; n < 5; ++n) { broken.clock += 250000; assert(!b.poll(&out[0])); }
        assert(broken.icon_reads == unsigned(k));                    // tried once
        b.want_icon(false);
        broken.clock += 1000; assert(b.poll(&out[0]) == S::PollPicture);
        b.close(); assert(broken.objects.empty());
    }
}

// A roundabout's icon as cut: the ring's middle empty, the way driven bright, the rest dim, the arrow out at `heading`.
static void ring_icon(VideoIcon& icon, float cx, float cy, int w, int h, float heading, int dim) {
    icon.clear();
    icon.w = w; icon.h = h;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const float dx = x + 0.5f - cx, dy = y + 0.5f - cy, r = sqrtf(dx * dx + dy * dy);
            float at = atan2f(dx, -dy) * 57.29578f;
            if (at < 0) at += 360;
            int a = 0;
            if (r >= 8 && r < 14) a = at >= heading && at <= 180 ? 255 : dim;
            const float hx = sinf(heading / 57.29578f), hy = -cosf(heading / 57.29578f), along = dx * hx + dy * hy;
            if (along > 9 && fabsf(dx * hy - dy * hx) < 3) a = 255;          // the exit
            if (dy > 9 && fabsf(dx) < 3) a = 255;                            // the entry
            icon.a[y * w + x] = uint8_t(a);
        }
    icon.bottom = 200;
}
static void test_exit_number() {
    static VideoIcon icon;
    static uint8_t with[277 * 160 * 4], without[277 * 160 * 4];
    hud::Canvas a = {with, 277, 160, 277 * 4}, b = {without, 277, 160, 277 * 4};
    // the ring moves about in the cut with the exit's direction; the car's picture: 60 x 46, middle at 39.5, 16
    static const struct { float cx, cy; int w, h; float heading; } kRing[] = {
        {39.5f, 16, 60, 46, 270}, {15, 30, 30, 60, 0}, {15, 16, 46, 46, 90}, {24, 26, 40, 56, 315}};
    for (int i = 0; i < 4; ++i)
        for (int dim = 90; dim <= 255; dim += 165) {
            ring_icon(icon, kRing[i].cx, kRing[i].cy, kRing[i].w, kRing[i].h, kRing[i].heading, dim);
            float cx = 0, cy = 0, r = 0;
            assert(find_ring_hole(icon, cx, cy, r));
            assert(fabsf(cx - kRing[i].cx) <= 1 && fabsf(cy - kRing[i].cy) <= 1 && r > 6.4f && r < 8.6f);
            assert(is_ring(icon));
            for (int number = 1; number <= 12; number += 11) {
                hud::NavState st;
                memset(&st, 0, sizeof(st));
                nav_clear(st.f);
                st.icon = &icon;
                st.f.aa_type = 35;
                st.f.has_style = true;
                st.f.style = nav_style_default();
                st.f.style.text |= TextVideoIcon;
                hud::render_hud(st, 0, b, 255);
                st.f.flags |= FlagExitNumber;
                st.f.exit_number = uint8_t(number);
                hud::render_hud(st, 0, a, 255);
                // the digits lie in the hole and nowhere else
                const float size = hud::IconSize * st.f.style.icon_pct / 100.0f, s = hud::video_icon_scale(icon, size);
                const float mx = hud::IconX + (size - icon.w * s) / 2 + kRing[i].cx * s,
                            my = hud::IconY + (size - icon.h * s) / 2 + kRing[i].cy * s;
                int changed = 0;
                for (int y = 0; y < 160; ++y)
                    for (int x = 0; x < 277; ++x) {
                        if (!memcmp(with + (y * 277 + x) * 4, without + (y * 277 + x) * 4, 4)) continue;
                        ++changed;
                        const float dx = x + 0.5f - mx, dy = y + 0.5f - my;
                        assert(sqrtf(dx * dx + dy * dy) <= 8 * s + 1);
                    }
                assert(changed > 15);
                // switched off, or not a roundabout: no number
                st.f.style.show &= uint8_t(~ShowExitNumber);
                hud::render_hud(st, 0, a, 255);
                assert(!memcmp(with, without, sizeof(with)));
            }
        }
    // no closed ring: no place for a number
    ring_icon(icon, 15, 30, 30, 60, 0, 0);
    float cx, cy, r;
    assert(!find_ring_hole(icon, cx, cy, r));
}

// The phone's roundabout with its way round in the accent colour; `roundabout = phone / drawn`.
static void test_ring_colour() {
    static VideoIcon icon, arrow;
    static uint8_t out[4][277 * 160 * 4];
    ring_icon(icon, 39.5f, 16, 60, 46, 270, 90);
    static const uint8_t kText[] = {0, TextRingPhone, TextRingDrawn, 0};
    pic::Look l = pic::usual();
    assert(read(l, arrow));
    int amber[4] = {0, 0, 0, 0}, grey[4] = {0, 0, 0, 0}, white[4] = {0, 0, 0, 0};
    for (int k = 0; k < 4; ++k) {
        hud::NavState st;
        nav_clear(st.f);
        st.icon = k == 3 ? &arrow : &icon;   // the card already shows a turn: never in the roundabout's colour
        st.f.aa_type = 35;
        st.f.flags = FlagGuidance | FlagExitAngle;
        st.f.exit_angle = 270;
        st.f.has_style = true;
        st.f.style = nav_style_default();
        st.f.style.text |= TextVideoIcon | kText[k];
        hud::Canvas cv = {out[k], 277, 160, 277 * 4};
        hud::render_hud(st, 0, cv, 255);
        for (int y = 0; y < 76; ++y)
            for (int x = 0; x < 90; ++x) {
                const uint8_t* p = out[k] + (y * 277 + x) * 4;
                if (p[2] > 200 && p[0] < 60) ++amber[k];
                if (p[2] > 60 && p[2] < 120 && p[0] == p[2]) ++grey[k];
                if (p[0] > 200) ++white[k];
            }
    }
    assert(amber[0] > 300 && grey[0] > 60 && !white[0]);
    assert(!amber[1] && white[1] > 300 && grey[1] > 60);
    assert(amber[2] > 300 && white[2] > 20);                 // ours: the entry is white
    assert(!amber[3] && white[3] > 300);
}

static void test_ring_kept() {
    static VideoIcon one, two, turn;
    static RingIcon ring;
    ring_icon(one, 39.5f, 16, 60, 46, 270, 90);
    ring_icon(two, 15, 30, 30, 60, 0, 90);
    pic::Look l = pic::usual();
    assert(read(l, turn));
    turn.time.w = 5; turn.time.h = 2; turn.next.w = 3;
    const uint32_t t = 0u - 1500u;
    ring.read(one, 7, t);
    ring.read(two, 7, t + 2000);       // the card runs ahead: the next roundabout, shortly before the step changes
    ring.stop();
    const VideoIcon* v = ring.held(turn, 7, t + 9000);
    assert(v && same_icon(*v, one) && v->time.w == 5 && !v->next.w);
    ring.read(one, 8, t + 10000);
    ring.read(two, 8, t + 11000);      // there for a second: the card laid out again
    ring.read(turn, 8, t + 12500);
    ring.stop();
    v = ring.held(turn, 8, t + 13000);
    assert(v && same_icon(*v, two));
    v = ring.held(turn, 9, t + 13000);  // another step: none, the drawn one
    assert(v && !v->w && v->time.w == 5);
    turn.time.w = 0;
    assert(!ring.held(turn, 9, t + 13000));
}

int main() {
    test_exit_number();
    test_ring_colour();
    test_ring_kept();
    test_cut();
    test_reader();
    test_kept();
    test_eta();
    test_long_time();
    test_draw();
    test_session(true);
    test_session(false);
    puts("PASS maneuver icon from the phone's map: found, cut, drawn, read by the capture session");
}
