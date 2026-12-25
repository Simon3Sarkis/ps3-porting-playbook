// The draw distance. settings.ini: [picture] draw_distance = 100 (as on the console), 150 or 200; "300" and "maximum", from an older file, count as 200: in a full arena with eight opponents 300 wants more than a list holds, gives way and comes back all the time, and as much pops up as without it (counted in matches, 25 December 2026).
//   A level is a tree of nodes. One kind of them holds a table: up to this distance this model, up to that one a coarser one, behind the last one nothing. The game multiplies the squared distance by a number of its own first (F51BF8: 1 for the
//   picture, others for some smaller views, less for the view of a guided missile). Buildings, trees, grass, fences, lamps, cars and people all go through these tables, for the picture and for the shadows. The option moves the last distance,
//   behind which there is nothing: that number is made smaller while such a table is looked at. The steps between the models stay where they are.
//   What the game has room for: 4096 things in one list (their number has 12 bits), 16384 in one picture, and the memory of a picture. It checks the first two itself and leaves out what comes too much, whatever that is, the ground too.
//   Therefore what the original would not draw is walked through here at once, with the game's own functions, and only so many things are let in that the original ones still have room behind them (distance.h).
//   With 100 nothing is taken over: the game runs as it always did.
#include "rt.h"
#include "distance.h"
#include "places.h"
#include <mutex>
namespace tmx::rt {
static u32 table_at(int i) { const u32 is[] = { AT(0x3C0818), AT(0x3BFEF0), AT(0x3C0618), AT(0x3C0A2C) }; return is[i]; }      // the game's four functions for such a node (at once or faded from one model to the next, for the picture or for shadows). They are only called through the code table
#define kScale AT(0xF51BF8)
#define kOpen AT(0xF6BBB4)
#define kRoom AT(0x1966DC0)
#define kNumber AT(0x17DFE60)
#define kMemory AT(0x17DFCB0)
#define kKinds AT(0xF51B80)
#define kWaiting AT(0x1768AC0)
#define kStack AT(0x1767CC0)
#define kState AT(0x1768AD0)
#define kFrames AT(0x17680C0)
#define kEye AT(0x1768DC0)
#define kSides AT(0x1768B80)
// The number; the list being filled (+4: how many); how many it may get; number of the picture; its memory (+8: size, +16: used)
// The walk through the tree (3BC248): a function for each kind of node; how many nodes wait, and where; what it is at (+19: which place); the places (64 bytes each); the eye; the sides of what it sees (x of all four, y, z)
static Fn* before_[4]; static std::atomic<float> asked{ 1 }, least{ 1 }; static std::mutex taking; static bool taken; static distance::Reach reach; static u32 number, open_; static bool inside;       // reach to inside (the picture and the list it is at; in the middle of an extra): only the game's main thread, for all four functions together
// What was in the picture as an extra. The game keeps for each object when it was last looked at, and lets it fade away for 0.3 seconds when it is too far all at once: not counted, up to 2300 things in a full list, and the ground had no room (measured
// on 24 December 2026). An object that is not looked at in one picture is forgotten there. So an extra for which there is no room any more is passed over; what the original drew itself still fades away
static struct Was { u32 node, who, picture; } were[1 << 16];                // two places for each; if both are taken, the older one goes: then it fades away as in the game
static Was& was_of(u32 node, u32 who) { Was* w = &were[(node ^ who * 0x9E3779B1u) * 0x9E3779B1u >> 16 & ~1u]; for (int i = 0; i < 2; i++) if (w[i].node == node && w[i].who == who) return w[i]; return w[w[1].picture < w[0].picture]; }
static float lf(const u8* p) { u32 v = (u32)ld32(p); float f; memcpy(&f, &v, 4); return f; }
static void sf(u8* p, float f) { u32 v; memcpy(&v, &f, 4); st32(p, v); }
// The places where the game's code names what is used here (kind of instruction, low half): in another version of the game something else stands there, and then nothing is changed
static bool right(const u8* m) {
    const struct { u32 at, kind, low; } places[] = { { AT(0x3C0068), 48, kScale }, { AT(0x3C06CC), 48, kScale }, { AT(0x3C08F8), 48, kScale }, { AT(0x3C0AEC), 48, kScale }, { AT(0x3BEDFC), 32, kRoom }, { AT(0x67F104), 36, kOpen }, { AT(0x3BC52C), 12, kKinds }, { AT(0x3BC564), 32, kWaiting }, { AT(0x3BC534), 12, kStack }, { AT(0x3BC57C), 14, kState }, { AT(0x3BFFBC), 12, kFrames }, { AT(0x3BFFD8), 12, kEye }, { AT(0x3BC13C), 14, kSides } };
    static int known = -1; if (known < 0) { known = 1; for (auto& p : places) if (u32 w = (u32)ld32(m + p.at); w >> 26 != p.kind || (w & 0xFFFF) != (p.low & 0xFFFF)) known = 0; if (!known) log("draw distance: this version of the game is not known here, it stays as on the console"); } return known;
}
// The rest of the game's walk (3BC540 to 3BC5DC) from this node on, until no more nodes wait than before
static void walk(Ppu& c, u8* m, u32 waited) {
    for (;;) {
        while (u32 node = (u32)c.r[3]) { u32 f = (u32)ld32(m + (u32)ld32(m + kKinds + 4 * ld8(m + node))); c.ctr = f; call(c, m, AT(0x3BC554), f); }
        u32 n = (u32)ld32(m + kWaiting); if (n <= waited) return; u8* e = m + kStack + 32 * --n; memcpy(m + kState, e, 32); u32 at = (u32)ld32(e), more = (u32)ld32(e + 4) - 1; bool on = (s32)more > 0; st32(e + 4, more); st32(e, at + 4 * on); st32(m + kWaiting, n + on); c.r[3] = (u32)(ld32(m + at) + at);
    }
}
static bool jumped(const u8* m) {                                      // the camera of the list that begins: is it somewhere else than that of the same list in the last picture? Its place, and the four sides of what it sees
    static float was[distance::kLists][15]; float* w = was[reach.next()]; bool jump = false; for (u32 i = 0; i < 15; i++) { float x = lf(m + (i < 3 ? kEye : kSides - 12) + 4 * i); if (!(fabsf(x - w[i]) < (i < 3 ? 60 : 0.3f))) jump = true; w[i] = x; } return jump;
}
template <int I> static TM_FUNC(look) {
    float far_ = std::max(asked.load(), least.load()); u32 list = (u32)ld32(m + kOpen); if (far_ <= 1 || !list || !right(m)) return before_[I](c, m); u32 picture = (u32)ld32(m + kNumber); auto things = [&](u32 l) { return (int)std::min((u32)ld32(m + l + 4), 4096u); };
    if (!inside && (picture != number || list != open_)) { if (open_ && picture - number < 2) reach.close(things(open_)); if (picture != number) reach.picture(seconds(), far_); number = picture; open_ = list; reach.open(list, jumped(m)); }       // the old list still stands in its picture's memory
    u32 node = (u32)c.r[3], place = kFrames + 64 * ld8(m + kState + 19); int count = ld8(m + node + 1); if (!count) return before_[I](c, m); auto last = [&](int i) { u32 e = node + 0x18 + 4 * i; return lf(m + e + (u32)ld32(m + e) + 4); };
    float k = reach.k, d = 0; for (u32 i = 0; i < 12; i += 4) { float x = lf(m + place + 48 + i) - lf(m + kEye + i); for (u32 j = 0; j < 3; j++) x += lf(m + node + 8 + 4 * j) * lf(m + place + 16 * j + i); d += x * x; }
    u64 old = ld32(m + kScale); float s = d * lf(m + kScale), end = last(count - 1), q = s / (end * end), from = count > 1 ? last(count - 2) : 0; if (s < from * from || !(d > 0)) return before_[I](c, m);          // a finer model than the last one: as in the original
    auto look_nearer = [&] { sf(m + kScale, std::max(s / (k * k), from * from * 1.0001f) / d); before_[I](c, m); st32(m + kScale, old); };                 // the last model, as if the node were k times nearer (not so near that it becomes a finer one)
    if (q < 1 || inside) return look_nearer();                        // the original draws it too, perhaps half faded away already; or it is a part of an extra, whose things are counted there
    reach.want(q); bool mine = q < k * k; u32 who = (u32)ld32(m + kState + 20); auto& w = was_of(node, who); int n = things(list), room = (int)ld32(m + kRoom), left = reach.left(room, (u32)ld32(m + kMemory + 16) / (float)std::max<u32>((u32)ld32(m + kMemory + 8), 1)); if (left <= 0) { reach.cut |= mine; if (w.node == node && w.who == who && picture - w.picture < 2) { c.r[3] = 0; return; } return before_[I](c, m); }
    u32 waited = (u32)ld32(m + kWaiting); inside = true; st32(m + kRoom, std::min(room, n + left)); look_nearer(); walk(c, m, waited); st32(m + kRoom, room); inside = false; if (int more = things(list) - n; mine || more) { w = { node, who, picture }; reach.extra(more); reach.cut |= more >= left; }        // r3 is 0: this node is done. Behind k too: it may still be fading away
}
static void take_over() {
    std::lock_guard l(taking); static Fn* const mine[] = { look<0>, look<1>, look<2>, look<3> }; if (!taken) { taken = true; for (int i = 0; i < 4; i++) { Fn*& e = g_code[(table_at(i) - g_code_begin) / 4]; before_[i] = e; std::atomic_ref(e).store(mine[i]); } }
}
void distance_least(float k) { if (k > 1) take_over(); least = std::clamp(k, 1.f, distance::kMost); }      // the photo mode: at least so far for a while, whatever the player has chosen; 1: over
bool distance_set(const std::string& v) {                             // from any thread, seen from the next object on
    char* end; float k = strtof(v.c_str(), &end) / 100; if (*end || v.empty() || !(k >= 1 && k <= distance::kMost)) return false;
    if (k > 1) take_over();
    if (asked.exchange(k) != k) log("draw distance: %s", v.c_str()); return true;
}
void distance_start() { if (const char* s = getenv("TMX_DRAW_DISTANCE"); s && *s && !distance_set(!strcmp(s, "maximum") || !strcmp(s, "300") ? "200" : s)) log("TMX_DRAW_DISTANCE=%s is not understood", s); }      // after settings_load and when the code table is there
}
