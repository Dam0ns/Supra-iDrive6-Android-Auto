// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// The vector HUD: kombi-player draws the next maneuver itself (NavVector packets, nav_vector.hpp) instead of
// showing the phone's small cluster map, which is hard to read on a windscreen HUD and shows a roundabout without
// its exits. Opt-in with NBT_KOMBI_HUD_VECTOR in nbt-aad.env; see docs/hud-vector.md.
//
// The picture is designed on the G30 HUD's 277 x 160 inset (VideoProfile::HudWidth/HudHeight) and drawn at the
// size of whichever destination the car selected, scaled uniformly and centred (the cluster's 620 x 313 inset, the
// Supra's 460 x 237). On black: the HUD shows black as see-through.
//   left       the maneuver: an arrow, or for a roundabout the ring with its entry at the bottom, the way round
//              (anticlockwise in right-hand traffic, clockwise in left-hand traffic) to the exit at its exit angle,
//              the exit arm with its head, short grey stubs where the usual other exits are, the exit number inside
//   right      the distance in large figures with its unit, a bar that shrinks towards the maneuver and says by its
//              colour how close it is (nav_urgency), and below it one of: the phone's lanes (the lanes to take in amber),
//              the maneuver after this one, the remaining time. To its right the car's state (HudStatusOverlay).
//              Far from the maneuver, or without a distance, the rest of the route instead of the bar.
//   bottom     the road: its numbers as shields, its name, a destination's address on a second line (road_text.hpp), cut
//              with "..." to fit (or, for testing, the raw Android Auto fields: ShowDebug)
// A road alert (Alert extension) takes the bottom line, or folded only its end; without a route it has the picture.
// Without a route and with idle_view set: the pages of hud_idle.hpp.
// Cruise (FlagCruise, the next maneuver further than the cruise distance): the maneuver small with its distance,
// oil / coolant / outside temperature, the track title (or the road name).
// How it looks (colours, line width, the road name's size, the roundabout's entry, the bar's range, which parts are
// shown) comes with every packet in its Style extension (nav_vector.hpp NavStyle, set in hud-vector.conf:
// hud_options.hpp); a packet without one is drawn with nav_style_default().
//
// Renderers: BasicManeuverRenderer draws from Android Auto's own maneuver data (Stage 1). ExternalGeometryRenderer is
// the Stage 5 hook for real junction geometry (the Junction extension): today it only draws a roundabout's real arms.
// choose_renderer() takes it only for usable geometry (geometry_usable(): external source, confidence >= 80, made for
// this step, fresh); anything else is drawn by the basic renderer, decided before a pixel is drawn, so a picture is
// never a mix of the two. Drawing only: tests/cluster_video/test_hud_renderer.cpp, previews: hud_vector_preview.cpp.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "alert_view.hpp"
#include "banner_icon.hpp"
#include "hud_raster.hpp"
#include "media_card.hpp"
#include "nav_vector.hpp"
#include "road_text.hpp"

namespace aa_cluster {
namespace hud {

enum {
    DesignWidth = 277,
    DesignHeight = 160,
    GeometryMinConfidence = 80,  // external geometry below this is not drawn
    GeometryMaxAgeMs = 3000      // nor geometry older than this
};

struct Palette {
    Rgb primary;   // the route, text
    Rgb accent;    // the exit, lanes to take, the exit number, the bar
    Rgb muted;     // other exits, other lanes, labels
    Rgb cold;      // a cold temperature
    Rgb hot;       // a hot temperature
};
inline Palette default_palette() {
    Palette p = {{255, 255, 255}, {255, 166, 0}, {96, 96, 96}, {90, 170, 255}, {255, 70, 40}};
    return p;
}
// The style's colours on the default palette (the temperature colours stay).
inline Palette palette_of(const NavStyle& st) {
    Palette p = default_palette();
    const Rgb primary = {st.primary.r, st.primary.g, st.primary.b}, accent = {st.accent.r, st.accent.g, st.accent.b},
              muted = {st.muted.r, st.muted.g, st.muted.b};
    p.primary = primary;
    p.accent = accent;
    p.muted = muted;
    const Rgb cold = {st.cold.r, st.cold.g, st.cold.b};
    p.cold = cold;
    return p;
}

// A grey of brightness v in the text's own tone: plain grey while the text is white.
inline Rgb soft_of(const Palette& p, unsigned v) {
    const Rgb c = {uint8_t(p.primary.r * v / 255), uint8_t(p.primary.g * v / 255), uint8_t(p.primary.b * v / 255)};
    return c;
}

// The car's state in its small place (StatusX/Y/W/H, on the cruise card the top right corner): the warm-up dot, an
// engine that runs too hot, the particulate filter's regeneration. Too hot goes before everything else. Nothing to say = not there, and lanes may use the place.
static const Rgb kStatusGreen = {48, 220, 96};   // warm, finished
struct HudStatusOverlay {
    bool visible;
    uint8_t dot;       // StatusDot
    bool hot, good, plain;    // the text in red, in green, in the page's white; else the accent colour
    char text[8], value[12];   // "DPF", "610\xC2\xB0""C"; "" = none
    HudStatusOverlay() : visible(false), dot(DotNone), hot(false), good(false), plain(false) { text[0] = value[0] = 0; }
};
inline HudStatusOverlay status_of(const NavVectorFields& f) {
    HudStatusOverlay s;
    s.visible = nav_has_status(f);
    s.dot = f.status_dot;
    if (f.status_flags & (StatusHotOil | StatusHotCoolant)) {
        const bool polish = (nav_style_of(f).text & TextPolish) != 0, oil = (f.status_flags & StatusHotOil) != 0;
        s.hot = true;
        s.dot = DotNone;
        snprintf(s.text, sizeof(s.text), "%s", oil ? (polish ? "OLEJ" : "OIL") : polish ? "P\xC5\x81YN" : "COOL");
        if (f.status_hot > 0) snprintf(s.value, sizeof(s.value), "%d\xC2\xB0""C", f.status_hot / 10);
    } else if (f.status_flags & StatusRegen) {
        snprintf(s.text, sizeof(s.text), "DPF");
        if (f.status_egt > 0) snprintf(s.value, sizeof(s.value), "%d\xC2\xB0""C", f.status_egt / 100 * 10);
    } else if (f.status_flags & StatusRegenDone) {   // the engine may be switched off
        s.good = true;
        snprintf(s.text, sizeof(s.text), "DPF");
        snprintf(s.value, sizeof(s.value), "OK");
    } else if (f.status_flags & StatusRegenSoon) {
        s.plain = true;
        snprintf(s.text, sizeof(s.text), "DPF");
        snprintf(s.value, sizeof(s.value), "%u%%", unsigned(f.status_load));
    }
    return s;
}

struct NavState {
    NavVectorFields f;
    uint32_t received_ms;   // the player's clock when the packet came
    const VideoIcon* icon;  // the phone's own icon to draw instead of the maneuver (TextVideoIcon), 0 = none
    NavState() : received_ms(0), icon(0) {}
};

// ---- the maneuver --------------------------------------------------------------------------------------------------

enum Glyph {
    GlyphStraight = 0, GlyphSlight, GlyphNormal, GlyphSharp, GlyphUTurn, GlyphKeep, GlyphOffRamp, GlyphMerge,
    GlyphRoundabout, GlyphDestination
};
struct Maneuver {
    Glyph glyph;
    bool left;        // the left variant (drawn mirrored)
    bool clockwise;   // roundabout: travel round it clockwise (left-hand traffic)
    int exit_angle;   // roundabout: 1..360, 0 = unknown
    int exit_number;  // roundabout: 0 = unknown
};

// Android Auto's NavigationStep.Maneuver.Type -> what is drawn. Ramps onto a road are drawn as turns of their
// sharpness; depart, name change, straight, ferries and unknown types as the straight arrow.
inline Maneuver maneuver_of(const NavVectorFields& f) {
    Maneuver m;
    m.glyph = GlyphStraight;
    m.left = false;
    m.clockwise = false;
    m.exit_angle = f.has(FlagExitAngle) && f.exit_angle >= 1 && f.exit_angle <= 360 ? f.exit_angle : 0;
    m.exit_number = f.has(FlagExitNumber) ? f.exit_number : 0;
    const int t = f.aa_type;
    switch (t) {
        case 3: case 4: m.glyph = GlyphKeep; m.left = t == 3; break;
        case 5: case 6: case 13: case 14: m.glyph = GlyphSlight; m.left = t == 5 || t == 13; break;
        case 7: case 8: case 15: case 16: m.glyph = GlyphNormal; m.left = t == 7 || t == 15; break;
        case 9: case 10: case 17: case 18: m.glyph = GlyphSharp; m.left = t == 9 || t == 17; break;
        case 11: case 12: case 19: case 20: m.glyph = GlyphUTurn; m.left = t == 11 || t == 19; break;
        case 21: case 22: case 23: case 24: m.glyph = GlyphOffRamp; m.left = t == 21 || t == 23; break;
        case 25: case 26: m.glyph = GlyphKeep; m.left = t == 25; break;
        case 27: case 28: m.glyph = GlyphMerge; m.left = t == 27; break;
        case 30: case 31: case 32: case 33: case 34: case 35: case 43: case 44: case 45: case 46:
            m.glyph = GlyphRoundabout;
            // ENTER_AND_EXIT_CW(_WITH_ANGLE), ENTER_CW, EXIT_CW: clockwise. The plain ENTER / EXIT say nothing: the
            // traffic side decides.
            m.clockwise = t == 32 || t == 33 || t == 43 || t == 44 || ((t == 30 || t == 31) && f.has(FlagLeftTraffic));
            break;
        case 39: case 40: case 41: case 42: m.glyph = GlyphDestination; break;
        default: break;
    }
    return m;
}

// The exit's heading (0 up, clockwise on screen) for an entry at the bottom: anticlockwise travel reaches the right
// side first (exit 90 = right), clockwise travel the left (cluster/hudterm_shapes.hpp uses the same rule).
inline float exit_heading(bool clockwise, int exit_angle) {
    return wrap360(clockwise ? 180.0f + exit_angle : 180.0f - exit_angle);
}

enum { BetaLinePct = 110 };   // the drawn arrow's line width in the HUD beta
enum { IconBox = 72 };   // the maneuver's box at 277 x 160 (icon = 100 in hud-vector.conf)

// Maps the 100 x 100 design box of an icon onto the canvas; mirrored for left variants. line: the line width factor.
struct Box {
    float x, y, size;
    bool mirror;
    float line;
    float X(float u) const { return x + (mirror ? 100.0f - u : u) * size / 100.0f; }
    float Y(float v) const { return y + v * size / 100.0f; }
    float S(float d) const { return d * size / 100.0f; }
    float W(float d) const { return d * line * size / 100.0f; }   // a line's width
    float H(float heading) const { return mirror ? wrap360(360.0f - heading) : heading; }
};

// A stroke along design points with an arrow head continuing its last segment.
inline void arrow(Mask& mk, const Box& b, const float* design, int n, float half_width, float head_len, float head_w) {
    float pts[32];
    if (n > 16) n = 16;
    for (int i = 0; i < n; ++i) { pts[2 * i] = b.X(design[2 * i]); pts[2 * i + 1] = b.Y(design[2 * i + 1]); }
    polyline(mk, pts, n, b.W(half_width));
    const float dx = pts[2 * n - 2] - pts[2 * n - 4], dy = pts[2 * n - 1] - pts[2 * n - 3];
    const float hd = heading_of(dx, dy);
    const float tx = pts[2 * n - 2] + hx(hd) * b.S(head_len), ty = pts[2 * n - 1] + hy(hd) * b.S(head_len);
    head(mk, tx, ty, hd, b.S(head_len) + b.W(half_width) * 0.6f, b.S(head_w) * (0.5f + 0.5f * b.line));
}
inline void stroke(Mask& mk, const Box& b, const float* design, int n, float half_width) {
    float pts[32];
    if (n > 16) n = 16;
    for (int i = 0; i < n; ++i) { pts[2 * i] = b.X(design[2 * i]); pts[2 * i + 1] = b.Y(design[2 * i + 1]); }
    polyline(mk, pts, n, b.W(half_width));
}

// Right-hand variants in design units (the left ones are mirrored).
static const float kStraight[] = {50, 94, 50, 30};
static const float kSlight[] = {42, 94, 42, 62, 64, 34};
static const float kNormal[] = {36, 94, 36, 56, 38, 46, 44, 39, 53, 35, 64, 35};
static const float kSharp[] = {34, 94, 34, 38, 37, 30, 44, 28, 51, 33, 64, 52};
static const float kUTurn[] = {34, 94, 34, 42, 37, 31, 44, 25, 53, 25, 60, 31, 63, 42, 63, 60};
static const float kKeepTrunk[] = {50, 94, 50, 64};
static const float kKeepOther[] = {50, 64, 31, 34, 31, 8};
static const float kKeepTaken[] = {50, 64, 68, 38, 68, 30};
static const float kRampRoad[] = {38, 94, 38, 6};
static const float kRampTaken[] = {38, 94, 38, 62, 64, 34};
static const float kMergeRoad[] = {60, 94, 60, 6};
static const float kMergeTaken[] = {34, 94, 34, 66, 56, 40, 56, 30};
enum { ShaftHalf = 6, HeadLen = 18, HeadWidth = 34 };
// The roundabout in design units: the ring's centre height and radius, the exit arm's length and head. The exit's tip
// reaches RingR + RingOut + RingHead from the centre: 10 units of room above a straight-on exit.
enum { RingCY = 53, RingR = 19, RingOut = 11, RingHead = 13 };

// What a glyph's look can change (NavStyle): the line width factor, the roundabout's entry length, its other exits.
struct GlyphStyle {
    float line;
    int entry;          // design units below the ring (0 = none)
    bool other_exits;
};
inline GlyphStyle glyph_style_of(const NavStyle& st) {
    GlyphStyle g = {st.line_pct / 100.0f, st.entry, (st.show & ShowOtherExits) != 0};
    return g;
}

// top: painted last, in the primary colour (the direction chevron on an amber ring).
inline void roundabout(Mask& muted, Mask& primary, Mask& accent, Mask& top, const Box& b, const Maneuver& m,
                       const NavJunction* arms, const GlyphStyle& gs) {
    const float cx = b.x + b.size * 0.5f, cy = b.Y(RingCY), rm = b.S(RingR), hw = b.W(5.5f);
    arc(muted, cx, cy, rm, hw * 0.8f, 0, 360);                       // the ring
    if (gs.entry > 0) {
        // the entry from the bottom, ending above the road name (the other glyphs end at 94, their caps at 100)
        const float entry[] = {50, float(RingCY + RingR + gs.entry), 50, float(RingCY + RingR)};
        stroke(primary, b, entry, 2, 5.5f);
    }
    if (!m.exit_angle) {
        // No angle: never invent an exit (a number alone does not say where it is). The whole ring in amber, no
        // stubs, and one white chevron on the ring at the top pointing the way round: left (anticlockwise, right-hand
        // traffic) or right (clockwise, left-hand traffic).
        arc(accent, cx, cy, rm, hw, 0, 360);
        const float along = m.clockwise ? 90.0f : 270.0f;
        const float arm = b.S(6.5f), tip_x = cx + hx(along) * arm * 0.35f, tip_y = cy - rm;
        float pts[6];
        for (int k = 0; k < 2; ++k) {   // the two arms, back from the tip at +-40 degrees, within the ring
            const float back = wrap360(along + 180.0f + (k ? 40.0f : -40.0f));
            pts[k ? 4 : 0] = tip_x + hx(back) * arm;
            pts[k ? 5 : 1] = tip_y + hy(back) * arm;
        }
        pts[2] = tip_x;
        pts[3] = tip_y;
        polyline(top, pts, 3, b.W(1.9f));
        return;
    }
    const float h = exit_heading(m.clockwise, m.exit_angle);
    // Other exits: the junction's real arms when given, else, if asked for, stubs where a four-way roundabout has them.
    if (arms && arms->arms) {
        for (unsigned i = 0; i < arms->arms; ++i) {
            if (arms->arm[i].role != ArmOther) continue;
            const float a = arms->arm[i].heading;
            capsule(muted, cx + (rm + hw) * hx(a), cy + (rm + hw) * hy(a), cx + (rm + b.S(12)) * hx(a),
                    cy + (rm + b.S(12)) * hy(a), hw * 0.8f);
        }
    } else if (gs.other_exits) {
        static const float kUsual[] = {0, 90, 270};
        for (int i = 0; i < 3; ++i) {
            const float a = kUsual[i];
            float d = wrap360(a - h);
            if (d > 180) d = 360 - d;
            if (d < 30) continue;
            capsule(muted, cx + (rm + hw) * hx(a), cy + (rm + hw) * hy(a), cx + (rm + b.S(12)) * hx(a),
                    cy + (rm + b.S(12)) * hy(a), hw * 0.8f);
        }
    }
    const float sweep = m.clockwise ? float(m.exit_angle) : -float(m.exit_angle);
    arc(accent, cx, cy, rm, hw, 180.0f, sweep);
    const float ex = cx + rm * hx(h), ey = cy + rm * hy(h);
    const float out = b.S(RingOut);
    capsule(accent, ex, ey, ex + out * hx(h), ey + out * hy(h), hw);
    head(accent, ex + (out + b.S(RingHead)) * hx(h), ey + (out + b.S(RingHead)) * hy(h), h, b.S(RingHead) + hw * 0.6f,
         b.S(26));
}

inline void destination(Mask& primary, Mask& accent, const Box& b) {
    static const float kPole[] = {34, 94, 34, 10};
    stroke(primary, b, kPole, 2, 4.0f);
    const float flag[] = {b.X(37), b.Y(10), b.X(78), b.Y(10), b.X(78), b.Y(42), b.X(37), b.Y(42)};
    convex(primary, flag, 4);
    for (int r = 0; r < 2; ++r)   // the chequers, painted over the white flag
        for (int c = 0; c < 4; ++c) {
            if ((r + c) & 1) continue;
            const float x0 = 37 + c * 10.25f, y0 = 10 + r * 16.0f;
            const float sq[] = {b.X(x0), b.Y(y0), b.X(x0 + 10.25f), b.Y(y0), b.X(x0 + 10.25f), b.Y(y0 + 16),
                                b.X(x0), b.Y(y0 + 16)};
            convex(accent, sq, 4);
        }
}

// The maneuver in a square box at (x, y), size pixels. arms: the junction's real arms (Stage 5) or 0.
inline void draw_maneuver(Canvas& cv, Mask& mk, const Palette& pal, const Maneuver& m, float x, float y, float size,
                          const NavJunction* arms = 0, const GlyphStyle* style = 0) {
    static const GlyphStyle kDefault = glyph_style_of(nav_style_default());
    const GlyphStyle& gs = style ? *style : kDefault;
    Box b = {x, y, size, m.left, gs.line};
    static Mask accent_mask, primary_mask, top_mask;   // the shared mask is the muted one
    Mask &muted = mk, &primary = primary_mask, &accent = accent_mask, &top = top_mask;
    primary.begin(cv.w, cv.h);
    accent.begin(cv.w, cv.h);
    top.begin(cv.w, cv.h);
    switch (m.glyph) {
        case GlyphSlight: arrow(primary, b, kSlight, 3, ShaftHalf, HeadLen, HeadWidth); break;
        case GlyphNormal: arrow(primary, b, kNormal, 6, ShaftHalf, HeadLen, HeadWidth); break;
        case GlyphSharp: arrow(primary, b, kSharp, 6, ShaftHalf, HeadLen, HeadWidth); break;
        case GlyphUTurn: arrow(primary, b, kUTurn, 8, ShaftHalf, HeadLen, HeadWidth); break;
        case GlyphKeep:
            stroke(muted, b, kKeepOther, 3, ShaftHalf - 1);
            stroke(primary, b, kKeepTrunk, 2, ShaftHalf);
            arrow(primary, b, kKeepTaken, 3, ShaftHalf, HeadLen, HeadWidth);
            break;
        case GlyphOffRamp:
            stroke(muted, b, kRampRoad, 2, ShaftHalf - 1);
            arrow(primary, b, kRampTaken, 3, ShaftHalf, HeadLen, HeadWidth);
            break;
        case GlyphMerge:
            stroke(muted, b, kMergeRoad, 2, ShaftHalf - 1);
            arrow(primary, b, kMergeTaken, 4, ShaftHalf, HeadLen, HeadWidth);
            break;
        case GlyphRoundabout: b.mirror = false; roundabout(muted, primary, accent, top, b, m, arms, gs); break;
        case GlyphDestination: b.mirror = false; destination(primary, accent, b); break;
        default: arrow(primary, b, kStraight, 2, ShaftHalf, HeadLen, HeadWidth); break;
    }
    paint(cv, muted, pal.muted);
    paint(cv, primary, pal.primary);
    paint(cv, accent, pal.accent);
    paint(cv, top, pal.primary);
}

// The phone's icon in a square box, whole, centred and never stretched. Its one scaling: bicubic (Catmull-Rom), so a
// small icon enlarged for the HUD keeps clean edges. An icon smaller than FullSide (a low, wide one) keeps the scale the
// others have.
inline float cubic_weight(float d) {
    d = fabsf(d);
    return d < 1 ? (1.5f * d - 2.5f) * d * d + 1 : d < 2 ? ((-0.5f * d + 2.5f) * d - 4) * d + 2 : 0;
}
// One pixel of a mask scaled by s with its corner at (ox, oy).
inline uint8_t scaled_pixel(const uint8_t* mask, int w, int h, float ox, float oy, float s, int pxl, int py);
inline void draw_mask(Canvas& cv, const uint8_t* mask, int w, int h, float ox, float oy, float s, Rgb col);
inline void scale_mask(const uint8_t* mask, int w, int h, float ox, float oy, float s, int x0, int y0, int out_w, int out_h, uint8_t* out) {
    for (int y = 0; y < out_h; ++y)
        for (int x = 0; x < out_w; ++x) out[y * out_w + x] = scaled_pixel(mask, w, h, ox, oy, s, x0 + x, y0 + y);
}
// The icon something was worked out for.
class VideoIconKey {
public:
    VideoIconKey() : w_(0), h_(0) {}
    bool same(const VideoIcon& i) const { return w_ > 0 && i.w == w_ && i.h == h_ && !memcmp(a_, i.a, size_t(w_ * h_)); }
    void keep(const VideoIcon& i) { w_ = i.w; h_ = i.h; memcpy(a_, i.a, size_t(w_ * h_)); }

private:
    int w_, h_;
    uint8_t a_[IconMaxSide * IconMaxSide];
};
inline float video_icon_scale(const VideoIcon& icon, float size) {
    enum { FullSide = 46 };   // Google Maps' arrows are 47 high at 800 x 480
    const float s = size / (icon.w > icon.h ? icon.w : icon.h), most = size / FullSide;
    return s > most ? most : s;
}
// The part of a phone's roundabout that is driven: white on its icon, the rest of the ring is grey. An edge pixel beside
// white belongs to it.
inline void driven_part(const VideoIcon& icon, uint8_t* out) {
    enum { White = 170 };
    for (int y = 0; y < icon.h; ++y)
        for (int x = 0; x < icon.w; ++x) {
            bool white = false;
            for (int j = y > 0 ? y - 1 : 0; j <= y + 1 && j < icon.h && !white; ++j)
                for (int i = x > 0 ? x - 1 : 0; i <= x + 1 && i < icon.w && !white; ++i) white = icon.a[j * icon.w + i] > White;
            out[y * icon.w + x] = white ? icon.a[y * icon.w + x] : 0;
        }
}
// route: a roundabout's driven part in this colour, 0 = all of it in col.
inline void draw_video_icon(Canvas& cv, const VideoIcon& icon, float x, float y, float size, Rgb col, const Rgb* route = 0) {
    if (icon.w <= 0 || icon.h <= 0) return;
    const float s = video_icon_scale(icon, size);
    const float ox = x + (size - icon.w * s) * 0.5f, oy = y + (size - icon.h * s) * 0.5f;
    // Scaling costs more than the rest of the picture and the icon stays for a whole maneuver: kept until it or its place changes.
    enum { Side = 256 };
    static VideoIconKey key;
    static uint8_t scaled[Side * Side], driven[Side * Side];
    static float at[3];
    static bool have_driven;
    const int px0 = int(floorf(ox)), py0 = int(floorf(oy)), w = int(ceilf(ox + icon.w * s)) - px0, h = int(ceilf(oy + icon.h * s)) - py0;
    if (w > Side || h > Side) { draw_mask(cv, icon.a, icon.w, icon.h, ox, oy, s, col); return; }
    if (!key.same(icon) || at[0] != ox || at[1] != oy || at[2] != s) {
        scale_mask(icon.a, icon.w, icon.h, ox, oy, s, px0, py0, w, h, scaled);
        key.keep(icon);
        at[0] = ox; at[1] = oy; at[2] = s;
        have_driven = false;
    }
    if (route && !have_driven) {
        static uint8_t part[IconMaxSide * IconMaxSide];
        driven_part(icon, part);
        scale_mask(part, icon.w, icon.h, ox, oy, s, px0, py0, w, h, driven);
        have_driven = true;
    }
    for (int i = 0; i < w * h; ++i) {
        const int a = scaled[i];
        if (!a) continue;
        Rgb c = col;
        if (route) {   // where the two meet: mixed by their shares
            const int d = driven[i] < a ? driven[i] : a;
            c.r = uint8_t((route->r * d + col.r * (a - d)) / a);
            c.g = uint8_t((route->g * d + col.g * (a - d)) / a);
            c.b = uint8_t((route->b * d + col.b * (a - d)) / a);
        }
        cv.blend(px0 + i % w, py0 + i / w, uint8_t(a), c);
    }
}
// find_ring_hole() is as slow: its answer is kept with the icon.
inline bool ring_hole(const VideoIcon& icon, float& cx, float& cy, float& radius) {
    static VideoIconKey key;
    static float x, y, r;
    static bool found;
    if (!key.same(icon)) {
        found = find_ring_hole(icon, x, y, r);
        key.keep(icon);
    }
    if (found) { cx = x; cy = y; radius = r; }
    return found;
}
inline uint8_t scaled_pixel(const uint8_t* mask, int w, int h, float ox, float oy, float s, int pxl, int py) {
    // Made smaller: each pixel averages what it covers, else the edges alias.
    const float wide = s < 1 ? 1 / s : 1, u = (pxl + 0.5f - ox) / s - 0.5f, v = (py + 0.5f - oy) / s - 0.5f;
    float a = 0, total = 0;
    for (int j = int(ceilf(v - 2 * wide)); j <= int(floorf(v + 2 * wide)); ++j) {
        const float wy = cubic_weight((j - v) / wide);
        for (int i = int(ceilf(u - 2 * wide)); i <= int(floorf(u + 2 * wide)); ++i) {
            const float k = wy * cubic_weight((i - u) / wide);
            total += k;
            if (i >= 0 && j >= 0 && i < w && j < h) a += k * mask[j * w + i];
        }
    }
    if (total > 0) a /= total;
    return uint8_t(a < 1 ? 0 : a > 255 ? 255 : int(a + 0.5f));
}
inline void draw_mask(Canvas& cv, const uint8_t* mask, int w, int h, float ox, float oy, float s, Rgb col) {
    const int px0 = int(floorf(ox)), py0 = int(floorf(oy)), px1 = int(ceilf(ox + w * s)), py1 = int(ceilf(oy + h * s));
    for (int py = py0; py < py1; ++py)
        for (int pxl = px0; pxl < px1; ++pxl)
            if (const uint8_t a = scaled_pixel(mask, w, h, ox, oy, s, pxl, py)) cv.blend(pxl, py, a, col);
}

// The remaining time's colour as on Google Maps' own bar, bright enough for the HUD.
// jam: NavStyle::jam, `jam` in hud-vector.conf.
inline Rgb traffic_colour(uint8_t traffic, Rgb plain, const NavRgb& jam) {
    const Rgb green = {70, 220, 110}, orange = {255, 160, 0}, red = {jam.r, jam.g, jam.b};
    return traffic == TrafficGreen ? green : traffic == TrafficOrange ? orange : traffic == TrafficRed ? red : plain;
}

// ---- text (the media card's fonts: Latin-1 and Latin Extended-A built in, other scripts from the head unit) --------

inline float glyph_advance(const card::Font& f, unsigned c, float s) {
    if (c == card::Ellipsis) return 3 * glyph_advance(f, '.', s);
    return card::glyph_for(f, c).advance * s;
}
inline float points_width(const card::Font& f, const unsigned* cp, int n, float s) {
    float w = 0;
    for (int i = 0; i < n; ++i) w += glyph_advance(f, cp[i], s);
    return w;
}
// One glyph at scale s (bilinear over its alpha; exact at 1). Returns its advance.
inline float draw_glyph(Canvas& cv, const card::Font& f, float x, float baseline, unsigned c, float s, Rgb col) {
    if (c == card::Ellipsis) {
        float w = 0;
        for (int k = 0; k < 3; ++k) w += draw_glyph(cv, f, x + w, baseline, '.', s, col);
        return w;
    }
    const card::GlyphView gl = card::glyph_for(f, c);
    if (gl.alpha && gl.w > 0 && gl.h > 0) {
        const int ox = int(floorf(x + gl.x * s + 0.5f)), oy = int(floorf(baseline + gl.y * s + 0.5f));
        const int w = int(gl.w * s) + 1, h = int(gl.h * s) + 1;
        for (int dy = 0; dy < h; ++dy)
            for (int dx = 0; dx < w; ++dx) {
                const float sx = (dx + 0.5f) / s - 0.5f, sy = (dy + 0.5f) / s - 0.5f;
                const int x0 = int(floorf(sx)), y0 = int(floorf(sy));
                const float fx = sx - x0, fy = sy - y0;
                float a = 0;
                for (int k = 0; k < 4; ++k) {
                    const int xx = x0 + (k & 1), yy = y0 + (k >> 1);
                    if (xx < 0 || yy < 0 || xx >= gl.w || yy >= gl.h) continue;
                    a += ((k & 1) ? fx : 1 - fx) * ((k >> 1) ? fy : 1 - fy) * gl.alpha[yy * gl.w + xx];
                }
                if (a >= 1) cv.blend(ox + dx, oy + dy, a > 255 ? 255u : unsigned(a + 0.5f), col);
            }
    }
    return gl.advance * s;
}
enum Align { AlignLeft = 0, AlignCentre, AlignRight };
// UTF-8 text on one line within [x, x + max_w): cut with "..." when it does not fit, put in display order (right-to-
// left scripts), aligned. Returns the drawn width.
inline float draw_text(Canvas& cv, const card::Font& f, float x, float baseline, float max_w, const char* utf8, float s,
                       Rgb col, Align align = AlignLeft) {
    static card::Line l;
    card::decode(utf8, l);
    if (points_width(f, l.cp, l.n, s) > max_w) {
        const float dots = glyph_advance(f, card::Ellipsis, s);
        float w = 0;
        int k = 0;
        while (k < l.n && w + glyph_advance(f, l.cp[k], s) + dots <= max_w) w += glyph_advance(f, l.cp[k++], s);
        while (k > 0 && l.cp[k - 1] == ' ') --k;
        l.n = k;
        l.cp[l.n++] = card::Ellipsis;
    }
    card::visual_order(l.cp, l.n);
    const float width = points_width(f, l.cp, l.n, s);
    float cx = align == AlignCentre ? x + (max_w - width) * 0.5f : align == AlignRight ? x + max_w - width : x;
    for (int i = 0; i < l.n; ++i) cx += draw_glyph(cv, f, cx, baseline, l.cp[i], s, col);
    return width;
}
inline float text_width(const card::Font& f, const char* utf8, float s) {
    static card::Line l;
    card::decode(utf8, l);
    return points_width(f, l.cp, l.n, s);
}

// Polish road names shortened the usual way, word by word ("Aleja Marszałka Józefa Piłsudskiego" -> "Al. Marsz.
// Józefa Piłsudskiego"), for a name that does not fit (TextAbbreviate). Only whole words, and most only before another one.
inline void abbreviate_road(const char* in, char* out, unsigned size) {
    static const char* const kWords[][2] = {
        {"Aleja ", "Al. "}, {"Aleje ", "Al. "}, {"Ulica ", "ul. "}, {"Plac ", "pl. "}, {"Osiedle ", "os. "},
        {"Marszałka ", "Marsz. "}, {"Generała ", "gen. "}, {"Pułkownika ", "płk. "}, {"Księdza ", "ks. "},
        {"Profesora ", "prof. "}, {"Świętego ", "św. "}, {"Świętej ", "św. "}, {"Świętych ", "św. "},
        {"Kardynała ", "kard. "}, {"Biskupa ", "bp. "}, {"Rondo ", "R. "}, {"Wybrzeże ", "Wyb. "},
        {"Bohaterów ", "Boh. "}, {"Powstańców ", "Powst. "}, {"Wojska Polskiego", "WP"}};
    unsigned o = 0;
    const char* p = in;
    while (*p && o + 1 < size) {
        bool done = false;
        if (p == in || p[-1] == ' ' || p[-1] == '-') {
            for (size_t k = 0; k < sizeof(kWords) / sizeof(kWords[0]) && !done; ++k) {
                const size_t n = strlen(kWords[k][0]);
                if (strncmp(p, kWords[k][0], n) || (kWords[k][0][n - 1] != ' ' && p[n] && p[n] != ' ')) continue;
                const size_t m = strlen(kWords[k][1]);
                if (o + m + 1 > size) break;
                memcpy(out + o, kWords[k][1], m);
                o += unsigned(m);
                p += n;
                done = true;
            }
        }
        if (!done) out[o++] = *p++;
    }
    out[o] = 0;
}

// The distance as figures and unit: the phone's own display text with its unit when it sent one, else metres.
inline void format_distance(const NavVectorFields& f, char* figures, unsigned fsize, char* unit, unsigned usize) {
    static const char* const kUnits[] = {"", "m", "km", "km", "mi", "mi", "ft", "yd"};
    figures[0] = unit[0] = 0;
    if (f.dist_text[0]) {
        snprintf(figures, fsize, "%s", f.dist_text);
        snprintf(unit, usize, "%s", f.aa_unit < 8 ? kUnits[f.aa_unit] : "");
        if (unit[0] || !f.has(FlagStepMetres)) return;
    }
    if (!f.has(FlagStepMetres)) return;
    const int32_t m = f.step_m < 0 ? 0 : f.step_m;
    if (m < 1000) {
        snprintf(figures, fsize, "%d", int(m >= 100 ? (m + 25) / 50 * 50 : (m + 5) / 10 * 10));
        snprintf(unit, usize, "m");
    } else {
        const int tenths = int((m + 50) / 100);
        if (tenths >= 100) snprintf(figures, fsize, "%d", (tenths + 5) / 10);
        else snprintf(figures, fsize, "%d.%d", tenths / 10, tenths % 10);
        snprintf(unit, usize, "km");
    }
}

// ---- layout --------------------------------------------------------------------------------------------------------

// The 277 x 160 design scaled uniformly into w x h and centred.
struct Layout {
    float s, ox, oy, end;                       // end: no text goes further right, however large
    float low, low_end;                         // what stands below low has to end there (LowY)
    float X(float u) const { return ox + u * s; }
    float Y(float v) const { return oy + v * s; }
    float Right(float u) const { const float x = X(u); return x < end ? x : end; }
};
enum { ColRight = 261 };
// Photo of a G31's HUD with the grid (2026-12-27): 5 to 145 can be seen, but the lower corners fade earlier, the right one
// from x 240 at 130. LastBaseline: small letters with tails still show.
enum { LowY = 128, LowRight = 238, LastBaseline = 140 };
inline Layout layout_for(int w, int h) {
    Layout l;
    const float sx = float(w) / DesignWidth, sy = float(h) / DesignHeight;
    l.s = sx < sy ? sx : sy;
    l.ox = (w - DesignWidth * l.s) * 0.5f;
    l.oy = (h - DesignHeight * l.s) * 0.5f;
    l.end = l.X(ColRight);
    l.low = l.Y(LowY);
    l.low_end = l.X(LowRight);
    return l;
}
// One element's own layout (NavStyle::place): moved, and its size changed about the point (ax, ay) of the design, which
// is where its left edge and its top or baseline are. right: where its text has to end. In its usual place: L itself.
inline Layout placed(const Layout& L, const NavStyle& st, Place id, float ax, float ay, float right = ColRight) {
    const NavPlace& p = st.place[id];
    Layout l = L;
    if (!p.usual()) {
        l.s = L.s * p.size / 100.0f;
        l.ox = L.X(ax + p.x) - ax * l.s;
        l.oy = L.Y(ay + p.y) - ay * l.s;
    }
    l.end = L.X(right + (p.x > 0 ? p.x : 0));
    if (l.Y(ay) > l.low && l.end > l.low_end) l.end = l.low_end;
    return l;
}

// Design coordinates of the parts (277 x 160).
enum {
    IconX = 16, IconY = 10, IconSize = IconBox,   // 16 clear at both sides
    ColGap = 18, ColX = IconX + IconSize + ColGap,
    DistBaseline = 40,
    BarY = 50, BarH = 7,
    RowBaseline = 62,                           // far from the maneuver: the rest of the route, in the bar's place
    StripY = 62, StripH = 28, StripRight = 187, LaneMaxW = 24, LaneForkW = 31,   // lanes (one with several directions is wider), the next maneuver or the time
    NextTop = 67, NextSize = 23,                // the next maneuver's icon: clear of the comma in the row above, middle as the status
    // HudStatusOverlay; lanes may use its place while that is not shown. Above the road name: the car covers the picture's bottom right corner, and the
    // right edge fades from about x 240 there (photo of a G31).
    StatusX = 193, StatusY = 63, StatusW = 56, StatusH = 28,
    CruiseStatusX = 185, CruiseStatusY = 8,    // on the cruise card, whose temperatures fill the other place
    AddressDrop = 8, NameRise = 9              // two lines: below and above the one line's baseline (NavStyle::road_y)
};

// A lane's directions (nav_vector.hpp shapes): the side, -1 left, 1 right, 0 straight on, and how far it turns.
enum { LaneStraight = 0, LaneSlight, LaneNormal, LaneSharp, LaneUTurn };
inline int lane_side(int shape) { return shape < 2 || shape > 9 ? 0 : (shape & 1) ? 1 : -1; }
inline int lane_turn(int shape) { return shape < 2 || shape > 9 ? int(LaneStraight) : shape >> 1; }

// One direction of a lane that has several, as Google Maps paints them: all of them leave one stem at `trunk`, straight
// on at the top, and on each side the wider turn above the tighter one, so that none hides another.
inline void lane_branch(Mask& mk, const Box& b, const NavLane& l, int shape, float trunk) {
    const int side = lane_side(shape), turn = lane_turn(shape);
    const float half = ShaftHalf + 0.5f, head_w = HeadWidth + 2, d = float(side);
    bool straight = false, wider = false, tighter = false;
    for (unsigned i = 0; i < nav_cap(l.count, NavMaxDirections); ++i) {
        const int s = lane_side(l.shape[i]), t = lane_turn(l.shape[i]);
        straight |= !s;
        wider |= s == side && t < turn;
        tighter |= s == side && t > turn;
    }
    if (!side) {
        const float pts[] = {trunk, 94, trunk, 30};
        arrow(mk, b, pts, 2, half, HeadLen, head_w);
    } else if (turn == LaneSlight) {
        const float y = tighter ? 58.0f : straight ? 74.0f : 62.0f;
        const float pts[] = {trunk, 94, trunk, y, trunk + d * 25, y - 29};
        arrow(mk, b, pts, 3, half, HeadLen, head_w);
    } else if (turn == LaneNormal) {
        const float y = straight ? (tighter ? 46.0f : 52.0f) : wider ? 60.0f : tighter ? 30.0f : 36.0f;
        const float pts[] = {trunk, 94, trunk, y + 14, trunk + d * 2, y + 6, trunk + d * 8, y + 1, trunk + d * 14, y, trunk + d * 28, y};
        arrow(mk, b, pts, 6, half, HeadLen, head_w);
    } else {   // sharp and U: over and down again
        const float y = straight || wider ? 58.0f : 32.0f, x = trunk + d * 30;
        const float pts[] = {trunk, 94, trunk, y + 14, trunk + d * 4, y + 4, trunk + d * 15, y, trunk + d * 26, y + 4, x, y + 14, x, y + 20};
        arrow(mk, b, pts, 7, half, HeadLen, head_w - 4);
    }
}

inline void draw_lanes(Canvas& cv, Mask& mk, const Palette& pal, const Layout& L, const NavVectorFields& f, float x0,
                       float x1, float y, float h, float line = 1.0f, bool lines = true) {
    enum { DividerMinW = 18 };   // narrower lanes run together with lines between them: only the arrows, a little apart
    const unsigned lanes = nav_cap(f.lanes, NavMaxLanes);
    if (!lanes) return;
    float full = 0;
    for (unsigned i = 0; i < lanes; ++i) full += (f.lane[i].count > 1 ? LaneForkW : LaneMaxW) * L.s;
    const float fit = full > x1 - x0 ? (x1 - x0) / full : 1.0f;
    const bool tight = LaneMaxW * fit < DividerMinW;
    float size = LaneMaxW * L.s * fit * (tight ? 1.3f : 1.12f);   // an arrow leaves room at both sides of its box
    if (size > h) size = h;
    float lx = x0;
    static Mask taken;
    taken.begin(cv.w, cv.h);
    for (unsigned i = 0; i < lanes; ++i) {
        const NavLane& l = f.lane[i];
        const unsigned count = nav_cap(l.count, NavMaxDirections);
        const float lane_w = (count > 1 ? LaneForkW : LaneMaxW) * L.s * fit;
        if (i && !tight && lines) capsule(mk, lx, y + h * 0.1f, lx, y + h * 0.9f, 0.6f * L.s);   // lane divider
        bool left = false, right = false;
        for (unsigned d = 0; d < count; ++d) {
            left |= lane_side(l.shape[d]) < 0;
            right |= lane_side(l.shape[d]) > 0;
        }
        for (unsigned d = 0; d < count; ++d) {   // the ones to take are painted last, stem and all
            Mask& target = l.highlighted[d] ? taken : mk;
            Box b = {lx + (lane_w - size) * 0.5f, y + (h - size) * 0.5f, size, false, line};
            if (count > 1) {
                lane_branch(target, b, l, l.shape[d], left == right ? 50.0f : left ? 66.0f : 34.0f);
                continue;
            }
            b.mirror = left;
            const float* pts = kStraight;
            int n = 2;
            switch (lane_turn(l.shape[d])) {
                case LaneSlight: pts = kSlight; n = 3; break;
                case LaneNormal: pts = kNormal; n = 6; break;
                case LaneSharp: pts = kSharp; n = 6; break;
                case LaneUTurn: pts = kUTurn; n = 8; break;
                default: break;
            }
            arrow(target, b, pts, n, ShaftHalf + 1.5f, HeadLen, HeadWidth + 4);
        }
        lx += lane_w;
    }
    paint(cv, mk, pal.muted);
    paint(cv, taken, pal.accent);
}

inline void draw_bar(Canvas& cv, Mask& mk, const Palette& pal, const Layout& L, const NavVectorFields& f,
                     int range_m = 500, float col_x = ColX, bool colour = true) {
    if (!f.has(FlagStepMetres) || range_m <= 0) return;
    const Rgb far = soft_of(pal, 150), now = {255, 230, 170};
    const NavUrgency urgency = nav_urgency(f, range_m);
    float left = f.step_m <= 0 ? 0 : f.step_m >= range_m ? 1 : float(f.step_m) / range_m;
    const float r = BarH * 0.5f * L.s, y = L.Y(BarY + BarH * 0.5f), x0 = L.X(col_x) + r, x1 = L.Right(ColRight) - r;
    capsule(mk, x0, y, x1, y, r * 0.45f);
    paint(cv, mk, pal.muted);
    if (left > 0) {
        capsule(mk, x0, y, x0 + (x1 - x0) * left, y, r);
        paint(cv, mk, urgency == UrgencyFar ? far : !colour ? pal.primary : urgency == UrgencyNow ? now : pal.accent);
    }
}

// The car's state in its place with its top left corner at (x, y). below: a row of figures ends right above it, so two
// lines are set a little lower and closer.
inline void draw_status(Canvas& cv, Mask& mk, const Palette& pal, const Layout& L, const HudStatusOverlay& st, float x,
                        float y, bool below = false) {
    const Rgb kDots[] = {{0, 0, 0}, pal.cold, {255, 230, 0}, kStatusGreen}, red = {255, 64, 48}, text = st.hot ? red : st.good ? kDots[DotGreen] : st.plain ? pal.primary : pal.accent;
    if (!st.visible) return;
    float left = x, w = StatusW;
    if (st.dot != DotNone && st.dot <= DotGreen) {
        const float r = st.text[0] ? 5.0f : 7.0f;
        if (!st.text[0]) x += 8;   // alone: clear of the time beside it
        disc(mk, L.X(x + r + 1), L.Y(y + StatusH * 0.5f), r * L.s);
        paint(cv, mk, kDots[st.dot]);
        left += 2 * r + 6;
        w -= 2 * r + 6;
    }
    if (!st.text[0]) return;
    // one line in the middle, or the value under it; both the same size, as large as the wider one fits
    const card::Font& font = card::kBold28;
    const float h = card::glyph_for(font, '0').h;
    float s = (!st.value[0] ? 15.0f : below ? 10.0f : 11.0f) / h;
    const float wide = text_width(font, st.text, s), wide2 = text_width(font, st.value, s), most = wide > wide2 ? wide : wide2;
    if (most > w) s *= w / most;
    const float cap = h * s, gap = below ? 4.0f : 6.0f;
    const float base = !st.value[0] ? y + (StatusH + cap) * 0.5f : below ? y + StatusH + 2 - gap - cap : y + StatusH * 0.5f - 3;
    draw_text(cv, font, L.X(left), L.Y(base), w * L.s + 1, st.text, s * L.s, text);
    if (st.value[0]) draw_text(cv, font, L.X(left), L.Y(base + gap + cap), w * L.s + 1, st.value, s * L.s, text);
}

inline Rgb temp_colour(const Palette& pal, const NavStyle& sty, int which, int tenths) {
    // which: 0 oil, 1 coolant, 2 outside. The same limits and colours as the warm-up dot (car/car_status.hpp).
    const Rgb red = {255, 64, 48}, yellow = {255, 230, 0};
    if (which == 0) return tenths < 600 ? pal.cold : tenths < sty.warm_oil * 10 ? yellow : tenths >= sty.hot_oil * 10 ? red : pal.primary;
    if (which == 1) return tenths < 600 ? pal.cold : tenths >= sty.hot_coolant * 10 ? red : pal.primary;
    return tenths <= 30 ? pal.cold : pal.primary;
}
inline void temp_text(char* out, unsigned size, int tenths, bool fahrenheit) {
    if (tenths == NavTempNone) { snprintf(out, size, "--"); return; }
    // in fiftieths of a degree (F = C x 9/5 + 32), then whole degrees, half away from zero
    const long v = fahrenheit ? long(tenths) * 9 + 1600 : long(tenths) * 5;
    const long whole = v >= 0 ? (v + 25) / 50 : (v - 25) / 50;
    snprintf(out, size, "%ld\xC2\xB0", whole);
}

// ---- the rest of the route -----------------------------------------------------------------------------------------

enum RoutePart { RouteTime = 0, RouteDistance, RouteClock };
// A part as text, from the phone's data; "" = it did not send it. brief: "1 h 25" for "1 h 25 min", in a small place.
inline void route_text(const NavVectorFields& f, RoutePart part, bool comma, char* out, unsigned size, bool brief = false) {
    static const char* const kUnits[] = {"", "m", "km", "km", "mi", "mi", "ft", "yd"};
    out[0] = 0;
    if (part == RouteClock) { snprintf(out, size, "%s", f.eta); return; }
    if (part == RouteTime) {
        if (f.dest_s <= 0) return;
        const int minutes = f.dest_s < 60 ? 1 : (f.dest_s + 30) / 60;
        if (minutes < 60) snprintf(out, size, "%d min", minutes);
        else snprintf(out, size, brief ? "%d h %02d" : "%d h %02d min", minutes / 60, minutes % 60);
        return;
    }
    if (f.dest_text[0] && f.dest_unit && f.dest_unit < 8) snprintf(out, size, "%s %s", f.dest_text, kUnits[f.dest_unit]);
    else if (!(f.flags2 & Flag2DestMetres) || f.dest_m <= 0) return;
    else if (f.dest_m < 1000) snprintf(out, size, "%d m", int((f.dest_m + 5) / 10 * 10));
    else if (f.dest_m < 9950) snprintf(out, size, "%d.%d km", int((f.dest_m + 50) / 1000), int((f.dest_m + 50) / 100 % 10));
    else snprintf(out, size, "%d km", int((f.dest_m + 500) / 1000));
    if (comma)
        for (char* c = out; *c; ++c)
            if (*c == '.') *c = ',';
}
// A part at (x, baseline), digits `digit` pixels high: the phone's data as text, else cut from its map (map may be 0).
// Without draw only its width; 0 = neither has it.
inline float route_part(Canvas& cv, const NavVectorFields& f, const VideoIcon* map, RoutePart part, bool comma, float x,
                        float baseline, float digit, Rgb col, bool draw, bool brief = false) {
    char text[32];
    route_text(f, part, comma, text, sizeof(text), brief);
    if (text[0]) {
        const card::Font& font = card::kBold28;
        const float s = digit / card::glyph_for(font, '0').h, w = text_width(font, text, s);
        if (draw) draw_text(cv, font, x, baseline, w + 1, text, s, col);
        return w;
    }
    if (!map || !map->digit_h) return 0;
    const uint8_t* a = part == RouteTime ? map->time.a : part == RouteDistance ? map->distance.a : map->clock.a;
    const int w = part == RouteTime ? map->time.w : part == RouteDistance ? map->distance.w : map->clock.w,
              h = part == RouteTime ? map->time.h : part == RouteDistance ? map->distance.h : map->clock.h;
    if (w <= 0) return 0;
    const float s = digit / map->digit_h;
    if (draw) draw_mask(cv, a, w, h, x - s, baseline - (map->digit_top + map->digit_h) * s, s, col);
    return (w - 2) * s;
}
// Parts side by side from x; when they do not fit max_w, the time is written briefly and then all are made smaller.
// Returns whether there was any.
inline bool route_row(Canvas& cv, const NavVectorFields& f, const VideoIcon* map, const RoutePart* parts, int n, bool comma,
                      float x, float baseline, float max_w, float digit, float gap, const Rgb* colours) {
    float w = 0;
    bool brief = false;
    for (int pass = 0; pass < 2; ++pass) {
        int have = 0;
        w = 0;
        for (int i = 0; i < n; ++i) {
            const float p = route_part(cv, f, map, parts[i], comma, 0, 0, digit, colours[i], false, brief);
            if (p > 0) { w += p; ++have; }
        }
        if (!have) return false;
        w += gap * (have - 1);
        if (w <= max_w) break;
        brief = true;
    }
    if (w > max_w) { digit *= max_w / w; gap *= max_w / w; }
    for (int i = 0; i < n; ++i) {
        const float p = route_part(cv, f, map, parts[i], comma, x, baseline, digit, colours[i], true, brief);
        if (p > 0) x += p + gap;
    }
    return true;
}

// Road numbers at (x, baseline), height h: a filled plate with the number, as on the signs. Returns the width used.
// Up to right: a shield without room is left out, and those after it.
inline float draw_shields(Canvas& cv, Mask& mk, const RoadText& road, float x, float baseline, float h, float right) {
    const Rgb red = {205, 25, 35}, green = {0, 125, 60}, yellow = {255, 205, 0}, white = {255, 255, 255}, black = {0, 0, 0};
    const card::Font& font = card::kBold28;
    const float s = h * 0.68f / card::glyph_for(font, '0').h, start = x;
    for (unsigned i = 0; i < road.shields; ++i) {
        const uint8_t colour = road.shield[i].colour;
        const float tw = text_width(font, road.shield[i].text, s), w = tw + h * 0.5f, top = baseline - h * 0.84f, c = h * 0.14f;
        if (x + w > right) break;
        const float pts[] = {x + c, top, x + w - c, top, x + w, top + c, x + w, top + h - c,
                             x + w - c, top + h, x + c, top + h, x, top + h - c, x, top + c};
        convex(mk, pts, 8);
        paint(cv, mk, colour == ShieldYellow ? yellow : colour == ShieldGreen ? green : red);
        draw_text(cv, font, x + (w - tw) * 0.5f, baseline, tw + 1, road.shield[i].text, s, colour == ShieldYellow ? black : white);
        x += w + h * 0.22f;
    }
    return x - start;
}

// ---- road alerts ---------------------------------------------------------------------------------------------------

// A round speed limit sign; the figures are white, for the HUD shows black as nothing.
inline void draw_limit(Canvas& cv, Mask& mk, unsigned limit, float cx, float cy, float r) {
    const Rgb red = {235, 30, 35}, white = {255, 255, 255};
    arc(mk, cx, cy, r * 0.88f, r * 0.12f, 0, 360);
    paint(cv, mk, red);
    char n[8];
    snprintf(n, sizeof(n), "%u", limit);
    const card::Font& font = card::kBold28;
    const float h = card::glyph_for(font, '0').h;
    float s = r * 0.86f / h;
    const float w = text_width(font, n, s), most = r * 1.42f;
    if (w > most) s *= most / w;
    draw_text(cv, font, cx - r, cy + h * s * 0.5f, 2 * r, n, s, white, AlignCentre);
}

// Where the report lies as seen from the car, in eighths of a turn; nothing when it is ahead. A compass needle, so that it
// is not taken for the maneuver's arrow.
inline bool alert_aside(const NavVectorFields& f) { return f.alert_state == AlertAhead && (f.alert_flags >> AlertDirShift) != 0; }
inline void alert_pointer(Canvas& cv, Mask& mk, const NavVectorFields& f, float cx, float cy, float size) {
    const Rgb amber = {255, 180, 0};
    const float a = 45.0f * (f.alert_flags >> AlertDirShift), r = size * 0.5f;
    const float dx = hx(a), dy = hy(a), tx = cx + dx * r, ty = cy + dy * r, nx = cx - dx * r * 0.42f, ny = cy - dy * r * 0.42f;
    for (int side = -1; side <= 1; side += 2) {
        const float p[] = {tx, ty, cx - dx * r * 0.85f - dy * r * 0.78f * side, cy - dy * r * 0.85f + dx * r * 0.78f * side, nx, ny};
        convex(mk, p, 3);
    }
    capsule(mk, nx, ny, cx + dx * r * 0.6f, cy + dy * r * 0.6f, r * 0.07f);
    paint(cv, mk, amber);
}

// An old or doubtful report is drawn at half the brightness.
struct AlertDimmed {
    Canvas& cv;
    AlertDimmed(Canvas& canvas, const NavVectorFields& f) : cv(canvas) { cv.dim = (f.alert_flags & AlertDim) != 0; }
    ~AlertDimmed() { cv.dim = false; }
};

// "Superb WZ 12345" in the width. Too long: the model loses its last word, then the next one. The plate is never cut.
inline void alert_car(Canvas& cv, const NavVectorFields& f, float x, float base, float width, float ls, Rgb c) {
    char model[NavAlertTextMax + 1], text[NavAlertTextMax + NavAlertPlateMax + 2];
    memcpy(model, f.alert_text, sizeof(model));
    const card::Font& font = card::kBold28;
    for (;;) {
        snprintf(text, sizeof(text), "%s%s%s", model, model[0] ? " " : "", f.alert_plate);
        const float s = 0.82f * ls, w = text_width(font, text, s), fit = w > width ? s * width / w * 0.998f : s;
        if (fit >= 0.6f * ls || !model[0]) { draw_text(cv, font, x, base, width, text, fit, c); return; }
        char* const space = strrchr(model, ' ');
        if (space) *space = 0; else model[0] = 0;
    }
}

// The alert in the bottom line, the important things first: icon, limit, distance (in a section: the average speed and
// what is left of it), then what it is.
inline void alert_line(Canvas& cv, Mask& mk, const Palette& pal, const Layout& whole, const NavVectorFields& f, const NavStyle& sty) {
    const Layout L = placed(whole, sty, PlaceAlert, IconX, sty.road_y);
    enum { Size = 28, SignR = 14, Gap = 7 };
    const Rgb soft = soft_of(pal, 190);
    const card::Font &bold = card::kBold28, &small = card::kRegular17;
    const float bs = 0.82f * L.s, base = L.Y(sty.road_y), right = L.Right(ColRight);
    const float middle = base - card::glyph_for(bold, '0').h * bs * 0.5f;
    const bool comma = (sty.text & TextComma) != 0, polish = (sty.text & TextPolish) != 0;
    const AlertDimmed dimmed(cv, f);
    float x = L.X(IconX);
    draw_alert_icon(cv, mk, f, x, middle - Size * 0.5f * L.s, Size * L.s);
    x += (Size + Gap) * L.s;
    if (f.alert_plate[0]) { alert_car(cv, f, x, base, right - x, L.s, pal.primary); return; }
    if (f.alert_limit) {
        draw_limit(cv, mk, f.alert_limit, x + SignR * L.s, middle, SignR * L.s);
        x += (2 * SignR + Gap) * L.s;
    }
    char figures[16], text[32];
    const char* unit;
    alert_distance(f.alert_m, comma, figures, sizeof(figures), unit);
    snprintf(text, sizeof(text), figures[0] ? "%s %s" : "%s", figures, unit);
    if (f.alert_state == AlertSection) {
        char avg[8] = "--", hint[24] = "";
        if (f.alert_avg) snprintf(avg, sizeof(avg), "%u", unsigned(f.alert_avg));
        if (f.alert_hint) snprintf(hint, sizeof(hint), polish ? "do %u" : "max %u", unsigned(f.alert_hint));
        // With a hint the line is full: the average stands beside the limit without its word.
        if (!hint[0]) x += draw_text(cv, small, x, base, right - x, polish ? "\xC5\x9Br." : "avg", L.s, soft) + 4 * L.s;
        x += draw_text(cv, bold, x, base, right - x, avg, bs, alert_colour(f, pal.primary)) + 10 * L.s;
        float s = L.s;
        if (hint[0]) {
            x += draw_text(cv, small, x, base, right - x, hint, s, pal.primary) + Gap * L.s;
            if (f.alert_m >= 9950) snprintf(text, sizeof(text), "%d km", int((f.alert_m + 500) / 1000));
            const float w = text_width(small, text, s);
            if (w > right - x) s *= (right - x) / w * 0.998f;
            if (s < 0.75f * L.s) return;
        }
        draw_text(cv, small, x, base, right - x, text, s, soft);
        return;
    }
    if (figures[0]) x += draw_text(cv, bold, x, base, right - x, text, bs, alert_colour(f, pal.primary)) + (Gap + 1) * L.s;
    float s = L.s;
    const bool aside = alert_aside(f);
    const bool plain = !(sty.parts & PartAlertWord) && !f.alert_car[0] && f.alert_type != AlertUnmarked;   // the icon says it
    if (aside) {
        enum { Pointer = 24 };
        alert_pointer(cv, mk, f, x + Pointer * 0.5f * L.s, middle, Pointer * L.s);
        x += (Pointer + Gap) * L.s;
    }
    if (plain) return;
    // With what is known besides if there is room for both; else the age alone, for the icon says what it is.
    char label[NavAlertTextMax + NavAlertColourMax + 2];
    const char* const more = f.alert_age[0] ? f.alert_age : f.alert_car;
    snprintf(label, sizeof(label), "%s%s%s", f.alert_text, f.alert_text[0] && more[0] ? " " : "", more);
    if (more[0] && text_width(small, label, s) * 0.75f > right - x)
        snprintf(label, sizeof(label), "%s", f.alert_age[0] && text_width(small, more, s) * 0.75f <= right - x ? more : f.alert_text);
    if (f.alert_type == AlertUnmarked)   // a long model name loses its last words here too, "Nieozn. Skoda" does not
        for (char* space; text_width(small, label, s) * 0.75f > right - x && (space = strrchr(label, ' ')) && space > label && space[-1] != '.';) *space = 0;
    const float w = text_width(small, label, s);
    if (aside) {
        if (w * 0.75f > right - x) return;   // the icon says it too
    }
    if (w > right - x) s *= (right - x) / w > 0.75f ? (right - x) / w * 0.998f : 0.75f;
    draw_text(cv, small, x, base, right - x, label, s, soft);
}

// PartAlertFrame: icon, distance, limit in a thin red frame in the middle, above the car's own line.
inline void alert_framed(Canvas& cv, Mask& mk, const Palette& pal, const Layout& whole, const NavVectorFields& f, const NavStyle& sty) {
    const Layout L = placed(whole, sty, PlaceAlert, IconX, sty.road_y);
    const AlertDimmed dimmed(cv, f);
    const float cy = L.Y(sty.road_y - 13), h = 30 * L.s, icon = 24 * L.s, r = 11.5f * L.s, gap = 7 * L.s, pad = 9 * L.s, line = 0.8f * L.s;
    char figures[16], text[32];
    const char* unit;
    alert_distance(f.alert_m, (sty.text & TextComma) != 0, figures, sizeof(figures), unit);
    snprintf(text, sizeof(text), figures[0] ? "%s %s" : "%s", figures, unit);
    const float bs = 0.82f * L.s, tw = text_width(card::kBold28, text, bs);
    const bool aside = alert_aside(f);
    const char* const label = f.alert_type == AlertUnmarked && f.alert_text[0] ? f.alert_text : 0;   // which car: the icon does not say it
    const float ls = 0.9f * L.s, lw = label ? text_width(card::kRegular17, label, ls) : 0;
    const float w = pad * 2 + icon + gap + tw + (f.alert_limit ? gap + 2 * r : 0) + (label ? gap + lw : 0) + (aside ? gap + 22 * L.s : 0);
    const float x0 = L.X(DesignWidth * 0.5f) - w * 0.5f, x1 = x0 + w, y0 = cy - h * 0.5f, y1 = cy + h * 0.5f, c = 7 * L.s;
    capsule(mk, x0 + c, y0, x1 - c, y0, line); capsule(mk, x0 + c, y1, x1 - c, y1, line);
    capsule(mk, x0, y0 + c, x0, y1 - c, line); capsule(mk, x1, y0 + c, x1, y1 - c, line);
    arc(mk, x0 + c, y0 + c, c, line, 270, 90); arc(mk, x1 - c, y0 + c, c, line, 0, 90);
    arc(mk, x1 - c, y1 - c, c, line, 90, 90); arc(mk, x0 + c, y1 - c, c, line, 180, 90);
    paint(cv, mk, alert_red());
    float x = x0 + pad;
    draw_alert_icon(cv, mk, f.alert_type, x, cy - icon * 0.5f, icon, &pal.primary);
    x += icon + gap;
    draw_text(cv, card::kBold28, x, cy + card::glyph_for(card::kBold28, '0').h * bs * 0.5f, tw + 1, text, bs, alert_colour(f, pal.primary));
    x += tw + gap;
    if (f.alert_limit) { draw_limit(cv, mk, f.alert_limit, x + r, cy, r); x += 2 * r + gap; }
    if (label) x += draw_text(cv, card::kRegular17, x, cy + 6 * L.s, lw + 1, label, ls, soft_of(pal, 190)) + gap;
    if (aside) alert_pointer(cv, mk, f, x + 11 * L.s, cy, 22 * L.s);
}

// Folded: the icon and the distance (in a section: the average speed) at the end of the road name's line. Returns where
// the name has to end, in design units.
inline float alert_folded(Canvas& cv, Mask& mk, const Palette& pal, const Layout& whole, const NavVectorFields& f, const NavStyle& sty) {
    enum { Size = 22, Right = StatusX + StatusW, Gap = 4 };   // further right the picture fades
    const Layout L = placed(whole, sty, PlaceAlertSmall, Right, sty.road_y);
    char figures[16], text[32];
    const char* unit;
    alert_distance(f.alert_m, (sty.text & TextComma) != 0, figures, sizeof(figures), unit);
    snprintf(text, sizeof(text), figures[0] ? "%s %s" : "%s", figures, unit);
    const bool section = f.alert_state == AlertSection;
    if (section) snprintf(text, sizeof(text), f.alert_avg ? "%u" : "--", unsigned(f.alert_avg));
    const card::Font& font = section ? card::kBold28 : card::kRegular17;
    const float s = (section ? 0.68f : 1.0f) * L.s, w = text_width(font, text, s), base = L.Y(sty.road_y);
    const bool aside = alert_aside(f);
    const float x = L.X(Right) - w - (aside ? 22 * L.s : 0), icon = x - (text[0] ? Gap : 0) * L.s - Size * L.s;
    const AlertDimmed dimmed(cv, f);
    draw_alert_icon(cv, mk, f, icon, base - (Size - 4) * L.s, Size * L.s);
    draw_text(cv, font, x, base, w + 2, text, s, alert_colour(f, pal.primary));
    if (aside) alert_pointer(cv, mk, f, L.X(Right) - 9 * L.s, base - 6 * L.s, 18 * L.s);
    return IconX + (icon - whole.X(IconX)) / whole.s - 8;
}

// Without a route: the alert in the maneuver's places.
inline void alert_page(Canvas& cv, Mask& mk, const Palette& pal, const Layout& whole, const NavVectorFields& f, const NavStyle& sty) {
    enum { SignR = 17, SignY = 72 };
    const Layout I = placed(whole, sty, PlaceAlertIcon, IconX, IconY), D = placed(whole, sty, PlaceAlertDist, ColX, DistBaseline),
                 L = placed(whole, sty, PlaceAlertSign, ColX, SignY), T = placed(whole, sty, PlaceAlert, IconX, sty.road_y);
    const Rgb soft = soft_of(pal, 190);
    const bool section = f.alert_state == AlertSection, comma = (sty.text & TextComma) != 0;
    const AlertDimmed dimmed(cv, f);
    draw_alert_icon(cv, mk, f, I.X(IconX), I.Y(IconY), IconSize * I.s);
    char figures[16], left[32];
    const char* unit;
    alert_distance(f.alert_m, comma, figures, sizeof(figures), unit);
    snprintf(left, sizeof(left), figures[0] ? "%s %s" : "%s", figures, unit);
    if (section) {
        snprintf(figures, sizeof(figures), f.alert_avg ? "%u" : "--", unsigned(f.alert_avg));
        unit = "km/h";
    }
    const float dx = D.X(ColX), dright = D.Right(ColRight);
    const float w = draw_text(cv, card::kBold34, dx, D.Y(DistBaseline), dright - dx, figures, D.s,
                              alert_colour(f, pal.primary));
    draw_text(cv, card::kRegular22, dx + w + 5 * D.s, D.Y(DistBaseline), dright - dx - w, unit, D.s, pal.primary);
    const float x = L.X(ColX), right = L.Right(ColRight);
    float row = x;
    if (f.alert_limit) {
        draw_limit(cv, mk, f.alert_limit, x + SignR * L.s, L.Y(SignY), SignR * L.s);
        row += (2 * SignR + 8) * L.s;
    }
    if (alert_aside(f)) alert_pointer(cv, mk, f, row + SignR * L.s, L.Y(SignY), 32 * L.s);
    if (section) {
        const float room = (nav_has_status(f) ? L.X(StatusX - 2) : right) - row, w17 = text_width(card::kRegular17, left, L.s);
        draw_text(cv, card::kRegular17, row, L.Y(SignY + 6), room, left, w17 > room ? L.s * room / w17 * 0.998f : L.s, soft);
    }
    if (f.alert_car[0] && !section) {   // the car's colour below the distance
        if (alert_aside(f)) row += (2 * SignR + 8) * L.s;
        const float room = L.X(StatusX - 2) - row, w22 = text_width(card::kRegular22, f.alert_car, 0.9f * L.s);
        const float s = w22 > room ? 0.9f * L.s * room / w22 * 0.998f : 0.9f * L.s;
        if (s >= 0.6f * L.s) draw_text(cv, card::kRegular22, row, L.Y(SignY + 6), room, f.alert_car, s, soft);
    }
    if (f.alert_plate[0] && !section) {
        alert_car(cv, f, T.X(IconX), T.Y(sty.road_y), T.Right(ColRight) - T.X(IconX), T.s, pal.primary);
        return;
    }
    char hint[40], label[NavAlertTextMax + NavAlertAgeMax + 2];
    snprintf(label, sizeof(label), "%s%s%s", f.alert_text, f.alert_age[0] ? " " : "", f.alert_age);
    const bool polish = (sty.text & TextPolish) != 0;
    snprintf(hint, sizeof(hint), polish ? "Dalej maks. %u km/h" : "Now max %u km/h", unsigned(f.alert_hint));
    const char* const text = !section ? label : f.alert_hint ? hint
                             : polish ? "\xC5\x9Arednia pr\xC4\x99" "dko\xC5\x9B\xC4\x87" : "Average speed";
    float s = 0.82f * T.s;
    const float width = T.Right(ColRight) - T.X(IconX), tw = text_width(card::kBold28, text, s);
    if (tw > width) s *= width / tw * 0.998f;
    draw_text(cv, card::kBold28, T.X(IconX), T.Y(sty.road_y), width, text, s, pal.primary);
}

// ---- without a destination (hud_idle.hpp) --------------------------------------------------------------------------

inline void draw_flake(Canvas& cv, Mask& mk, float cx, float cy, float r, Rgb c) {
    const float w = r * 0.075f + 0.3f;
    for (int i = 0; i < 6; ++i) {
        const float a = i * 60.0f, bx = cx + hx(a) * r * 0.58f, by = cy + hy(a) * r * 0.58f;
        capsule(mk, cx, cy, cx + hx(a) * r, cy + hy(a) * r, w);
        for (int s = -50; s <= 50; s += 100) capsule(mk, bx, by, bx + hx(a + s) * r * 0.36f, by + hy(a + s) * r * 0.36f, w);
    }
    paint(cv, mk, c);
}
inline void draw_thermometer(Canvas& cv, Mask& mk, float x, float y, float s, Rgb c) {
    capsule(mk, x + s * 0.4f, y + s * 0.14f, x + s * 0.4f, y + s * 0.74f, s * 0.12f);
    disc(mk, x + s * 0.4f, y + s * 0.78f, s * 0.2f);
    for (int i = 0; i < 3; ++i) {
        const float v = y + s * (0.16f + 0.17f * i);
        capsule(mk, x + s * 0.64f, v, x + s * 0.8f, v, s * 0.035f);
    }
    paint(cv, mk, c);
}
inline void draw_note(Canvas& cv, Mask& mk, float x, float y, float s, Rgb c) {
    capsule(mk, x + s * 0.38f, y + s * 0.2f, x + s * 0.38f, y + s * 0.78f, s * 0.045f);
    capsule(mk, x + s * 0.82f, y + s * 0.1f, x + s * 0.82f, y + s * 0.68f, s * 0.045f);
    capsule(mk, x + s * 0.38f, y + s * 0.22f, x + s * 0.82f, y + s * 0.12f, s * 0.08f);
    disc(mk, x + s * 0.27f, y + s * 0.79f, s * 0.14f);
    disc(mk, x + s * 0.71f, y + s * 0.69f, s * 0.14f);
    paint(cv, mk, c);
}

// The small signs in the status place: the warm-up dot with the oil temperature (or what draw_status says), and the
// snowflake with the outside temperature; both together: the snowflake above.
inline void idle_signs(Canvas& cv, Mask& mk, const Palette& pal, const Layout& whole, const NavVectorFields& f, bool ice) {
    const Layout L = placed(whole, nav_style_of(f), PlaceStatus, StatusX, StatusY);
    enum { SignX = StatusX - 2, TextX = StatusX + 13, IceUp = 30 };
    const card::Font& font = card::kBold28;
    const HudStatusOverlay st = status_of(f);
    char t[16];
    if (st.visible && (st.text[0] || f.oil == NavTempNone)) {
        draw_status(cv, mk, pal, L, st, StatusX, StatusY);
    } else if (st.visible) {
        const Rgb kDots[] = {{0, 0, 0}, pal.cold, {255, 230, 0}, kStatusGreen};
        disc(mk, L.X(SignX), L.Y(StatusY + 14), 7 * L.s);
        paint(cv, mk, kDots[st.dot <= DotGreen ? st.dot : 0]);
        temp_text(t, sizeof(t), f.oil, f.has(FlagFahrenheit));
        draw_text(cv, font, L.X(TextX), L.Y(StatusY + 22), 62 * L.s, t, 0.78f * L.s, pal.primary);
    }
    if (!ice || f.outside == NavTempNone) return;
    const float y = StatusY - (st.visible ? IceUp : 0);
    draw_flake(cv, mk, L.X(SignX), L.Y(y + 14), 10 * L.s, pal.cold);
    temp_text(t, sizeof(t), f.outside, f.has(FlagFahrenheit));
    draw_text(cv, font, L.X(TextX), L.Y(y + 22), 62 * L.s, t, 0.78f * L.s, pal.primary);
}
// A temperature in large figures beside its sign, and what it means below.
inline void idle_large(Canvas& cv, const Layout& L, const Layout& T, const NavVectorFields& f, const NavStyle& sty, int tenths, Rgb col, const char* text, Rgb plain) {
    char t[16];
    const float width = T.Right(ColRight) - T.X(IconX);
    if (tenths != NavTempNone) {
        temp_text(t, sizeof(t), tenths, f.has(FlagFahrenheit));
        t[strlen(t) - 2] = 0;   // the degree sign goes to the unit
        const float w = draw_text(cv, card::kBold34, L.X(ColX), L.Y(58), 120 * L.s, t, 1.25f * L.s, col);
        draw_text(cv, card::kRegular22, L.X(ColX) + w + 4 * L.s, L.Y(58), 40 * L.s, f.has(FlagFahrenheit) ? "\xC2\xB0""F" : "\xC2\xB0""C", L.s, col);
    }
    float s = 0.82f * T.s;
    const float w = text_width(card::kBold28, text, s);
    if (w > width) s *= width / w * 0.998f;
    draw_text(cv, card::kBold28, T.X(IconX), T.Y(sty.road_y), width, text, s, plain);
}

inline void idle_page(Canvas& cv, Mask& mk, const Palette& pal, const Layout& whole, const NavVectorFields& f, const NavStyle& sty) {
    const Layout L = placed(whole, sty, PlaceIdle, IconX, IconY), T = placed(whole, sty, PlaceIdleLine, IconX, sty.road_y);
    const bool polish = (sty.text & TextPolish) != 0;
    const Rgb soft = soft_of(pal, 190);
    const bool hot = (f.status_flags & (StatusHotOil | StatusHotCoolant)) != 0;
    if (!hot && f.idle_view == IdleInfo) {
        static const char* const kEnglish[] = {"Oil", "Coolant", "Outside"};
        static const char* const kPolish[] = {"Olej", "P\xC5\x82yn", "Zewn."};
        const int values[] = {f.oil, f.coolant, f.outside};
        for (int i = 0; i < 3; ++i) {
            const float x = L.X(IconX + i * 78.0f);
            char t[16];
            temp_text(t, sizeof(t), values[i], f.has(FlagFahrenheit));
            draw_text(cv, card::kRegular17, x, L.Y(34), 74 * L.s, polish ? kPolish[i] : kEnglish[i], L.s, soft);
            draw_text(cv, card::kBold34, x, L.Y(68), 77 * L.s, t, 0.9f * L.s, values[i] == NavTempNone ? pal.muted : temp_colour(pal, sty, i, values[i]));
        }
        const HudStatusOverlay st = status_of(f);
        if (st.text[0]) {   // the filter; the dot's colour is the oil's
            char line[24];
            snprintf(line, sizeof(line), "%s %s", st.text, st.value);
            draw_text(cv, card::kBold28, T.X(IconX), T.Y(sty.road_y), T.Right(ColRight) - T.X(IconX), line, 0.82f * T.s, st.good ? kStatusGreen : st.plain ? pal.primary : pal.accent);
        } else if (f.title[0]) {
            draw_note(cv, mk, T.X(IconX - 3), T.Y(sty.road_y - 20), 24 * T.s, soft);
            draw_text(cv, card::kRegular22, T.X(IconX + 26), T.Y(sty.road_y), T.Right(ColRight) - T.X(IconX + 26), f.title, 0.9f * T.s, pal.primary);
        }
        return;
    }
    if (hot) {
        const bool oil = (f.status_flags & StatusHotOil) != 0;
        draw_thermometer(cv, mk, L.X(IconX), L.Y(IconY), IconSize * L.s, alert_red());
        idle_large(cv, L, T, f, sty, f.status_hot, alert_red(), oil ? (polish ? "Przegrzany olej" : "Oil too hot")
                   : polish ? "Przegrzany p\xC5\x82yn" : "Coolant too hot", pal.primary);
    } else if (f.idle_view == IdleIce) {
        draw_flake(cv, mk, L.X(IconX + 36), L.Y(46), 33 * L.s, pal.cold);
        idle_large(cv, L, T, f, sty, f.outside, pal.primary, polish ? "Mo\xC5\xBCliwy l\xC3\xB3""d" : "Ice possible", pal.primary);
        idle_signs(cv, mk, pal, whole, f, false);
    } else {
        idle_signs(cv, mk, pal, whole, f, true);
        if (f.idle_view == IdleTrack && f.title[0]) {   // in the two lines of a destination and its address
            const float x = T.X(IconX + 34), width = T.Right(ColRight) - T.X(IconX + 34);
            draw_note(cv, mk, T.X(IconX - 3), T.Y(sty.road_y - 26), 32 * T.s, soft);
            draw_text(cv, card::kBold28, x, T.Y(sty.road_y - (f.idle_artist[0] ? NameRise : 0)), width, f.title, 0.75f * T.s, pal.primary);
            if (f.idle_artist[0]) draw_text(cv, card::kRegular17, x, T.Y(sty.road_y + AddressDrop), width, f.idle_artist, T.s, soft);
            return;
        }
    }
    if (f.title[0])   // the simulation's TEST
        draw_text(cv, card::kRegular17, whole.X(StatusX), whole.Y(24), StatusW * whole.s, f.title, whole.s, pal.accent);
}

// ---- renderers -----------------------------------------------------------------------------------------------------

class HudRenderer {
public:
    virtual ~HudRenderer() {}
    virtual const char* name() const = 0;
    virtual void render(const NavState& st, Canvas& cv) = 0;
};

class BasicManeuverRenderer : public HudRenderer {
public:
    explicit BasicManeuverRenderer(const Palette& p = default_palette()) : base_(p), pal_(p) {}
    const char* name() const { return "basic"; }
    void render(const NavState& st, Canvas& cv) { draw(st, cv, 0); }

protected:
    Palette base_;  // for a packet without a style
    Palette pal_;   // the colours of this picture (palette_of its style)

    void draw(const NavState& st, Canvas& cv, const NavJunction* arms) {
        static Mask mk;
        mk.begin(cv.w, cv.h);
        const NavVectorFields& f = st.f;
        const NavStyle& sty = nav_style_of(f);
        pal_ = f.has_style ? palette_of(sty) : base_;
        GlyphStyle gs = glyph_style_of(sty);
        const Layout whole = layout_for(cv.w, cv.h);
        Layout L = placed(whole, sty, PlaceAll, DesignWidth * 0.5f, DesignHeight * 0.5f);
        // A page moved down stops where its second line can still be read.
        const float last = L.Y(sty.road_y + AddressDrop), most = whole.Y(LastBaseline);
        if (sty.place[PlaceAll].y > 0 && last > most && two_lines(f, sty)) L.oy -= last - most;
        const Maneuver m = maneuver_of(f);
        const HudStatusOverlay status = status_of(f);
        if (f.alert_state && !f.has(FlagGuidance)) {
            alert_page(cv, mk, pal_, L, f, sty);
            draw_status(cv, mk, pal_, placed(L, sty, PlaceStatus, StatusX, StatusY), status, StatusX, StatusY);
            return;
        }
        if (f.idle_view && !f.has(FlagGuidance)) {
            idle_page(cv, mk, pal_, L, f, sty);
            return;
        }
        char figures[24], unit[8];
        format_distance(f, figures, sizeof(figures), unit, sizeof(unit));
        if (!(sty.show & ShowUnit)) unit[0] = 0;
        if (sty.text & TextComma)
            for (char* c = figures; *c; ++c)
                if (*c == '.') *c = ',';
        const VideoIcon* const map = (sty.text & TextVideoIcon) ? st.icon : 0;
        if (f.has(FlagCruise)) {
            cruise(cv, mk, L, f, sty, gs, m, map, figures, unit, status.visible ? CruiseStatusX - 6 : 269);
            draw_status(cv, mk, pal_, placed(L, sty, PlaceStatus, CruiseStatusX, CruiseStatusY), status, CruiseStatusX, CruiseStatusY);
            return;
        }
        // Setting off, Android Auto says "0 m", as text alone or with the metres: there is nothing to count down to.
        // At a turn "0 m" stays.
        const bool depart = f.aa_type == 1 && (f.has(FlagStepMetres) ? f.step_m <= 0 : !strpbrk(f.dist_text, "123456789"));
        if (depart) figures[0] = unit[0] = 0;
        const float icon = IconSize * sty.icon_pct / 100.0f, col_x = IconX + icon + ColGap;
        const Layout I = placed(L, sty, PlaceIcon, IconX, IconY);
        const bool ring = m.glyph == GlyphRoundabout;
        const VideoIcon* const video = map && map->w && !(ring && m.exit_angle && (sty.text & TextRingDrawn)) ? map : 0;
        float hx0 = 0, hy0 = 0, hr = 0;   // the phone's own ring: its middle is where the cut has it
        const bool hole = video && ring && ring_hole(*video, hx0, hy0, hr) && round_hole(*video, hx0, hy0, hr);
        // Google Maps' icons, cut and scaled, have lines of 8.4 to 9.4 px (car pictures); the drawn arrow's are 8.6.
        if ((sty.text & TextVideoIcon) && !video) gs.line *= BetaLinePct / 100.0f;
        if (video) draw_video_icon(cv, *video, I.X(IconX), I.Y(IconY), icon * I.s, pal_.primary, hole && !(sty.text & TextRingPhone) ? &pal_.accent : 0);
        else draw_maneuver(cv, mk, pal_, m, I.X(IconX), I.Y(IconY), icon * I.s, arms, &gs);
        if (ring && m.exit_number > 0 && (sty.show & ShowExitNumber)) {
            char n[12];
            snprintf(n, sizeof(n), "%d", m.exit_number);
            float cx = I.X(IconX + icon * 0.5f), cy = I.Y(IconY + icon * RingCY / 100.0f);
            float ds = (n[1] ? 0.62f : 0.8f) * I.s * icon / 112.0f;   // two digits: smaller, inside the ring
            if (hole) {
                const float size = icon * I.s, vs = video_icon_scale(*video, size);
                cx = I.X(IconX) + (size - video->w * vs) * 0.5f + hx0 * vs;
                cy = I.Y(IconY) + (size - video->h * vs) * 0.5f + hy0 * vs;
                ds = (n[1] ? 0.042f : 0.056f) * hr * vs;   // a digit is 25 high at 1: 0.7 of the hole
            }
            const NavPlace& own = sty.place[PlaceExit];
            if (!own.usual()) { cx += own.x * L.s; cy += own.y * L.s; ds *= own.size / 100.0f; }
            if (!video || hole)
                draw_text(cv, card::kBold34, cx - 60 * L.s, cy + 12.5f * ds, 120 * L.s, n, ds, pal_.primary, AlignCentre);
        }
        // the distance: figures large, the unit beside them
        Layout D = placed(L, sty, PlaceDist, col_x, DistBaseline);
        if (sty.parts & PartLargeDist) {
            enum { LargePct = 112 };
            const float s = D.s * LargePct / 100.0f;
            D.ox += col_x * (D.s - s);
            D.oy += DistBaseline * (D.s - s);
            D.s = s;
        }
        const Layout R = placed(L, sty, PlaceRoute, col_x, RowBaseline),
                     N = placed(L, sty, PlaceLanes, col_x, StripY), X = placed(L, sty, PlaceNext, col_x, NextTop);
        const NavPlace& up = sty.place[PlaceUnit];
        const float col = D.X(col_x), col_w = D.Right(ColRight) - col, us = D.s * up.size / 100.0f;
        const float unit_w = unit[0] ? text_width(card::kRegular22, unit, us) + 5 * D.s : 0;
        float fig_s = D.s;
        const float fig_w = text_width(card::kBold34, figures, fig_s);
        if (fig_w + unit_w > col_w) fig_s *= (col_w - unit_w) / fig_w;
        const float drawn = draw_text(cv, card::kBold34, col, D.Y(DistBaseline), col_w - unit_w, figures, fig_s,
                                      pal_.primary);
        if (unit[0])
            draw_text(cv, card::kRegular22, col + drawn + 5 * D.s + up.x * L.s, D.Y(DistBaseline) + up.y * L.s, unit_w, unit, us, pal_.primary);
        // Far away, or with nothing to count down to: the rest of the route in the bar's place.
        const bool comma = (sty.text & TextComma) != 0;
        const bool counting = figures[0] != 0;   // the large figures are the distance
        const bool waits = !counting && (f.route_flags & RouteWaits);   // the distance comes in a moment: its place stays empty
        const bool far = !waits && (!counting || (f.has(FlagStepMetres) && f.step_m > 2 * int(sty.bar_m) && !(f.route_flags & RouteNear)));
        const Rgb traffic = traffic_colour(map && map->time.w ? map->traffic : uint8_t(TrafficNone), pal_.primary, sty.jam);
        const Rgb soft = soft_of(pal_, 190);
        const bool time = (sty.text & TextEta) != 0;
        const bool framed = (sty.parts & PartAlertFrame) && (sty.show & ShowRoad) && f.alert_state == AlertAhead && !(f.alert_flags & AlertFolded) && !f.alert_plate[0];
        bool route = false;
        RoutePart strip = RouteTime;
        if (far && (sty.cruise & PageRoute)) {
            const bool clock = (sty.parts & PartArrival) != 0, left = (sty.parts & PartRest) != 0;
            const RoutePart with_time[] = {RouteTime, RouteClock}, rest[] = {RouteClock, RouteDistance}, only[] = {RouteTime};
            const Rgb time_soft[] = {traffic, soft}, softs[] = {soft, soft};
            if (counting) {
                route = route_row(cv, f, map, time ? with_time : with_time + 1, (time ? 1 : 0) + (clock ? 1 : 0), comma, R.X(col_x), R.Y(RowBaseline),
                                  R.Right(ColRight) - R.X(col_x), 13 * R.s, 12 * R.s, time ? time_soft : softs);
                if (left) strip = RouteDistance;
            } else {
                route = time && route_row(cv, f, map, only, 1, comma, col, D.Y(DistBaseline), col_w, 24 * D.s, 0, time_soft);
                route = route_row(cv, f, map, clock ? rest : rest + 1, (clock ? 1 : 0) + (left ? 1 : 0), comma, R.X(col_x), R.Y(RowBaseline), R.Right(ColRight) - R.X(col_x), 13 * R.s, 12 * R.s, softs) || route;
            }
        }
        if (!route && (sty.show & ShowBar) && !depart && !waits) draw_bar(cv, mk, pal_, placed(L, sty, PlaceBar, col_x, BarY), f, sty.bar_m, col_x, (sty.parts & PartBarColour) != 0);
        // Below it, one thing at a time.
        if ((sty.show & ShowLanes) && f.lanes) {
            draw_lanes(cv, mk, pal_, N, f, N.X(col_x), N.X(status.visible ? StripRight : StatusX + StatusW), N.Y(StripY - (framed ? 5 : 0)), StripH * N.s, gs.line, (sty.parts & PartLaneLines) != 0);
        } else if ((sty.cruise & PageNext) && next_maneuver(cv, mk, X, f, map, sty, gs, X.X(col_x))) {
        } else if (framed) {   // the road name below the bar, for the alert has its line
            const Layout U = placed(L, sty, PlaceTime, col_x, StripY + 18);
            static RoadText road;
            read_road(f.road, f.aa_type >= 39 && f.aa_type <= 42, f.address, (sty.cruise & PageShields) != 0, road);
            float x = col_x;
            if (road.shields) x += draw_shields(cv, mk, road, U.X(x), U.Y(StripY + 18), 18 * U.s, U.Right(ColRight)) / U.s + 2;
            bottom_line(cv, L, f, sty, PlaceTime, road.name, card::kBold28, 0.7f, StripY + 18, x, ColRight);
        } else if (strip == RouteDistance ? route : time && !far && (sty.parts & PartTimeNear)) {
            const Rgb softer = soft_of(pal_, 150), c = strip == RouteDistance ? softer : traffic;
            const float base = strip == RouteDistance ? RowBaseline + 20 : StripY + 23;
            const Layout T = placed(L, sty, PlaceTime, col_x, base);
            route_row(cv, f, map, &strip, 1, comma, T.X(col_x), T.Y(base), (StripRight - col_x) * T.s,
                      (strip == RouteDistance ? 12 : 18) * T.s, 0, &c);
        }
        draw_status(cv, mk, pal_, placed(L, sty, PlaceStatus, StatusX, StatusY), status, StatusX, StatusY, route);
        const bool folded = (f.alert_flags & AlertFolded) && (sty.show & ShowRoad);
        if (framed) alert_framed(cv, mk, pal_, L, f, sty);
        else if (f.alert_state && !folded) alert_line(cv, mk, pal_, L, f, sty);
        else if (sty.show & ShowRoad) road_line(cv, mk, L, f, sty, card::kBold28, 0.82f, false,
                                                folded ? alert_folded(cv, mk, pal_, L, f, sty) : float(ColRight));
        else bottom_line(cv, L, f, sty, PlaceRoad, 0, card::kBold28, 0.82f, sty.road_y, IconX, ColRight);
    }

    // "Then" and the maneuver after this one. The phone's card says it only when that one follows soon, so with a card
    // the card decides; without one (Waze) the data does, close to the first maneuver.
    bool next_maneuver(Canvas& cv, Mask& mk, const Layout& L, const NavVectorFields& f, const VideoIcon* map, const NavStyle& sty,
                       const GlyphStyle& gs, float x) {
        const bool card = map && map->w, cut = card && map->next.w;
        if (card ? !cut : !f.next_type || nav_urgency(f, sty.bar_m) == UrgencyFar) return false;
        const Rgb soft = soft_of(pal_, 190);
        const char* word = (sty.text & TextPolish) ? "Potem" : "Then";
        float ws = L.s;
        const float full = text_width(card::kRegular17, word, ws), room = (StripRight - NextSize - 5) * L.s + L.ox - x;
        if (full > room) ws *= room / full;
        const float w = draw_text(cv, card::kRegular17, x, L.Y(StripY + 20), full * 1.01f, word, ws, soft);
        const float box = NextSize * L.s, ix = x + w + 5 * L.s, iy = L.Y(NextTop);
        if (cut) {
            const NextMask& n = map->next;
            const float s = box / (n.w > n.h ? n.w : n.h);
            draw_mask(cv, n.a, n.w, n.h, ix + (box - n.w * s) * 0.5f, iy + (box - n.h * s) * 0.5f, s, pal_.primary);
        } else {
            NavVectorFields next;
            nav_clear(next);
            next.flags = uint8_t((f.flags & FlagLeftTraffic) | (f.next_angle ? FlagExitAngle : 0));
            next.aa_type = f.next_type;
            next.exit_angle = f.next_angle;
            GlyphStyle bold = gs;
            bold.line *= 1.2f;
            draw_maneuver(cv, mk, pal_, maneuver_of(next), ix, iy, box, 0, &bold);
        }
        return true;
    }

    // Is there a line below the bottom line: an address, or the artist?
    static bool two_lines(const NavVectorFields& f, const NavStyle& sty) {
        if (f.idle_view && !f.has(FlagGuidance)) return f.idle_view == IdleTrack && f.title[0] && f.idle_artist[0];
        if (f.has(FlagCruise) || !(sty.show & ShowRoad) || (sty.show & ShowDebug) || (f.alert_state && !(f.alert_flags & AlertFolded))) return false;
        static RoadText road;
        read_road(f.road, f.aa_type >= 39 && f.aa_type <= 42, f.address, (sty.cruise & PageShields) != 0, road);
        return road.second[0] != 0;
    }

    // The road at the bottom: shields and name, or a place with its address below it. right: a folded alert begins there.
    void road_line(Canvas& cv, Mask& mk, const Layout& L, const NavVectorFields& f, const NavStyle& sty, const card::Font& font,
                   float scale, bool one_line, float right = ColRight) {
        static RoadText road;
        const int t = f.aa_type;
        read_road(f.road, t >= 39 && t <= 42, f.address, (sty.cruise & PageShields) != 0, road);
        if (sty.show & ShowDebug) road.shields = 0;
        float x0 = IconX;
        if (road.shields) {
            const Layout S = placed(L, sty, PlaceShields, IconX, sty.road_y, right);
            x0 += draw_shields(cv, mk, road, S.X(IconX), S.Y(sty.road_y), 21 * S.s, S.Right(right)) / L.s + 2;
        }
        // Beside shields a few letters say nothing.
        if (road.shields && right - x0 < 40 && text_width(card::kRegular17, road.name, L.s) > (right - x0) * L.s) road.name[0] = 0;
        const bool two = !one_line && road.second[0] && !(sty.show & ShowDebug);
        bottom_line(cv, L, f, sty, one_line ? PlaceCruiseLine : PlaceRoad, road.name, font, scale, sty.road_y - (two ? NameRise : 0), x0, right);
        const Rgb soft = soft_of(pal_, 170);
        if (two) {
            const Layout A = placed(L, sty, PlaceAddress, IconX, sty.road_y + AddressDrop, right);
            draw_text(cv, card::kRegular17, A.X(IconX), A.Y(sty.road_y + AddressDrop), A.Right(right) - A.X(IconX), road.second,
                      A.s, soft);
        }
    }

    // The bottom line: the road (or the cruise card's title), the raw fields with ShowDebug, the label at the right.
    // font at scale (design units) for the text; the label takes at most 40 % of the line.
    void bottom_line(Canvas& cv, const Layout& whole, const NavVectorFields& f, const NavStyle& sty, Place id, const char* text,
                     const card::Font& font, float scale, float baseline, float x0, float x1) {
        const Layout L = placed(whole, sty, id, x0, baseline, x1);
        float right = x1;
        if ((sty.show & ShowLabel) && sty.label[0]) {
            const float room = (x1 - x0) * 0.4f;
            const float w = draw_text(cv, card::kRegular17, L.Right(x1) - room * L.s, L.Y(baseline), room * L.s, sty.label, L.s,
                                      pal_.muted, AlignRight);
            right = (L.Right(x1) - w - L.X(0)) / L.s - 6;
        }
        if (sty.show & ShowDebug) {
            char line[64];
            nav_debug_line(f, line, sizeof(line), false);
            draw_text(cv, card::kRegular17, L.X(x0), L.Y(baseline), L.Right(right) - L.X(x0), line, 0.8f * L.s, pal_.accent);
        } else if (text && text[0]) {
            // too long: abbreviated (TextAbbreviate), then smaller (23 -> 18), only then cut with "..."
            const float max_w = L.Right(right) - L.X(x0);
            float ts = scale * sty.text_pct / 100.0f * L.s;
            static char shorter[NavTextMax + 1];
            if (text_width(font, text, ts) > max_w && (sty.text & TextAbbreviate)) {
                abbreviate_road(text, shorter, sizeof(shorter));
                text = shorter;
            }
            const card::Font* face = &font;
            const float full = text_width(font, text, ts);
            if (full > max_w * 1.25f) {              // the regular face is narrower
                face = &card::kRegular22;
                ts *= 0.82f * card::glyph_for(font, '0').h / card::glyph_for(*face, '0').h;
                const float regular = text_width(*face, text, ts);
                if (regular > max_w) ts *= max_w / regular > 0.87f ? max_w / regular * 0.998f : 0.87f;
            } else if (full > max_w) {
                ts *= max_w / full * 0.998f;
            }
            draw_text(cv, *face, L.X(x0), L.Y(baseline), max_w, text, ts, pal_.primary);
        }
    }

    void cruise(Canvas& cv, Mask& mk, const Layout& L, const NavVectorFields& f, const NavStyle& sty,
                const GlyphStyle& gs, const Maneuver& m, const VideoIcon* map, const char* figures, const char* unit, float right) {
        const Layout C = placed(L, sty, PlaceCruiseIcon, IconX, 6), T = placed(L, sty, PlaceCruiseTemps, IconX, 60);
        // the next maneuver small, with its distance
        float dist_x = IconX;
        if (sty.cruise & CruiseManeuver) {
            draw_maneuver(cv, mk, pal_, m, C.X(IconX), C.Y(6), 38 * C.s, 0, &gs);
            dist_x = IconX + 46;
        }
        char dist[40];
        snprintf(dist, sizeof(dist), unit[0] ? "%s %s" : "%s", figures, unit);
        const Layout D = placed(L, sty, PlaceCruiseDist, dist_x, 34, right);
        draw_text(cv, card::kBold28, D.X(dist_x), D.Y(34), D.Right(right) - D.X(dist_x), dist, D.s, pal_.primary);
        // oil, coolant, outside
        if (sty.cruise & CruiseTemps) {
            static const char* const kEnglish[] = {"Oil", "Coolant", "Outside"};
            static const char* const kPolish[] = {"Olej", "P\xC5\x82yn", "Zewn."};
            const char* const* kLabels = (sty.text & TextPolish) ? kPolish : kEnglish;
            const Rgb label = soft_of(pal_, 185);
            const int values[] = {f.oil, f.coolant, f.outside};
            for (int i = 0; i < 3; ++i) {
                const float x = T.X(IconX + i * 83.0f);
                draw_text(cv, card::kRegular17, x, T.Y(60), 80 * T.s, kLabels[i], T.s, label);
                char t[16];
                temp_text(t, sizeof(t), values[i], f.has(FlagFahrenheit));
                draw_text(cv, card::kBold28, x, T.Y(87), 80 * T.s, t, T.s,
                          values[i] == NavTempNone ? pal_.muted : temp_colour(pal_, sty, i, values[i]));
            }
        }
        if (f.alert_state) { alert_line(cv, mk, pal_, L, f, sty); return; }
        // With a reason to be there (CruiseAuto) the card keeps the route's time and arrival; else the track or the road.
        const bool comma = (sty.text & TextComma) != 0;
        if ((sty.cruise & CruiseAuto) && (sty.cruise & PageRoute)) {
            const Rgb soft = soft_of(pal_, 190), colours[] = {traffic_colour(map && map->time.w ? map->traffic : uint8_t(TrafficNone), pal_.primary, sty.jam), soft};
            const RoutePart parts[] = {RouteTime, RouteClock};
            const bool time = (sty.text & TextEta) != 0;
            const Layout B = placed(L, sty, PlaceCruiseLine, IconX, sty.road_y);
            if (route_row(cv, f, map, time ? parts : parts + 1, time ? 2 : 1, comma, B.X(IconX), B.Y(sty.road_y), B.Right(ColRight) - B.X(IconX), 19 * B.s,
                          14 * B.s, time ? colours : colours + 1))
                return;
        }
        const char* title = (sty.cruise & CruiseTitle) && f.title[0] ? f.title : 0;
        if (!title && (sty.cruise & CruiseRoad)) road_line(cv, mk, L, f, sty, card::kRegular22, 1.0f, true);
        else bottom_line(cv, L, f, sty, PlaceCruiseLine, title, card::kRegular22, 1.0f, sty.road_y, IconX, ColRight);
    }
};

// Stage 5: a junction drawn from real geometry. Today: a roundabout with its real arms; everything else as basic.
class ExternalGeometryRenderer : public BasicManeuverRenderer {
public:
    explicit ExternalGeometryRenderer(const Palette& p = default_palette()) : BasicManeuverRenderer(p) {}
    const char* name() const { return "external"; }
    void render(const NavState& st, Canvas& cv) {
        draw(st, cv, st.f.junction.kind == JunctionRoundabout ? &st.f.junction : 0);
    }
};

// The fallback rule: external geometry is drawn only when it came from an external source with confidence >= 80,
// was made for this very step, and is younger than GeometryMaxAgeMs (its age when sent plus the time since).
inline bool geometry_usable(const NavState& st, uint32_t now_ms) {
    const NavJunction& j = st.f.junction;
    if (!j.present || j.source != GeometryExternal || j.confidence < GeometryMinConfidence || j.kind == JunctionNone)
        return false;
    if (j.step_seq != st.f.step_seq) return false;
    const uint32_t since = now_ms - st.received_ms;
    return since < GeometryMaxAgeMs && j.age_ms < GeometryMaxAgeMs - since;
}

inline HudRenderer& choose_renderer(const NavState& st, uint32_t now_ms) {
    static BasicManeuverRenderer basic;
    static ExternalGeometryRenderer external;
    if (geometry_usable(st, now_ms)) return external;
    return basic;
}

// The HUD's inset with a line every 10 design pixels, brighter every 50, a frame on its very edge, and the heights
// written in three columns: what the car cuts off, and where (grid = on). The lowest 40 pixels in amber.
inline void draw_grid(Canvas& cv) {
    const Layout L = layout_for(cv.w, cv.h);
    const Rgb thin = {0, 60, 90}, thick = {0, 140, 190}, low = {150, 95, 0}, low_thick = {255, 166, 0}, white = {255, 255, 255};
    const int x0 = int(L.X(0)), y0 = int(L.Y(0)), x1 = int(L.X(DesignWidth)), y1 = int(L.Y(DesignHeight));
    for (int v = 10; v < DesignHeight; v += 10)
        for (int x = x0; x < x1; ++x) cv.blend(x, int(L.Y(v)), 255, v >= 120 ? (v % 50 ? low : low_thick) : v % 50 ? thin : thick);
    for (int u = 10; u < DesignWidth; u += 10)
        for (int y = y0; y < y1; ++y) cv.blend(int(L.X(u)), y, 255, u % 50 ? thin : thick);
    for (int x = x0; x < x1; ++x) { cv.blend(x, y0, 255, white); cv.blend(x, y1 - 1, 255, white); }
    for (int y = y0; y < y1; ++y) { cv.blend(x0, y, 255, white); cv.blend(x1 - 1, y, 255, white); }
    char n[12];
    for (int v = 20; v < DesignHeight; v += v >= 100 ? 10 : 20) {
        snprintf(n, sizeof(n), "%d", v);
        for (int c = 0; c < 3; ++c) draw_text(cv, card::kBold28, L.X(12 + c * 112.0f), L.Y(v + 4), 40 * L.s, n, 0.42f * L.s, white);
    }
    for (int u = 50; u < DesignWidth; u += 50) {
        snprintf(n, sizeof(n), "%d", u);
        draw_text(cv, card::kBold28, L.X(u + 2), L.Y(9), 40 * L.s, n, 0.42f * L.s, white);
    }
}

// Clears the canvas to black with the style's alpha (a packet without a style: background_alpha) and draws the state.
// Returns the renderer used.
inline const char* render_hud(const NavState& st, uint32_t now_ms, Canvas& cv, uint8_t background_alpha) {
    cv.clear(st.f.has_style ? st.f.style.alpha : background_alpha);
    HudRenderer& r = choose_renderer(st, now_ms);
    r.render(st, cv);
    const NavStyle sty = nav_style_of(st.f);
    if (sty.grid) draw_grid(cv);
    if (sty.mark) {
        const Layout L = layout_for(cv.w, cv.h);
        const Rgb c = {255, 166, 0};
        char n[8];
        snprintf(n, sizeof(n), "%u", unsigned(sty.mark));
        draw_text(cv, card::kBold28, L.X(210), L.Y(22), 40 * L.s, n, 0.6f * L.s, c, AlignRight);
    }
    return r.name();
}

} // namespace hud
} // namespace aa_cluster
