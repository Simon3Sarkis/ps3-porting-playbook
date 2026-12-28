// One PowerPC instruction -> one C++ statement on runtime/include/tmx/ppu.h.
#include "ppu.h"
#include <algorithm>
#include <cstdarg>
using S = std::string;

S fmt(const char* f, ...) {
    char b[1024]; va_list v; va_start(v, f); int n = vsnprintf(b, sizeof b, f, v); va_end(v);
    if (n < 0 || n >= (int)sizeof b) die("fmt: too long");
    return b;
}
static S R(u32 n) { return fmt("c.r[%u]", n); }
static S FR(u32 n) { return fmt("c.f[%u]", n); }
static S VR(u32 n) { return fmt("c.v[%u]", n); }
static S rc(u32 w, u32 reg) { return w & 1 ? " rc0(c, " + R(reg) + ");" : ""; }
static u64 mask(u32 mb, u32 me) { u64 a = ~0ull >> mb, b = ~0ull << (63 - me); return mb <= me ? a & b : a | b; }
static S hex(u64 x) { return fmt("0x%llXull", (unsigned long long)x); }
static S cat(const char* f, const S& a, const S& b) { return fmt(f, a.c_str(), b.c_str()); }
static S cat(const char* f, const S& a, const S& b, const S& d) { return fmt(f, a.c_str(), b.c_str(), d.c_str()); }

// ---- jumps
S Emitter::go(u32 t) {
    if (t >= fn->start && t < fn->end) return fmt("goto L%X;", t);
    if (!p.im.code(t)) return fmt("{ tmx::bad_call(c, m, 0x%X, 0x%X); return; }", at, t);
    return fmt(keeps_frame ? "{ f_%08X(c, m); return; }" : "[[clang::musttail]] return f_%08X(c, m);", t);
}
S Emitter::jump(u32 w) {
    u32 o = f_op(w), bo = f_d(w), bi = f_a(w); bool link = w & 1; S act, pre, cond;
    if (o != 19) {
        u32 t = jump_target(at, w);
        if (link && t == p.set_jump && t)             // longjmp comes back here with the guest's registers as setjmp saved them
            act = fmt("void* j = tmx::jump_buffer(c, (tmx::u32)c.r[3]); f_%08X(c, m); TMX_SETJMP(j);", t);
        else act = !link ? go(t) : t == at + 4 ? S() : p.im.code(t) ? fmt("f_%08X(c, m);", t) : fmt("tmx::bad_call(c, m, 0x%X, 0x%X);", at, t);
    } else if (f_xo(w) == 16) {
        if (link) { pre = "tmx::u32 t = (tmx::u32)c.lr & ~3u; "; act = fmt("call(c, m, 0x%X, t);", at); } else act = p.long_jump && fn->start == p.long_jump ? "tmx::long_jump(c, jb);" : "return;";
    } else if (link) act = fmt("call(c, m, 0x%X, (tmx::u32)c.ctr & ~3u);", at);
    else if (auto t = p.tables.find(at); t != p.tables.end()) {
        act = "switch ((tmx::u32)c.ctr) { "; std::set<u32> seen;
        for (u32 x : t->second.targets) if (seen.insert(x).second) act += fmt("case 0x%X: ", x) + go(x) + " ";
        act += fmt("default: tmx::bad_call(c, m, 0x%X, (tmx::u32)c.ctr); return; }", at);
    } else act = fmt("{ call(c, m, 0x%X, (tmx::u32)c.ctr & ~3u); return; }", at);
    if (link) pre += fmt("c.lr = 0x%X; ", at + 4);
    if (o != 18) {
        if (!(bo & 4)) { pre += "--c.ctr; "; cond = bo & 2 ? "c.ctr == 0" : "c.ctr != 0"; }
        if (!(bo & 16)) cond += S(cond.empty() ? "" : " && ") + fmt(bo & 8 ? "c.cr[%u]" : "!c.cr[%u]", bi);
    }
    return "{ " + pre + (cond.empty() ? act : "if (" + cond + ") { " + act + " }") + " }";
}

// ---- integer
S Emitter::op30(u32 w) { // 64-bit rotates
    u32 s = f_d(w), a = f_a(w), sh = f_b(w) | (w & 2) << 4, mb = (w >> 6 & 31) | (w & 32), k = w >> 2 & 7; S r;
    if ((w >> 1 & 15) >= 8) {
        if ((w >> 1 & 15) > 9) return "";
        r = cat("rot64(%s, (tmx::u32)%s & 63)", R(s), R(f_b(w))) + " & " + hex((w >> 1 & 15) == 8 ? mask(mb, 63) : mask(0, mb));
        return R(a) + " = " + r + ";" + rc(w, a);
    }
    S x = sh ? fmt("rot64(c.r[%u], %u)", s, sh) : R(s); u64 q;
    switch (k) {
    case 0: q = mask(mb, 63); break;
    case 1: q = mask(0, mb); break;
    case 2: q = mask(mb, 63 - sh); break;
    case 3: q = mask(mb, 63 - sh); return R(a) + " = (" + x + " & " + hex(q) + ") | (" + R(a) + " & " + hex(~q) + ");" + rc(w, a);
    default: return "";
    }
    return R(a) + " = " + x + " & " + hex(q) + ";" + rc(w, a);
}

S Emitter::op31(u32 w) {
    u32 d = f_d(w), a = f_a(w), b = f_b(w), x = f_xo(w);
    S D = R(d), A = R(a), B = R(b);
    S ea = a ? "(tmx::u32)(" + A + " + " + B + ")" : "(tmx::u32)" + B, up = "(tmx::u32)(" + A + " + " + B + ")";
    auto set = [&](const S& v) { return D + " = " + v + ";" + rc(w, d); };           // result in D
    auto logic = [&](const S& v) { return A + " = " + v + ";" + rc(w, a); };         // result in A, source in D
    auto load = [&](const char* f) { return D + " = " + f + "(m + " + ea + ");"; };
    auto loadu = [&](const S& f) -> S { if (!a || a == d) return ""; return "{ tmx::u32 e = " + up + "; " + f + "(m + e); " + A + " += " + B + "; }"; };
    auto store = [&](const char* f, const S& v) { return S(f) + "(m + " + ea + ", " + v + ");"; };
    auto storeu = [&](const char* f, const S& v) -> S { if (!a) return ""; return "{ tmx::u32 e = " + up + "; " + f + "(m + e, " + v + "); " + A + " += " + B + "; }"; };
    switch (x) {
    case 0: return fmt(d & 1 ? "cmp_s(c, %u, (tmx::s64)%s, (tmx::s64)%s);" : "cmp_s(c, %u, (tmx::s32)%s, (tmx::s32)%s);", d >> 2, A.c_str(), B.c_str());
    case 32: return fmt(d & 1 ? "cmp_u(c, %u, %s, %s);" : "cmp_u(c, %u, (tmx::u32)%s, (tmx::u32)%s);", d >> 2, A.c_str(), B.c_str());
    case 4: case 68: {
        if (d == 31) return fmt("tmx::trap(c, m, 0x%X);", at);
        const char* s = x == 4 ? "(tmx::s32)" : "(tmx::s64)", *u = x == 4 ? "(tmx::u32)" : "(tmx::u64)"; S q;
        static const struct { u32 bit; bool sign; const char* op; } T[] = { {16, true, "<"}, {8, true, ">"}, {4, true, "=="}, {2, false, "<"}, {1, false, ">"} };
        for (auto& t : T) if (d & t.bit) q += (q.empty() ? "" : " || ") + S(t.sign ? s : u) + A + " " + t.op + " " + (t.sign ? s : u) + B;
        return q.empty() ? S(";") : "if (" + q + fmt(") tmx::trap(c, m, 0x%X);", at);
    }
    // arithmetic
    case 266: return set(A + " + " + B);
    case 40: return set(B + " - " + A);
    case 10: return set("add_c(c, " + A + ", " + B + ", 0)");
    case 8: return set("add_c(c, ~" + A + ", " + B + ", 1)");
    case 138: return set("add_c(c, " + A + ", " + B + ", c.ca)");
    case 136: return set("add_c(c, ~" + A + ", " + B + ", c.ca)");
    case 202: return set("add_c(c, " + A + ", 0, c.ca)");
    case 200: return set("add_c(c, ~" + A + ", 0, c.ca)");
    case 234: return set("add_c(c, " + A + ", ~0ull, c.ca)");
    case 232: return set("add_c(c, ~" + A + ", ~0ull, c.ca)");
    case 104: return set("0 - " + A);
    case 235: return set(cat("(tmx::u64)((tmx::s64)(tmx::s32)%s * (tmx::s32)%s)", A, B));
    case 233: return set(A + " * " + B);
    case 75: return set(cat("(tmx::u64)((tmx::s64)(tmx::s32)%s * (tmx::s32)%s >> 32)", A, B));
    case 11: return set(cat("(tmx::u64)(tmx::u32)%s * (tmx::u32)%s >> 32", A, B));
    case 73: return set(cat("(tmx::u64)__mulh((tmx::s64)%s, (tmx::s64)%s)", A, B));
    case 9: return set(cat("__umulh(%s, %s)", A, B));
    case 491: return set(cat("divw(%s, %s)", A, B));
    case 459: return set(cat("divwu(%s, %s)", A, B));
    case 489: return set(cat("divd(%s, %s)", A, B));
    case 457: return set(cat("divdu(%s, %s)", A, B));
    // logic
    case 28: return logic(D + " & " + B);
    case 60: return logic(D + " & ~" + B);
    case 124: return d == b ? logic("~" + D) : logic("~(" + D + " | " + B + ")");
    case 284: return logic("~(" + D + " ^ " + B + ")");
    case 316: return d == b ? logic("0") : logic(D + " ^ " + B);
    case 412: return logic(D + " | ~" + B);
    case 444: return d == b ? (d == a && !(w & 1) ? S(";") : logic(D)) : logic(D + " | " + B);
    case 476: return logic("~(" + D + " & " + B + ")");
    case 26: return logic("_lzcnt_u32((tmx::u32)" + D + ")");
    case 58: return logic("_lzcnt_u64(" + D + ")");
    case 954: return logic("(tmx::u64)(tmx::s64)(tmx::s8)" + D);
    case 922: return logic("(tmx::u64)(tmx::s64)(tmx::s16)" + D);
    case 986: return logic("(tmx::u64)(tmx::s64)(tmx::s32)" + D);
    case 24: return logic(cat("slw(%s, (tmx::u32)%s)", D, B));
    case 536: return logic(cat("srw(%s, (tmx::u32)%s)", D, B));
    case 27: return logic(cat("sld(%s, (tmx::u32)%s)", D, B));
    case 539: return logic(cat("srd(%s, (tmx::u32)%s)", D, B));
    case 792: return logic(cat("sraw(c, %s, (tmx::u32)%s)", D, B));
    case 794: return logic(cat("srad(c, %s, (tmx::u32)%s)", D, B));
    case 824: return logic(fmt("sraw(c, %s, %u)", D.c_str(), b));
    case 826: case 827: return logic(fmt("srad(c, %s, %u)", D.c_str(), b | (w & 2) << 4));
    // loads and stores
    case 87: return load("ld8"); case 279: return load("ld16"); case 23: return load("ld32"); case 21: return load("ld64");
    case 343: return D + " = (tmx::u64)(tmx::s64)(tmx::s16)ld16(m + " + ea + ");";
    case 341: return D + " = (tmx::u64)(tmx::s64)(tmx::s32)ld32(m + " + ea + ");";
    case 119: return loadu(D + " = ld8"); case 311: return loadu(D + " = ld16"); case 55: return loadu(D + " = ld32"); case 53: return loadu(D + " = ld64");
    case 375: return loadu(D + " = (tmx::u64)(tmx::s64)(tmx::s16)ld16"); case 373: return loadu(D + " = (tmx::u64)(tmx::s64)(tmx::s32)ld32");
    case 790: return D + " = _byteswap_ushort(ld16(m + " + ea + "));";
    case 534: return D + " = _byteswap_ulong(ld32(m + " + ea + "));";
    case 532: return D + " = _byteswap_uint64(ld64(m + " + ea + "));";
    case 215: return store("st8", D); case 407: return store("st16", D); case 151: return store("st32", D); case 149: return store("st64", D);
    case 247: return storeu("st8", D); case 439: return storeu("st16", D); case 183: return storeu("st32", D); case 181: return storeu("st64", D);
    case 918: return store("st16", "_byteswap_ushort((tmx::u16)" + D + ")");
    case 662: return store("st32", "_byteswap_ulong((tmx::u32)" + D + ")");
    case 660: return store("st64", "_byteswap_uint64(" + D + ")");
    case 20: return D + " = reserve32(c, m, " + ea + ");";
    case 84: return D + " = reserve64(c, m, " + ea + ");";
    case 150: return w & 1 ? "stcx(c, m, " + ea + ", " + D + ", 4);" : S();
    case 214: return w & 1 ? "stcx(c, m, " + ea + ", " + D + ", 8);" : S();
    case 535: return FR(d) + " = ldf(m + " + ea + ");"; case 599: return FR(d) + " = u2d(ld64(m + " + ea + "));";
    case 567: return a ? "{ tmx::u32 e = " + up + "; " + FR(d) + " = ldf(m + e); " + A + " += " + B + "; }" : S();
    case 631: return a ? "{ tmx::u32 e = " + up + "; " + FR(d) + " = u2d(ld64(m + e)); " + A + " += " + B + "; }" : S();
    case 663: return store("stf", FR(d)); case 727: return store("st64", "d2u(" + FR(d) + ")"); case 983: return store("st32", "d2u(" + FR(d) + ")");
    case 695: return storeu("stf", FR(d)); case 759: return storeu("st64", "d2u(" + FR(d) + ")");
    case 597: case 725: { // lswi, stswi: a string of bytes, four to a register from the top of its low 32 bits, r31 is followed by r0; 0 stands for 32 bytes
        u32 n = b ? b : 32; bool in = x == 597; S r = a ? "{ tmx::u32 e = (tmx::u32)" + A + ";" : "{ tmx::u32 e = 0;";
        if (in) for (u32 i = 0; i < n; i += 4) if (((d + i / 4) & 31) == a) return "";     // loading over the address is not allowed, r0 as the address included
        for (u32 i = 0; i < n; i += 4) {
            S q = R((d + i / 4) & 31), at_ = fmt("(m + (tmx::u32)(e + %u)", i), last = fmt("(m + (tmx::u32)(e + %u)", i + 2); u32 k = n - i;
            if (in) r += " " + q + " = " + (k >= 4 ? "ld32" + at_ + ");" : k == 3 ? "(tmx::u32)ld16" + at_ + ") << 16 | (tmx::u32)ld8" + last + ") << 8;" : k == 2 ? "(tmx::u32)ld16" + at_ + ") << 16;" : "(tmx::u32)ld8" + at_ + ") << 24;");
            else r += " " + (k >= 4 ? "st32" + at_ + ", " + q + ");" : k == 3 ? "st16" + at_ + ", " + q + " >> 16); st8" + last + ", " + q + " >> 8);" : k == 2 ? "st16" + at_ + ", " + q + " >> 16);" : "st8" + at_ + ", " + q + " >> 24);");
        }
        return r + " }";
    }
    // vector loads and stores
    case 7: case 39: case 71: case 103: case 359: return VR(d) + " = ldv(m, " + ea + ");"; // of a single element the rest is undefined
    case 231: case 487: return "stv(m, " + ea + ", " + VR(d) + ");";
    case 135: return "stve8(m, " + ea + ", " + VR(d) + ");"; case 167: return "stve16(m, " + ea + ", " + VR(d) + ");"; case 199: return "stve32(m, " + ea + ", " + VR(d) + ");";
    case 519: case 775: return VR(d) + " = lvlx(m, " + ea + ");"; case 551: case 807: return VR(d) + " = lvrx(m, " + ea + ");";
    case 647: case 903: return "stvlx(m, " + ea + ", " + VR(d) + ");"; case 679: case 935: return "stvrx(m, " + ea + ", " + VR(d) + ");";
    case 6: return VR(d) + " = lvsl(" + ea + ");"; case 38: return VR(d) + " = lvsr(" + ea + ");";
    // system
    case 19: if (w & 0x100000) { u32 k = w >> 12 & 255; if (!k || k & (k - 1)) return ""; } return D + " = get_cr(c);";
    case 144: { u32 k = w >> 12 & 255; return fmt("set_cr(c, 0x%X, ", k) + D + ");"; }
    case 339: switch (b << 5 | a) { case 1: return D + " = (tmx::u64)c.so << 31 | (tmx::u64)c.ov << 30 | (tmx::u64)c.ca << 29;"; case 8: return D + " = c.lr;"; case 9: return D + " = c.ctr;"; case 256: return D + " = c.vrsave;"; } return "";
    case 467: switch (b << 5 | a) { case 1: return "c.so = " + D + " >> 31 & 1; c.ov = " + D + " >> 30 & 1; c.ca = " + D + " >> 29 & 1;"; case 8: return "c.lr = " + D + ";"; case 9: return "c.ctr = " + D + ";"; case 256: return "c.vrsave = (tmx::u32)" + D + ";"; } return "";
    case 371: return (b << 5 | a) == 268 ? D + " = tmx::timebase();" : (b << 5 | a) == 269 ? D + " = tmx::timebase() >> 32;" : S();
    case 598: return "TM_BARRIER; _mm_mfence(); TM_BARRIER;"; case 854: return "TM_BARRIER;"; // eieio orders nothing that x64 does not. lwsync need not keep a load behind an earlier store either, but the system's SPURS library counts on it (tests/ppu/barrier_test.py)
    case 1014: return "memset(m + (" + ea + " & ~127u), 0, 128);";
    case 54: case 86: case 246: case 278: case 982: case 342: case 374: case 822: return ";";     // cache hints
    }
    return "";
}

// ---- floating point
S Emitter::op59(u32 w) {
    if (w & 1) return "";
    S D = FR(f_d(w)), A = FR(f_a(w)), B = FR(f_b(w)), C = FR(f_c(w));
    switch (w >> 1 & 31) {
    case 18: return D + " = single(" + A + " / " + B + ");";
    case 20: return D + " = single(" + A + " - " + B + ");";
    case 21: return D + " = single(" + A + " + " + B + ");";
    case 22: return D + " = single(fsqrt_(" + B + "));";
    case 24: return D + " = single(1.0 / " + B + ");";
    case 25: return D + " = single(" + A + " * " + C + ");";
    case 28: return D + cat(" = fma32(%s, %s, fneg(%s));", A, C, B);
    case 29: return D + cat(" = fma32(%s, %s, %s);", A, C, B);
    case 30: return D + cat(" = neg_result(fma32(%s, %s, fneg(%s)));", A, C, B);
    case 31: return D + cat(" = neg_result(fma32(%s, %s, %s));", A, C, B);
    }
    return "";
}
S Emitter::op63(u32 w) {
    S D = FR(f_d(w)), A = FR(f_a(w)), B = FR(f_b(w)), C = FR(f_c(w));
    if (f_xo(w) == 0 || f_xo(w) == 32) return fmt("cmp_f(c, %u, ", f_d(w) >> 2) + A + ", " + B + ");";
    if (w & 1) return "";                             // CR1 from FPSCR: no use in the game
    switch (w >> 1 & 31) {
    case 18: return D + " = " + A + " / " + B + ";";
    case 20: return D + " = " + A + " - " + B + ";";
    case 21: return D + " = " + A + " + " + B + ";";
    case 22: return D + " = fsqrt_(" + B + ");";
    case 23: return D + cat(" = fsel(%s, %s, %s);", A, C, B);
    case 25: return D + " = " + A + " * " + C + ";";
    case 26: return D + " = 1.0 / fsqrt_(" + B + ");";
    case 28: return D + cat(" = fma64(%s, %s, fneg(%s));", A, C, B);
    case 29: return D + cat(" = fma64(%s, %s, %s);", A, C, B);
    case 30: return D + cat(" = neg_result(fma64(%s, %s, fneg(%s)));", A, C, B);
    case 31: return D + cat(" = neg_result(fma64(%s, %s, %s));", A, C, B);
    }
    switch (f_xo(w)) {
    case 12: return D + " = single(" + B + ");";
    case 14: return D + " = to_s32(" + B + ", false);"; case 15: return D + " = to_s32(" + B + ", true);";
    case 814: return D + " = to_s64(" + B + ", false);"; case 815: return D + " = to_s64(" + B + ", true);";
    case 846: return D + " = (tmx::f64)(tmx::s64)d2u(" + B + ");";
    case 40: return D + " = fneg(" + B + ");"; case 72: return D + " = " + B + ";";
    case 264: return D + " = fabs_(" + B + ");"; case 136: return D + " = fneg(fabs_(" + B + "));";
    case 711: return fmt("set_fpscr(c, 0x%X, ", w >> 17 & 255) + B + ");";
    case 583: return D + " = u2d(0xFFF8000000000000ull | c.fpscr);";
    }
    return "";
}

// ---- vectors
S Emitter::op4(u32 w) {
    u32 d = f_d(w), a = f_a(w), b = f_b(w), x = w & 2047;
    S D = VR(d) + " = ", A = VR(a), B = VR(b), C = VR(f_c(w));
    switch (w & 63) {
    case 32: return D + cat("vmhadd<0>(%s, %s, %s);", A, B, C); case 33: return D + cat("vmhadd<0x4000>(%s, %s, %s);", A, B, C);
    case 34: return D + cat("_mm_add_epi16(_mm_mullo_epi16(%s, %s), %s);", A, B, C);
    case 36: return D + cat("msum<tmx::u8, tmx::u8>(%s, %s, %s, 0, 0);", A, B, C);
    case 37: return D + cat("msum<tmx::s8, tmx::u8>(%s, %s, %s, 0, 0);", A, B, C);
    case 38: return D + cat("msum<tmx::u16, tmx::u16>(%s, %s, %s, 0, 0);", A, B, C);
    case 39: return D + cat("msum<tmx::u16, tmx::u16>(%s, %s, %s, 0, UINT32_MAX);", A, B, C);
    case 40: return D + cat("_mm_add_epi32(_mm_madd_epi16(%s, %s), %s);", A, B, C);
    case 41: return D + cat("msum<tmx::s16, tmx::s16>(%s, %s, %s, INT32_MIN, INT32_MAX);", A, B, C);
    case 42: return D + cat("vsel(%s, %s, %s);", A, B, C); case 43: return D + cat("vperm(%s, %s, %s);", A, B, C);
    case 44: return w & 0x400 ? S() : D + fmt("_mm_alignr_epi8(%s, %s, %u);", A.c_str(), B.c_str(), 16 - (w >> 6 & 15));
    case 46: return D + cat("vmaddfp(%s, %s, %s);", A, C, B); case 47: return D + cat("vnmsubfp(%s, %s, %s);", A, C, B);
    }
    auto two = [&](const char* f) { return D + f + "(" + A + ", " + B + ");"; };
    auto swapped = [&](const char* f) { return D + f + "(" + B + ", " + A + ");"; };
    auto flt = [&](const char* f) { return D + "vi(" + f + "(vf(" + A + "), vf(" + B + ")));"; };
    auto cmp = [&](const S& v, const char* flags = "cr6") { return "{ V q = " + v + "; " + D + "q;" + (w & 0x400 ? S(" ") + flags + "(c, q);" : S()) + " }"; };
    auto cmpi = [&](const char* f, const char* bias) { return cmp(S(f) + "(" + bias + "(" + A + "), " + bias + "(" + B + "))"); };
    auto cmpf = [&](const char* f) { return cmp(S("vi(") + f + "(vf(" + A + "), vf(" + B + ")))"); };
    switch (x & 1023) {
    case 6: return cmpi("_mm_cmpeq_epi8", ""); case 70: return cmpi("_mm_cmpeq_epi16", ""); case 134: return cmpi("_mm_cmpeq_epi32", "");
    case 774: return cmpi("_mm_cmpgt_epi8", ""); case 838: return cmpi("_mm_cmpgt_epi16", ""); case 902: return cmpi("_mm_cmpgt_epi32", "");
    case 518: return cmpi("_mm_cmpgt_epi8", "bias8"); case 582: return cmpi("_mm_cmpgt_epi16", "bias16"); case 646: return cmpi("_mm_cmpgt_epi32", "bias32");
    case 198: return cmpf("_mm_cmpeq_ps"); case 454: return cmpf("_mm_cmpge_ps"); case 710: return cmpf("_mm_cmpgt_ps");
    case 966: return cmp("vcmpbfp(" + A + ", " + B + ")", "cr6_bounds");
    }
    static const std::map<u32, const char*> plain = {
        {0, "_mm_add_epi8"}, {64, "_mm_add_epi16"}, {128, "_mm_add_epi32"}, {384, "vaddcuw"}, {512, "_mm_adds_epu8"}, {576, "_mm_adds_epu16"}, {640, "vadduws"},
        {768, "_mm_adds_epi8"}, {832, "_mm_adds_epi16"}, {896, "vaddsws"}, {1024, "_mm_sub_epi8"}, {1088, "_mm_sub_epi16"}, {1152, "_mm_sub_epi32"}, {1408, "vsubcuw"},
        {1536, "_mm_subs_epu8"}, {1600, "_mm_subs_epu16"}, {1664, "vsubuws"}, {1792, "_mm_subs_epi8"}, {1856, "_mm_subs_epi16"}, {1920, "vsubsws"},
        {2, "_mm_max_epu8"}, {66, "_mm_max_epu16"}, {130, "_mm_max_epu32"}, {258, "_mm_max_epi8"}, {322, "_mm_max_epi16"}, {386, "_mm_max_epi32"},
        {514, "_mm_min_epu8"}, {578, "_mm_min_epu16"}, {642, "_mm_min_epu32"}, {770, "_mm_min_epi8"}, {834, "_mm_min_epi16"}, {898, "_mm_min_epi32"},
        {1026, "_mm_avg_epu8"}, {1090, "_mm_avg_epu16"},
        {4, "vrl<tmx::u8>"}, {68, "vrl<tmx::u16>"}, {132, "vrl<tmx::u32>"}, {260, "vsl_e<tmx::u8>"}, {324, "vsl_e<tmx::u16>"}, {388, "vslw"},
        {516, "vsr_e<tmx::u8>"}, {580, "vsr_e<tmx::u16>"}, {644, "vsrw"}, {772, "vsr_e<tmx::s8>"}, {836, "vsr_e<tmx::s16>"}, {900, "vsraw"},
        {452, "vsl"}, {708, "vsr"}, {1036, "vslo"}, {1100, "vsro"},
        {14, "vpkuhum"}, {78, "vpkuwum"}, {142, "vpkuhus"}, {206, "vpkuwus"}, {782, "vpkpx"},
        {776, "vmulesb"}, {840, "vmulesh"}, {264, "vmulosb"}, {328, "vmulosh"}, {520, "vmuleub"}, {584, "vmuleuh"}, {8, "vmuloub"}, {72, "vmulouh"},
        {1544, "vsum<tmx::u8, 4, false>"}, {1608, "vsum<tmx::s16, 2, true>"}, {1800, "vsum<tmx::s8, 4, true>"}, {1672, "vsum<tmx::s32, 2, true>"}, {1928, "vsum<tmx::s32, 4, true>"},
        {1028, "_mm_and_si128"}, {1156, "_mm_or_si128"}, {1034, "vmaxfp"}, {1098, "vminfp"} };
    if (auto i = plain.find(x); i != plain.end()) return x == 1156 && a == b ? D + A + ";" : two(i->second);
    static const std::map<u32, const char*> backwards = { // the host wants the operand of the lower half first
        {12, "_mm_unpackhi_epi8"}, {76, "_mm_unpackhi_epi16"}, {140, "_mm_unpackhi_epi32"}, {268, "_mm_unpacklo_epi8"}, {332, "_mm_unpacklo_epi16"}, {396, "_mm_unpacklo_epi32"},
        {270, "_mm_packus_epi16"}, {334, "_mm_packus_epi32"}, {398, "_mm_packs_epi16"}, {462, "_mm_packs_epi32"}, {1092, "_mm_andnot_si128"} };
    if (auto i = backwards.find(x); i != backwards.end()) return swapped(i->second);
    s32 si = (s32)(a << 27) >> 27; u32 ui = a;
    switch (x) {
    case 10: return flt("_mm_add_ps"); case 74: return flt("_mm_sub_ps");
    case 1220: return a == b ? D + "_mm_setzero_si128();" : two("_mm_xor_si128");
    case 1284: return D + "vnot(_mm_or_si128(" + A + ", " + B + "));";
    case 524: return D + "_mm_shuffle_epi8(" + B + fmt(", _mm_set1_epi8(%u));", 15 - (ui & 15));
    case 588: return D + "_mm_shuffle_epi8(" + B + fmt(", _mm_set1_epi16(0x%X));", ((7 - (ui & 7)) * 2 + 1) << 8 | (7 - (ui & 7)) * 2);
    case 652: return D + "_mm_shuffle_epi32(" + B + fmt(", 0x%X);", (3 - (ui & 3)) * 0x55);
    case 780: return D + fmt("_mm_set1_epi8(%d);", si); case 844: return D + fmt("_mm_set1_epi16(%d);", si); case 908: return D + fmt("_mm_set1_epi32(%d);", si);
    case 526: return D + "_mm_cvtepi8_epi16(high(" + B + "));"; case 654: return D + "_mm_cvtepi8_epi16(" + B + ");";
    case 590: return D + "_mm_cvtepi16_epi32(high(" + B + "));"; case 718: return D + "_mm_cvtepi16_epi32(" + B + ");";
    case 846: return D + "unpack_pixels(high(" + B + "));"; case 974: return D + "unpack_pixels(" + B + ");";
    case 266: return D + "vrefp(" + B + ");"; case 330: return D + "vrsqrtefp(" + B + ");"; case 394: return D + "vexptefp(" + B + ");"; case 458: return D + "vlogefp(" + B + ");";
    case 522: return D + "vi(_mm_round_ps(vf(" + B + "), 8));"; case 586: return D + "vi(_mm_round_ps(vf(" + B + "), 11));";
    case 650: return D + "vi(_mm_round_ps(vf(" + B + "), 10));"; case 714: return D + "vi(_mm_round_ps(vf(" + B + "), 9));";
    case 778: return D + "vcfux(" + B + fmt(", %u);", ui); case 842: return D + "vcfsx(" + B + fmt(", %u);", ui);
    case 906: return D + "vctuxs(" + B + fmt(", %u);", ui); case 970: return D + "vctsxs(" + B + fmt(", %u);", ui);
    }
    return "";
}

S Emitter::one(u32 w) {
    u32 o = f_op(w), d = f_d(w), a = f_a(w), b = f_b(w), u = w & 0xFFFF; s32 i = f_imm(w);
    if (is_jump(w)) return jump(w);
    S D = R(d), A = R(a);
    S ea = a ? fmt("(tmx::u32)(%s + %d)", A.c_str(), i) : fmt("0x%Xu", (u32)i);
    auto with_update = [&](const S& s, bool load) -> S { // the address register changes after the access; loading into it is not allowed
        if (!a || (load && a == d)) return "";
        return "{ tmx::u32 e = " + ea + "; " + s + " " + A + fmt(" += (tmx::s64)%d; }", i);
    };
    auto shifted = [&](u32 sh, u32 mb, u32 me) { return (sh ? fmt("rot32(%s, %u)", D.c_str(), sh) : mb <= me ? D : fmt("rot32(%s, 0)", D.c_str())) + " & " + hex(mask(mb + 32, me + 32)); };
    switch (o) {
    case 2: case 3: {
        if (d == 31) return fmt("tmx::trap(c, m, 0x%X);", at);
        const char* s = o == 3 ? "(tmx::s32)" : "(tmx::s64)", *v = o == 3 ? "(tmx::u32)" : "(tmx::u64)"; S q;
        static const struct { u32 bit; bool sign; const char* op; } T[] = { {16, true, "<"}, {8, true, ">"}, {4, true, "=="}, {2, false, "<"}, {1, false, ">"} };
        for (auto& t : T) if (d & t.bit) q += (q.empty() ? "" : " || ") + S(t.sign ? s : v) + A + " " + t.op + " " + (t.sign ? s : v) + fmt("(tmx::s64)%d", i);
        return q.empty() ? S(";") : "if (" + q + fmt(") tmx::trap(c, m, 0x%X);", at);
    }
    case 4: return op4(w);
    case 7: return D + " = " + A + fmt(" * (tmx::u64)(tmx::s64)%d;", i);
    case 8: return D + " = add_c(c, ~" + A + fmt(", (tmx::u64)(tmx::s64)%d, 1);", i);
    case 10: return d & 2 ? S() : fmt(d & 1 ? "cmp_u(c, %u, %s, %u);" : "cmp_u(c, %u, (tmx::u32)%s, %u);", d >> 2, A.c_str(), u);
    case 11: return d & 2 ? S() : fmt(d & 1 ? "cmp_s(c, %u, (tmx::s64)%s, %d);" : "cmp_s(c, %u, (tmx::s32)%s, %d);", d >> 2, A.c_str(), i);
    case 12: return D + " = add_c(c, " + A + fmt(", (tmx::u64)(tmx::s64)%d, 0);", i);
    case 13: return D + " = add_c(c, " + A + fmt(", (tmx::u64)(tmx::s64)%d, 0); rc0(c, ", i) + D + ");";
    case 14: return D + " = " + (a ? A + fmt(" + (tmx::s64)%d;", i) : fmt("(tmx::u64)(tmx::s64)%d;", i));
    case 15: return D + " = " + (a ? A + fmt(" + (tmx::s64)%d;", i * 65536) : fmt("(tmx::u64)(tmx::s64)%d;", i * 65536));
    case 17: return w & 2 ? fmt("c.lr = c.lr; tmx::system_call(c, m);") : S();
    case 19: {
        u32 x = f_xo(w); S t = fmt("c.cr[%u] = ", d), p1 = fmt("c.cr[%u]", a), q = fmt("c.cr[%u]", b);
        switch (x) {
        case 0: return fmt("memmove(&c.cr[%u], &c.cr[%u], 4);", d & 28, a & 28);
        case 150: return "TM_BARRIER;";               // isync
        case 257: return t + p1 + " & " + q + ";"; case 449: return t + p1 + " | " + q + ";";
        case 193: return a == b ? t + "0;" : t + p1 + " ^ " + q + ";"; case 289: return a == b ? t + "1;" : t + p1 + " ^ " + q + " ^ 1;";
        case 129: return t + p1 + " & (" + q + " ^ 1);"; case 417: return t + p1 + " | (" + q + " ^ 1);";
        case 33: return t + "(" + p1 + " | " + q + ") ^ 1;"; case 225: return t + "(" + p1 + " & " + q + ") ^ 1;";
        }
        return "";
    }
    case 20: { u64 q = mask((w >> 6 & 31) + 32, (w >> 1 & 31) + 32); return A + " = (rot32(" + D + fmt(", %u) & ", b) + hex(q) + ") | (" + A + " & " + hex(~q) + ");" + rc(w, a); }
    case 21: return A + " = " + shifted(b, w >> 6 & 31, w >> 1 & 31) + ";" + rc(w, a);
    case 23: return A + " = rot32(" + D + ", (tmx::u32)" + R(b) + " & 31) & " + hex(mask((w >> 6 & 31) + 32, (w >> 1 & 31) + 32)) + ";" + rc(w, a);
    case 24: return a == d && !u ? S(";") : A + " = " + D + fmt(" | 0x%Xu;", u); case 25: return A + " = " + D + fmt(" | 0x%Xu;", u << 16);
    case 26: return A + " = " + D + fmt(" ^ 0x%Xu;", u); case 27: return A + " = " + D + fmt(" ^ 0x%Xu;", u << 16);
    case 28: return A + " = " + D + fmt(" & 0x%Xu; rc0(c, ", u) + A + ");"; case 29: return A + " = " + D + fmt(" & 0x%Xu; rc0(c, ", u << 16) + A + ");";
    case 30: return op30(w); case 31: return op31(w);
    case 32: return D + " = ld32(m + " + ea + ");"; case 34: return D + " = ld8(m + " + ea + ");"; case 40: return D + " = ld16(m + " + ea + ");";
    case 42: return D + " = (tmx::u64)(tmx::s64)(tmx::s16)ld16(m + " + ea + ");";
    case 33: return with_update(D + " = ld32(m + e);", true); case 35: return with_update(D + " = ld8(m + e);", true);
    case 41: return with_update(D + " = ld16(m + e);", true); case 43: return with_update(D + " = (tmx::u64)(tmx::s64)(tmx::s16)ld16(m + e);", true);
    case 36: return "st32(m + " + ea + ", " + D + ");"; case 38: return "st8(m + " + ea + ", " + D + ");"; case 44: return "st16(m + " + ea + ", " + D + ");";
    case 37: return with_update("st32(m + e, " + D + ");", false); case 39: return with_update("st8(m + e, " + D + ");", false); case 45: return with_update("st16(m + e, " + D + ");", false);
    case 48: return FR(d) + " = ldf(m + " + ea + ");"; case 50: return FR(d) + " = u2d(ld64(m + " + ea + "));";
    case 49: return with_update(FR(d) + " = ldf(m + e);", false); case 51: return with_update(FR(d) + " = u2d(ld64(m + e));", false);
    case 52: return "stf(m + " + ea + ", " + FR(d) + ");"; case 54: return "st64(m + " + ea + ", d2u(" + FR(d) + "));";
    case 53: return with_update("stf(m + e, " + FR(d) + ");", false); case 55: return with_update("st64(m + e, d2u(" + FR(d) + "));", false);
    case 58: i &= ~3; ea = a ? fmt("(tmx::u32)(%s + %d)", A.c_str(), i) : fmt("0x%Xu", (u32)i);
        switch (w & 3) { case 0: return D + " = ld64(m + " + ea + ");"; case 1: return with_update(D + " = ld64(m + e);", true); case 2: return D + " = (tmx::u64)(tmx::s64)(tmx::s32)ld32(m + " + ea + ");"; } return "";
    case 62: i &= ~3; ea = a ? fmt("(tmx::u32)(%s + %d)", A.c_str(), i) : fmt("0x%Xu", (u32)i);
        switch (w & 3) { case 0: return "st64(m + " + ea + ", " + D + ");"; case 1: return with_update("st64(m + e, " + D + ");", false); } return "";
    case 59: return op59(w); case 63: return op63(w);
    }
    return "";
}

// Loops that may wait for another thread or the SPU: without stores or very small. To the compiler nothing in them changes the memory they read, so it would read once, or take the loop for one that ends anyway and delete it.
// Their loads are made volatile. A call protects such a loop only if something happens in the function: the compiler looks into one that merely reads (is it done yet?) or does nothing at all (a short delay), and its loads wait as well.
static bool is_call(u32 w) { return (is_jump(w) && w & 1) || f_op(w) == 17; }
static bool is_store(u32 w) {
    u32 o = f_op(w), x = f_xo(w); if ((o >= 36 && o <= 39) || (o >= 44 && o <= 47) || (o >= 52 && o <= 55) || o == 62) return true;
    return o == 31 && (x == 151 || x == 183 || x == 215 || x == 247 || x == 407 || x == 439 || x == 149 || x == 181 || x == 150 || x == 214 || x == 662 || x == 660 || x == 918 || x == 663 || x == 695 || x == 727 || x == 759 || x == 983 || x == 1014 || x == 725
        || x == 135 || x == 167 || x == 199 || x == 231 || x == 487);
}
static std::set<u32> split_waits;                                       // heads of waiting loops whose halves lie apart
static bool only_reads(const Program& p, const Function& f) {           // no store, no call, no barrier, no clock, nothing left to others
    if (p.hooks.count(f.start) || f.start == p.set_jump || f.start == p.long_jump) return false;
    for (u32 a : f.code) {
        u32 w = p.im.w(a), o = f_op(w), x = f_xo(w); if (is_store(w) || is_call(w) || p.patches.count(a) || o == 2 || o == 3) return false;
        if (is_jump(w)) { if (o == 19 ? x != 16 : jump_target(a, w) < f.start || jump_target(a, w) >= f.end) return false; } else if (o == 19 ? x == 150 : o == 31 && (x == 20 || x == 84 || x == 598 || x == 854 || x == 371 || x == 4 || x == 68)) return false;
    }
    return !f.code.empty();
}
// The instructions of the loop that the jump from `last` back to `head` closes, along the jumps and not in the order of the memory: everything that comes to `last` without passing `head`. A compiler likes to put the waiting half of a loop at the end of the function, behind code that has nothing to do with it.
// (27 December 2026: such a wait was not seen as one, the compiler here read the value once and made an endless jump of the rest; a slower PC stood still at the first menu.) Empty: more than `most`, that is no waiting loop
static std::vector<u32> round(const std::map<u32, std::vector<u32>>& from, u32 head, u32 last, size_t most = 128) {
    std::set<u32> in{ head, last }; std::vector<u32> todo; if (last != head) todo.push_back(last);
    while (!todo.empty()) { const u32 a = todo.back(); todo.pop_back(); if (auto i = from.find(a); i != from.end()) for (u32 b : i->second) if (in.insert(b).second) { if (in.size() > most) return {}; todo.push_back(b); } }
    return { in.begin(), in.end() };
}
static std::map<u32, std::vector<u32>> comes_from(const Program& p, const Function& f) {
    std::map<u32, std::vector<u32>> r; for (u32 a : f.code) {
        const u32 w = p.im.w(a); bool on = true; if (is_jump(w) && !is_call(w)) { if (f_op(w) != 19) if (const u32 t = jump_target(a, w); t >= f.start && std::binary_search(f.code.begin(), f.code.end(), t)) r[t].push_back(a); on = !jump_always(w); }
        if (on && std::binary_search(f.code.begin(), f.code.end(), a + 4)) r[a + 4].push_back(a);
    }
    return r;
}
static std::set<u32> waiting_loads(const Program& p, const Function& f, std::set<u32>* through = nullptr, size_t* loops = nullptr) {
    std::set<u32> r; for (u32 a : f.code) {
        u32 w = p.im.w(a); if (!is_jump(w) || w & 1 || f_op(w) == 19) continue; u32 t = jump_target(a, w); if (t > a || t < f.start) continue;
        auto i = std::lower_bound(f.code.begin(), f.code.end(), t), e = std::upper_bound(f.code.begin(), f.code.end(), a); bool call = false, store = false; std::set<u32> readers;
        for (auto k = i; k != e; ++k) { u32 x = p.im.w(*k); store |= is_store(x); if (is_call(x)) { u32 to = f_op(x) == 18 ? jump_target(*k, x) : 0; if (to && p.only_read.count(to)) readers.insert(to); else call = true; } }
        if (!call && (!store || e - i <= 16)) { r.insert(i, e); if (through) through->insert(readers.begin(), readers.end()); if (loops) *loops += !readers.empty(); }
    }
    if (p.careful_waits) { std::map<u32, std::vector<u32>> from; for (u32 a : f.code) {
        u32 w = p.im.w(a); if (!is_jump(w) || w & 1 || f_op(w) == 19) continue; u32 t = jump_target(a, w); if (t > a || t < f.start || r.count(a) || !std::binary_search(f.code.begin(), f.code.end(), t)) continue;
        if (from.empty()) from = comes_from(p, f); const std::vector<u32> in = round(from, t, a); if (in.empty()) continue; bool call = false, store = false; std::set<u32> readers;
        for (u32 k : in) { u32 x = p.im.w(k); store |= is_store(x); if (is_call(x)) { u32 to = f_op(x) == 18 ? jump_target(k, x) : 0; if (to && p.only_read.count(to)) readers.insert(to); else call = true; } }
        if (!call && (!store || in.size() <= 16)) { r.insert(in.begin(), in.end()); if (through) through->insert(readers.begin(), readers.end()); if (loops) { *loops += !readers.empty(); split_waits.insert(t); } }
    } }
    return r;
}
size_t find_waits(Program& p) {
    size_t n = 0; for (auto& f : p.functions) if (only_reads(p, f)) p.only_read.insert(f.start); for (auto& f : p.functions) waiting_loads(p, f, &p.waited_in, &n); if (!p.careful_waits) { p.only_read.clear(); p.waited_in.clear(); } return n;      // without the option: as the first game was translated
}
static S as_volatile(S s) { for (const char* k : { "ld8(", "ld16(", "ld32(", "ld64(", "ldf(" }) for (size_t i = 0; (i = s.find(k, i)) != S::npos; i += strlen(k) + 1) if (!i || !isalnum((u8)s[i - 1])) s.insert(i + 2, "v"); return s; }

void Emitter::function(S& out, const Function& f, const char* linkage) {
    fn = &f;
    out += linkage; out += fmt("TM_FUNC(f_%08X) {\n", f.start);
    if (p.hooks.count(f.start)) out += fmt("{ tmx::Fn* h = tmx::g_code[(0x%X - tmx::g_code_begin) / 4]; if (h != f_%08X && !c.pad0) return h(c, m); c.pad0 = 0; }\n", f.start, f.start);
    keeps_frame = false;
    if (p.set_jump) for (u32 a : f.code) { u32 w = p.im.w(a); if (f_op(w) == 18 && w & 1 && jump_target(a, w) == p.set_jump) keeps_frame = true; }
    if (f.start == p.long_jump && f.start) out += "tmx::u32 jb = (tmx::u32)c.r[3];\n";
    const Scratch::Info* own = nullptr; if (scratch) if (const Scratch::Info& y = scratch->f[scratch->index.at(f.start)]; y.local) { own = &y; out += "tmx::Local l{}; l.so = c.so; " + scratch->in(y.li) + "\n"; } size_t nth = 0;
    std::set<u32> waits = waiting_loads(p, f); if (p.waited_in.count(f.start)) waits.insert(f.code.begin(), f.code.end()); u32 next = f.start; bool open = true;             // open: control can reach `next` from the line before
    for (u32 a : f.code) {
        if (a != next && open) die("hole in function %08X at %08X", f.start, next);
        at = a; u32 w = p.im.w(a);
        if (f.labels.count(a)) out += fmt("L%X:;\n", a);
        S s = one(w);
        if (s.empty()) { unsupported[a] = w; s = fmt("tmx::bad_instruction(c, 0x%X, 0x%08X);", a, w); }
        nth++; if (own) s = scratch->rewrite(s, p, *own, a, w, nth < f.code.size() && f.code[nth] == a + 4 ? own->live[nth] : ~0u);
        if (waits.count(a)) s = as_volatile(s);
        if (auto q = p.patches.find(a); q != p.patches.end()) {               // decided while the game runs: the option can be off, and then nothing is different
            const Patch& k = q->second; S on = fmt("if (tmx::code_state().on[tmx::%s]) ", k.group.c_str());
            if (k.kind == 3) s += "\n" + on + (k.rule == '/' || k.rule == '#' ? fmt("c.r[%u] = tmx::%s((u32)c.r[%u]);", k.reg, k.rule == '/' ? "rate_count" : "rate_number", k.reg) : fmt("c.%c[%u] = tmx::%s(c.%c[%u]);", k.file, k.reg, k.rule == '*' ? "rate_part" : k.rule == '^' ? "rate_keep" : "rate_mix", k.file, k.reg));
            else if (k.kind == 4) s = on + "{ if (tmx::code_state().tick) { " + s + " } } else { " + s + " }";
            else if (k.kind == 7) s += "\n" + on + fmt("if (!tmx::code_state().tick) c.cr[%u] = 0;", (w >> 23 & 7) * 4 + 2);
            else if (k.kind == 8) s = on + fmt("{ tmx::code_hook(c, m, 0x%Xu); bool yes = c.pad0; c.pad0 = 0; if (yes) { ", k.name | 0x80000000) + s + " } } else { " + s + " }";
            else if (k.kind == 5) s = on + "tmx::rate_step(c);\n" + s;
            else if (k.kind == 6) {                   // read_patches has let only lwz and stw through
                S ea = f_a(w) ? fmt("(tmx::u32)(c.r[%u] + %d)", f_a(w), f_imm(w)) : fmt("0x%Xu", (u32)f_imm(w));
                s = on + "{ " + (f_op(w) == 32 ? fmt("c.r[%u] = (tmx::u32)tmx::device_load(c, m, %s, 4);", f_d(w), ea.c_str()) : fmt("tmx::device_store(c, m, %s, (tmx::u32)c.r[%u], 4);", ea.c_str(), f_d(w))) + " } else { " + s + " }";
            }
            else if (k.kind == 1) s = on + fmt("tmx::code_hook(c, m, 0x%X);\n", a) + s; else { S n = k.kind == 2 ? fmt("tmx::code_hook(c, m, 0x%X);", a) : one(k.word); if (n.empty()) die("patch at %08X: %08X is not supported", a, k.word); s = on + "{ " + n + " } else { " + s + " }"; }
        }
        if (auto q = p.marks.find(a); q != p.marks.end()) s += fmt("\ntmx::code_marks[%u]++;", q->second);
        if (s != ";") { out += s; out += '\n'; }
        next = a + 4; open = !(is_jump(w) && !(w & 1) && jump_always(w));
    }
    if (open) { at = next - 4; S s = go(next); if (own) scratch->tails(s, *own); out += s; out += '\n'; }
    out += "}\n\n";
}
