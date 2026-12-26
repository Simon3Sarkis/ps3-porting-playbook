// mirror.cpp alone: a game that writes, releases commands and draws at random, and a card that is behind. Nothing here needs a graphics card.
// Two promises: at every draw the mirror holds what memory holds, and nothing that the card still reads is written over.
#include "gpu.h"
#include "mirror.h"
#include "shelf.h"
#include <cstdio>
#include <cstring>
#include <random>
#include <set>
#include <vector>
namespace tmx::rt { void log(const char*, ...) {} }
using namespace tmx::rt::gpu;
static u8* base[2]; static std::set<std::pair<u32, u32>> dirty, loose /* written while commands were already in sight: what a draw sees of it is open until the next ones come */; static bool doubt; static u64 number = 1, done; static u32 looks, wrong, checks; static std::vector<u8> card; static u64 buffer_name = 5; static constexpr u64 kBefore = 1 << 20;      // the ring in front of it
#define CHECK(x, ...) do { checks++; if (!(x)) { if (++wrong < 9) { printf("WRONG (line %d): ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)
namespace tmx::rt::gpu {
Room shelf_memory() { return { (VkBuffer)buffer_name, kBefore, card.data() + kBefore }; } bool is_done(u64 n) { return n <= done; } u64 recording_number() { return number; }
static void tell(u32 s, u32 from, u32 to, bool all) { for (auto i = dirty.lower_bound({ s, from }); i != dirty.end() && i->first == s && i->second < to;) if (all || mirror_has((Space)s, i->second)) { const u32 p = i->second; i = dirty.erase(i); mirror_written((Space)s, (u64)p << 12, ((u64)p + 1) << 12); } else ++i; }
void mirror_look() { if (!doubt) return; doubt = false; looks++; loose.clear(); for (u32 s = 0; s < 2; s++) tell(s, 0, ~0u, false); }
bool mirror_watch(Space s, u32 offset, u32 bytes) { tell(s, offset >> 12, ((offset + bytes - 1) >> 12) + 1, true); return true; } void mirror_list_old() {}
}
struct Ram : Memory { u8* at(Space s, u32 o, u32 n) override { return (u64)o + n <= (s ? 0x20000000u : 0x0F900000u) ? base[s] + o : nullptr; } bool read(Space, u32, void*, u32) override { return false; } bool write(Space, u32, const void*, u32) override { return false; } } ram;
int main(int n, char** a) {
    _putenv("TMX_MIRROR=1"); card.resize(kBefore + kShelf); for (u32 s = 0; s < 2; s++) base[s] = (u8*)VirtualAlloc(nullptr, s ? 0x20000000 : 0x0F900000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    std::mt19937 r(n > 1 ? atoi(a[1]) : 1); static State state; state.memory = &ram; struct Used { u64 number; u64 at; std::vector<u8> bytes; }; std::vector<Used> used; u64 drawn = 0; u32 most = 0;
    auto place = [&](Space& s) { s = r() % 3 ? MAIN : LOCAL; const u32 regions = r() % 50 ? 12 : 200; u32 o = (r() % regions + (s ? 40 : 3)) << 20; return o + (r() % 6 ? r() % 0x8000 : 0xFC000 + r() % 0x4000); };      // most in a few megabytes, some over the border to the next, now and then somewhere else
    auto change = [&](Space s, u32 o, u32 k, bool told) { for (u32 i = 0; i < k; i++) base[s][o + i] = (u8)r(); if (told) for (u32 p = o >> 12; p <= (o + k - 1) >> 12; p++) dirty.insert({ s, p }); };
    for (u32 i = 0; i < 3000; i++) { Space s; u32 o = place(s); change(s, o & ~4095u, 4096, false); }
    for (u32 step = 0; step < 200000; step++) {
        const u32 k = r() % 1000;
        if (k < 20) { for (u32 w = 1 + r() % 4; w--;) { Space s; const u32 o = r() % 3 ? place(s) : (s = MAIN, (41u << 20) + r() % 0x3000); change(s, o, 1 + r() % 300, true); } doubt = true; }      // the game writes, some places again and again, and releases commands afterwards
        else if (k >= 980) { Space s; const u32 o = place(s), n = 1 + r() % 300; change(s, o, n, true); for (u32 p = o >> 12; p <= (o + n - 1) >> 12; p++) loose.insert({ s, p }); }
        else if (k < 40) { number++; } else if (k < 60) { if (done + 1 < number) { done += 1 + r() % (number - 1 - done); std::erase_if(used, [](const Used& u) { return u.number <= done; }); } }
        else if (k < 75) { mirror_flip(); } else if (k == 75 && !(r() % 40)) { for (u32 q = 0; q < 400; q++) { Space s; const u32 o = place(s); if (s == MAIN) change(MAIN, o, 64, false); } mirror_moved(); }      // another mapping: nobody tells which pages are new
        else if (k == 76 && !(r() % 10)) { done = number++; used.clear(); if (r() & 1) mirror_stop(); buffer_name++; for (u8& b : card) b = 0xEE; } else if (k == 77 && !(r() % 10)) for (u32 q = 0; q < 200; q++) mirror_flip();
        else {
            Geometry g{}; for (u32 q = 1 + r() % 3; q--;) { Space s; const u32 o = place(s), bytes = 1 + r() % (r() % 9 ? 3000 : 70000); g.pieces.push_back({ s, o, 0, bytes, 1u, 0 }); } mirror_draw(state, g); drawn += g.pieces.size();
            for (auto& p : g.pieces) if (p.shelf) { CHECK(p.shelf >= kBefore && p.shelf + p.bytes <= card.size() && !((p.shelf ^ p.offset) & 4095), "a place outside: %llX for %X", p.shelf, p.offset); { auto open = loose.lower_bound({ p.space, p.offset >> 12 }); CHECK((open != loose.end() && open->first == p.space && open->second <= (p.offset + p.bytes - 1) >> 12) || !memcmp(&card[p.shelf], base[p.space] + p.offset, p.bytes), "step %u: other bytes for %u:%X", step, p.space, p.offset); } if (r() % 8 == 0) used.push_back({ number, p.shelf, { &card[p.shelf], &card[p.shelf] + p.bytes } }); }
            if (step % 16 == 0) for (auto& u : used) CHECK(!memcmp(&card[u.at], u.bytes.data(), u.bytes.size()), "step %u: the card reads submission %llu, and its vertices were written over", step, u.number);
        }
        most = std::max<u32>(most, (u32)mirror_stats.places);
    }
    CHECK(mirror_stats.found + mirror_stats.left == drawn, "%llu and %llu of %llu", mirror_stats.found, mirror_stats.left, drawn); CHECK(mirror_stats.found * 10 > drawn * 3, "only %llu of %llu pieces were there", mirror_stats.found, drawn); CHECK(mirror_stats.left > 1000, "nothing was ever left out"); CHECK(most == 96, "at most %u places", most); CHECK(looks > 1000, "%u looks", looks);
    // a draw that is too large for the ring gets a buffer of its own: nothing of it may point into the mirror
    { mirror_stop(); dirty.clear(); done = number++; change(MAIN, 60u << 20, 64, true); doubt = true; auto ask = [&](size_t bytes, u32 indices, bool shorts) { Geometry g{}; g.pieces.push_back({ MAIN, 60u << 20, 0, 64, 1u, 0 }); g.vertex_bytes = bytes; if (shorts) { g.as_shorts = true; g.count = indices; } else g.indices.resize(indices); mirror_draw(state, g); return g.pieces[0].shelf != 0; };
      CHECK(ask(100, 3, false), "a small one"); CHECK(ask((16 << 20) - 1, 3, true), "just small enough"); CHECK(!ask(16 << 20, 3, true), "too many vertices"); CHECK(!ask(100, 4 << 20, false), "too many indices"); CHECK(!ask(100, 8 << 20, true), "too many indices of 16 bits"); }
    // a place that is written in every picture: it is tried again after longer and longer times only
    mirror_stop(); dirty.clear(); done = number++; const u64 before = mirror_stats.copied; for (u32 i = 0; i < 1000; i++) { change(MAIN, 50u << 20, 64, true); doubt = true; Geometry g{}; g.pieces.push_back({ MAIN, 50u << 20, 0, 64, 1u, 0 }); mirror_draw(state, g); CHECK(!g.pieces[0].shelf || !memcmp(&card[g.pieces[0].shelf], base[1] + (50u << 20), 64), "flip %u: other bytes", i); done = number++; mirror_flip(); } CHECK(mirror_stats.copied - before >= 4 && mirror_stats.copied - before <= 8, "a page that changes all the time was copied %llu times", mirror_stats.copied - before);
    printf("mirror: %u checks, %u wrong; %llu of %llu pieces were there, %llu pages copied, %u looks\n", checks, wrong, mirror_stats.found, drawn, mirror_stats.copied, looks); return wrong != 0;
}
