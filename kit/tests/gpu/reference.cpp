#include "reference.h"
#include <algorithm>
#include <bit>
#include <cstring>
namespace tmx::rt::gpu::reference {
using s64 = int64_t;
// ---- numbers with a range
static constexpr double kInf = INFINITY, kUlp = 0x1p-23, kTiny = 1.2e-38, kFixedTop = 2047 / 1024.;   // small numbers may be flushed to 0
Num anything() { return { -kInf, kInf }; }
Num exact(double x) { return std::isfinite(x) ? Num{ x, x } : anything(); }
Num hull(Num a, Num b) { return { std::min(a.lo, b.lo), std::max(a.hi, b.hi) }; }
Num around(double x, double e) { return { x - e, x + e }; }
static thread_local u32 doubt_bits;
static void doubt(u32 d) { doubt_bits |= d; }
static double big(Num a) { return std::max(fabs(a.lo), fabs(a.hi)); }
static Num checked(Num a) { if (!(a.lo <= a.hi) || big(a) > 3.4e38) { if (a.lo == a.lo && std::isfinite(big(a))) doubt(TOO_LARGE); return anything(); } return a; }
static Num wide(Num a, double error) { return checked({ a.lo - error, a.hi + error }); }
static bool is_float(double x) { return (double)(float)x == x && (x == 0 || fabs(x) > kTiny); }
static Num add(Num a, Num b) { if (!a.known() || !b.known()) return anything(); Num r{ a.lo + b.lo, a.hi + b.hi }; if (a.point() && b.point() && is_float(r.lo) && r.lo - a.lo == b.lo) return r; return wide(r, (big(a) + big(b)) * kUlp + kTiny); }   // error by the larger operands: the order of sums is free
static Num neg(Num a) { return { -a.hi, -a.lo }; }
static Num absolute(Num a) { return a.lo >= 0 ? a : a.hi <= 0 ? neg(a) : Num{ 0, big(a) }; }
static Num mul(Num a, Num b) {
    if ((a.point() && a.lo == 0 && b.known()) || (b.point() && b.lo == 0 && a.known())) return { 0, 0 }; if (!a.known() || !b.known()) return anything();
    double p[4] = { a.lo * b.lo, a.lo * b.hi, a.hi * b.lo, a.hi * b.hi }; Num r{ *std::min_element(p, p + 4), *std::max_element(p, p + 4) }; if (a.point() && b.point() && is_float(r.lo)) return r; return wide(r, big(r) * kUlp + kTiny);
}
static Num smaller(Num a, Num b) { return { std::min(a.lo, b.lo), std::min(a.hi, b.hi) }; }
static Num larger(Num a, Num b) { return { std::max(a.lo, b.lo), std::max(a.hi, b.hi) }; }
static Num clamp(Num a, double lo, double hi) { return { std::clamp(a.lo, lo, hi), std::clamp(a.hi, lo, hi) }; }   // also `anything`: a clamped value is always in range (NaN: becomes a number too, see the notes)
static Num rcp(Num a) { if (!a.known()) return anything(); if (a.has(0) || fabs(a.lo) < 1e-37 || fabs(a.hi) < 1e-37) { doubt(DIVIDE_BY_0); return anything(); } Num r{ 1 / a.hi, 1 / a.lo }; if (a.point() && is_float(r.lo) && std::frexp(fabs(a.lo), std::array<int, 1>{}.data()) == 0.5) return r; return wide(r, big(r) * 3 * kUlp); }
static Num divide(Num a, Num b) { if (a.point() && a.lo == 0 && b.known() && !b.has(0)) return { 0, 0 }; Num r = mul(a, rcp(b)); return a.point() && b.point() && r.known() ? around(a.lo / b.lo, fabs(a.lo / b.lo) * 4 * kUlp + kTiny) : r; }
static Num root(Num a) { if (!a.known()) return anything(); if (a.lo < 0) { if (a.hi < 0) { doubt(ROOT_OF_NEGATIVE); return anything(); } a.lo = 0; } Num r{ sqrt(a.lo), sqrt(a.hi) }; return { r.lo - r.lo * 4 * kUlp, r.hi + r.hi * 4 * kUlp }; }
static Num rsq(Num a) { if (!a.known()) return anything(); if (a.lo < 0) { doubt(ROOT_OF_NEGATIVE); return anything(); } if (a.lo < 1e-37) { doubt(ROOT_OF_0); return anything(); } Num r{ 1 / sqrt(a.hi), 1 / sqrt(a.lo) }; return wide(r, r.hi * 4 * kUlp); }
static Num exp2n(Num a) { if (!a.known()) return a.hi < -140 ? Num{ 0, 1e-37 } : anything(); if (a.hi > 128) { doubt(TOO_LARGE); return anything(); } Num r{ exp2(a.lo), exp2(a.hi) }; return checked({ r.lo * (1 - (4 + 2 * big(a)) * kUlp) - kTiny, r.hi * (1 + (4 + 2 * big(a)) * kUlp) + kTiny }); }   // near 2^128 the allowed error reaches infinity
static Num log2n(Num a) { if (!a.known()) return anything(); if (a.lo < 1e-37) { doubt(LOG_OF_0); return anything(); } Num r{ log2(a.lo), log2(a.hi) }; return wide(r, 0x1p-20 + big(r) * 4 * kUlp); }
static Num power(Num a, Num b) { return exp2n(mul(log2n(a), b)); }
static Num floorn(Num a) { return a.known() ? Num{ floor(a.lo), floor(a.hi) } : anything(); }
static Num fraction(Num a) { if (!a.known()) return anything(); double f = floor(a.lo); if (floor(a.hi) != f) return { 0, 1 }; if (a.point()) return is_float(a.lo - f) ? exact(a.lo - f) : around(a.lo - f, kUlp); return { std::max(0., a.lo - f - kUlp * fabs(a.lo)), std::min(1., a.hi - f + kUlp * fabs(a.hi)) }; }
static Num sine(Num a, double turn) {                                 // sin(a + turn)
    if (!a.known()) return anything(); if (a.hi - a.lo > 6) return { -1.0005, 1.0005 }; double lo = a.lo + turn, hi = a.hi + turn, pi = 3.14159265358979323846; Num r{ std::min(sin(lo), sin(hi)), std::max(sin(lo), sin(hi)) };
    if (floor((hi - pi / 2) / (2 * pi)) != floor((lo - pi / 2) / (2 * pi))) r.hi = 1; if (floor((hi + pi / 2) / (2 * pi)) != floor((lo + pi / 2) / (2 * pi))) r.lo = -1; return wide(r, 0x1p-11 + big(a) * 0x1p-21);   // the precision Vulkan promises
}
static Num dot(const Num* a, const Num* b, u32 n) { Num r = mul(a[0], b[0]); double size = big(r); bool all = true; for (u32 i = 0; i < n; i++) all &= a[i].known() && b[i].known(); if (!all) return anything(); bool points = true; double s = 0; Num q{ 0, 0 };
    for (u32 i = 0; i < n; i++) { Num p = mul(a[i], b[i]); points &= p.point(); s += p.lo; q.lo += p.lo; q.hi += p.hi; if (i) size += big(p); } if (points && is_float(s) && size < 1e6 && s * 256 == floor(s * 256)) return { s, s }; return wide(q, size * 3 * kUlp + kTiny); }   // small whole numbers have no rounding in any order
enum Tri : u8 { NO, YES, MAYBE };
static Tri test(Num v, u32 c) {                                       // bits of c: 1 less than 0, 2 equal, 4 greater
    if (c == 0) return NO; if (c == 7) return YES; if (!v.known()) return MAYBE; u32 can = (v.lo < 0 ? 1 : 0) | (v.has(0) ? 2 : 0) | (v.hi > 0 ? 4 : 0); return (can & c) == can ? YES : can & c ? MAYBE : NO;
}
static Num compare(Num a, Num b, u32 c) {                             // 1 or 0
    if (a.known() && b.known()) { if (a.point() && b.point()) return exact(((a.lo < b.lo) && c & 1) || ((a.lo == b.lo) && c & 2) || ((a.lo > b.lo) && c & 4)); Tri t = test({ a.lo - b.hi, a.hi - b.lo }, c); return t == YES ? Num{ 1, 1 } : t == NO ? Num{ 0, 0 } : Num{ 0, 1 }; } return { 0, 1 };
}
static float bits_float(u32 x) { return std::bit_cast<float>(x); }
static u32 float_bits(double x) { return std::bit_cast<u32>((float)x); }
static double half_value(u32 h) { u32 e = h >> 10 & 31, m = h & 1023; double v = e == 31 ? (m ? NAN : kInf) : e ? ldexp(1024 + m, e - 25) : ldexp(m, -24); return h & 0x8000 ? -v : v; }
static double half_step(double x) { x = fabs(x); if (x < 0x1p-14) return 0x1p-24; int e; frexp(x, &e); return ldexp(1, e - 11); }
static u32 half_bits(double x) { u32 s = std::signbit(x) ? 0x8000 : 0; x = fabs(x); if (x >= 65520) return s | 0x7C00; double k = half_step(x), r = nearbyint(x / k) * k; if (r < 0x1p-14) return s | (u32)(r * 0x1p24); int e; frexp(r, &e); return s | (u32)((e + 14) << 10) | ((u32)ldexp(r, 11 - e) & 1023); }
static bool is_half(double x) { return fabs(x) <= 65504 && half_value(half_bits(x)) == x; }
static Num to_half(Num a) { if (!a.known()) return a; if (big(a) > 65504) { doubt(HALF_TOO_LARGE); return anything(); } if (a.point() && is_half(a.lo)) return a; return { a.lo - half_step(a.lo), a.hi + half_step(a.hi) }; }   // rounded to nearest, cut off, or not rounded at all: a translator may choose

// ---- a register's 32 bits: a float, two halves or four bytes, whatever was written last
struct Cell { enum Kind : u8 { FULL, HALVES, BYTES } kind = FULL; bool written = false; Num n[4]; };
static Num full_of(const Cell& c) {
    if (c.kind == Cell::FULL) return c.n[0]; doubt(RAW_BITS);
    if (c.kind == Cell::BYTES) { u32 x = 0; for (u32 i = 0; i < 4; i++) { if (!c.n[i].point()) return anything(); x |= (u32)c.n[i].lo << i * 8; } return exact(bits_float(x)); }
    if (!c.n[1].known()) return anything(); if (c.n[0].point() && c.n[1].point() && is_half(c.n[0].lo) && is_half(c.n[1].lo)) { u32 x = half_bits(c.n[0].lo) | half_bits(c.n[1].lo) << 16; return (x & 0x7F800000) ? exact(bits_float(x)) : around(0, 1e-37); }
    double a = bits_float(half_bits(c.n[1].lo) << 16 | (c.n[1].lo < 0 ? 0xFFFF : 0)), b = bits_float(half_bits(c.n[1].hi) << 16 | (c.n[1].hi < 0 ? 0 : 0xFFFF)); return checked({ std::min(a, b), std::max(a, b) });
}
static Num half_of(const Cell& c, u32 part) { if (c.kind == Cell::HALVES) return c.n[part]; if (!c.written) return c.n[0]; doubt(RAW_BITS); Num f = full_of(c); return f.point() && f.known() ? exact(half_value(float_bits(f.lo) >> part * 16 & 0xFFFF)) : anything(); }

std::string doubt_names(u32 d) { static const char* const n[] = { "division by 0", "root of a negative number", "1 / root of 0", "logarithm of 0 or less", "overflow", "overflow of half precision", "normal of 0", "never written", "raw bits", "constant index out of range", "a branch that depends on rounding", "instruction not in the reference" }; std::string s; for (u32 i = 0; i < 12; i++) if (d >> i & 1) s += (s.empty() ? "" : ", ") + std::string(n[i]); return s; }

// ---- vertex programs: fields of the four words
struct VertexWord {
    const u32* d;
    u32 vector_op() const { return d[1] >> 22 & 31; } u32 scalar_op() const { return d[1] >> 27; } u32 address_part() const { return d[0] & 3; } u32 address() const { return d[0] >> 24 & 1; }
    u32 condition() const { return d[0] >> 10 & 7; } u32 condition_part(u32 i) const { return d[0] >> (8 - 2 * i) & 3; } bool conditional() const { return d[0] >> 13 & 1; } bool sets_condition() const { return d[0] >> 14 & 1; } u32 condition_register() const { return d[0] >> 25 & 1; }
    u32 vector_temporary() const { return d[0] >> 15 & 63; } u32 scalar_temporary() const { return d[3] >> 7 & 63; } bool saturate() const { return d[0] >> 26 & 1; } bool vector_result() const { return d[0] >> 30 & 1; } u32 output() const { return d[3] >> 2 & 31; }
    u32 vector_mask() const { u32 m = d[3] >> 13 & 15; return (m >> 3 & 1) | (m >> 1 & 2) | (m << 1 & 4) | (m << 3 & 8); } u32 scalar_mask() const { u32 m = d[3] >> 17 & 15; return (m >> 3 & 1) | (m >> 1 & 2) | (m << 1 & 4) | (m << 3 & 8); }   // to bit 0 = x
    u32 constant() const { return d[1] >> 12 & 1023; } u32 input() const { return d[1] >> 8 & 15; } bool constant_indexed() const { return d[3] >> 1 & 1; } bool end() const { return d[3] & 1; } u32 target() const { return (d[0] >> 23 & 1) << 9 | (d[2] & 63) << 3 | d[3] >> 29; }
    u32 source(u32 i) const { return i == 0 ? (d[1] & 255) << 9 | d[2] >> 23 : i == 1 ? d[2] >> 6 & 0x1FFFF : (d[2] & 63) << 11 | d[3] >> 21; } bool source_abs(u32 i) const { return d[0] >> (21 + i) & 1; }
};
void fetch(const State& s, u32 a, const u8* bytes, size_t size, const VertexBlock& b, u32 vertex, Num out[4]) {
    u32 r = s(0x1740 + a * 4), type = r & 15, count = r >> 4 & 15; for (u32 i = 0; i < 4; i++) out[i] = exact(b.current[a][i]); if (!count) return;
    s32 element = b.first_index + (s32)vertex; u32 f = (u32)b.attribute[a][2]; if (f) element = b.frequency_modulo >> a & 1 ? element % f : element / f;
    s64 at = (s64)b.attribute[a][0] + (s64)element * b.attribute[a][1]; auto byte = [&](s64 p) -> u32 { return p >= 0 && p < (s64)size ? bytes[p] : 0; }; auto two = [&](s64 p) { return byte(p) << 8 | byte(p + 1); }; auto four = [&](s64 p) { return two(p) << 16 | two(p + 2); };
    for (u32 i = 0; i < 4; i++) out[i] = exact(i == 3);
    auto norm = [](double v, double most) { Num x = exact(v / most), y = exact((2 * v + 1) / (2 * most + 1)), z = exact(std::max(v / most, -1.)); return wide(hull(hull(x, y), z), kUlp); };   // both ways of reading signed integers as -1..1 pass
    if (type == 6) { u32 v = four(at); out[0] = norm((s32)(v << 21) >> 21, 1023); out[1] = norm((s32)(v << 10) >> 21, 1023); out[2] = norm((s32)v >> 22, 511); return; }
    for (u32 i = 0; i < count && i < 4; i++) switch (type) {
        case 1: out[i] = norm((int16_t)two(at + i * 2), 32767); break; case 2: { float v = bits_float(four(at + i * 4)); out[i] = v != 0 && fabs(v) < kTiny ? around(0, kTiny) : exact(v); break; }
        case 3: out[i] = exact(half_value(two(at + i * 2))); break; case 4: out[i] = around(byte(at + i) / 255., 2 * kUlp); break; case 5: out[i] = exact((int16_t)two(at + i * 2)); break; case 7: out[i] = exact(byte(at + i)); break; default: out[i] = anything(); doubt(NOT_IN_REFERENCE);
    }
}
void run_vertex(const State& s, const Num (*attributes)[4], Vertex& o, const Lookup* lookup) {
    doubt_bits = 0; Num t[64][4]{}, cc[2][4]{}; s32 a[2][4]{}; bool a_known[2][4]; memset(a_known, 1, sizeof a_known); o = {}; for (auto& x : o.out) { for (Num& c : x) c = { 0, 0 }; x[3] = { 1, 1 }; } u32 calls[8], depth = 0, pc = s(0x1EA0) % kProgram;   // results start as (0, 0, 0, 1), temporaries as 0
    auto lose = [&](u32 why) { doubt(why); o.lost = true; for (auto& x : o.out) for (Num& c : x) c = anything(); };
    for (;; pc++) {
        if (pc >= kProgram || ++o.steps > 20000) { lose(BRANCH); break; } VertexWord w{ s.program[pc] }; Num in[3][4];
        for (u32 i = 0; i < 3; i++) {
            u32 r = w.source(i), type = r & 3; Num v[4]; for (Num& c : v) c = { 0, 0 };
            if (type == 1) for (u32 k = 0; k < 4; k++) v[k] = t[r >> 2 & 63][k]; else if (type == 2) for (u32 k = 0; k < 4; k++) v[k] = attributes[w.input()][k];
            else if (type == 3) { s32 c = w.constant(); bool ok = true; if (w.constant_indexed()) { ok = a_known[w.address()][w.address_part()]; c += a[w.address()][w.address_part()]; } if (c < 0 || c > 511) ok = false; for (u32 k = 0; k < 4; k++) v[k] = ok ? exact(bits_float(s.constants[c][k])) : anything(); if (!ok) doubt(FAR_CONSTANT); }
            for (u32 k = 0; k < 4; k++) { Num c = v[r >> (14 - 2 * k) & 3]; if (w.source_abs(i)) c = absolute(c); if (r >> 16 & 1) c = neg(c); in[i][k] = c; }
        }
        Num v[4]{}, z[4]{}; const Num *x = in[0], *y = in[1], *u = in[2], q = in[2][0]; u32 vop = w.vector_op(), sop = w.scalar_op(); bool vector = vop != 0, scalar = false, jump = false; auto all = [](Num* to, Num n) { for (u32 i = 0; i < 4; i++) to[i] = n; };
        switch (vop) {
        case 0: break; case 1: for (u32 i = 0; i < 4; i++) v[i] = x[i]; break; case 2: for (u32 i = 0; i < 4; i++) v[i] = mul(x[i], y[i]); break; case 3: for (u32 i = 0; i < 4; i++) v[i] = add(x[i], u[i]); break;
        case 4: for (u32 i = 0; i < 4; i++) v[i] = add(mul(x[i], y[i]), u[i]); break; case 5: all(v, dot(x, y, 3)); break; case 6: { Num p[4] = { x[0], x[1], x[2], { 1, 1 } }; all(v, dot(p, y, 4)); break; } case 7: all(v, dot(x, y, 4)); break;
        case 8: v[0] = { 1, 1 }; v[1] = mul(x[1], y[1]); v[2] = x[2]; v[3] = y[3]; break; case 9: for (u32 i = 0; i < 4; i++) v[i] = smaller(x[i], y[i]); break; case 10: for (u32 i = 0; i < 4; i++) v[i] = larger(x[i], y[i]); break;
        case 11: for (u32 i = 0; i < 4; i++) v[i] = compare(x[i], y[i], 1); break; case 12: for (u32 i = 0; i < 4; i++) v[i] = compare(x[i], y[i], 6); break; case 13: case 23: for (u32 i = 0; i < 4; i++) v[i] = floorn(vop == 23 ? add(x[i], { 0.5, 0.5 }) : x[i]); break;
        case 14: for (u32 i = 0; i < 4; i++) v[i] = fraction(x[i]); break; case 15: for (u32 i = 0; i < 4; i++) v[i] = floorn(x[i]); break; case 16: for (u32 i = 0; i < 4; i++) v[i] = compare(x[i], y[i], 2); break; case 17: all(v, { 0, 0 }); break;
        case 18: for (u32 i = 0; i < 4; i++) v[i] = compare(x[i], y[i], 4); break; case 19: for (u32 i = 0; i < 4; i++) v[i] = compare(x[i], y[i], 3); break; case 20: for (u32 i = 0; i < 4; i++) v[i] = compare(x[i], y[i], 5); break; case 21: all(v, { 1, 1 }); break;
        case 22: for (u32 i = 0; i < 4; i++) v[i] = add(compare(x[i], { 0, 0 }, 4), neg(compare(x[i], { 0, 0 }, 1))); break;
        case 25: if (lookup) { Sample k{}; k.unit = 16 + (w.d[2] >> 8 & 3); k.kind = Sample::LEVEL; for (u32 p = 0; p < 4; p++) { for (u32 i = 0; i < 4; i++) k.at[p][i] = x[i]; k.level[p] = x[3]; } Num r[4][4]; (*lookup)(k, r); for (u32 i = 0; i < 4; i++) v[i] = r[0][i]; break; } [[fallthrough]];
        default: all(v, anything()); doubt(NOT_IN_REFERENCE);
        }
        switch (sop) {
        case 0: break; case 1: scalar = true; for (u32 i = 0; i < 4; i++) z[i] = hull(u[i], q); break;   /* one value for all, or part by part: not known */ case 2: scalar = true; all(z, rcp(q)); break; case 3: scalar = true; { Num r = rcp(q); if (r.known()) r = r.lo > 0 ? clamp(r, 5.42101e-20 * 0.999, 1.884467e19 * 1.001) : clamp(r, -1.884467e19 * 1.001, -5.42101e-20 * 0.999); all(z, r); } break;
        case 4: scalar = true; all(z, rsq(q)); break; case 5: scalar = true; z[0] = exp2n(floorn(q)); z[1] = fraction(q); z[2] = exp2n(q); z[3] = { 1, 1 }; break;
        case 6: { scalar = true; Num m = absolute(q), l = log2n(m); z[2] = l; z[3] = { 1, 1 }; z[0] = m.point() && m.lo > 0 ? exact(floor(log2(m.lo))) : floorn(l); z[1] = m.point() && m.lo > 0 ? around(m.lo / exp2(floor(log2(m.lo))), 8 * kUlp) : l.known() ? Num{ 1, 2 } : anything(); if (z[1].lo < 1.00001 || z[1].hi > 1.99999) { z[0] = l.known() ? Num{ floor(l.lo - 1e-5), floor(l.hi + 1e-5) } : anything(); if (l.known() && z[0].lo != z[0].hi) z[1] = { 1, 2 }; } break; }
        case 7: { scalar = true; Num e = clamp(u[3], -127.9961, 127.9961), b = larger(u[1], { 0, 0 }); z[0] = z[3] = { 1, 1 }; z[1] = larger(u[0], { 0, 0 }); Num p = b.hi <= 0 ? (e.lo > 0 ? Num{ 0, 0 } : anything()) : power(b, e); z[2] = u[0].hi <= 0 ? Num{ 0, 0 } : u[0].lo > 0 ? p : hull(p, { 0, 0 }); break; }
        case 9: case 11: case 12: jump = true; break; case 13: scalar = true; all(z, log2n(q)); break; case 14: scalar = true; all(z, exp2n(q)); break; case 15: scalar = true; all(z, sine(q, 0)); break; case 16: scalar = true; all(z, sine(q, 1.57079632679489662)); break;
        default: doubt(NOT_IN_REFERENCE); lose(NOT_IN_REFERENCE); 
        }
        if (o.lost) break;
        if (w.saturate()) for (u32 i = 0; i < 4; i++) { v[i] = clamp(v[i], 0, 1); z[i] = clamp(z[i], 0, 1); }
        Tri may[4]; for (u32 i = 0; i < 4; i++) may[i] = w.conditional() ? test(cc[w.condition_register()][w.condition_part(i)], w.condition()) : YES;
        Tri go = MAYBE; if (jump) { u32 yes = 0, no = 0; for (u32 i = 0; i < 4; i++) { Tri k = test(cc[w.condition_register()][w.condition_part(i)], w.condition()); yes += k == YES; no += k == NO; } go = yes ? YES : no == 4 ? NO : MAYBE; }   // the branch looks at the codes before this instruction changes them
        auto put = [&](Num& to, Num n, Tri k) { if (k == YES) to = n; else if (k == MAYBE) to = hull(to, n); };
        if (vector) { u32 m = w.vector_mask(), to = w.vector_temporary();
            if (vop == 13 || vop == 23) { for (u32 i = 0; i < 4; i++) if (m >> i & 1) { if (may[i] == MAYBE || !v[i].point() || fabs(v[i].lo) > 1e6) a_known[to & 1][i] = false; else if (may[i] == YES) a_known[to & 1][i] = true, a[to & 1][i] = (s32)v[i].lo; } }
            else { if (to != 63) for (u32 i = 0; i < 4; i++) if (m >> i & 1) put(t[to][i], v[i], may[i]); if (w.vector_result() && w.output() < 16) for (u32 i = 0; i < 4; i++) if (m >> i & 1) { put(o.out[w.output()][i], v[i], may[i]); o.written[w.output()] |= 1 << i; } } }
        if (scalar) { u32 m = w.scalar_mask(), to = w.scalar_temporary(); if (to != 63) for (u32 i = 0; i < 4; i++) if (m >> i & 1) put(t[to][i], z[i], may[i]); if (!w.vector_result() && w.output() < 16) for (u32 i = 0; i < 4; i++) if (m >> i & 1) { put(o.out[w.output()][i], z[i], may[i]); o.written[w.output()] |= 1 << i; } }
        if (w.sets_condition()) { u32 m = vector ? w.vector_mask() : w.scalar_mask(); for (u32 i = 0; i < 4; i++) if (m >> i & 1) put(cc[w.condition_register()][i], vector ? v[i] : z[i], may[i]); }
        if (jump) { if (go == MAYBE) { lose(BRANCH); break; } if (go == YES) { if (sop == 12) { if (!depth) break; pc = calls[--depth]; continue; } if (sop == 11) { if (depth == 8) { lose(BRANCH); break; } calls[depth++] = pc; } pc = w.target() - 1; continue; } }   // the last instruction may jump back
        if (w.end()) break;
    }
    o.doubts = doubt_bits;
}

// ---- fragment programs
static u32 swapped(const u8* p) { return (u32)p[2] << 24 | (u32)p[3] << 16 | (u32)p[0] << 8 | p[1]; }   // 16 bit halves change places
std::vector<Text> fragment_words(const State& s) {
    std::vector<Text> r; u32 f = s(0x8E4), n = 0; Space space = (f & 3) == 1 ? LOCAL : MAIN;
    for (;;) { u8 b[16]; if (n >= 2048 || !s.memory->read(space, (f & ~3u) + n * 16, b, 16)) return r; Text t{ n, {}, false }; for (u32 i = 0; i < 4; i++) t.words[i] = swapped(b + i * 4); if (!(t.words[2] >> 31)) for (u32 i = 1; i < 4; i++) t.constant |= (t.words[i] & 3) == 2; n += t.constant ? 2 : 1; r.push_back(t); if (t.words[0] & 1) return r; }
}
struct Fragment {
    const State& s; const Quad& q; const Lookup& lookup; Pixels& o; std::vector<Text> code; Cell r[64][4][4]; Num cc[2][4][4]{}; bool lost[4]{}; u32 steps = 0; bool raw = false;
    using Mask = u8;                                                  // pixels
    struct Way { Mask broken = 0, returned = 0; };
    Num input_part(u32 which, u32 p, u32 c) {
        if (which >= 4 && which < 14 && s(0xB40 + (which - 4) * 4) & 1 && c > 1) { doubt(UNWRITTEN); return anything(); }   // the coordinate is declared two-dimensional
        return q.input[which][p][c];
    }
    static u32 reads(u32 op, u32 j, u32 mask) {                           // parts of a source, after its swizzle, that matter
        switch (op) { case 0x05: case 0x39: case 0x36: return 7; case 0x06: case 0x2B: return 15; case 0x38: return 3; case 0x2E: return j == 2 ? 1 : 3; case 0x17: case 0x18: case 0x19: case 0x2F: case 0x31: return j ? 1 : op == 0x18 ? 15 : 7; case 0x1A: case 0x1B: case 0x1C: case 0x1D: case 0x22: case 0x23: case 0x26: case 0x25: case 0x28: case 0x2D: case 0x14: case 0x2A: return 1; case 0x3A: case 0x3B: return j ? 1 : mask; case 0x24: case 0x29: return 3; case 0x27: case 0x2C: case 0x13: case 0x1E: case 0x3C: return 15; } return mask;
    }
    void source(const Text& t, u32 j, u32 p, Num out[4], bool& used_raw) {
        u32 matter = reads(t.words[0] >> 24 & 63, j, t.words[0] >> 9 & 15);
        u32 w = t.words[1 + j], type = w & 3, n = w >> 2 & 63; Num v[4];
        if (type == 0) { bool half = w >> 8 & 1; for (u32 c = 0; c < 4; c++) { const Cell& cell = half ? r[n >> 1][(n & 1) * 2 + (c >> 1)][p] : r[n][c][p]; if (cell.written && (half ? cell.kind != Cell::HALVES : cell.kind != Cell::FULL)) for (u32 k = 0; k < 4; k++) used_raw |= (w >> (9 + 2 * k) & 3) == c && matter >> k & 1; v[c] = half ? half_of(cell, c & 1) : full_of(cell); } }
        else if (type == 1) for (u32 c = 0; c < 4; c++) { v[c] = input_part(t.words[0] >> 13 & 15, p, c); if (t.words[3] >> 31) v[c] = mul(v[c], q.inverse_w[p]); }   // bit 31 of the last word: without the correction for perspective, that is value / w
        else if (type == 2) { u8 b[16]{}; s.memory->read((s(0x8E4) & 3) == 1 ? LOCAL : MAIN, (s(0x8E4) & ~3u) + (t.at + 1) * 16, b, 16); for (u32 c = 0; c < 4; c++) { float f = bits_float(swapped(b + c * 4)); v[c] = f != 0 && fabs(f) < kTiny ? around(0, kTiny) : exact(f); } }
        else for (Num& c : v) { c = anything(); doubt(NOT_IN_REFERENCE); }
        u32 range = t.words[2] >> (19 + 3 * j) & 7, own = t.words[0] >> 22 & 3; if (!range && own >= 2) range = own;       // without a mark, fixed point instructions limit their operands to their own range (NV_fragment_program)
        for (u32 c = 0; c < 4; c++) { Num x = v[w >> (9 + 2 * c) & 3]; if (range == 1) x = clamp(x, -65504, 65504); else if (range == 2) x = clamp(x, -2, kFixedTop); else if (range == 3) x = clamp(x, -1, 1); else if (range == 4) x = clamp(x, 0, 1);   // 5: seen in the game with normals, does nothing
            if (t.words[1 + j] >> (j ? 18 : 29) & 1) x = absolute(x); if (w >> 17 & 1) x = neg(x); out[c] = x; }
    }
    Tri allowed(const Text& t, u32 c, u32 p) { return test(cc[t.words[1] >> 31][t.words[1] >> (21 + 2 * c) & 3][p], t.words[1] >> 18 & 7); }
    Tri any(const Text& t, u32 p) { u32 yes = 0, no = 0; for (u32 c = 0; c < 4; c++) { Tri k = allowed(t, c, p); yes += k == YES; no += k == NO; } return yes ? YES : no == 4 ? NO : MAYBE; }
    void store(const Text& t, u32 p, const Num v[4], const Cell* raw_cells) {
        u32 d = t.words[0], n = d >> 1 & 63; bool half = d >> 7 & 1; Num x[4]; static const double scales[8] = { 1, 2, 4, 8, 1, 0.5, 0.25, 0.125 };
        for (u32 c = 0; c < 4; c++) {
            x[c] = raw_cells ? raw_cells[c].n[0] : mul(v[c], exact(scales[t.words[2] >> 28 & 7])); if (raw_cells) continue; if (d >> 31) x[c] = clamp(x[c], 0, 1); u32 precision = d >> 22 & 3;
            if (precision == 2) { bool out = !x[c].known() || big(x[c]) > 2; x[c] = clamp(x[c], -2, kFixedTop); if (!x[c].point() || x[c].lo * 1024 != floor(x[c].lo * 1024) || out) x[c] = { std::max(-2., x[c].lo - 0x1p-9), std::min(kFixedTop, x[c].hi + 0x1p-9) }; }
            else if (precision == 3) x[c] = clamp(x[c], -1, 1); if (precision == 1 || half) x[c] = to_half(x[c]);
        }
        if (!(d >> 30 & 1)) for (u32 c = 0; c < 4; c++) if (d >> (9 + c) & 1) {
            Tri k = allowed(t, c, p); if (k == NO) continue;
            if (half) { Cell& cell = r[n >> 1][(n & 1) * 2 + (c >> 1)][p]; if (cell.kind != Cell::HALVES) { Cell old = cell; cell.kind = Cell::HALVES; for (u32 i = 0; i < 2; i++) cell.n[i] = old.written ? half_of(old, i) : Num{ 0, 0 }; } Num y = raw_cells ? full_of(raw_cells[c]) : x[c]; cell.n[c & 1] = k == YES ? y : hull(y, cell.n[c & 1]); cell.written = true; }
            else { Cell& cell = r[n][c][p]; Cell now; if (raw_cells) now = raw_cells[c]; else now.n[0] = x[c]; now.written = true; if (k == YES) cell = now; else if (now.kind == cell.kind) { for (u32 i = 0; i < 4; i++) cell.n[i] = hull(cell.n[i], now.n[i]); cell.written = true; } else { Num h = hull(full_of(cell), full_of(now)); cell = {}; cell.n[0] = h; cell.written = true; } }
        }
        if (d >> 8 & 1) { Num y[4]; for (u32 c = 0; c < 4; c++) { Tri k = d >> (9 + c) & 1 ? allowed(t, c, p) : NO; Num now = raw_cells ? full_of(raw_cells[c]) : x[c]; Num old = cc[t.words[1] >> 30 & 1][c][p]; y[c] = k == YES ? now : k == NO ? old : hull(old, now); } for (u32 c = 0; c < 4; c++) cc[t.words[1] >> 30 & 1][c][p] = y[c]; }
    }
    static Num linear(Num x) { auto f = [](double v) { return v <= 0.04045 ? v / 12.92 : pow((v + 0.055) / 1.055, 2.4); }; Num r{ f(x.lo), f(x.hi) }; return { r.lo * 0.995 - 0x1p-11, r.hi * 1.005 + 0x1p-11 }; }
    static Num curved(Num x) { auto f = [](double v) { return v <= 0.0031308 ? v * 12.92 : 1.055 * pow(v, 1 / 2.4) - 0.055; }; return { f(x.lo) * 0.998, f(x.hi) * 1.002 }; }
    void texture(const Text& t, u32 op, Mask on) {
        Sample k{}; k.unit = t.words[0] >> 17 & 15; k.kind = op == 0x31 ? Sample::BIAS : op == 0x2F ? Sample::LEVEL : op == 0x19 ? Sample::GRADIENT : Sample::PLAIN; bool dummy = false; Num out[4][4];
        for (u32 p = 0; p < 4; p++) { Num a[4]; source(t, 0, p, a, raw); if (op == 0x18) for (u32 c = 0; c < 3; c++) a[c] = divide(a[c], a[3]); for (u32 c = 0; c < 4; c++) k.at[p][c] = a[c]; if (op == 0x31 || op == 0x2F) { source(t, 1, p, a, dummy); k.level[p] = a[0]; } if (op == 0x19) { source(t, 1, p, a, dummy); for (u32 c = 0; c < 4; c++) k.dx[p][c] = a[c]; source(t, 2, p, a, dummy); for (u32 c = 0; c < 4; c++) k.dy[p][c] = a[c]; } }
        lookup(k, out); if (t.words[0] >> 21 & 1) for (auto& p : out) for (Num& c : p) c = add(mul(c, { 2, 2 }), { -1, -1 }); for (u32 p = 0; p < 4; p++) if (on >> p & 1) store(t, p, out[p], nullptr);
    }
    void one(const Text& t, u32 op, Mask on) {
        if (op == 0 || op == 0x3D || op == 0x3E) return;
        if (op == 0x12) { for (u32 p = 0; p < 4; p++) if (on >> p & 1) { Tri k = any(t, p); if (k == YES) o.killed[p] = Pixels::YES; else if (k == MAYBE && o.killed[p] == Pixels::NO) o.killed[p] = Pixels::MAYBE; } return; }
        if (op == 0x17 || op == 0x18 || op == 0x19 || op == 0x2F || op == 0x31) return texture(t, op, on);
        static const u8 sources[64] = { 0, 1, 2, 2, 3, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 1, 1, 0, 1, 1, 1, 1, 1, 1, 3, 1, 1, 1, 1, 1, 3, 0, 0, 1, 1, 1, 1, 2, 1, 1, 1, 1, 3, 1, 1, 3, 2, 0, 2, 0, 2, 2, 3, 2, 1, 2, 1, 2, 2, 1, 0, 0, 0 };
        Num in[4][3][4]; bool strange = false; for (u32 p = 0; p < 4; p++) for (u32 j = 0; j < sources[op]; j++) source(t, j, p, in[p][j], strange);
        u32 d = t.words[0], a0 = t.words[1]; bool plain_target = !(d >> 7 & 1) && !(d >> 31) && !(t.words[2] >> 28 & 7) && !(d >> 22 & 3), plain_source = !(a0 & 3) && !(a0 >> 8 & 1) && !(a0 >> 17 & 1) && !(a0 >> 29 & 1) && !(t.words[2] >> 19 & 7);
        raw |= strange && !(op == 1 && (a0 & 0x1FF) == (d >> 1 & 63) << 2 && !(d >> 7 & 1)) && op != 0x28 && op != 0x2D && op != 0x25;   // a register moved onto itself, and unpacking, are no overlap
        for (u32 p = 0; p < 4; p++) {
            if (!(on >> p & 1)) continue; const Num *x = in[p][0], *y = in[p][1], *z = in[p][2]; Num v[4]{}; auto all = [&](Num n) { for (Num& c : v) c = n; }; auto each = [&](auto f) { for (u32 i = 0; i < 4; i++) v[i] = f(i); };
            auto pack = [&](u32 parts, auto f) { Cell c; c.written = true; c.kind = parts == 2 ? Cell::HALVES : parts == 4 ? Cell::BYTES : Cell::FULL; if (parts != 3) for (u32 i = 0; i < parts; i++) c.n[i] = f(x[i]); else { Num a = f(x[0]), e = f(x[1]); c.n[0] = a.point() && e.point() ? exact(bits_float((u32)a.lo | (u32)e.lo << 16)) : anything(); } Cell four[4] = { c, c, c, c }; if (plain_target) store(t, p, nullptr, four); else { all(full_of(c)); store(t, p, v, nullptr); } };
            auto bytes = [&](Num out[4]) { if (plain_source) { const Cell& c = r[a0 >> 2 & 63][a0 >> 9 & 3][p]; if (c.kind == Cell::BYTES) { for (u32 i = 0; i < 4; i++) out[i] = c.n[i]; return; } } for (u32 i = 0; i < 4; i++) { u32 a = float_bits(x[0].lo), e = float_bits(x[0].hi); if (a > e) std::swap(a, e); out[i] = x[0].known() && (i == 3 ? (a ^ e) >> 31 == 0 : a >> (8 * i + 8) == e >> (8 * i + 8)) ? Num{ (double)(a >> i * 8 & 255), (double)(e >> i * 8 & 255) } : Num{ 0, 255 }; } };
            auto to_byte = [](Num n) { n = clamp(n, 0, 1); return Num{ floor(n.lo * 255 + 0.5 - 1e-4), floor(n.hi * 255 + 0.5 + 1e-4) }; }; Num b[4];
            switch (op) {
            case 0x01: if (plain_target && plain_source) { Cell c[4]; for (u32 i = 0; i < 4; i++) c[i] = r[a0 >> 2 & 63][a0 >> (9 + 2 * i) & 3][p]; store(t, p, nullptr, c); continue; } each([&](u32 i) { return x[i]; }); break;   // bits as they are: the compiler moves registers onto themselves after writing halves
            case 0x02: each([&](u32 i) { return mul(x[i], y[i]); }); break; case 0x03: each([&](u32 i) { return add(x[i], y[i]); }); break; case 0x04: each([&](u32 i) { return add(mul(x[i], y[i]), z[i]); }); break;
            case 0x05: all(dot(x, y, 3)); break; case 0x06: all(dot(x, y, 4)); break; case 0x38: all(dot(x, y, 2)); break; case 0x2E: all(add(dot(x, y, 2), z[0])); break; case 0x07: v[0] = { 1, 1 }; v[1] = mul(x[1], y[1]); v[2] = x[2]; v[3] = y[3]; break;
            case 0x08: each([&](u32 i) { return smaller(x[i], y[i]); }); break; case 0x09: each([&](u32 i) { return larger(x[i], y[i]); }); break;
            case 0x0A: each([&](u32 i) { return compare(x[i], y[i], 1); }); break; case 0x0B: each([&](u32 i) { return compare(x[i], y[i], 6); }); break; case 0x0C: each([&](u32 i) { return compare(x[i], y[i], 3); }); break; case 0x0D: each([&](u32 i) { return compare(x[i], y[i], 4); }); break; case 0x0E: each([&](u32 i) { return compare(x[i], y[i], 5); }); break; case 0x0F: each([&](u32 i) { return compare(x[i], y[i], 2); }); break;
            case 0x10: each([&](u32 i) { return fraction(x[i]); }); break; case 0x11: each([&](u32 i) { return floorn(x[i]); }); break;
            case 0x15: case 0x16: { u32 step = op == 0x15 ? 1 : 2; each([&](u32 i) { Num k = add(in[p | step][0][i], neg(in[p & ~step][0][i])), l = add(in[(p ^ 3) | step][0][i], neg(in[(p ^ 3) & ~step][0][i])); return hull(k, l); }); break; }   // one difference for the quad or one a row: both pass
            case 0x1A: all(rcp(x[0])); break; case 0x1B: all(rsq(x[0])); break; case 0x1C: all(exp2n(x[0])); break; case 0x1D: all(log2n(x[0])); break; case 0x22: all(sine(x[0], 1.57079632679489662)); break; case 0x23: all(sine(x[0], 0)); break; case 0x26: all(power(x[0], y[0])); break;
            case 0x1E: { Num e = clamp(x[3], -127.9961, 127.9961), q0 = larger(x[1], { 0, 0 }); v[0] = v[3] = { 1, 1 }; v[1] = larger(x[0], { 0, 0 }); Num pw = q0.hi <= 0 ? (e.lo > 0 ? Num{ 0, 0 } : anything()) : power(q0, e); v[2] = x[0].hi <= 0 ? Num{ 0, 0 } : x[0].lo > 0 ? pw : hull(pw, { 0, 0 }); break; }
            case 0x1F: each([&](u32 i) { Num n = add(mul(x[i], y[i]), mul(add({ 1, 1 }, neg(x[i])), z[i])); return n.known() ? wide(n, (big(x[i]) * big(y[i]) + (1 + big(x[i])) * big(z[i])) * 2 * kUlp) : n; }); break;   // also as z + x * (y - z) case 0x20: all({ 1, 1 }); break; case 0x21: all({ 0, 0 }); break;
            case 0x24: pack(2, [](Num n) { return to_half(n); }); continue; case 0x25: { bool full = plain_source && r[a0 >> 2 & 63][a0 >> 9 & 3][p].kind == Cell::HALVES; Num h[2]; for (u32 i = 0; i < 2; i++) h[i] = full ? r[a0 >> 2 & 63][a0 >> 9 & 3][p].n[i] : x[0].point() && x[0].known() ? exact(half_value(float_bits(x[0].lo) >> i * 16 & 0xFFFF)) : anything(); v[0] = v[2] = h[0]; v[1] = v[3] = h[1]; break; }
            case 0x27: pack(4, to_byte); continue; case 0x2C: { u32 i = 0; pack(4, [&](Num n) { return to_byte(i++ < 3 ? curved(clamp(n, 0, 1)) : n); }); continue; } case 0x28: bytes(b); each([&](u32 i) { return wide(mul(b[i], exact(1 / 255.)), kUlp); }); break; case 0x2D: bytes(b); each([&](u32 i) { Num n{ b[i].lo / 255, b[i].hi / 255 }; return i < 3 ? linear(n) : wide(n, kUlp); }); break;
            case 0x13: pack(4, [](Num n) { n = clamp(n, -128 / 127., 1); return Num{ floor(n.lo * 127 + 0.5 - 1e-4) + 128, floor(n.hi * 127 + 0.5 + 1e-4) + 128 }; }); continue; case 0x14: bytes(b); each([&](u32 i) { return Num{ (b[i].lo - 128) / 127 - kUlp, (b[i].hi - 128) / 127 + kUlp }; }); break;
            case 0x29: pack(3, [](Num n) { n = clamp(n, 0, 1); return Num{ floor(n.lo * 65535 + 0.5 - 1e-2), floor(n.hi * 65535 + 0.5 + 1e-2) }; }); continue; case 0x2A: { Num h[2]; for (u32 i = 0; i < 2; i++) h[i] = x[0].point() && x[0].known() ? around((float_bits(x[0].lo) >> i * 16 & 0xFFFF) / 65535., kUlp) : anything(); v[0] = v[2] = h[0]; v[1] = v[3] = h[1]; break; }
            case 0x2B: v[0] = v[2] = add(x[0], add(mul(y[0], z[0]), mul(y[1], z[1]))); v[1] = v[3] = add(x[1], add(mul(y[0], z[2]), mul(y[1], z[3]))); break;
            case 0x36: { Num k = divide(mul({ 2, 2 }, dot(x, y, 3)), dot(x, x, 3)); each([&](u32 i) { return add(mul(k, x[i]), neg(y[i])); }); v[3] = anything(); break; }
            case 0x39: { Num l = dot(x, x, 3); if (l.known() && l.lo <= 1e-37) { doubt(NORMAL_OF_0); if (l.hi <= 0) { all(anything()); break; } } if (!l.known()) { all(anything()); break; } Num k = l.lo > 1e-37 ? rsq(l) : anything(); each([&](u32 i) { Num n = mul(x[i], k); return n.known() ? clamp(n, -1.0001, 1.0001) : Num{ -1.0001, 1.0001 }; }); if (l.lo <= 1e-37) all(anything()); v[3] = anything(); break; }
            case 0x3A: { each([&](u32 i) { return divide(x[i], y[0]); }); break; }
            case 0x3B: { bool same = (t.words[1] & 0x1FF) == (t.words[2] & 0x1FF) && (t.words[1] & 3) == 0; each([&](u32 i) {   // the compiler writes a square root as x / sqrt(x), so 0 / sqrt(0) has to be 0
                if (x[i].point() && x[i].lo == 0 && y[0].known() && y[0].lo >= 0) return Num{ 0, 0 }; if (same && (t.words[1] >> (9 + 2 * i) & 3) == (t.words[2] >> 9 & 3) && !(t.words[1] >> 17 & 1) && !(t.words[2] >> 17 & 1) && x[i].lo >= 0 && x[i].lo == y[0].lo && x[i].hi == y[0].hi) return root(y[0]); return mul(x[i], rsq(y[0])); }); break; }
            case 0x3C: v[0] = v[3] = { 1, 1 }; v[1] = v[2] = anything(); break;       // LIF: public descriptions disagree about y and z
            default: all(anything()); doubt(NOT_IN_REFERENCE);
            }
            store(t, p, v, nullptr);
        }
    }
    u32 index_of(u32 place) { for (u32 i = 0; i < code.size(); i++) if (code[i].at >= place) return i; return (u32)code.size(); }
    void run(u32 from, u32 to, Mask on, Way& way) {
        for (u32 pc = from; pc < to; pc++) {
            Mask now = on & ~way.broken & ~way.returned; if (!now) return; if (++steps > 100000) { for (bool& l : lost) l = true; doubt(BRANCH); return; } const Text& t = code[pc]; u32 op = t.words[0] >> 24 & 63;
            if (!(t.words[2] >> 31)) { one(t, op, now); if (t.words[0] & 1) { way.returned |= now; return; } continue; }
            Mask take = 0; for (u32 p = 0; p < 4; p++) if (now >> p & 1) { Tri k = any(t, p); if (k == MAYBE) { lost[p] = true; doubt(BRANCH); } else if (k == YES) take |= 1 << p; }
            u32 end = index_of((t.words[3] & 0x7FFFFFFF) >> 2), other = index_of((t.words[2] & 0x7FFFFFFF) >> 2);
            switch (op) {
            case 0: way.broken |= take; break; case 1: { Way inner; run(other, (u32)code.size(), take, inner); break; } case 5: way.returned |= take; break;
            case 2: run(pc + 1, other, take, way); run(other, end, now & ~take, way); pc = end - 1; break;
            case 3: case 4: { u32 count = t.words[2] >> 2 & 255, first = t.words[2] >> 10 & 255, step = t.words[2] >> 19 & 255; (void)first; (void)step; Way inner;       // the first number is how often (NV_fragment_program2); start and step are for an index that no instruction here uses
                 inner.returned = way.returned; for (u32 i = 0; i < count; i++) run(pc + 1, end, take, inner); way.returned |= inner.returned; pc = end - 1; break; }
            default: doubt(NOT_IN_REFERENCE); for (bool& l : lost) l = true;
            }
        }
    }
};
void run_fragment(const State& s, const Quad& q, const Lookup& lookup, Pixels& o) {
    doubt_bits = 0; o = {}; static thread_local std::unique_ptr<Fragment> f; f.reset(new Fragment{ s, q, lookup, o, fragment_words(s), {}, {}, {}, 0, false }); if (f->code.empty()) { doubt(NOT_IN_REFERENCE); for (bool& l : o.lost) l = true; o.doubts = doubt_bits; return; }
    Fragment::Way way; f->run(0, (u32)f->code.size(), 15, way); u32 control = s(0x1D60); bool full = control & 0x40; u32 before = doubt_bits;
    for (u32 k = 0; k < kTargets; k++) for (u32 c = 0; c < 4; c++) for (u32 p = 0; p < 4; p++) {   // R0 R2 R3 R4, or H0 H4 H6 H8
        static const u8 fulls[4] = { 0, 2, 3, 4 }, halves[4] = { 0, 4, 6, 8 }; const Cell& cell = full ? f->r[fulls[k]][c][p] : f->r[halves[k] >> 1][c >> 1][p]; o.colour[k][p][c] = !cell.written ? anything() : full ? full_of(cell) : half_of(cell, c & 1); bool other = cell.written && cell.kind != (full ? Cell::FULL : Cell::HALVES); if (other && k) o.colour[k][p][c] = anything(); else f->raw |= other; if (cell.written && !(other && k)) o.colour_written[k] |= 1 << c;   // targets 1..3: a register used for something else is no colour
    }
    for (u32 p = 0; p < 4; p++) { const Cell& cell = f->r[1][2][p]; o.depth[p] = cell.written ? full_of(cell) : anything(); if (f->lost[p]) { o.lost[p] = true; for (auto& k : o.colour) for (Num& c : k[p]) c = anything(); o.depth[p] = anything(); } } o.depth_written = (control & 0xE) != 0; o.doubts = before | (doubt_bits & (UNWRITTEN | RAW_BITS)); o.steps = f->steps; o.overlap = f->raw;
    // which targets are on: 1 and 2 are A or B alone (B then gets the program's first colour), with bit 4 both, with C and D by bits 2 and 3
    for (u32 p = 0; p < 4; p++) o.alpha[p] = o.colour[0][p][3]; u32 on = s(0x220), format = s(0x208) & 31;
    if (s(0x1FEC) & 1 && !full && format != 11 && format != 12 && format != 13) for (auto& t : o.colour) for (auto& p : t) for (u32 c = 0; c < 3; c++) if (p[c].known()) p[c] = Fragment::curved(clamp(p[c], 0, 1)); else p[c] = { 0, 1 };       // linear light is stored with the curve of sRGB
    if (on == 2) on = 1;      /* target B alone is bound as the first one: a game that draws everything that way was black before */ u32 mask = on & 16 ? 3 | (on & 12) : on & 3; for (u32 k = 0; k < kTargets; k++) if (!(mask >> k & 1)) o.colour_written[k] = 0;
}
u32 fragment_inputs(const State& s) { u32 m = 0; for (const Text& t : fragment_words(s)) if (!(t.words[2] >> 31)) for (u32 j = 1; j < 4; j++) if ((t.words[j] & 3) == 1) m |= 1u << (t.words[0] >> 13 & 15); return m; }
u32 fragment_units(const State& s) { u32 m = 0; for (const Text& t : fragment_words(s)) { u32 op = t.words[0] >> 24 & 63; if (!(t.words[2] >> 31) && (op == 0x17 || op == 0x18 || op == 0x19 || op == 0x2F || op == 0x31)) m |= 1u << (t.words[0] >> 17 & 15); } return m; }
u32 vertex_inputs(const State& s) {
    u32 m = 0, a = s(0x1EA0) % kProgram, last = a; for (u32 i = a; i < kProgram; i++) {
        VertexWord w{ s.program[i] }; u32 v = w.vector_op(), z = w.scalar_op(), uses = 0; if (v && v != 17 && v != 21) uses |= v == 3 ? 5 : v == 4 ? 7 : v == 1 || (v >= 13 && v <= 15) || v >= 22 ? 1 : 3; if (z && !(z >= 8 && z <= 12)) uses |= 4;
        for (u32 j = 0; j < 3; j++) if (uses >> j & 1 && (w.source(j) & 3) == 2) m |= 1u << w.input(); if (z == 9 || z == 11) last = std::max(last, w.target()); if (w.end() && i >= last) break;
    } return m;
}

// ---- readable text
static std::string print(const char* form, auto... a) { char b[400]; snprintf(b, sizeof b, form, a...); return b; }
static const char* const kConditions[] = { "FL", "LT", "EQ", "LE", "GT", "NE", "GE", "TR" };
std::string fragment_text(const Text& t, const float k[4]) {
    static const char* const ops[] = { "NOP", "MOV", "MUL", "ADD", "MAD", "DP3", "DP4", "DST", "MIN", "MAX", "SLT", "SGE", "SLE", "SGT", "SNE", "SEQ", "FRC", "FLR", "KIL", "PK4B", "UP4B", "DDX", "DDY", "TEX", "TXP", "TXD", "RCP", "RSQ", "EX2", "LG2", "LIT", "LRP", "STR", "SFL", "COS", "SIN", "PK2H", "UP2H", "POW", "PK4UB", "UP4UB", "PK2US", "UP2US", "BEM", "PK4UBG", "UP4UBG", "DP2A", "TXL", "30", "TXB", "32", "TEXBEM", "TXPBEM", "BEMLUM", "REFL", "TIMESWTEX", "DP2", "NRM", "DIV", "DIVSQ", "LIF", "FENCT", "FENCB", "3F" };
    static const char* const branches[] = { "BRK", "CAL", "IFE", "LOOP", "REP", "RET", "?", "?" }; static const char* const inputs[] = { "WPOS", "COL0", "COL1", "FOG", "TC0", "TC1", "TC2", "TC3", "TC4", "TC5", "TC6", "TC7", "TC8", "TC9", "FACE", "15" };
    u32 d = t.words[0], op = d >> 24 & 63; auto parts = [](u32 w, u32 at) { std::string s; for (u32 i = 0; i < 4; i++) s += "xyzw"[w >> (at + 2 * i) & 3]; return s; };
    if (t.words[2] >> 31) return print("%3u %s (%s%u.%s) else %u end %u  [%08X %08X %08X %08X]", t.at, branches[op & 7], kConditions[t.words[1] >> 18 & 7], t.words[1] >> 31, parts(t.words[1], 21).c_str(), (t.words[2] & 0x7FFFFFFF) >> 2, t.words[3] >> 2, d, t.words[1], t.words[2], t.words[3]);
    static const char* const scales[] = { "", "_X2", "_X4", "_X8", "_?", "_D2", "_D4", "_D8" }; std::string s = print("%3u %s%s%s%s%s%s ", t.at, ops[op], std::array{ "", "H", "X", "B" }[d >> 22 & 3], d >> 31 ? "_SAT" : "", scales[t.words[2] >> 28 & 7], d >> 21 & 1 ? "_BX2" : "", d >> 8 & 1 ? t.words[1] >> 30 & 1 ? "_C1" : "_C0" : "");
    s += d >> 30 & 1 ? "-." : print("%c%u.", d >> 7 & 1 ? 'H' : 'R', d >> 1 & 63); for (u32 i = 0; i < 4; i++) if (d >> (9 + i) & 1) s += "xyzw"[i]; if ((t.words[1] >> 18 & 7) != 7) s += print(" (%s%u.%s)", kConditions[t.words[1] >> 18 & 7], t.words[1] >> 31, parts(t.words[1], 21).c_str());
    for (u32 j = 0; j < 3; j++) { u32 w = t.words[1 + j]; std::string r = (w & 3) == 0 ? print("%c%u", w >> 8 & 1 ? 'H' : 'R', w >> 2 & 63) : (w & 3) == 1 ? inputs[d >> 13 & 15] : (w & 3) == 2 ? print("{%g,%g,%g,%g}", k[0], k[1], k[2], k[3]) : "?"; r += "." + parts(w, 9); if (w >> (j ? 18 : 29) & 1) r = "|" + r + "|"; if (w >> 17 & 1) r = "-" + r; if (u32 m = t.words[2] >> (19 + 3 * j) & 7) r += print("<%u>", m); s += (j ? ", " : " ") + r; }
    if (op == 0x17 || op == 0x18 || op == 0x19 || op == 0x2F || op == 0x31) s += print(" unit %u", d >> 17 & 15); if (t.words[3] >> 31) s += " /w"; return s;
}
std::string vertex_text(const u32 d[4]) {
    static const char* const v[] = { "NOP", "MOV", "MUL", "ADD", "MAD", "DP3", "DPH", "DP4", "DST", "MIN", "MAX", "SLT", "SGE", "ARL", "FRC", "FLR", "SEQ", "SFL", "SGT", "SLE", "SNE", "STR", "SSG", "ARR", "ARA", "TXL", "?", "?", "?", "?", "?", "?" }, * const z[] = { "NOP", "MOV", "RCP", "RCC", "RSQ", "EXP", "LOG", "LIT", "BRA", "BRI", "CAL", "CLI", "RET", "LG2", "EX2", "SIN", "COS", "BRB", "CLB", "PSH", "POP", "?", "?", "?", "?", "?", "?", "?", "?", "?", "?", "?" };
    VertexWord w{ d }; auto mask = [](u32 m) { std::string s; for (u32 i = 0; i < 4; i++) if (m >> i & 1) s += "xyzw"[i]; return s; }; auto name = [](u32 t) { return t == 63 ? std::string("-") : print("r%u", t); };
    std::string s = print("%s%s %s", v[w.vector_op()], w.saturate() ? "_SAT" : "", name(w.vector_temporary()).c_str()) + (w.vector_result() && w.output() != 31 ? print("/o%u", w.output()) : "") + "." + mask(w.vector_mask()) + " | " + z[w.scalar_op()] + " " + name(w.scalar_temporary()) + (!w.vector_result() && w.output() != 31 ? print("/o%u", w.output()) : "") + "." + mask(w.scalar_mask());
    for (u32 j = 0; j < 3; j++) { u32 r = w.source(j); std::string x = (r & 3) == 1 ? print("r%u", r >> 2 & 63) : (r & 3) == 2 ? print("v%u", w.input()) : (r & 3) == 3 ? w.constant_indexed() ? print("c[%u+a%u.%c]", w.constant(), w.address(), "xyzw"[w.address_part()]) : print("c%u", w.constant()) : "?"; x += "."; for (u32 i = 0; i < 4; i++) x += "xyzw"[r >> (14 - 2 * i) & 3]; if (w.source_abs(j)) x = "|" + x + "|"; if (r >> 16 & 1) x = "-" + x; s += (j ? ", " : " ") + x; }
    if (w.conditional() || w.condition() != 7) { s += print(" (%s%u.", kConditions[w.condition()], w.condition_register()); for (u32 i = 0; i < 4; i++) s += "xyzw"[w.condition_part(i)]; s += w.conditional() ? ")" : ") branch only"; } if (w.sets_condition()) s += " sets the condition"; if (w.scalar_op() >= 8 && w.scalar_op() <= 12) s += print(" -> %u", w.target()); if (w.end()) s += " END"; return s;
}
}
