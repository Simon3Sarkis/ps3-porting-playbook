// See shelf.h. Two halves are filled one after the other; when both are full the older one is emptied, after the card has done all it has. What is written again and again is left to the ring.
#include "shelf.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>
namespace tmx::rt::gpu {
static constexpr u64 kHalf = kShelf / 2, kDraw = 8 << 20 /* so much is free when a draw begins; what does not fit goes over the ring */; static constexpr u32 kPlaces = 1 << 15;
static u64 flips; void shelf_flip() { if (!(++flips & 255)) still_forget(); }
struct Times { u64 until; u32 n; bool wait() const { return flips < until; } void changed() { n = std::min(n + 1, 10u); until = flips + (30ull << n); } };      // what was written again stays off the shelf for a second, the next time for two ...
struct Place { u64 key, stamp; u32 at, age; Times times; }; struct IndexPlace { u64 key[2], stamp; u32 at, age, low, high, count; bool restart; Times times; };      // at: from the beginning of the shelf. age: of its half
static Place* places; static IndexPlace* index_places; static u32 ages[2] = { 1, 1 }, half; static u64 head; static Room room_;
static u32 slot_of(u64 a, u64 b) { return (u32)((a * 0x9E3779B97F4A7C15ull ^ b * 0xC2B2AE3D27D4EB4Full) >> 40) & (kPlaces - 1); }
static bool there(u32 at, u32 age) { return age && ages[at >= kHalf] == age; }
bool shelf_wanted() { const char* e = getenv("TMX_SHELF"); return e && atoi(e); }
bool shelf_begin() {
    static const bool wanted = shelf_wanted(); if (!wanted) return false; Room now = shelf_memory(); if (!now.buffer) return false;
    if (now.buffer != room_.buffer || !places) { shelf_stop(); room_ = now; places = new Place[kPlaces]{}; index_places = new IndexPlace[kPlaces]{}; }
    if (head + kDraw > (half + 1) * kHalf) { half ^= 1; if (ages[half] > 1 || ages[half ^ 1] > 1 || half == 0) wait_done(submit()); ages[half]++; head = half * kHalf; statistics.shelves++; } return true;
}
void shelf_stop() { delete[] places; delete[] index_places; places = nullptr; index_places = nullptr; head = 0; half = 0; ages[0]++; ages[1]++; room_ = {}; }
static bool put(u32 like, u64 bytes, u32& at) { u64 a = (head + 15 & ~15ull) + (like & 15); if (a + bytes + 16 > (half + 1) * kHalf) return false; at = (u32)a; head = a + bytes; statistics.shelved += bytes; return true; }     // the same place within 16 bytes; shaders may read whole words beyond the end
bool shelf_find(Geometry::Ready& r) {
    IndexPlace& p = index_places[slot_of(r.key[0], r.key[1])]; u32 offset = (u32)(r.key[0] >> 32), bytes = (u32)r.key[0] * (r.key[1] >> 7 & 1 ? 2 : 4); if (p.key[0] != r.key[0] || p.key[1] != r.key[1] || !there(p.at, p.age) || !still(offset, bytes, p.stamp)) return false;
    r.low = p.low; r.high = p.high; r.count = p.count; r.restart = p.restart; r.at = room_.offset + p.at; return true;
}
void shelf_draw(const State& s, Geometry& g) {
    if (g.keep && !g.ready) {
        Geometry::Ready& r = g.got; IndexPlace& p = index_places[slot_of(r.key[0], r.key[1])]; u32 offset = (u32)(r.key[0] >> 32), bytes = (u32)r.key[0] * (r.key[1] >> 7 & 1 ? 2 : 4), at; bool same = p.key[0] == r.key[0] && p.key[1] == r.key[1]; u64 size = g.indices.size() * 4;
        if (!same) p = {}; else if (there(p.at, p.age)) { p.age = 0; p.times.changed(); }
        if (!p.times.wait() && size && still(offset, bytes, memory_clock()) && put(0, size, at)) { memcpy(room_.data + at, g.indices.data(), size); p = { { r.key[0], r.key[1] }, memory_clock(), at, ages[half], r.low, r.high, (u32)g.indices.size(), g.restart, p.times }; r.at = room_.offset + at; g.ready = true; }
    }
    for (Geometry::Piece& x : g.pieces) if (x.space == LOCAL) {
        u64 key = (u64)x.offset << 32 | x.bytes; Place& p = places[slot_of(key, 0)]; bool same = p.key == key; if (same && there(p.at, p.age) && still(x.offset, x.bytes, p.stamp)) { x.shelf = room_.offset + p.at; continue; }
        if (!same) { p = {}; p.key = key; } else if (there(p.at, p.age)) { p.age = 0; p.times.changed(); } if (p.times.wait()) continue; u32 at; const u8* m = s.memory->at(LOCAL, x.offset, x.bytes); if (!m || !still(x.offset, x.bytes, memory_clock()) || !put(x.offset, x.bytes, at)) continue;
        memcpy(room_.data + at, m, x.bytes); p.stamp = memory_clock(); p.at = at; p.age = ages[half]; x.shelf = room_.offset + at;
    }
}
}
