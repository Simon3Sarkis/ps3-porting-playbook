// The pointer in all the menus of the game that game_menus.cpp and pause_menu.cpp know nothing of: over a button it is chosen, a click takes it, a click on the left or right half of a value turns it. The wheel and the right button work
// as keys (input_options.cpp). Each kind of page is a class with a table of functions; when a page of a new kind is seen in front for the first time, the entries "each picture" and "choose" of its table are set to functions of this file.
// So no address of such a page is known here, and it is the same for every version of the game. Where the buttons are says a function that menu_movie.cpp puts into the movie.
#include "menu_inner.h"
#include "menu_movie.h"
#include "menu_spots.h"
#include "pads.h"
#include <map>
namespace tmx::rt::menus {
using namespace inner; using std::string;
namespace {
struct Kind { u32 frame = 0, ok = 0; }; SRWLOCK lock = SRWLOCK_INIT; std::map<u32, Kind> kinds; std::atomic<u32> list_table; u32 our_frame, our_ok;       // by the table: the functions of the game that were there
struct Locked { Locked() { AcquireSRWLockExclusive(&lock); } ~Locked() { ReleaseSRWLockExclusive(&lock); } };
u32 far_word(u32 a) { u32 v = 0; SIZE_T n; return a > 0x10000 && ReadProcessMemory(GetCurrentProcess(), g + a, &v, 4, &n) && n == 4 ? _byteswap_ulong(v) : 0; }
bool code(u32 a) { return !(a & 3) && a >= g_code_begin && (a - g_code_begin) / 4 < g_code_words && g_code[(a - g_code_begin) / 4]; }
u32 code_of(u32 page, bool frame) { Locked l; auto i = kinds.find(rd(page)); return i == kinds.end() ? 0 : frame ? i->second.frame : i->second.ok; }
bool telling() { static const bool x = getenv("TMX_MENU_LOOK") != nullptr; return x; }
u32 seen_page; double seen_at = -9, seen_since = -9; Spots seen;      // the buttons of the page in front, asked anew while the pointer moves: ten times a second at first, pages come in with a movement, later twice a second. The movie needs some milliseconds for the answer
const Spots& places(Ppu& c, u32 page, bool now) {
    const double t = seconds(); if (page != seen_page) seen_since = t; if (page == seen_page && !now && t - seen_at < (t - seen_since < 2 ? 0.1 : 0.5)) return seen; seen_page = page; seen_at = t; seen = {}; u32 view = rd(page + 88); if (!view) return seen;
    const string name = text(g, page + 93); if (name.empty() || name.size() > 40) return seen; memset(g + values, 0, 16); const u32 f = rd(rd(rd(view) + 88)); run(c, f, { view, plain(name + "." + kPlaces), values, values + 16, 0 });
    const u32 kind = rd(values + 4); string told; if ((kind & 15) == 4) { u32 s = rd(values + 8); if (kind & 0x40) s = rd(s); if (s) for (u32 i = 0; i < 20000 && ld8(g + s + i); i++) told += (char)ld8(g + s + i); }      // our own page has 18 lines and says about 5000 letters
    if (telling()) { static string last; static double most; most = std::max(most, seconds() - t); if (std::abs((int)told.size() - (int)last.size()) > 20) log("menus: %s says (%X, %zu letters, %.2f ms at most) %s", name.c_str(), kind, told.size(), most * 1000, told.substr(0, 1500).c_str()); last = told; }
    if (kind & 0x40) { run(c, AT(0x8280B8), { rd(values), values, rd(values + 8) }); st32(g + values, 0); } return seen = spots_of(told);
}
u32 list_of(u32 page, int spot, int chosen) {                         // the game's own list of these buttons: the first in the page's object that has as many and stands where the movie does
    const u32 t = list_table; if (!t) return 0; for (u32 at = 100; at < 2400; at += 4) { u32 l = rd(page + at); if (l > 0x10000 && !(l & 3) && far_word(l) == t && spot < (int)(far_word(l + 32) >> 24) && (s8)(far_word(l + 48) >> 24) == chosen) return l; } return 0;
}
}
void inner::tell(u32 page) {                                          // for finding out: which page is in front
    static u32 last; if (page == last || !telling()) return; last = page; string s; const u32 t = list_table; for (u32 at = 100; at < 2400; at += 4) { u32 l = rd(page + at); if (l > 0x10000 && !(l & 3) && t && far_word(l) == t) s += " +" + std::to_string(at) + ":" + std::to_string(far_word(l + 32) >> 24) + "/" + std::to_string((s8)(far_word(l + 48) >> 24)); }
    log("menus: page %X in front, table %X, view %X, \"%s\", buttons %d %d, %d %d %d %d %d, lists%s", page, rd(page), rd(page + 88), rd(page + 88) ? text(g, page + 93) : "", (s32)rd(page + 4), (s32)rd(page + 8), (s32)rd(page + 48), (s32)rd(page + 52), (s32)rd(page + 56), (s32)rd(page + 60), (s32)rd(page + 64), s.c_str());
}
namespace {
NATIVE(any_frame) {
    const u32 page = (u32)c.r[3], code = code_of(page, true); if (!code) return 0;
    { Frame f(c); if (on_top(c, page) && !ld8(g + page + 127)) { tell(page); Look at = look(); if (rd(page + 88)) { static double until; if (at.moved) until = seconds() + 0.5; if (at.moved || seconds() < until || page != seen_page) places(c, page, false); if (!seen.all.empty() || !seen.signs.empty()) input::pointing();
        if (at.moved && at.x >= 0) if (Hit h = hit(seen, at.x, at.y); h.spot >= 0 && h.spot != seen.chosen) if (u32 l = list_of(page, h.spot, seen.chosen)) { run(c, AT(0x5F1DB8), { l, (u64)h.spot }); sound(c, MOVE); seen.chosen = h.spot; } } } }
    g_code[(code - g_code_begin) / 4](c, m); return c.r[3];
}
NATIVE(any_ok) {
    const u32 page = (u32)c.r[3], code = code_of(page, false); if (!code) return 0;
    { Frame f(c); Look at = look(); if (at.clicked && rd(page + 88)) {
        places(c, page, true); Hit h = hit(seen, at.x, at.y); const bool any = std::any_of(seen.all.begin(), seen.all.end(), [](const Spot& s) { return s.box.there; }); if (telling()) log("menus: a click at %.0f, %.0f: button %d, way %d, sign %d", at.x, at.y, h.spot, h.way, (int)h.sign);
        if (h.sign == Does::BACK || h.sign == Does::SQUARE || h.sign == Does::TRIANGLE) { pads_send(h.sign == Does::BACK ? PAD_CIRCLE : h.sign == Does::SQUARE ? PAD_SQUARE : PAD_TRIANGLE); return 0; }
        if (h.sign == Does::NOTHING && any) { if (h.spot < 0) return 0; if (h.spot != seen.chosen) if (u32 l = list_of(page, h.spot, seen.chosen)) { run(c, AT(0x5F1DB8), { l, (u64)h.spot }); seen.chosen = h.spot; } if (h.way) { pads_send(h.way < 0 ? PAD_LEFT : PAD_RIGHT); return 0; } } } }
    g_code[(code - g_code_begin) / 4](c, m); return c.r[3];
}
}
void inner::know_list(u32 list) { if (!list_table) list_table = rd(list); }
void inner::watch_page(u32 page) {                                    // any thread. The page may just be taken away, so nothing here trusts what it reads
    const u32 t = far_word(page); if (t < 0x10000 || t & 3 || !our_frame) return; Locked l; if (kinds.count(t)) return; const u32 a = far_word(far_word(t)), b = far_word(far_word(t + 28)); if (!code(a) || !code(b)) { kinds[t] = {}; if (a >> 16 != 0xBFFF) log("menus: a page with the table %X is no page like the others", t); return; }       // BFFF: one of ours is there already
    for (Hook* h = hooks; h->table; h++) if (h->table == t) { kinds[t] = {}; return; }
    kinds[t] = { a, b }; st32(g + t + 28, our_ok); st32(g + t, our_frame); if (telling()) log("menus: pages with the table %X have the pointer", t);
}
Does inner::sign_at(Ppu& c, u32 page, const Look& at) { places(c, page, true); return hit(seen, at.x, at.y).sign; }       // what the line of button pictures says there
void inner::start_mouse() { our_frame = native_descriptor(any_frame); our_ok = native_descriptor(any_ok); }
}
