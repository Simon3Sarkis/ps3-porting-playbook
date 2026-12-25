// What game_menus.cpp and pause_menu.cpp share: calls into the game, texts, sounds, the pointer, hooks. Inner: only these two files include it
#pragma once
#include "places.h"
#include "button_pictures.h"
#include "input.h"
#include "menu_book.h"
#include "menu_spots.h"
#include <algorithm>
#include <cmath>
#include <mutex>
namespace tmx::rt::menus::inner {
// ---- calling the game
inline u32 rd(u32 a) { return ld32(g + a); }
struct Frame { Ppu& c; std::unique_ptr<Ppu> keep; explicit Frame(Ppu& x) : c(x), keep(new Ppu(x)) { u32 sp = (u32)c.r[1]; c.r[1] = sp - 512; st64(g + sp - 512, sp); } ~Frame() { c = *keep; c.res_size = 0; } };       // room on the stack, and afterwards all registers as before
inline u64 run(Ppu& c, u32 at, std::initializer_list<u64> a) { int i = 3; for (u64 x : a) c.r[i++] = x; g_code[(at - g_code_begin) / 4](c, g); return c.r[3]; }
inline u64 method(Ppu& c, u32 object, u32 entry, std::initializer_list<u64> more = {}) { u32 d = rd(rd(object) + entry); int i = 4; c.r[3] = object; for (u64 x : more) c.r[i++] = x; u32 at = rd(d), k = (at - g_code_begin) >> 2; if (k < g_code_words) g_code[k](c, g); else bad_call(c, g, 0, at); return c.r[3]; }
extern u32 pool, pool_at, values; constexpr u32 POOL = 0x20000;       // pool: texts for the game, used round and round: the movie copies them, the pause menu has its own. values: room for arguments
inline u32 give(const void* p, u32 n) { n = (n + 15) & ~15u; if (pool_at + n > POOL) pool_at = 0; u32 a = pool + pool_at; pool_at += n; memcpy(g + a, p, n); return a; }
inline u32 plain(const std::string& s) { std::vector<char> v(s.size() + 17); memcpy(v.data(), s.c_str(), s.size() + 1); return give(v.data(), (u32)s.size() + 1); }
inline std::vector<u8> big(const std::string& s) { int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0); std::wstring w((size_t)n, 0); MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n); std::vector<u8> v(w.size() * 2 + 18); for (size_t i = 0; i < w.size(); i++) st16(&v[i * 2], w[i]); return v; }       // the game's texts: 16 bits, high byte first
inline u32 wide_text(const std::string& s) { auto v = big(s); return give(v.data(), (u32)v.size() - 16); }
inline u32 words(Ppu& c, u32 id) { return (u32)run(c, AT(0x35AE68), { plain("trans"), id }); }        // a text of the game in the player's language
enum Sound { SELECT = 28, BACK = 36, MOVE = 8, WHOOSH = 64 }; inline void sound(Ppu& c, u32 s) { if (u32 o = rd(AT(0xF58BBC))) method(c, o, s); }
// One press is one step. The game asks two questions (over the middle, over another level), and a button may pass the two in different pictures
struct Steps { bool was[32]{}; double at[32]{}; bool operator()(Ppu& c, u32 pads, u32 code, u32 mask) { bool now = run(c, AT(0x5CDE34), { pads, code, mask }) & 0xFF; if (code > 10) now |= (run(c, AT(0x5CDD50), { pads, code, mask }) & 0xFF) != 0; bool step = now && !was[code] && seconds() - at[code] > 0.05; was[code] = now; if (now) at[code] = seconds(); return step; } };
// ---- the pointer: the window's thread writes it down, the menus read it once a picture. x and y in the movie's units (1280 x 720), which fill the largest 16:9 box in the middle of the window
struct Pointer { std::mutex lock; float x = -1, y = -1; bool moved = false; double pressed = -10; }; extern Pointer pointer;
struct Look { float x, y; bool moved, clicked; };                     // clicked: the OK that comes now is the left mouse button's
inline Look look() { std::lock_guard l(pointer.lock); Look o{ pointer.x, pointer.y, pointer.moved, seconds() - pointer.pressed < 0.3 }; pointer.moved = false; return o; }
inline int line_at(const Look& p, float top, float pitch, int n, float left, float right) { int i = (int)floorf((p.y - top) / pitch); return p.x < left || p.x > right || i < 0 || i >= n ? -1 : i; }
// ---- memory
inline u32 stack_of(u32 size, const char* name) { u32 s = library_memory.take(size + 64, 16); if (!s) return 0; memset(g + s, 0, 64); st32(g + s, s + 64); st32(g + s + 4, s + 64); st32(g + s + 8, s + 64); st32(g + s + 12, size); st32(g + s + 16, s + 64 + size); u32 n = library_memory.take(32, 16); strcpy(text(g, n), name); st32(g + s + 28, n); return s; }       // the game's own kind of memory store
inline u32 make_factory(u32 f, u32 memory, u32 manager, u32 style) { st32(g + f, memory); st32(g + f + 4, manager + 10800); st32(g + f + 8, style); return f; }
// ---- hooks: entries of the game's tables of virtual functions
struct Hook { u32 table, entry, code; Native* f; }; extern Hook* hooks; u64 original(Ppu& c, u8* m, int i); void watch_page(u32 page); void know_list(u32 list); void start_mouse(); void tell(u32 page); Does sign_at(Ppu& c, u32 page, const Look& at);       // hooks: the last one is empty. The others: menu_mouse.cpp
 extern Book* book;
inline bool on_top(Ppu& c, u32 p) { u32 i = (u32)method(c, p, 80), m = rd(p + 12), d = rd(m + i * 4 + 10768); return (s32)d >= 0 && rd(m + i * 40 + d * 4 + 16) == p; }
#define NATIVE(name) u64 name(Ppu& c, u8* m)
NATIVE(pause_enter_0); NATIVE(pause_ok_0); NATIVE(pause_back_0); NATIVE(pause_frame_0); NATIVE(pause_enter_1); NATIVE(pause_ok_1); NATIVE(pause_back_1); NATIVE(pause_frame_1); NATIVE(pause_enter_2); NATIVE(pause_ok_2); NATIVE(pause_back_2); NATIVE(pause_frame_2);
constexpr int kFirstPauseHook = 6;                                    // challenges and story; a match against the PC; a match over the network
#define PAUSE_HOOKS { 0xD08E38, 12, 0x4E10E8, pause_enter_0 }, { 0xD08E38, 28, 0x4E21D0, pause_ok_0 }, { 0xD08E38, 32, 0x4E2798, pause_back_0 }, { 0xD08E38, 0, 0x4E1748, pause_frame_0 }, { 0xD06790, 12, 0x462550, pause_enter_1 }, { 0xD06790, 28, 0x463BE0, pause_ok_1 }, { 0xD06790, 32, 0x464114, pause_back_1 }, { 0xD06790, 0, 0x463038, pause_frame_1 }, { 0xD06810, 12, 0x467120, pause_enter_2 }, { 0xD06810, 28, 0x468870, pause_ok_2 }, { 0xD06810, 32, 0x468E6C, pause_back_2 }, { 0xD06810, 0, 0x467988, pause_frame_2 }
}
