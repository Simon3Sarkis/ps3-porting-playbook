// What makes the graphics thread fast and can be tested without the renderer: which constants a vertex program reads, and indices that are kept (Geometry::find).   speed_test SHADERS_FOLDER
#include "common.h"
#include <algorithm>
#include <filesystem>
#include <set>
#include <string>
static int bad, checks; static u32 found, indexed; static void need(bool ok, const std::string& what) { checks++; if (!ok && bad++ < 15) printf("WRONG %s\n", what.c_str()); }
// The GLSL says it: c[12], or c[(a0.x + 12) & 511] for places that are counted out
static void compare(const State& s, const std::string& name) {
    std::string g = translate_vertex(s).glsl; std::vector<Span> spans; vertex_constants(s, spans); std::set<u32> used; bool counted = false;
    for (size_t at = g.find("void program()"); (at = g.find("c[", at)) != g.npos; at += 2) { if (at && (isalnum((u8)g[at - 1]) || g[at - 1] == '_')) continue; if (isdigit((u8)g[at + 2])) used.insert((u32)atoi(&g[at + 2])); else counted = true; } found += (u32)used.size(); indexed += counted;
    auto sent = [&](u32 c) { return std::any_of(spans.begin(), spans.end(), [&](const Span& x) { return c >= x.from && c < x.to; }); }; u32 all = 0; for (size_t i = 0; i < spans.size(); i++) { all += spans[i].to - spans[i].from; need(spans[i].from < spans[i].to && spans[i].to <= 512 && (!i || spans[i - 1].to < spans[i].from), name + ": spans that are not in order"); }
    if (counted) { need(all == 512, name + ": counts places out, but gets only " + std::to_string(all)); return; } for (u32 c : used) need(sent(c), name + ": constant " + std::to_string(c) + " is missing"); if (used.empty()) return;
    if (all < 512) need(all <= used.size() * 4 + 64, name + ": " + std::to_string(all) + " are sent for " + std::to_string(used.size())); for (const Span& x : spans) if (all < 512 && spans.size() == 1) need(used.size() != 1 || x.to - x.from <= 512, name);
}
// Draws with random indices, each read afresh and with what was kept from the draws before: both must be the same
struct Kept { Geometry::Ready r; std::vector<u32> indices; }; static std::vector<Kept> shelf; static u32 hits; static bool look_up(Geometry::Ready& r) { for (Kept& k : shelf) if (k.r.key[0] == r.key[0] && k.r.key[1] == r.key[1]) { r = k.r; r.at = (u64)(&k - shelf.data()); hits++; return true; } return false; }
struct Flat : Memory { std::vector<u8> b[2]{ std::vector<u8>(0x40000), std::vector<u8>(0x40000) }; u8* at(Space s, u32 o, u32 n) override { return (u64)o + n <= b[s].size() ? &b[s][o] : nullptr; } bool read(Space s, u32 o, void* t, u32 n) override { u8* p = at(s, o, n); if (p) memcpy(t, p, n); else memset(t, 0, n); return p; } bool write(Space, u32, const void*, u32) override { return false; } };
static void draws() {
    static Flat f; static State s{}; s.memory = &f; u64 x = 77; auto next = [&](u32 most) { x ^= x << 13; x ^= x >> 7; x ^= x << 17; return (u32)((x * 0x2545F4914F6CDD1D) >> 33) % most; }; auto set = [&](u32 r, u32 v) { s.reg[r >> 2] = v; };
    for (u32 i = 0; i < 0x20000; i += 2) { u32 v = next(40) ? next(300) + 5 : 0xFFFF; for (auto& b : f.b) b[i] = (u8)(v >> 8), b[i + 1] = (u8)v; } u32 good = 0;
    for (u32 turn = 0; turn < 16000; turn++) {
        for (u32 a = 0; a < 16; a++) set(0x1740 + a * 4, next(4) ? 0 : (a % 2 ? 0x1832 : 0x1444) | next(3) << 16 & 0x30000); set(0x1740, 0x1832); u32 where = 0x20000 + next(4) * 0x40; for (u32 a = 0; a < 16; a++) set(0x1680 + a * 4, where + a * 4 + (next(5) ? 0 : 0x80000000u)); set(0x1FF0, 0xFFFF); set(0x1738, 0);
        set(0x173C, next(3) * 7); set(0x1DAC, next(2)); set(0x1DB0, next(3) ? 0xFFFF : 9); set(0x181C, next(5) * 32); set(0x1820, (next(4) ? 0x10 : 0) | (next(5) ? 0 : 1)); std::vector<Primitive> parts; u32 first = next(4) * 6; for (u32 k = 1 + next(3); k; k--) { u32 c = 6 + next(5) * 12; parts.push_back({ first, c }); first += c + (next(5) ? 0 : 6); }
        if (!(s(0x1820) >> 4)) for (auto& p : parts) p.first &= ~1u; u32 kind = 1 + next(10); static Geometry a, b; a.find = nullptr; b.find = look_up; bool x1 = geometry(s, kind, true, parts, {}, {}, a), x2 = geometry(s, kind, true, parts, {}, {}, b); if (x1 != x2) { need(false, "draw " + std::to_string(turn) + ": only one can be drawn"); continue; } if (!x1) continue; good++;
        const std::vector<u32>& got = b.ready ? shelf[b.got.at].indices : b.indices; bool pieces = a.pieces.size() == b.pieces.size(); for (size_t i = 0; pieces && i < a.pieces.size(); i++) pieces = a.pieces[i].offset == b.pieces[i].offset && a.pieces[i].bytes == b.pieces[i].bytes && a.pieces[i].space == b.pieces[i].space && a.pieces[i].to == b.pieces[i].to;
        need(got == a.indices && a.count == b.count && a.indexed == b.indexed && a.restart == b.restart && a.first_index == b.first_index && a.topology == b.topology && a.vertex_bytes == b.vertex_bytes && pieces && !memcmp(a.attribute, b.attribute, sizeof a.attribute), "draw " + std::to_string(turn) + " with kept indices, kind " + std::to_string(kind));
        need(!(b.keep && (s(0x1820) & 1)), "indices from main memory are not kept"); if (b.keep && !b.ready) { b.got.count = b.count; b.got.restart = b.restart; shelf.push_back({ b.got, b.indices }); }
        u32 on = 0; for (u32 i = 0; i < 16; i++) if (s(0x1740 + i * 4) >> 4 & 15) on |= 1u << i; u32 seen = 0; for (auto& p : a.pieces) { need(!(seen & p.attributes), "an attribute in two pieces"); seen |= p.attributes; for (u32 i = 0; i < 16; i++) if (p.attributes >> i & 1) { u32 w = s(0x1680 + i * 4); need((w >> 31 ? MAIN : LOCAL) == p.space && (s32)((w & 0x7FFFFFFF) - p.offset + p.to) == a.attribute[i][0], "an attribute belongs to another piece"); } } need(seen == on, "an attribute without a piece");
    }
    printf("%u draws, %u of them with kept indices\n", good, hits); need(good > 2000 && hits > 500, "too few cases");
}
int main(int n, char** a) {
    if (n < 2) return 2; draws(); u32 programs = 0, whole = 0; double share = 0;
    for (auto& e : std::filesystem::directory_iterator(a[1])) if (e.path().extension() == ".vp") {
        Bench b; auto d = read_file(e.path()); b.vertex(d.data(), d.size()); compare(*b.s, e.path().filename().string()); programs++; std::vector<Span> spans; vertex_constants(*b.s, spans); u32 all = 0; for (auto& x : spans) all += x.to - x.from; whole += all == 512; share += all / 512.0;
        for (u32 turn = 0; turn < 24; turn++) {                       // the same program with other constants, some of them counted out
            u64 x = 0x9E3779B97F4A7C15 * (programs * 100 + turn + 1); auto next = [&](u32 most) { x ^= x << 13; x ^= x >> 7; x ^= x << 17; return (u32)((x * 0x2545F4914F6CDD1D) >> 33) % most; }; State t = *b.s; for (u32 k = 0; k < 3; k++) { u32* w = t.program[(t(0x1EA0) + next(40)) & 511]; w[1] = (w[1] & ~(1023u << 12)) | next(512) << 12; if (turn % 4 == 3) w[3] ^= 2; } compare(t, e.path().filename().string() + " changed " + std::to_string(turn));
        }
    }
    need(found > 20000 && indexed > 50, "too few constants in the texts: " + std::to_string(found) + ", " + std::to_string(indexed) + " indexed"); printf("%u programs, %u read all, %.1f %% of the constants are sent; %d checks, %d wrong\n", programs, whole, 100 * share / std::max(programs, 1u), checks, bad); return bad != 0 || !programs;
}
