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
//   right      the distance in large figures with its unit, a bar that shrinks over the last BarRangeM metres, and
//              the phone's lanes (the lanes to take in amber)
//   bottom     the road name, cut with "..." to fit (or, for testing, the raw Android Auto fields: ShowDebug)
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
#include "banner_icon.hpp"
#include "hud_raster.hpp"
#include "media_card.hpp"
#include "nav_vector.hpp"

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
    return p;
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
    // Other exits: the junction's real arms when given, else stubs where a four-way roundabout has them.
    if (!gs.other_exits) {
    } else if (arms && arms->arms) {
        for (unsigned i = 0; i < arms->arms; ++i) {
            if (arms->arm[i].role != ArmOther) continue;
            const float a = arms->arm[i].heading;
            capsule(muted, cx + (rm + hw) * hx(a), cy + (rm + hw) * hy(a), cx + (rm + b.S(12)) * hx(a),
                    cy + (rm + b.S(12)) * hy(a), hw * 0.8f);
        }
    } else {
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
inline void draw_mask(Canvas& cv, const uint8_t* mask, int w, int h, float ox, float oy, float s, Rgb col);
inline void draw_video_icon(Canvas& cv, const VideoIcon& icon, float x, float y, float size, Rgb col) {
    if (icon.w <= 0 || icon.h <= 0) return;
    enum { FullSide = 46 };   // Google Maps' arrows are 47 high at 800 x 480
    const float kMaxScale = size / FullSide;
    float s = size / (icon.w > icon.h ? icon.w : icon.h);
    if (s > kMaxScale) s = kMaxScale;
    draw_mask(cv, icon.a, icon.w, icon.h, x + (size - icon.w * s) * 0.5f, y + (size - icon.h * s) * 0.5f, s, col);
}
inline void draw_mask(Canvas& cv, const uint8_t* mask, int w, int h, float ox, float oy, float s, Rgb col) {
    // Made smaller: each pixel averages what it covers, else the edges alias.
    const float wide = s < 1 ? 1 / s : 1;
    const int px0 = int(floorf(ox)), py0 = int(floorf(oy)), px1 = int(ceilf(ox + w * s)),
              py1 = int(ceilf(oy + h * s));
    for (int py = py0; py < py1; ++py) {
        const float v = (py + 0.5f - oy) / s - 0.5f;
        for (int pxl = px0; pxl < px1; ++pxl) {
            const float u = (pxl + 0.5f - ox) / s - 0.5f;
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
            if (a >= 1) cv.blend(pxl, py, a > 255 ? 255u : unsigned(a + 0.5f), col);
        }
    }
}

// The remaining time under the bar, in the traffic's colour as on Google Maps' own bar, bright enough for the HUD.
inline Rgb traffic_colour(uint8_t traffic, Rgb plain) {
    const Rgb green = {70, 220, 110}, orange = {255, 160, 0}, red = {255, 70, 50};
    return traffic == TrafficGreen ? green : traffic == TrafficOrange ? orange : traffic == TrafficRed ? red : plain;
}
inline void draw_eta(Canvas& cv, const VideoIcon& v, float x, float y, float max_w, float height, Rgb plain) {
    if (v.eta_w <= 0 || v.eta_h <= 0) return;
    float s = height / v.eta_h;
    if (v.eta_w * s > max_w) s = max_w / v.eta_w;
    draw_mask(cv, v.eta, v.eta_w, v.eta_h, x, y, s, traffic_colour(v.traffic, plain));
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

// Google Maps in Polish starts a route with "w kierunku: Fabryczna": the name alone says the same beside the arrow.
inline const char* bare_road(const char* road) {
    static const char kLead[] = "w kierunku";
    const size_t n = sizeof(kLead) - 1;
    if ((road[0] != 'w' && road[0] != 'W') || strncmp(road + 1, kLead + 1, n - 1)) return road;
    const char* p = road + n;
    if (*p != ':' && *p != ' ') return road;
    while (*p == ':' || *p == ' ') ++p;
    return *p ? p : road;
}

// Polish road names shortened the usual way, word by word ("Aleja Marszałka Józefa Piłsudskiego" -> "Al. Marsz.
// Józefa Piłsudskiego"), for a name that does not fit (TextAbbreviate). Only whole words followed by a space.
inline void abbreviate_road(const char* in, char* out, unsigned size) {
    static const char* const kWords[][2] = {
        {"Aleja ", "Al. "}, {"Aleje ", "Al. "}, {"Ulica ", "ul. "}, {"Plac ", "pl. "}, {"Osiedle ", "os. "},
        {"Marszałka ", "Marsz. "}, {"Generała ", "gen. "}, {"Pułkownika ", "płk. "}, {"Księdza ", "ks. "},
        {"Profesora ", "prof. "}, {"Świętego ", "św. "}, {"Świętej ", "św. "}, {"Świętych ", "św. "},
        {"Kardynała ", "kard. "}, {"Biskupa ", "bp. "}};
    unsigned o = 0;
    const char* p = in;
    while (*p && o + 1 < size) {
        bool done = false;
        if (p == in || p[-1] == ' ' || p[-1] == '-') {
            for (size_t k = 0; k < sizeof(kWords) / sizeof(kWords[0]) && !done; ++k) {
                const size_t n = strlen(kWords[k][0]);
                if (strncmp(p, kWords[k][0], n)) continue;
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
    float s, ox, oy;
    float X(float u) const { return ox + u * s; }
    float Y(float v) const { return oy + v * s; }
};
inline Layout layout_for(int w, int h) {
    Layout l;
    const float sx = float(w) / DesignWidth, sy = float(h) / DesignHeight;
    l.s = sx < sy ? sx : sy;
    l.ox = (w - DesignWidth * l.s) * 0.5f;
    l.oy = (h - DesignHeight * l.s) * 0.5f;
    return l;
}

// Design coordinates of the parts (277 x 160).
enum {
    IconX = 16, IconY = 10, IconSize = IconBox,   // 16 clear at both sides
    ColGap = 18, ColX = IconX + IconSize + ColGap, ColRight = 261,
    DistBaseline = 40,
    BarY = 50, BarH = 7,
    EtaY = 67, EtaH = 22,                       // where the lanes go when there are any
    LanesY = 64, LanesH = 32, LaneMaxW = 30     // the road name (NavStyle::road_y) is below them and the icon
};

inline void draw_lanes(Canvas& cv, Mask& mk, const Palette& pal, const Layout& L, const NavVectorFields& f, float x0,
                       float x1, float y, float h, float line = 1.0f) {
    if (!f.lanes) return;
    const float lane_w_max = LaneMaxW * L.s;
    float lane_w = (x1 - x0) / f.lanes;
    if (lane_w > lane_w_max) lane_w = lane_w_max;
    const float total = lane_w * f.lanes, start = x0 + ((x1 - x0) - total) * 0.5f;
    static Mask taken;
    taken.begin(cv.w, cv.h);
    for (unsigned i = 0; i < f.lanes; ++i) {
        const float lx = start + i * lane_w;
        if (i) capsule(mk, lx, y + h * 0.1f, lx, y + h * 0.9f, 0.6f * L.s);   // lane divider
        const float size = lane_w < h ? lane_w : h;
        for (int pass = 0; pass < 2; ++pass)   // other directions first, the ones to take on top
            for (unsigned d = 0; d < f.lane[i].count; ++d) {
                if (f.lane[i].highlighted[d] != (pass == 1)) continue;
                Maneuver m;
                m.left = false; m.clockwise = false; m.exit_angle = m.exit_number = 0;
                switch (f.lane[i].shape[d]) {
                    case 2: case 3: m.glyph = GlyphSlight; m.left = f.lane[i].shape[d] == 2; break;
                    case 4: case 5: m.glyph = GlyphNormal; m.left = f.lane[i].shape[d] == 4; break;
                    case 6: case 7: m.glyph = GlyphSharp; m.left = f.lane[i].shape[d] == 6; break;
                    case 8: case 9: m.glyph = GlyphUTurn; m.left = f.lane[i].shape[d] == 8; break;
                    default: m.glyph = GlyphStraight; break;
                }
                Box b = {lx + (lane_w - size) * 0.5f, y + (h - size) * 0.5f, size, m.left, line};
                Mask& target = pass ? taken : mk;
                const float* pts = kStraight;
                int n = 2;
                if (m.glyph == GlyphSlight) { pts = kSlight; n = 3; }
                else if (m.glyph == GlyphNormal) { pts = kNormal; n = 6; }
                else if (m.glyph == GlyphSharp) { pts = kSharp; n = 6; }
                else if (m.glyph == GlyphUTurn) { pts = kUTurn; n = 8; }
                arrow(target, b, pts, n, ShaftHalf + 1.5f, HeadLen, HeadWidth + 4);
            }
    }
    paint(cv, mk, pal.muted);
    paint(cv, taken, pal.accent);
}

inline void draw_bar(Canvas& cv, Mask& mk, const Palette& pal, const Layout& L, const NavVectorFields& f,
                     int range_m = 500, float col_x = ColX) {
    if (!f.has(FlagStepMetres) || range_m <= 0) return;
    float left = f.step_m <= 0 ? 0 : f.step_m >= range_m ? 1 : float(f.step_m) / range_m;
    const float r = BarH * 0.5f * L.s, y = L.Y(BarY + BarH * 0.5f), x0 = L.X(col_x) + r, x1 = L.X(ColRight) - r;
    capsule(mk, x0, y, x1, y, r * 0.45f);
    paint(cv, mk, pal.muted);
    if (left > 0) {
        capsule(mk, x0, y, x0 + (x1 - x0) * left, y, r);
        paint(cv, mk, pal.accent);
    }
}

inline Rgb temp_colour(const Palette& pal, int which, int tenths) {
    // which: 0 oil, 1 coolant, 2 outside (temps_card.hpp's thresholds, in C)
    if (which == 0) return tenths < 700 ? pal.cold : tenths >= 1300 ? pal.hot : pal.primary;
    if (which == 1) return tenths < 600 ? pal.cold : tenths >= 1150 ? pal.hot : pal.primary;
    return tenths <= 30 ? pal.cold : pal.primary;
}
inline void temp_text(char* out, unsigned size, int tenths, bool fahrenheit) {
    if (tenths == NavTempNone) { snprintf(out, size, "--"); return; }
    // in fiftieths of a degree (F = C x 9/5 + 32), then whole degrees, half away from zero
    const long v = fahrenheit ? long(tenths) * 9 + 1600 : long(tenths) * 5;
    const long whole = v >= 0 ? (v + 25) / 50 : (v - 25) / 50;
    snprintf(out, size, "%ld\xC2\xB0", whole);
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
        const GlyphStyle gs = glyph_style_of(sty);
        const Layout L = layout_for(cv.w, cv.h);
        const Maneuver m = maneuver_of(f);
        char figures[24], unit[8];
        format_distance(f, figures, sizeof(figures), unit, sizeof(unit));
        if (!(sty.show & ShowUnit)) unit[0] = 0;
        if (sty.text & TextComma)
            for (char* c = figures; *c; ++c)
                if (*c == '.') *c = ',';
        if (f.has(FlagCruise)) { cruise(cv, mk, L, f, sty, gs, m, figures, unit); return; }
        // Setting off, Android Auto says "0 m": there is nothing to count down to.
        const bool depart = f.aa_type == 1 && f.has(FlagStepMetres) && f.step_m <= 0;
        if (depart) figures[0] = unit[0] = 0;
        const float icon = IconSize * sty.icon_pct / 100.0f, col_x = IconX + icon + ColGap;
        const VideoIcon* const map = (sty.text & TextVideoIcon) ? st.icon : 0;
        const VideoIcon* const video = map && map->w ? map : 0;
        if (video) draw_video_icon(cv, *video, L.X(IconX), L.Y(IconY), icon * L.s, pal_.primary);
        else draw_maneuver(cv, mk, pal_, m, L.X(IconX), L.Y(IconY), icon * L.s, arms, &gs);
        if (!video && m.glyph == GlyphRoundabout && m.exit_number > 0 && (sty.show & ShowExitNumber)) {
            char n[12];
            snprintf(n, sizeof(n), "%d", m.exit_number);
            const float cx = L.X(IconX + icon * 0.5f), cy = L.Y(IconY + icon * RingCY / 100.0f);
            const float ds = (n[1] ? 0.62f : 0.8f) * L.s * icon / 112.0f;   // two digits: smaller, inside the ring
            draw_text(cv, card::kBold34, cx - 60 * L.s, cy + 12.5f * ds, 120 * L.s, n, ds, pal_.primary, AlignCentre);
        }
        // the distance: figures large, the unit beside them
        const float col = L.X(col_x), col_w = (ColRight - col_x) * L.s;
        const float unit_w = unit[0] ? text_width(card::kRegular22, unit, L.s) + 5 * L.s : 0;
        float fig_s = L.s;
        const float fig_w = text_width(card::kBold34, figures, fig_s);
        if (fig_w + unit_w > col_w) fig_s *= (col_w - unit_w) / fig_w;
        const float drawn = draw_text(cv, card::kBold34, col, L.Y(DistBaseline), col_w - unit_w, figures, fig_s,
                                      pal_.primary);
        if (unit[0])
            draw_text(cv, card::kRegular22, col + drawn + 5 * L.s, L.Y(DistBaseline), unit_w, unit, L.s, pal_.primary);
        if ((sty.show & ShowBar) && !depart) draw_bar(cv, mk, pal_, L, f, sty.bar_m, col_x);
        if (sty.show & ShowLanes)
            draw_lanes(cv, mk, pal_, L, f, col, L.X(ColRight), L.Y(LanesY), LanesH * L.s, gs.line);
        if (map && (sty.text & TextEta) && !((sty.show & ShowLanes) && f.lanes))
            draw_eta(cv, *map, col, L.Y(EtaY), col_w, EtaH * L.s, pal_.primary);
        bottom_line(cv, L, f, sty, (sty.show & ShowRoad) ? bare_road(f.road) : 0, card::kBold28, 0.82f, sty.road_y, IconX,
                    ColRight);
    }

    // The bottom line: the road (or the cruise card's title), the raw fields with ShowDebug, the label at the right.
    // font at scale (design units) for the text; the label takes at most 40 % of the line.
    void bottom_line(Canvas& cv, const Layout& L, const NavVectorFields& f, const NavStyle& sty, const char* text,
                     const card::Font& font, float scale, float baseline, float x0, float x1) {
        float right = x1;
        if ((sty.show & ShowLabel) && sty.label[0]) {
            const float room = (x1 - x0) * 0.4f;
            const float w = draw_text(cv, card::kRegular17, L.X(x1 - room), L.Y(baseline), room * L.s, sty.label, L.s,
                                      pal_.muted, AlignRight);
            right = x1 - w / L.s - 6;
        }
        if (sty.show & ShowDebug) {
            char line[64];
            nav_debug_line(f, line, sizeof(line), false);
            draw_text(cv, card::kRegular17, L.X(x0), L.Y(baseline), (right - x0) * L.s, line, 0.8f * L.s, pal_.accent);
        } else if (text && text[0]) {
            // too long: abbreviated (TextAbbreviate), then one size smaller, only then cut with "..."
            const float max_w = (right - x0) * L.s;
            float ts = scale * sty.text_pct / 100.0f * L.s;
            static char shorter[NavTextMax + 1];
            if (text_width(font, text, ts) > max_w && (sty.text & TextAbbreviate)) {
                abbreviate_road(text, shorter, sizeof(shorter));
                text = shorter;
                if (text_width(font, text, ts) > max_w) ts *= 0.86f;
            }
            draw_text(cv, font, L.X(x0), L.Y(baseline), max_w, text, ts, pal_.primary);
        }
    }

    void cruise(Canvas& cv, Mask& mk, const Layout& L, const NavVectorFields& f, const NavStyle& sty,
                const GlyphStyle& gs, const Maneuver& m, const char* figures, const char* unit) {
        // the next maneuver small, with its distance
        float dist_x = IconX;
        if (sty.cruise & CruiseManeuver) {
            draw_maneuver(cv, mk, pal_, m, L.X(IconX), L.Y(6), 38 * L.s, 0, &gs);
            dist_x = IconX + 46;
        }
        char dist[40];
        snprintf(dist, sizeof(dist), unit[0] ? "%s %s" : "%s", figures, unit);
        draw_text(cv, card::kBold28, L.X(dist_x), L.Y(34), (269 - dist_x) * L.s, dist, L.s, pal_.primary);
        // oil, coolant, outside
        if (sty.cruise & CruiseTemps) {
            static const char* const kEnglish[] = {"Oil", "Coolant", "Outside"};
            static const char* const kPolish[] = {"Olej", "P\xC5\x82yn", "Zewn."};
            const char* const* kLabels = (sty.text & TextPolish) ? kPolish : kEnglish;
            const int values[] = {f.oil, f.coolant, f.outside};
            for (int i = 0; i < 3; ++i) {
                const float x = L.X(IconX + i * 83.0f);
                draw_text(cv, card::kRegular17, x, L.Y(60), 80 * L.s, kLabels[i], L.s, pal_.muted);
                char t[16];
                temp_text(t, sizeof(t), values[i], f.has(FlagFahrenheit));
                draw_text(cv, card::kBold28, x, L.Y(87), 80 * L.s, t, L.s,
                          values[i] == NavTempNone ? pal_.muted : temp_colour(pal_, i, values[i]));
            }
        }
        // the track, else the road
        const char* text = (sty.cruise & CruiseTitle) && f.title[0] ? f.title : (sty.cruise & CruiseRoad) ? bare_road(f.road) : 0;
        bottom_line(cv, L, f, sty, text, card::kRegular22, 1.0f, sty.road_y, IconX, ColRight);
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

// Clears the canvas to black with the style's alpha (a packet without a style: background_alpha) and draws the state.
// Returns the renderer used.
inline const char* render_hud(const NavState& st, uint32_t now_ms, Canvas& cv, uint8_t background_alpha) {
    cv.clear(st.f.has_style ? st.f.style.alpha : background_alpha);
    HudRenderer& r = choose_renderer(st, now_ms);
    r.render(st, cv);
    return r.name();
}

} // namespace hud
} // namespace aa_cluster
