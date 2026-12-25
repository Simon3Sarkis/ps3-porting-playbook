// What the photo mode needs of Twisted Metal (photo.h, struct Game). The addresses are those of version 1.06, places.h has the others.
//   Standing still is the game's own pause: its clock, the cars, fire, smoke and sound stop there, and it goes on drawing the whole scene, choosing anew in every picture what the camera sees. So only the camera is another one:
//   its 832 bytes are ours from the beginning to the end of each picture (65E838) and the game's own again behind it. Nothing else of the match is written.
//   A picture: 65E838 -> 672AC8 effects and finished picture of the scene before -> 10D928 (the first of the program's own functions behind it, called through its table) -> .. -> 10EB48 the next scene, then signs and menus. At 10D928 a word goes into the
//   graphics chip's queue: from there on what is drawn on the screen is flat.
#include "places.h"
#include "photo.h"
#include "pause_self.h"
#include "input.h"
#include "rt.h"
#include <memory>
#include <unordered_map>
#include <vector>
namespace tmx::rt { void distance_least(float k);                                // distance.cpp
bool camera_ray(const Ppu& c, u8* m, camera::P a, camera::P b, camera::Hit& to); }      // camera.cpp
namespace tmx::input { uint32_t game_vehicle(uint32_t port); }           // input_game.cpp
namespace tmx::rt::photo {
#define kViews AT(0x1A41570)
#define kViewCount AT(0x1A41514)
#define kApp AT(0xF5A498)
#define kContext AT(0x1A5DB40)
#define kNodes AT(0x17E73A0)
enum : u32 { SIZE = 0x340, RIGHT = 0x2E0, AHEAD = 0x2F0, UP = 0x300, PLACE = 0x310, SHAPE = 0x320, ACROSS = 0x324, HIGH = 0x328, HALF = 0x32C, FOLLOWS = 0x338, OLD_LENS = 0x339, OLD_PLACE = 0x33A };      // of a camera (wide.cpp, fireball.cpp): shape height / width; angles in degrees; tangent of half the vertical one; the vertical one follows from the other; the matrices of lens and place are old
static float lf(const u8* p) { u32 v = (u32)ld32(p); float f; memcpy(&f, &v, 4); return f; } static void sf(u8* p, float f) { u32 v; memcpy(&v, &f, 4); st32(p, v); } static P three(const u8* p) { return { lf(p), lf(p + 4), lf(p + 8) }; } static void put(u8* p, P v, float w) { sf(p, v.x); sf(p + 4, v.y); sf(p + 8, v.z); sf(p + 12, w); }
static bool film() { const u32 app = (u32)ld32(g + kApp); return app && readable(app, 0x260) && g[app + 0x25B]; }
static std::string why() {
    if (!g || !readable(kViews, 16)) return "Only in a match."; u32 here = 0; for (u32 p = 0; p < input::PORTS; p++) here += input::game_vehicle(p) != 0; if (here > 1 || (here && ld32(g + kViewCount) != 1)) return "Not in split screen."; if (!here) return "Only in a match."; if (film()) return "Not while a film is shown."; if (!pause_host.paused() && !pause_host.in_play()) return "Only in a match."; return "";
}
static bool still() { return pause_host.paused(); } static void stand(bool) { pause_host.start(); }      // the same button opens the pause and closes it
static Box box(u8* m) {                                                // the points of the game's own map for its computer drivers lie everywhere where one can drive: a good way beyond them is the end
    Box b{ { 1e9f, 1e9f, 1e9f }, { -1e9f, -1e9f, -1e9f } }; const u32 a = (u32)ld32(m + kNodes + 4), n = (u32)ld32(m + kNodes + 0xD0); if (n < 2 || n > 5000 || !readable(a, n * 64)) return { { -20000, -20000, -5000 }, { 20000, 20000, 5000 } };
    for (u32 i = 0; i < n; i++) { const P p = three(m + a + 64 * i); b.low = { std::min(b.low.x, p.x), std::min(b.low.y, p.y), std::min(b.low.z, p.z) }; b.high = { std::max(b.high.x, p.x), std::max(b.high.y, p.y), std::max(b.high.z, p.z) }; } return { b.low - P{ 600, 600, 150 }, b.high + P{ 600, 600, 900 } };
}
// A vehicle's body stands in the scene as an instance of a model: +8 of the vehicle points to it, bit 80 of its byte 15 says whether it is drawn (the same as with pickups; a car that has blown up has it off)
struct Hidden { u32 at[80]; int n = 0; void off(u8* m, u32 instance) { if (n < 80 && m[instance + 15] & 0x80) m[at[n++] = instance + 15] &= 0x7F; } void on(u8* m) { while (n) m[at[--n]] |= 0x80; } };
// The people in the vehicles are instances of their own. All that moves in the scene stands in one list; bit 40 of that byte belongs to vehicles and people only, and whoever is that near to a vehicle sits in it
// Whoever is drawn gets a mark in his instance (byte 13, 3BC880 and its sisters: a bit for each kind of list). It is only taken away when the game goes on, which asks it who was seen. So a vehicle that only our camera has seen would count as seen: all marks are kept before our first picture and put back behind the last one
static std::unordered_map<u32, bool> pages; static bool there(u32 at) { auto one = [](u32 page) { auto [i, fresh] = pages.try_emplace(page); if (fresh) i->second = readable(page << 12, 4096); return i->second; }; return one(at >> 12) && one((at + 0x6F) >> 12); }      // an instance: may it be read? Windows is asked once for each page, not for two thousand instances in every picture (that took a quarter of a second)
struct Marks { std::vector<std::pair<u32, u8>> were; void keep(u8* m) { were.clear(); each(m, [&](u32 x) { were.push_back({ x, m[x + 13] }); }); } void back(u8* m) { for (auto [x, v] : were) m[x + 13] = v; }
    template <class F> static void each(u8* m, F f) { const u32 all = std::min((u32)ld32(m + AT(0x172B7EC)), 2048u); for (u32 i = 0; i < all; i++) if (const u32 x = (u32)ld32(m + AT(0x17296BC) + 4 * i); x >= 0x10000 && !(x & 15) && there(x)) f(x); } };
static void hide(u8* m, Hidden& h, Hide what) {
    if (!what.mine && !what.others) return; P mine_at[17]; int n = 0;
    u32 mine = 0; for (u32 p = 0; p < input::PORTS && !mine; p++) mine = input::game_vehicle(p); for (u32 i = 0; i < 17; i++) if (const u32 v = (u32)ld32(m + AT(0x12BB0F0) + 4 * i); v > 0x10000 && !(v & 3) && there(v) && (v == mine ? what.mine : what.others)) { const u32 i_ = (u32)ld32(m + v + 8); if (i_ < 0x10000 || !there(i_)) continue; mine_at[n++] = three(m + i_ + 0x40); h.off(m, i_); }
    Marks::each(m, [&](u32 x) { if ((m[x + 15] & 0xC0) != 0xC0) return; const P p = three(m + x + 0x40); for (int k = 0; k < n; k++) if (const P d = p - mine_at[k]; camera::dot(d, d) < 49) { h.off(m, x); break; } });
}
static Fn *before_picture, *before_effects; static std::atomic<bool> ours;
// Behind a car that was moving fast the game's camera goes on settling for a while, in the pause too. What the game does to its camera while ours stands there is done to its own one, which is kept beside it: so ours stands still, and the game's is afterwards where it would have been
static u32 here; static u8 theirs[SIZE]; static u32 settled, strayed; constexpr int kMoves = 4; static u32 move_at(int i) { const u32 at[] = { AT(0x680C60), AT(0x680978), AT(0x680B48), AT(0x680A20) }; return at[i]; } static Fn* before_move[kMoves];      // place and direction; the angle, in two ways; the shape. here: the camera that is ours now, 0: none
template <int I> static TM_FUNC(moved) {
    if (!here || (u32)c.r[3] != here) { c.pad0 = 1; return before_move[I](c, m); } u8 *k = m + here, mine[SIZE]; memcpy(mine, k, SIZE); memcpy(k, theirs, SIZE); c.pad0 = 1; before_move[I](c, m); memcpy(theirs, k, SIZE); memcpy(k, mine, SIZE); settled++;
}
static Marks marks; static bool first;
#define kDice AT(0x1949FA0)                                          // the game's random numbers (63F854, three words), one row for vehicles, weapons, computer drivers and for some drawing: what only our camera sees takes numbers too, and the match would go on differently. In the pause nobody takes any but for the first pictures behind ours, in which things fade in again: so they are held until the match goes on
static u8 dice[12]; static bool held;
static void own_picture(Ppu& c, u8* m) { held = held && still(); if (held) memcpy(m + kDice, dice, sizeof dice); c.pad0 = 1; before_picture(c, m); if (held && still()) memcpy(m + kDice, dice, sizeof dice); }
static TM_FUNC(picture) {                                              // 65E838, the whole of a picture
    const u32 cam = ours && open() && ld32(m + kViewCount) == 1 ? (u32)ld32(m + kViews) : 0; if (!cam || !readable(cam, SIZE)) return own_picture(c, m);
    if (first) first = false, marks.keep(m), memcpy(dice, m + kDice, sizeof dice); u8* k = m + cam; memcpy(theirs, k, SIZE); static Box around; static u32 of; if (const u32 n = (u32)ld32(m + kNodes + 4); of != n) of = n, around = box(m);
    const Eye own = eye_of(three(k + PLACE), three(k + AHEAD), three(k + UP), 2 * atan(lf(k + HALF))); Ppu& cpu = c; const Eye e = step({ own, around, [&](P a, P b, Hit& h) { return camera_ray(cpu, m, a, b, h); } });
    if (!open()) { marks.back(m); memcpy(m + kDice, dice, sizeof dice); held = true; return own_picture(c, m); }         // that was the last one
    const Axes a = axes(e); const float half = (float)tan(e.fov / 2), shape = lf(k + SHAPE); put(k + RIGHT, a.right, 0); put(k + AHEAD, a.ahead, 0); put(k + UP, a.up, 0); put(k + PLACE, { (float)e.x, (float)e.y, (float)e.z }, 1);
    k[FOLLOWS] = 0; sf(k + HALF, half); sf(k + HIGH, (float)(e.fov * 180 / kPi)); if (shape > 0) sf(k + ACROSS, (float)(2 * atan(half / shape) * 180 / kPi)); k[OLD_LENS] = k[OLD_PLACE] = 1; Hidden h; hide(m, h, hides()); here = cam; c.pad0 = 1; before_picture(c, m); here = 0; h.on(m); if (lf(k + PLACE) != (float)e.x || lf(k + PLACE + 4) != (float)e.y || lf(k + PLACE + 8) != (float)e.z || lf(k + HALF) != half) strayed++; memcpy(k, theirs, SIZE); k[OLD_LENS] = k[OLD_PLACE] = 1;      // the game makes its own matrices anew
}
static TM_FUNC(effects) {                                              // 10D928: the effects are through; the mark for photo_card.cpp
    if (!open()) return before_effects(c, m); u8* q = m + (u32)ld32(m + kContext); if ((u32)ld32(q + 8) + 8 > (u32)ld32(q + 4)) { auto keep = std::make_unique<Ppu>(c); c.r[3] = ld32(m + kContext); c.r[4] = 2; g_code[(AT(0x7905EC) - g_code_begin) / 4](c, m); c = *keep; } const u32 p = (u32)ld32(q + 8); st32(m + p, 1 << 18 | 0x100); st32(m + p + 4, kFlat); st32(q + 8, p + 8); before_effects(c, m);
}
#define kLight AT(0x1964590)
#define kLight2 AT(0x19645D0)                                        // the game's exposure: it follows what is seen, also in the photo mode, and is put back afterwards
static u64 light;
static void take() {                                                   // from the first opening on the two functions go through here; while the photo mode is shut they only go on to the game's own
    static bool taken; first = true; pages.clear(); settled = strayed = 0; if (!taken) { taken = true; Fn* const mine[] = { moved<0>, moved<1>, moved<2>, moved<3> }; for (int i = 0; i < kMoves; i++) { Fn*& e = g_code[(move_at(i) - g_code_begin) / 4]; before_move[i] = e; std::atomic_ref(e).store(mine[i]); } for (auto [at, f, b] : { std::tuple{ AT(0x65E838), (Fn*)picture, &before_picture }, { AT(0x10D928), (Fn*)effects, &before_effects } }) { Fn*& e = g_code[(at - g_code_begin) / 4]; *b = e; std::atomic_ref(e).store(f); } } light = (u64)ld32(g + kLight) << 32 | (u32)ld32(g + kLight2); distance_least(2); ours = true;
}
static void back() { if (settled || strayed) log("photo: the game moved its own camera %u times meanwhile%s", settled, strayed ? ", AND OURS TOO" : ""); ours = false; distance_least(1); st32(g + kLight, light >> 32); st32(g + kLight2, (u32)light); }
const Game game{ "Twisted Metal", why, still, stand, take, back, 70, 7 };
}
