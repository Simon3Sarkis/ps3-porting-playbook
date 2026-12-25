// Pictures wider or higher than 16:9, a free field of view, and the place of the signs. settings.ini: [picture] aspect, fov, hud.
//   The game always draws 1280x720 points. For another shape its cameras get another angle and all flat things are made narrower (or lower); surfaces.cpp then stretches the finished picture to the wanted shape.
//   The game's functions named here are taken over through the code table (tools/ppu/hooks.h). With "16:9" and fov 1 nothing is taken over at all: the game sends exactly what it always did.
//   aspect = auto follows the window while the game runs. A menu changes any of the three with wide_set("aspect", "21:9"): from any thread, seen from one of the next pictures on.   For tests: TMX_ASPECT_TOUR=8:1.6,16:2.3889 (seconds after the start : shape), TMX_HUD_LIST=1 (tells once from where each flat thing is drawn)
#include "places.h"
#include "rt.h"
#include <algorithm>
#include <cmath>
#include <mutex>
namespace tmx::rt {
extern std::atomic<float> picture_shape, window_shape;                 // surfaces.cpp, width / height: what it makes of the game's picture (0: as it comes), and the window it shows it in
struct Asked { float fixed = 16 / 9.f, more = 1; bool edges = false; };                                    // fixed: width / height, 0 = as the window; more: the field of view
static std::mutex asking; static Asked asked; static std::atomic<bool> news; static float fixed_ = 16 / 9.f, more = 1; static bool edges, list_, taken_over;      // asked, taken_over: only with the lock; the others belong to the game's thread
static float shape = 0.5625f, k_ = 1, squeeze = 1; static u32 up; static std::vector<float> before_;    // height / width as the game counts; k_: its share of 16:9; up: higher than 16:9, then everything here is done with y instead of x; before_: the shapes there were
static const float kBig = 8388608.f; 
#define kRect AT(0x1A415E0)                                           // left, top, width, height of the piece of the 1280x720 plane that is drawn to (each + 2^23), a constant of the game's sprite program
static float lf(const u8* p) { u32 v = (u32)ld32(p); float f; memcpy(&f, &v, 4); return f; }
static void sf(u8* p, float f) { u32 v; memcpy(&v, &f, 4); st32(p, v); }
struct Hook { u32 at; Fn* f; Fn** before; };
static std::vector<Hook>& hooks() { static std::vector<Hook> v; return v; }
struct Say { Say(u32 at, Fn* f, Fn** b) { hooks().push_back({ at, f, b }); } };
#define HOOK(a) static Fn* b_##a; static TM_FUNC(h_##a); static Say s_##a(0x##a, h_##a, &b_##a); static TM_FUNC(h_##a)
#define ORIGINAL(a) (c.pad0 = 1, b_##a(c, m))                         // pad0: the function is not to ask the table again
static void guest(Ppu& c, u8* m, u32 at) { g_code[(at - g_code_begin) / 4](c, m); }

static std::atomic<bool> video_shown;                                 // a video or a picture that keeps its shape is in this picture
static std::atomic<u32> pictures, menu_at = ~0u >> 1;                  // the pause menu was drawn last in this one

static std::atomic<u32> seen_from[4096];
static bool first(u32 lr) { for (u32 i = lr >> 2 & 4095, n = 0; n < 64; i = (i + 1) & 4095, n++) { u32 v = seen_from[i]; if (v == lr) return false; if (!v && seen_from[i].compare_exchange_strong(v, lr)) return true; if (v == lr) return false; } return false; }

// ---- cameras: +800 shape of the view, +804 horizontal angle in degrees (what the game asked for, meant for 16:9), +808 vertical angle, +812 tangent of half of it, +824 vertical follows from horizontal, +825 matrices are old
//      A wider picture keeps the vertical angle of 16:9 and shows more at the sides; a higher one keeps the horizontal angle and shows more above and below
static bool screens(const u8* c) { float s = lf(c + 800); for (float x : { shape, lf(g + AT(0x1A41584)) }) if (fabsf(s - x) < 1e-4f) return true; return false; }       // it has the shape of the picture or of one player's part of it. The others are lights with shadows (68BD80), missiles (145338) and the like, which draw square pictures of their own: they stay
static void widen(u8* c) {
    if (!c[824] || !screens(c)) return; float t = tanf(lf(c + 804) * 0.008726646f) * lf(c + 800) * (shape < 0.5625f ? 0.5625f / shape : 1.f) * more; if (t == lf(c + 812)) return; sf(c + 812, t); sf(c + 808, atanf(t) * 114.59156f); c[825] = 1;
}
static bool plain() { return shape == 0.5625f && more == 1 && before_.empty(); }
static void tell_screen() { picture_shape = shape == 0.5625f ? 0.f : 1 / shape; }       // only from here: with game code that does not ask the table (an old tmx_code.dll) everything stays 16:9
HOOK(006C04B8) { if (c.f[1] < 0.74) c.f[1] = shape, tell_screen(); ORIGINAL(006C04B8); }      // the start: the shape of the screen
HOOK(00680978) { u8* p = m + (u32)c.r[3]; ORIGINAL(00680978); if (!plain()) widen(p); }         // horizontal angle
HOOK(00680B48) { u8* p = m + (u32)c.r[3]; ORIGINAL(00680B48); if (!plain()) widen(p); }         // horizontal angle from its tangent
HOOK(00680A20) { u8* p = m + (u32)c.r[3]; ORIGINAL(00680A20); if (!plain()) widen(p); }         // shape of a view
HOOK(006808B8) {                                                      // before every use: the matrices, if something is new
    if (u8* p = m + (u32)c.r[3]; list_ && first((u32)c.lr ^ (u32)ld32(p + 800) << 2)) log("camera: from %06X shape %.4f angle %.2f high %.2f%s%s", (u32)c.lr, lf(p + 800), lf(p + 804), lf(p + 808), p[824] ? "" : ", its own height", screens(p) ? "" : ", not the screen's");
    if (!plain()) { u8* p = m + (u32)c.r[3]; float s = lf(p + 800); if (s != shape) for (float b : before_) if (s == b) { sf(p + 800, shape); p[825] = 1; break; } widen(p); } ORIGINAL(006808B8);
}
static float height_by_width(float a) { a = std::clamp(a, 1.3336f, 5.f); return fabsf(a / (16 / 9.f) - 1) < 0.01f ? 0.5625f : 1 / a; }     // not higher than 4:3 (0.75 exactly would switch the game to its layout for old television sets); near 16:9 is 16:9
static void take(float s) { shape = s; k_ = s / 0.5625f; up = k_ > 1; squeeze = up ? 1 / k_ : k_; }
static float wanted() {                                               // the shape the picture should have now
    static const std::vector<std::pair<double, float>> tour = [] { std::vector<std::pair<double, float>> v; double t; float a; int n; for (const char* s = getenv("TMX_ASPECT_TOUR"); s && sscanf(s, "%lf:%f%n", &t, &a, &n) == 2; s += n + (s[n] == ',')) v.push_back({ t, a }); return v; }();
    float a = fixed_ ? fixed_ : window_shape.load(); for (auto& [t, x] : tour) if (seconds() >= t) a = x; return a ? height_by_width(a) : shape;
}
static void use(const Asked& a) {                                     // before the start, or between two pictures
    if (a.more != more && std::find(before_.begin(), before_.end(), shape) == before_.end()) before_.push_back(shape); fixed_ = a.fixed; more = a.more; edges = a.edges; sf(g + AT(0x137AF4), 1 / more); sf(g + AT(0xD6D30), 1 / more);     // these two: how far away the solid signs stand, as a share of 20
}
HOOK(0065E838) {                                                      // once per picture, before the game begins with it
    video_shown = false; pictures++; if (news.exchange(false)) { std::lock_guard l(asking); use(asked); }
    static float next; static double since; float w = wanted(); if (w == shape) next = 0; else if (w != next) next = w, since = seconds(); else if (seconds() - since > 0.25) {      // the window's size stands still
        if (std::find(before_.begin(), before_.end(), shape) == before_.end()) before_.push_back(shape); take(w); tell_screen(); next = 0; log("the picture is now %.4f wide for a height of 1", 1 / shape);
        sf(m + AT(0x1A41580), shape); auto keep = std::make_unique<Ppu>(c); c.r[3] = ld32(m + AT(0x1A41510)); guest(c, m, AT(0x6C02C0)); c = *keep;      // the game's own way to divide the screen: it gives all views their shape
    }
    ORIGINAL(0065E838);
}

// ---- the flat things: signs, bars, texts and menus, drawn in points of that plane. A wider piece of it makes them narrower again: x' = p + (x - p) * squeeze, where p is the point that stays where it is:
//      the middle, with hud = edges the nearer edge (not in the pause menu), and for the names and marks of cars the place of the car.
enum { SPOT, BOX, THREE, WHOLE, TEXT };                               // what the arguments are: x, y, ...; x, y, width, height; three points; none; x, y and a text
static bool in_menu() { return pictures - menu_at < 3; }
static float pivot(float a, float b, float w) { return !edges || in_menu() ? w / 2 : b < w * 0.66f && a + b < w * 0.5f ? 0 : a > w * 0.34f && a + b > w * 1.5f ? w : w / 2; }      // a thing from a to b on a screen of width w: with its middle in the left or right quarter it goes to that edge
// The piece of the screen a thing belongs to, in the direction that is squeezed. More players: the game's list of views, the first quarters or halves; with two players each view is 1024 wide and the 256 beside it stay black
// and hold the radar and the score. A thing over the border of two views (the clock) and the pause menu belong to the whole screen
struct Piece { float from, wide; bool middle; float still(float a, float b) const { return from + (middle ? wide / 2 : pivot(a - from, b - from, wide)); } };      // middle: whatever hud says, things keep around the middle here. still: the point that stays, for a thing from a to b
static Piece piece(u8* m, const float* lo, const float* hi, float from, float w) {
    u32 n = (u32)ld32(m + AT(0x1A41514)); if (n < 2 || n > 4 || in_menu()) return { from, w, false }; if (lf(m + kRect + 8) < kBig + 1279 || lf(m + kRect + 12) < kBig + 719) return { from, w, up != 0 }; float x = (lo[0] + hi[0]) / 2, y = (lo[1] + hi[1]) / 2; Piece best{ from, w, false };
    for (u32 i = 0; i < n; i++) {
        float v[4]; for (u32 k = 0; k < 4; k++) v[k] = lf(m + AT(0x1A41520) + 16 * i + 4 * k) - kBig; float r = v[0] + v[2], b = v[1] + v[3]; for (float e : { v[1], b }) if (e > 0 && e < 720 && lo[1] < e - 6 && hi[1] > e + 6) return { from, w, false }; if (n > 2) for (float e : { v[0], r }) if (e > 0 && e < 1280 && lo[0] < e - 6 && hi[0] > e + 6) return { from, w, false };
        if (y < v[1] || y >= b) continue; if (up) { best = { v[1], v[3], true }; continue; } float a = v[0] > 0 && n == 2 ? v[0] + 12 : v[0], e = r < 1280 && n == 2 ? r - 12 : r; if (x >= a && x < e) return { v[0], v[2], false }; if (n == 2) best = x < a ? Piece{ 0, v[0], true } : Piece{ r, 1280 - r, true };
    } return best;
}
static thread_local struct { int depth; bool set; float x, y; } spot; // drawing something that belongs to a place in the level: where its first part was
static float over(float x) { float d = spot.set ? x - spot.x : 0; if (!spot.set || fabsf(d) > 160) spot.set = true, spot.x = x; return spot.x; }
struct At { At() { if (!spot.depth++) spot.set = false; } ~At() { spot.depth--; } };
static float text_width(u8* m, u32 at, u32 n) {                       // the longest line, as 685B50 measures it: a letter is as wide as the sum of three numbers of its font
    const u32 S = AT(0x196AFA0); bool plain_font = m[S + 4] & 1; u32 font = (u32)ld32(m + S); float line = 0, best = 0, one = lf(m + AT(0xF6BBEC)), size = lf(m + AT(0x196AF34));
    for (u32 i = 0; i < n && i < 255; i++) {
        u32 ch = (u32)ld16(m + at + 2 * i), p; if (!ch) break; if (ch == 10) { best = std::max(best, line); line = 0; continue; }
        if (plain_font) p = AT(0x1970000) - 20506 - 2 + 10 * std::min(ch, 127u); else if (ch < 127) p = (u32)ld32(m + AT(0x1970000) - 19008 + 4 * ch + 508 * font);
        else { u8* t = m + AT(0x1970000) - 19152 + 12 * font; u32 list = (u32)ld32(t), a = 0, b = (u32)ld32(t + 8); p = list + 12 * b; while (a < b) { u32 k = (a + b) / 2, v = (u32)ld16(m + list + 12 * k); if (v == ch) { p = list + 12 * k; break; } if (ch < v) b = k; else a = k + 1; } }
        line += ld16(m + p + 6) == 0xFFFF ? one : (float)((s16)ld16(m + p + 8) + (s32)ld16(m + p + 6) + (s16)ld16(m + p + 10)) * one * size;
    } return std::max(best, line);
}
static void black(Ppu& c, u8* m);
static bool by_a_car(u32 lr) { return lr > AT(0xB4C98) && lr < AT(0xB6900); }      // B4C98 goes through the cars and draws at their places on the screen ([object + 96], [+ 100]); its text at B6AA0 is a message for the whole screen
template <int KIND> static void flat(Ppu& __restrict c, u8* __restrict m, Fn* f, u32 F) {
    u32 lr = (u32)c.lr; if (list_ && first(lr)) log("flat: %06X from %06X rect %.0f %.0f %.0f %.0f  %.1f %.1f %.1f %.1f %.2f %.2f%s", F, lr, lf(m + kRect) - kBig, lf(m + kRect + 4) - kBig, lf(m + kRect + 8) - kBig, lf(m + kRect + 12) - kBig, c.f[1], c.f[2], c.f[3], c.f[4], c.f[5], c.f[6], spot.depth ? "  in the level" : "");
    c.pad0 = 1; if (squeeze == 1) return f(c, m); u8* r = m + kRect + 4 * up; float a = lf(r), b = lf(r + 8), from = a - kBig, w = b - kBig, lo[2] = { (float)c.f[1], (float)c.f[2] }, hi[2] = { lo[0], lo[1] }, &x0 = lo[up], &x1 = hi[up]; if (!(w > 0)) return f(c, m); if (lr >= AT(0x5D0000) && lr < AT(0x610000)) menu_at = pictures.load();
    if (KIND == BOX) for (int i = 0; i < 2; i++) hi[i] += (float)c.f[3 + i]; else if (KIND == WHOLE) x0 = from, x1 = from + w; else if (KIND == THREE) for (int i = 0; i < 2; i++) { float p = (float)c.f[3 + i], q = (float)c.f[5 + i]; hi[i] = std::max({ lo[i], p, q }); lo[i] = std::min({ lo[i], p, q }); }
    else if (KIND == TEXT && !up && (edges || spot.depth || by_a_car(lr) || (u32)ld32(m + AT(0x1A41514)) > 1)) { u32 how = (u32)ld32(m + AT(0x196AFA4)) >> 28 & 3; float n = text_width(m, (u32)c.r[5], (u32)c.r[6]); x0 -= how == 1 ? n : how == 2 ? n / 2 : 0; x1 = x0 + n; }
    if (KIND == BOX && x0 <= from + 1 && x1 >= from + w - 1) {        // what covers the whole screen stays so, but pictures keep their shape: films (1DCBA4, 3DFC2C, 3E6BD8, 3EBDA8) and those shown while a level loads
        bool film = lr == AT(0x1DCBA4) || lr == AT(0x3DFC2C) || lr == AT(0x3E6BD8) || lr == AT(0x3EBDA8); if (!film && lr != AT(0x6BFB64) && lr != AT(0x359828)) return f(c, m); if (film) { video_shown = true; c.pad0 = 0; black(c, m); c.pad0 = 1; }
    }
    Piece z = KIND == WHOLE ? Piece{ from, w, true } : piece(m, lo, hi, from, w); float p = spot.depth ? over((x0 + x1) / 2) : by_a_car(lr) ? (x0 + x1) / 2 : z.still(x0, x1); sf(r, kBig + p - (p - from) / squeeze); sf(r + 8, kBig + w / squeeze); f(c, m); sf(r, a); sf(r + 8, b);
}
#define FLAT(a, kind) HOOK(a) { flat<kind>(c, m, b_##a, 0x##a); }
FLAT(006A6830, BOX) FLAT(006A6EC0, BOX) FLAT(006A92E8, BOX) FLAT(006A9A58, BOX) FLAT(006AA160, BOX) FLAT(006AA980, BOX) FLAT(006A76E0, THREE) FLAT(00685B50, TEXT) FLAT(00583F78, WHOLE)
FLAT(006A5D40, SPOT) FLAT(006A6360, SPOT) FLAT(006A8668, SPOT) FLAT(006A8C78, SPOT) FLAT(006AB368, BOX) FLAT(006ABB00, SPOT) FLAT(006AC2D0, SPOT) FLAT(006ACFB0, SPOT) FLAT(006AED58, SPOT) FLAT(006BB1D0, SPOT)
static void black(Ppu& c, u8* m) {                               // over the whole screen, before a film that does not fill it; 1A27750: the colour of flat things
    auto keep = std::make_unique<Ppu>(c); u32 colour = (u32)ld32(m + AT(0x1A27750)); st32(m + AT(0x1A27750), 0xFF); for (int i = 0; i < 4; i++) c.f[1 + i] = lf(m + kRect + 4 * i) - kBig; c.r[7] = 0; c.pad0 = 1; b_006A6830(c, m); st32(m + AT(0x1A27750), colour); c = *keep;
}
// Names, bars, arrows and marks of cars, and texts at places of the level
#define LEVEL(a) HOOK(a) { At at; ORIGINAL(a); }
LEVEL(0009B8D0) LEVEL(000AD380) LEVEL(000AD7C0) LEVEL(000ADE88) LEVEL(000AE2B8) LEVEL(000AE420) LEVEL(000B0270) LEVEL(000B0630) LEVEL(000B2F38) LEVEL(000B35F8) LEVEL(000B3990) LEVEL(000B6C60) LEVEL(000D6778) LEVEL(000D76E0)
LEVEL(001AA3A0) LEVEL(002F50A0) LEVEL(00338DD8) LEVEL(00363940) LEVEL(00363AD0) LEVEL(00363C80)
LEVEL(000AF470) LEVEL(000B0D98) LEVEL(000B1C10) LEVEL(000B2070) LEVEL(000B2CB8)
HOOK(00687008) { if (!by_a_car((u32)c.lr)) return (void)ORIGINAL(00687008); At at; ORIGINAL(00687008); }      // a text at a place: the name of a car
HOOK(006C0694) { u32 lr = (u32)c.lr; ORIGINAL(006C0694); if (squeeze != 1 && (lr == AT(0xA9534) || lr == AT(0x35A114))) c.f[1] = 0.5625; }     // the radar and the gauges make up for the shape themselves: here that is done for everything at once
HOOK(006C10B4) {                                                      // the part of the screen that is drawn to (the radar's): left, top, width, height
    u8* r = m + (u32)c.r[3]; u8 *s = r + 4 * up, *q = m + kRect + 4 * up; float x = lf(s) - kBig, w = lf(s + 8) - kBig, from = lf(q) - kBig, all = lf(q + 8) - kBig; if (squeeze == 1 || w >= all - 1) return (void)ORIGINAL(006C10B4);
    float lo[] = { lf(r) - kBig, lf(r + 4) - kBig }, hi[] = { lo[0] + lf(r + 8) - kBig, lo[1] + lf(r + 12) - kBig }; Piece z = piece(m, lo, hi, from, all); float p = z.still(x, x + w); u8 keep[16]; memcpy(keep, r, 16); sf(s, kBig + floorf(p + (x - p) * squeeze)); sf(s + 8, kBig + ceilf(w * squeeze) + 1); ORIGINAL(006C10B4); memcpy(r, keep, 16);
}

// ---- solid signs in front of the camera: the health bars, the ability signs and others, put at a share of the screen. 6C08B8 gives how large a point of the screen is at a distance (r5: x, r6: y); share 1.7854 (another in one of several views, by its shape and its angle from side to side, 85 degrees for one player, 65 for four) is the
//      edge (2 * tan(54.5 / 2) / tan(30): the size is asked for distance 10, the sign stands at 20). They stand nearer when the camera sees more (wide_start), so their place and size stay.
static thread_local u32 solid_from;
HOOK(000D6D60) { solid_from = (u32)c.lr; ORIGINAL(000D6D60); solid_from = 0; }
HOOK(001381D0) { solid_from = (u32)c.lr; ORIGINAL(001381D0); solid_from = 0; }
HOOK(006C08B8) {
    u32 lr = (u32)c.lr, view = (u32)c.r[3]; u8 *px = m + (u32)c.r[5], *py = m + (u32)c.r[6]; ORIGINAL(006C08B8); if (list_ && first(solid_from ? solid_from : lr)) log("solid: %06X from %06X", lr, solid_from); if (squeeze == 1) return;
    float ax, ay; if (lr == AT(0x137C5C)) { ax = (float)c.f[30]; ay = (float)c.f[31]; } else if (lr == AT(0xD6F60)) { u8* o = m + (u32)c.r[31]; ax = lf(o + 72); ay = lf(o + 76); } else return;
    if (up) { sf(px, lf(px) * k_); sf(py, lf(py) * k_); } if ((solid_from >= AT(0x2D93B8) && solid_from < AT(0x2D9800)) || (solid_from >= AT(0xABAA8) && solid_from < AT(0xAE000))) return;     // the two ranges follow cars (names, the sight)
    float edge = 1.7854f; bool many = (u32)ld32(m + AT(0x1A41514)) > 1; if (many && view < 4) { u8* cam = m + (u32)ld32(m + AT(0x1A41570) + 4 * view); float a = tanf(lf(cam + 804) * 0.008726646f), v = lf(m + AT(0x1A41584)); if (a > 0.1f && a < 5 && v > 0) edge *= v / shape * a / 0.91633f; if (list_ && first(view + 8)) log("view %u: angle %.2f, edge %.3f", view, lf(cam + 804), edge); }
    if (up && many) { sf(py, lf(py) * squeeze); return; }                 // as in piece(): there things keep around the middle
    float at = fabsf(up ? ay : ax) / edge; u8* to = up ? py : px; sf(to, lf(to) * (edges && at > 0.3f ? (1 - (1 - at) * squeeze) / at : squeeze));
}

// ---- the Flash player's films: menus, logos, fades. A film keeps its shape in the middle; what covers all of it (a black ground, a fade) is drawn over the whole picture
static thread_local struct { u32 player, all[2], from[2], size[2], points, corners; u64 count; } film;     // the film that is being drawn: buffer, place in it, the last points and corners it handed over
HOOK(007E4C10) {                                                      // "your viewport is" (r4: width and height of the buffer, left, top, width, height)
    u32 lr = (u32)c.lr; if (squeeze != 1 && (lr == AT(0x5C3A78) || lr == AT(0x5C3D08))) { u8* v = m + (u32)c.r[4] + 4 * up; u32 w = (u32)ld32(v + 16); if (!ld32(v + 8) && w == (u32)ld32(v)) { u32 n = (u32)lroundf((float)w * squeeze) & ~1u; st32(v + 8, (w - n) / 2); st32(v + 16, n); } } ORIGINAL(007E4C10);
}
HOOK(009B9290) { u8* v = m + (u32)c.r[5]; film = {}; film.player = (u32)c.r[3]; for (int i = 0; i < 2; i++) film.all[i] = (u32)ld32(v + 4 * i), film.from[i] = (u32)ld32(v + 8 + 4 * i), film.size[i] = (u32)ld32(v + 16 + 4 * i); ORIGINAL(009B9290); }
HOOK(009BA180) { film.points = (u32)c.r[4]; ORIGINAL(009BA180); }
HOOK(009BA268) { film.corners = (u32)c.r[4]; film.count = (u32)c.r[5]; ORIGINAL(009BA268); }
static bool covers(u8* m, u32 o, u32 base, u32 start, u32 count) {    // do these triangles cover the whole film (looked at in 25 places; the outermost 7 % lie under the black border), or are they a side of the dirty frame around the menus: a long thin picture along the edge?
    u32 kind = (u32)ld32(m + o + 308), step = kind == 1 ? 4 : kind == 3 ? 8 : kind == 4 ? 12 : 0; if (!step || !film.points || !film.corners || count > 64 || start + count * 3 > film.count) return false; u32 hit = 0; float lo[2] = { 9, 9 }, hi[2] = { -9, -9 }; u8 *v = m + o + 28, *u = m + o + 164, *t = m + o + 188;
    auto place = [&](u32 i, float* q) { u8* p = m + film.points + (base + i) * step; float x = (s16)ld16(p), y = (s16)ld16(p + 2), a[2], b[2]; for (int k = 0; k < 2; k++) a[k] = lf(t + 12 * k) * x + lf(t + 12 * k + 4) * y + lf(t + 12 * k + 8); for (int k = 0; k < 2; k++) b[k] = lf(u + 12 * k) * a[0] + lf(u + 12 * k + 4) * a[1] + lf(u + 12 * k + 8); for (int k = 0; k < 2; k++) q[k] = lf(v + 16 * k) * b[0] + lf(v + 16 * k + 4) * b[1] + lf(v + 16 * k + 12); };
    for (u32 n = 0; n < count; n++) {
        float q[3][2]; for (u32 k = 0; k < 3; k++) { place((u32)ld16(m + film.corners + 2 * (start + 3 * n + k)), q[k]); for (int i = 0; i < 2; i++) lo[i] = std::min(lo[i], q[k][i]), hi[i] = std::max(hi[i], q[k][i]); }
        for (u32 i = 0; i < 25; i++) { float x = (float)(i % 5) * 0.465f - 0.93f, y = (float)(i / 5) * 0.465f - 0.93f; bool more_ = false, less = false; for (int k = 0; k < 3; k++) { float *a = q[k], *b = q[(k + 1) % 3], d = (b[0] - a[0]) * (y - a[1]) - (b[1] - a[1]) * (x - a[0]); more_ |= d > 0; less |= d < 0; } if (more_ != less) hit |= 1u << i; }
    } if (hit == (1u << 25) - 1) return true; if (kind != 4 || !ld32(m + o + 376) || video_shown) return false;
    for (int i = 0; i < 2; i++) if (hi[i] - lo[i] > 1.5f && hi[1 - i] - lo[1 - i] < 0.4f && (lo[1 - i] < -0.99f || hi[1 - i] > 0.99f)) return true;
    return false;
}
static void place_film(Ppu& c, u8* m, u32 o, u32 x, u32 n) {          // commands for the graphics chip: the film's place in the picture, in the direction that is squeezed
    u8* q = m + (u32)ld32(m + o + 12); if ((u32)ld32(q + 8) + 32 > (u32)ld32(q + 4)) { auto keep = std::make_unique<Ppu>(c); c.r[3] = ld32(m + o + 12); c.r[4] = 8; guest(c, m, AT(0x7905EC)); c = *keep; } u8* p = m + (u32)ld32(q + 8); float half = (float)n / 2;
    u32 w[] = { 0x40A00 + 4 * up, n << 16 | x, 0x408C0 + 4 * up, n << 16 | x, 0x40A20 + 4 * up, 0, 0x40A30 + 4 * up, 0 }; float at = (float)x + half; memcpy(&w[5], &at, 4); memcpy(&w[7], &half, 4); for (u32 i = 0; i < 8; i++) st32(p + 4 * i, w[i]); st32(q + 8, ld32(q + 8) + 32);
}
HOOK(009BAC00) {                                                      // triangles: r4 first point, r7 first corner, r8 how many
    u32 o = (u32)c.r[3]; bool wide = squeeze != 1 && film.player == o && film.size[up] < film.all[up] && covers(m, o, (u32)c.r[4], (u32)c.r[7], (u32)c.r[8]);
    if (list_ && covers(m, o, (u32)c.r[4], (u32)c.r[7], (u32)c.r[8])) { static u32 told[64], n; u32 id = (u32)ld32(m + o + 364) << 28 ^ (u32)ld32(m + o + 376) ^ (u32)c.r[8]; if (std::find(told, told + n, id) == told + n && n < 64) told[n++] = id, log("film: covered by fill %u of picture %X, %u triangles of kind %u", (u32)ld32(m + o + 364), (u32)ld32(m + o + 376), (u32)c.r[8], (u32)ld32(m + o + 308)); }
    if (wide) place_film(c, m, o, 0, film.all[up]); ORIGINAL(009BAC00); if (wide) place_film(c, m, o, film.from[up], film.size[up]);
}

static bool understand(Asked& a, const std::string& name, const std::string& v) {
    if (name == "hud") { a.edges = v == "edges"; return v == "edges" || v == "centre"; } char* end; if (name == "fov") { float x = strtof(v.c_str(), &end); if (*end || v.empty() || !(x >= 0.5f && x <= 2)) return false; a.more = x; return true; }
    if (name != "aspect") return false; if (!_stricmp(v.c_str(), "auto")) { a.fixed = 0; return true; } float x, y; int n = 0; if (sscanf(v.c_str(), "%f:%f%n", &x, &y, &n) != 2 || n != (int)v.size() || !(x > 0 && y > 0)) return false; a.fixed = std::clamp(x / y, 1.f, 5.f); return true;
}
static void take_over() { if (taken_over) return; taken_over = true; for (auto& h : hooks()) { Fn*& e = g_code[(place_of(h.at) - g_code_begin) / 4]; *h.before = e; std::atomic_ref(e).store(h.f); } }      // the game may be running: each function goes from one to the other in one step, and with 16:9 both do the same
bool wide_set(const std::string& name, const std::string& value) {    // aspect, fov or hud, with the words of settings.ini; false: not understood
    std::lock_guard l(asking); Asked a = asked; if (!understand(a, name, value)) return false; if (a.fixed == asked.fixed && a.more == asked.more && a.edges == asked.edges) return true; asked = a; take_over(); news = true; return true;
}
void wide_start() {                                                   // after settings_load and when the code table is there
    std::lock_guard l(asking); std::string say; for (auto [name, variable] : { std::pair{ "aspect", "TMX_ASPECT" }, { "fov", "TMX_FOV" }, { "hud", "TMX_HUD" } }) if (const char* s = getenv(variable); s && *s) { say += std::string(" ") + name + " " + s; if (!understand(asked, name, s)) log("%s=%s is not understood", variable, s); }
    list_ = getenv("TMX_HUD_LIST"); auto off = [](const char* n) { const char* s = getenv(n); return s && *s && !atoi(s); }; if (!asked.fixed && (off("TMX_WINDOW") || (getenv("TMX_NULL_GPU") && !off("TMX_NULL_GPU")))) asked.fixed = 16 / 9.f;      // no window to follow
    if (asked.fixed && height_by_width(asked.fixed) == 0.5625f && asked.more == 1 && !list_ && !getenv("TMX_ASPECT_TOUR")) { fixed_ = asked.fixed; edges = asked.edges; log("the picture is 16:9, as on the console"); return; }
    if (asked.fixed) take(height_by_width(asked.fixed)); use(asked); take_over(); log("the picture:%s", say.c_str());
}
}
