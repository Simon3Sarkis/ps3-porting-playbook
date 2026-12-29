// See moves.h
#include "moves.h"
#include "photo_hooks.h"
#include "upscale.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <intrin.h>
namespace tmx::rt { void log(const char* format, ...); }
namespace tmx::rt::gpu {
MoveMark move_mark; bool moves_on = [] { const char* e = getenv("TMX_MOVES"); return e && *e == '1'; }();
float moves_lens[4][4]; bool moves_seen; u32 moves_part;
namespace {
struct Row { float x[4]; };
struct Drawn { u64 key; u32 slots, count, camera, again; u64 loose = 0; u32 part = 0; };            // key: program, vertices, indices. slots: where its constants begin in `slots` and `values`. camera: which of the cameras; ~0: none, its matrix has the camera in it
struct Picture { std::vector<Drawn> draws; std::vector<Stream> streams; std::vector<std::pair<u64, u32>> loose; std::vector<u16> slots; std::vector<Row> values; std::vector<Again> again; struct View { float m[4][4]; u32 seen; }; std::vector<View> views; std::vector<std::pair<u64, u32>> order; bool ordered;
    void clear() { draws.clear(); streams.clear(); loose.clear(); slots.clear(); values.clear(); again.clear(); views.clear(); order.clear(); ordered = false; }
    int scene() const { int k = -1; for (u32 i = 0; i < views.size(); i++) if (k < 0 || views[i].seen > views[k].seen) k = (int)i; return k; } } pictures[2];
u32 now_; u64 group[8]; bool drew = true; std::vector<Moved> found; struct { u64 pictures, draws, still, moved, fresh, noting, finding, bodies, hands; } count;
// A thing is looked for among all of its kind (a crowd of the same figures: each with every other one, all bones). The sum of a comparison only grows, so it is given up as soon as it is no better than the best so far: the same thing is found. Without that a fight cost 14 ms in every picture
// (issue 3 of a player with DLSS, 29 December 2026). TMX_MOVES_CHECK=1: each search is done to the end as well, and it is counted how often something else came out
const bool to_the_end = [] { const char* e = getenv("TMX_MOVES_CHECK"); return e && *e == '1'; }(); u64 searched, otherwise;
u64 mix(u64 h, u64 x) { h = (h ^ x) * 0x9E3779B97F4A7C15ull; return h ^ h >> 29; }
bool inverse(const float (&f)[4][4], double (&to)[4][4]) {            // Gauss, with the largest of a column first
    double a[4][8]; for (int i = 0; i < 4; i++) for (int k = 0; k < 8; k++) a[i][k] = k < 4 ? f[i][k] : k - 4 == i;
    for (int c = 0; c < 4; c++) { int p = c; for (int i = c + 1; i < 4; i++) if (std::fabs(a[i][c]) > std::fabs(a[p][c])) p = i; if (std::fabs(a[p][c]) < 1e-30) return false; if (p != c) std::swap(a[p], a[c]); const double d = 1 / a[c][c]; for (double& x : a[c]) x *= d; for (int i = 0; i < 4; i++) if (i != c) { const double m = a[i][c]; for (int k = 0; k < 8; k++) a[i][k] -= m * a[c][k]; } }
    for (int i = 0; i < 4; i++) for (int k = 0; k < 4; k++) to[i][k] = a[i][k + 4]; return true;
}
// ---- games with one matrix from the thing to the screen (MoveMark::product). The last eight rows of a draw are its own matrix and that product
void note_product(const State& s, const VertexPlace& place, u64 program, u32 attributes, bool indexed, std::span<const Primitive> parts, const Again& again, const VertexBlock& block) {
    const u32 m = move_mark.product, own = move_mark.own; if (!(place.fixed[m >> 6] >> (m & 63) & 15)) return; const u64 since = __rdtsc(); count.draws++; Picture& p = pictures[now_]; const Row* c = (const Row*)s.constants;
    u64 key = mix(program, indexed ? (u64)s(0x181C) << 32 | s(0x1820) : 1), loose = key; for (u32 a = attributes; a; a &= a - 1) { const u32 k = (u32)std::countr_zero(a); key = mix(key, (u64)s(0x1680 + k * 4) << 32 | s(0x1740 + k * 4)); loose = mix(loose, s(0x1740 + k * 4)); } key = mix(key, s(0x1738)); for (const Primitive& x : parts) key = mix(key, (u64)x.first << 32 | x.count), loose = mix(loose, (u64)x.first << 32 | x.count);
    Drawn d{ key, (u32)p.slots.size(), 0, ~0u, (u32)p.again.size(), loose, moves_part }; auto put = [&](u32 k) { p.slots.push_back((u16)k); p.values.push_back(c[k]); d.count++; };
    for (u32 i = 0; i < 8; i++) for (u64 bits = place.fixed[i]; bits; bits &= bits - 1) { const u32 k = i * 64 + (u32)std::countr_zero(bits); if (k - m >= 4 && k - own >= 4) put(k); } for (u32 k = 0; k < 4; k++) put(own + k); for (u32 k = 0; k < 4; k++) put(m + k);
    bool plain = true; for (int i = 0; i < 16; i++) plain &= c[own + (u32)i / 4].x[i & 3] == (i % 5 ? 0.f : 1.f); if (plain) { u32 i = 0; for (; i < p.views.size() && memcmp(p.views[i].m, c + m, 64); i++) {} if (i == p.views.size()) { p.views.push_back({}); memcpy(p.views[i].m, c + m, 64); } p.views[i].seen++; }
    Stream t; memcpy(t.attribute, block.attribute, sizeof t.attribute); memcpy(t.current, block.current, sizeof t.current); t.first = block.first_index; t.base = again.indexed ? again.base : 0; p.streams.push_back(t); p.draws.push_back(d); p.again.push_back(again); count.noting += __rdtsc() - since;
}
bool seen_by(const float (&view)[4][4], const Row* own, const Row* product, int parts = 11) {      // is this product made with this camera? The depth may be cut another way (the sky)
    for (int k = 0; k < 4; k++) { __m128 x = _mm_setzero_ps(), size = _mm_setzero_ps(); for (int j = 0; j < 4; j++) { const __m128 y = _mm_mul_ps(_mm_set1_ps(own[k].x[j]), _mm_loadu_ps(view[j])); x = _mm_add_ps(x, y); size = _mm_add_ps(size, _mm_andnot_ps(_mm_set1_ps(-0.f), y)); }
        const __m128 e = _mm_andnot_ps(_mm_set1_ps(-0.f), _mm_sub_ps(x, _mm_loadu_ps(product[k].x))); if (_mm_movemask_ps(_mm_cmpgt_ps(e, _mm_add_ps(_mm_mul_ps(size, _mm_set1_ps(1e-3f)), _mm_set1_ps(1e-3f)))) & parts) return false; } return true;
}
bool camera_of(const Picture& p, float (&to)[4][4]) {                 // as the constants stand: [axis][part]
    if (const int k = p.scene(); k >= 0) { memcpy(to, p.views[k].m, 64); return true; }
    // nothing lies in the world as it is: the camera of a thing with a matrix of its own, the one that most of the others agree with
    u32 most = 0; const u32 n = (u32)p.draws.size(), pace = std::max(1u, n / 12); for (u32 t = 0; t < n; t += pace) {
        const Drawn& d = p.draws[t]; const Row* v = p.values.data() + d.slots + d.count - 8; double back[4][4]; float own[4][4], view[4][4]; memcpy(own, v, 64); if (!inverse(own, back)) continue; for (int i = 0; i < 4; i++) for (int r = 0; r < 4; r++) { double x = 0; for (int j = 0; j < 4; j++) x += back[i][j] * v[4 + j].x[r]; view[i][r] = (float)x; }
        u32 agree = 0; for (const Drawn& o : p.draws) { const Row* w = p.values.data() + o.slots + o.count - 8; agree += seen_by(view, w, w + 4, 15); } if (agree > most) { most = agree; memcpy(to, view, 64); } } return most != 0;
}
void found_product(MoveCamera& camera) {
    const u64 since = __rdtsc(); Picture &p = pictures[now_], &q = pictures[now_ ^ 1]; float now[4][4], was[4][4]; const bool a = camera_of(p, now), b = camera_of(q, was); camera.both = a && b; if (!a) return; for (int i = 0; i < 4; i++) for (int k = 0; k < 4; k++) { camera.now[k][i] = now[i][k]; camera.was[k][i] = b ? was[i][k] : now[i][k]; }
    static std::vector<bool> taken; taken.assign(q.draws.size(), false); u32 next = 0; if (!q.ordered) { q.ordered = true; for (u32 i = 0; i < q.draws.size(); i++) { q.order.push_back({ q.draws[i].key, i }); q.loose.push_back({ q.draws[i].loose, i }); } std::sort(q.order.begin(), q.order.end()); std::sort(q.loose.begin(), q.loose.end()); }
    for (const Drawn& d : p.draws) {
        const Row* v = p.values.data() + d.slots; const u32 n = d.count - 4; const bool world = seen_by(now, v + n - 4, v + n); u32 best = ~0u; float least = 1e30f;
        auto look = [&](u32 i) { const Drawn& o = q.draws[i]; if (taken[i] || o.count != d.count || o.part != d.part) return; const Row* w = q.values.data() + o.slots; float sum = 0; for (u32 k = 0; k < n; k++) if (memcmp(v[k].x, w[k].x, 16)) { const __m128 e = _mm_sub_ps(_mm_loadu_ps(v[k].x), _mm_loadu_ps(w[k].x)); sum += _mm_cvtss_f32(_mm_dp_ps(e, e, 0xF1)) + 1e-20f; if (sum >= least) return; } if (sum < least && !memcmp(q.slots.data() + o.slots, p.slots.data() + d.slots, d.count * 2)) { least = sum; best = i; } };
        auto among = [&](const std::vector<std::pair<u64, u32>>& all, u64 key) { for (auto i = std::lower_bound(all.begin(), all.end(), std::pair<u64, u32>{ key, 0 }); i != all.end() && i->first == key && least > 0; ++i) look(i->second); };
        if (next < q.draws.size() && q.draws[next].key == d.key) look(next); if (least > 0) among(q.order, d.key); const bool body = best == ~0u; if (body) among(q.loose, d.loose);
        if (best == ~0u) { count.fresh++; if (!world) found.push_back({ d.again, 0, 0, 0, ~0u, d.part }); continue; }      // in the player's hands: it stands still on the screen
        taken[best] = true; next = best + 1; const Drawn& o = q.draws[best]; if (world && !body && least == 0) { count.still++; continue; } count.moved++; count.bodies += body; count.hands += !world; found.push_back({ d.again, o.slots, o.slots, o.count, o.again, d.part });
    }
    count.finding += __rdtsc() - since;
}
}
bool moves_lens_of(const MoveCamera& c, const float (&k)[8], float& near_, float& far_, float& angle) {
    const float *y = c.now[1], *z = c.now[2], *w = c.now[3]; const double ww = (double)w[0] * w[0] + (double)w[1] * w[1] + (double)w[2] * w[2], yy = (double)y[0] * y[0] + (double)y[1] * y[1] + (double)y[2] * y[2]; if (ww < 1e-9 || yy < 1e-9) return false;
    const double A = ((double)z[0] * w[0] + (double)z[1] * w[1] + (double)z[2] * w[2]) / ww, B = z[3] - A * w[3], n = k[2] * A + k[6], f = n - 1; if (std::fabs(n) < 1e-9 || std::fabs(f) < 1e-9 || B == 0) return false; const float a = (float)std::fabs(k[2] * B / n), b = (float)std::fabs(k[2] * B / f); near_ = std::min(a, b); far_ = std::max(a, b); angle = (float)(2 * std::atan(std::sqrt(ww / yy))); return true;
}
const Stream& moves_stream(u32 i, bool before) { return pictures[now_ ^ (u32)before].streams[i]; }
void moves_constants(u32 from, u32 n) {
    const u32 low = std::max(from, move_mark.world), high = std::min(from + n, 512u); if (low >= high) return; if (drew) { memset(group, 0, sizeof group); drew = false; } for (u32 c = low; c < high; c++) group[c >> 6] |= 1ull << (c & 63);
}
void moves_note(const State& s, const VertexPlace& place, u64 program, u32 attributes, bool indexed, std::span<const Primitive> parts, const Again& again, const VertexBlock& block) {
    if (move_mark.product) return note_product(s, place, program, attributes, indexed, parts, again, block);
    const u64 since = __rdtsc(); drew = true; count.draws++; Picture& p = pictures[now_]; const u32 m = move_mark.camera;
    u64 key = mix(program, indexed ? (u64)s(0x181C) << 32 | s(0x1820) : 1); for (u32 a = attributes; a; a &= a - 1) { const u32 k = (u32)std::countr_zero(a); key = mix(key, (u64)s(0x1680 + k * 4) << 32 | s(0x1740 + k * 4)); } key = mix(key, s(0x1738)); for (const Primitive& x : parts) key = mix(key, (u64)x.first << 32 | x.count);
    Drawn d{ key, (u32)p.slots.size(), 0, ~0u, (u32)p.again.size() }; const Row* c = (const Row*)s.constants;
    if (place.fixed[m >> 6] >> (m & 63) & 15) { u32 i = 0; for (; i < p.views.size() && memcmp(p.views[i].m, c + m, 64); i++) {} if (i == p.views.size()) { p.views.push_back({}); memcpy(p.views[i].m, c + m, 64); } p.views[i].seen++; d.camera = i; }
    for (u32 i = 0; i < 8; i++) { u64 bits = place.fixed[i] | (place.indexed ? group[i] : 0); if (i == m >> 6) bits &= ~(15ull << (m & 63)); for (; bits; bits &= bits - 1) { const u32 k = i * 64 + (u32)std::countr_zero(bits); p.slots.push_back((u16)k); p.values.push_back(c[k]); d.count++; } }
    if (!moves_seen && place.fixed[move_mark.lens >> 6] >> (move_mark.lens & 63) & 1) { memcpy(moves_lens, c + move_mark.lens, 64); moves_seen = true; }
    p.draws.push_back(d); p.again.push_back(again); count.noting += __rdtsc() - since;
}
const std::vector<Moved>& moves_found(MoveCamera& camera) {
    const u64 since = __rdtsc(); found.clear(); if (move_mark.product) { found_product(camera); return found; } Picture &p = pictures[now_], &q = pictures[now_ ^ 1]; const int a = p.scene(), b = q.scene(); camera.both = a >= 0 && b >= 0; if (a >= 0) memcpy(camera.now, p.views[a].m, 64); if (b >= 0) memcpy(camera.was, q.views[b].m, 64); double back[4][4]; float turn[4][4]; if (!camera.both || !inverse(camera.now, back)) { camera.both = false; return found; }
    for (int i = 0; i < 4; i++) for (int k = 0; k < 4; k++) { double x = 0; for (int j = 0; j < 4; j++) x += (double)camera.was[i][j] * back[j][k]; turn[i][k] = (float)x; }      // a matrix of a still thing, now -> then: rows are dotted with the point
    static std::vector<bool> taken; taken.assign(q.draws.size(), false); u32 next = 0; const u32 both = move_mark.both;
    for (const Drawn& d : p.draws) {
        const Row* v = p.values.data() + d.slots; const u16* s = p.slots.data() + d.slots; u32 at = d.count; if (d.camera == ~0u) for (u32 k = 0; k + 3 < d.count; k++) if (s[k] == both && s[k + 3] == both + 3) { at = k; break; }
        Row then[4]; if (at < d.count) for (int i = 0; i < 4; i++) { __m128 x = _mm_setzero_ps(); for (int j = 0; j < 4; j++) x = _mm_add_ps(x, _mm_mul_ps(_mm_set1_ps(turn[i][j]), _mm_loadu_ps(v[at + j].x))); _mm_storeu_ps(then[i].x, x); }
        auto apart = [&](const Drawn& o, float enough) {                             // how far from "it stood still"; 0: it did. enough: from there on it does not matter any more
            if (o.key != d.key || o.count != d.count || (o.camera == ~0u) != (d.camera == ~0u)) return -1.f; const Row* w = q.values.data() + o.slots; float sum = 0; if (d.camera != ~0u && ((int)d.camera != a || (int)o.camera != b)) sum = 1e-3f;
            for (u32 k = 0; k < d.count; k++) { const bool turned = k >= at && k < at + 4; const float* x = turned ? then[k - at].x : v[k].x; if (!turned && !memcmp(x, w[k].x, 16)) continue; const __m128 e = _mm_sub_ps(_mm_loadu_ps(x), _mm_loadu_ps(w[k].x)); const float f = _mm_cvtss_f32(_mm_dp_ps(e, e, 0xF1)); if (turned) { const __m128 y = _mm_loadu_ps(x); if (f <= 1e-9f * _mm_cvtss_f32(_mm_dp_ps(y, y, 0xF1)) + 1e-10f) continue; } sum += f + 1e-20f; if (sum >= enough) return sum; } return memcmp(q.slots.data() + o.slots, s, d.count * 2) ? -1.f : sum; };      // the same constants? Asked last: few get this far
        u32 best = ~0u; float least = 1e30f; auto look = [&](u32 i) { if (taken[i]) return; const float f = apart(q.draws[i], least); if (f >= 0 && f < least) { least = f; best = i; } };
        if (next < q.draws.size()) look(next); if (least > 0) { if (!q.ordered) { q.ordered = true; for (u32 i = 0; i < q.draws.size(); i++) q.order.push_back({ q.draws[i].key, i }); std::sort(q.order.begin(), q.order.end()); } for (auto i = std::lower_bound(q.order.begin(), q.order.end(), std::pair<u64, u32>{ d.key, 0 }); i != q.order.end() && i->first == d.key && least > 0; ++i) look(i->second); }
        if (to_the_end) [[unlikely]] { u32 other = ~0u; float l = 1e30f; auto whole = [&](u32 i) { if (taken[i]) return; const float f = apart(q.draws[i], 1e38f); if (f >= 0 && f < l) { l = f; other = i; } }; if (next < q.draws.size()) whole(next); if (l > 0) for (u32 i = 0; i < q.order.size() && l > 0; i++) if (q.order[i].first == d.key) whole(q.order[i].second);
            searched++; otherwise += other != best; if (searched % 100000 == 0) log("moves: %llu searches done to the end too, %llu of them found something else", (unsigned long long)searched, (unsigned long long)otherwise); }
        if (best == ~0u) { count.fresh++; continue; } taken[best] = true; next = best + 1; if (least == 0) { count.still++; continue; } count.moved++; const Drawn& o = q.draws[best]; found.push_back({ d.again, o.slots, o.slots, o.count });
        if (o.camera != ~0u) { const u32 to = (u32)q.slots.size(); for (u32 k = 0; k < o.count; k++) { q.slots.push_back(q.slots[o.slots + k]); const Row r = q.values[o.slots + k]; q.values.push_back(r); } for (u32 k = 0; k < 4; k++) { q.slots.push_back((u16)(move_mark.camera + k)); Row r; memcpy(r.x, q.views[o.camera].m[k], 16); q.values.push_back(r); } found.back() = { d.again, to, to, o.count + 4 }; }
    }
    count.finding += __rdtsc() - since; return found;
}
bool moves_inverse(const float (&f)[4][4], double (&to)[4][4]) { return inverse(f, to); }
const Again& moves_again(u32 i) { return pictures[now_].again[i]; } const u16* moves_slots() { return pictures[now_ ^ 1].slots.data(); } const float (*moves_values())[4] { return (const float (*)[4])pictures[now_ ^ 1].values.data(); }
void moves_picture() {
    static const bool always = moves_on; const bool wanted = always || ((scene_two_samples || scene_marked) && (upscale::now().maker != upscale::OFF || photo::hooks.load())); if (!moves_on && !wanted) return; if (moves_on != wanted) { moves_on = wanted; for (Picture& p : pictures) p.clear(); return; } if (!pictures[now_].draws.empty() && ++count.pictures == 300) { const double n = 300; log("moves: %.0f draws of the scene a picture, %.0f still, %.1f move, %.1f new, %.1f bodies, %.1f in the hands; %zu cameras; %.3f million ticks to note them, %.3f to compare", count.draws / n, count.still / n, count.moved / n, count.fresh / n, count.bodies / n, count.hands / n, pictures[now_].views.size(), count.noting / n / 1e6, count.finding / n / 1e6); count = {}; }
    now_ ^= 1; pictures[now_].clear(); moves_seen = false; moves_part = 0; drew = true; memset(group, 0, sizeof group);
}
}
