// See mirror.h. The console's memory is cut into megabytes; each one that is drawn from gets a place on the card, neighbours next to each other, so that a piece may go over the border between two.
#include "mirror.h"
#include "shelf.h"
#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <vector>
namespace tmx::rt { void log(const char* format, ...); }
namespace tmx::rt::gpu {
MirrorStats mirror_stats;
static constexpr u32 kPlaces = (u32)(kShelf >> 20), kPages = 256, kRegions = 512, kNone = 0xFFFF;
struct Page { u64 free_after /* submission after which the card no longer reads what was here */, until /* flip before which it is not tried again */; u32 changes; };
struct Region { bool taken; Space space; u32 region; u64 used; u64 there[kPages / 64]; u8 count[16] /* pages there of each 64 KB */; Page page[kPages]; };
static Region* places; static u16 place_of[2][kRegions]; static u64 flips; static Room room_;
// TMX_MIRROR_CHECK=n (tests, in the running game): of every n-th piece that is there the bytes are compared with memory; a second copy in ordinary memory serves for that, because reading the card's is slow
static u32 checking() { static const u32 n = [] { const char* e = getenv("TMX_MIRROR_CHECK"); return e ? (u32)atoi(e) : 0u; }(); return n; }
static std::vector<u8> second;
static std::atomic<bool> moved; void mirror_moved() { moved = true; }
bool mirror_wanted() {
#ifdef __linux__
    const bool otherwise = true;
#else
    const bool otherwise = false;
#endif
    const char *e = getenv("TMX_MIRROR"), *shelf = getenv("TMX_SHELF"); return (e ? atoi(e) != 0 : otherwise) && !(shelf && atoi(shelf));      // never both: each asks which pages were written and forgets the answer, and with both a town had torn houses (Steam Deck, 26 December 2026)
}
void mirror_stop() { delete[] places; places = nullptr; room_ = {}; mirror_stats.places = 0; mirror_list_old(); }
void mirror_flip() { flips++; }
bool mirror_interest(Space s, u32 block) { if (!places) return false; const u16 p = place_of[s][block >> 4]; return p != kNone && places[p].count[block & 15]; }
bool mirror_has(Space s, u32 page) { if (!places) return false; const u16 p = place_of[s][page >> 8]; const u32 k = page & 255; return p != kNone && places[p].there[k >> 6] >> (k & 63) & 1; }
static void gone(Region& r, u32 k) {                                  // a page is no longer there
    if (!(r.there[k >> 6] >> (k & 63) & 1)) return; r.there[k >> 6] &= ~(1ull << (k & 63)); if (!--r.count[k >> 4]) mirror_list_old(); r.page[k].free_after = recording_number();
}
void mirror_written(Space s, u64 from, u64 to) {
    if (!places || from >= to) return; for (u64 q = from >> 12, e = std::min<u64>(((to - 1) >> 12) + 1, (u64)kRegions << 8); q < e;) {
        const u16 p = place_of[s][q >> 8]; if (p == kNone) { q = (q | 255) + 1; continue; } Region& r = places[p]; const u32 k = (u32)q & 255; q++;
        if (r.there[k >> 6] >> (k & 63) & 1) { gone(r, k); Page& x = r.page[k]; x.changes = std::min(x.changes + 1, 10u); x.until = flips + (15ull << x.changes); }      // half a second, a second, two ...
    }
}
static void give_back(u32 p) { Region& r = places[p]; for (u32 k = 0; k < kPages; k++) { gone(r, k); r.page[k].until = 0; r.page[k].changes = 0; } place_of[r.space][r.region] = kNone; r.taken = false; mirror_stats.places--; }
static u32 take_place(Space s, u32 region) {                          // next to its neighbours in memory if they are here, else in the middle of the largest gap
    u32 at = kNone; if (region && place_of[s][region - 1] != kNone) { const u32 p = place_of[s][region - 1] + 1u; if (p < kPlaces && !places[p].taken) at = p; } if (at == kNone && region + 1 < kRegions && place_of[s][region + 1] != kNone) { const u32 p = place_of[s][region + 1]; if (p && !places[p - 1].taken) at = p - 1; }
    if (at == kNone) { u32 best = 0; for (u32 p = 0; p < kPlaces;) { u32 e = p; while (e < kPlaces && !places[e].taken) e++; if (e - p > best) { best = e - p; at = p + best / 2; } p = e + 1; } }
    if (at == kNone) { u32 old = 0; for (u32 p = 1; p < kPlaces; p++) if (places[p].used < places[old].used) old = p; if (places[old].used + 120 > flips) return kNone; give_back(old); at = old; }      // the one that was not used for the longest time, if that is more than two seconds
    Region& r = places[at]; r.taken = true; r.space = s; r.region = region; place_of[s][region] = (u16)at; mirror_stats.places++; return at;
}
static bool copy_pages(const State& s, Region& r, u32 place, u32 a, u32 b) {      // what is missing of the pages a..b; all or nothing
    auto free = [&] { for (u32 k = a; k <= b; k++) if (!(r.there[k >> 6] >> (k & 63) & 1) && (r.page[k].until > flips || !is_done(r.page[k].free_after))) return false; return true; };
    const u32 from = r.region << 20; if (!free() || !mirror_watch(r.space, from + (a << 12), (b - a + 1) << 12) || !free()) return false;      // first watch, then copy: what is written meanwhile is noticed. The look may have found that pages of these are out of date
    for (u32 k = a; k <= b; k++) if (!(r.there[k >> 6] >> (k & 63) & 1)) {
        const u8* m = s.memory->at(r.space, from + (k << 12), 4096); if (!m) return false; memcpy(room_.data + ((u64)place << 20) + (k << 12), m, 4096); if (!second.empty()) memcpy(&second[((u64)place << 20) + (k << 12)], m, 4096); r.there[k >> 6] |= 1ull << (k & 63); if (!r.count[k >> 4]++) mirror_list_old(); mirror_stats.copied++;
    }
    return true;
}
static u64 bits(u32 a, u32 b) { return (b == 63 ? ~0ull : (1ull << (b + 1)) - 1) & ~0ull << a; }
static bool all_there(const Region& r, u32 a, u32 b) { for (u32 w = a >> 6; w <= b >> 6; w++) { const u64 m = bits(w == a >> 6 ? a & 63 : 0, w == b >> 6 ? b & 63 : 63); if ((r.there[w] & m) != m) return false; } return true; }
static bool find(const State& s, Space space, u32 offset, u32 bytes, u64& at) {
    // Only what lies in graphics memory, if TMX_MIRROR=2: that is where the shapes lie that never change. Main memory holds what the game makes anew for each picture, and between two looks at the record of written pages a piece there can be older than the game's (second game, 25 December: 2 of 20.8 million)
    static const bool local_only = [] { const char* e = getenv("TMX_MIRROR"); return e && atoi(e) == 2; }(); if (local_only && space != LOCAL) return false;
    const u32 end = offset + bytes - 1, first = offset >> 20, last = end >> 20; if (!bytes || end < offset || last >= kRegions) return false; u32 place = kNone;
    for (u32 q = first; q <= last; q++) {
        u32 p = place_of[space][q]; if (p == kNone && (p = take_place(space, q)) == kNone) return false; if (q == first) place = p; else if (p != place + (q - first)) return false; Region& r = places[p]; r.used = flips;
        const u32 a = q == first ? offset >> 12 & 255 : 0, b = q == last ? end >> 12 & 255 : 255; if (!all_there(r, a, b) && !copy_pages(s, r, p, a, b)) return false;
    }
    at = room_.offset + ((u64)place << 20) + (offset & 0xFFFFF); return true;
}
static void check(const State& s, const Geometry::Piece& x) {
    const u8 *m = s.memory->at(x.space, x.offset, x.bytes), *q = &second[x.shelf - room_.offset]; mirror_stats.checked++; if (!m || !memcmp(m, q, x.bytes)) return; u32 i = 0; while (i < x.bytes && m[i] == q[i]) i++; if (i == x.bytes) return; if (mirror_stats.wrong++ < 40) log("the mirror: %s memory %X, %X bytes: byte %X is %02X, the mirror has %02X", x.space == MAIN ? "main" : "graphics", x.offset, x.bytes, i, m[i], q[i]);
}
void mirror_draw(const State& s, Geometry& g) {
    static const bool wanted = mirror_wanted(); if (!wanted || g.pieces.empty() || g.vertex_bytes >= 16u << 20 || (g.as_shorts ? g.count / 2 : g.indices.size()) >= 4u << 20) return; const Room now = shelf_memory(); if (!now.buffer) return;
    if (now.buffer != room_.buffer || !places) { mirror_stop(); room_ = now; places = new Region[kPlaces]{}; memset(place_of, 0xFF, sizeof place_of); if (checking()) second.assign(kShelf, 0); }
    if (moved.exchange(false)) for (u32 p = 0; p < kPlaces; p++) if (places[p].taken && places[p].space == MAIN) give_back(p);
    mirror_look(); for (Geometry::Piece& x : g.pieces) if (!x.shelf) { u64 at; if (find(s, x.space, x.offset, x.bytes, at)) { x.shelf = at; mirror_stats.found++; if (checking() && !(mirror_stats.found % checking())) check(s, x); } else mirror_stats.left++; }
}
}
