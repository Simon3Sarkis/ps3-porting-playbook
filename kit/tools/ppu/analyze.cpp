// Loads the executable and finds its code: functions, jump tables, import stubs.
#include "ppu.h"
#include <algorithm>

static u64 be64(const Image& m, size_t o) { return (u64)m.be(o) << 32 | m.be(o + 4); }
static u32 be16(const Image& m, size_t o) { return (u32)m.d[o] << 8 | m.d[o + 1]; }

s64 Image::off(u32 va) const {
    for (auto& s : segs) if (s.type == 1 && va >= s.va && va - s.va + 4 <= s.fsz) return (s64)(va - s.va + s.off);
    return -1;
}

void Image::load(const char* path) {
    FILE* f = fopen(path, "rb"); if (!f) die("cannot open %s", path);
    fseek(f, 0, SEEK_END); d.resize(ftell(f)); fseek(f, 0, SEEK_SET);
    if (fread(d.data(), 1, d.size(), f) != d.size()) die("cannot read %s", path);
    fclose(f);
    if (d.size() < 64 || be(0) != 0x7F454C46 || d[4] != 2 || be16(*this, 18) != 21) die("%s is not a PPC64 ELF (still encrypted?)", path);
    size_t ph = be64(*this, 32), sh = be64(*this, 40); u32 pn = be16(*this, 56), sn = be16(*this, 60);
    entry = (u32)be64(*this, 24);
    if (ph + pn * 56 > d.size() || sh + sn * 64 > d.size()) die("damaged ELF headers");
    size_t param = 0;
    for (u32 i = 0; i < pn; i++) {
        size_t o = ph + i * 56; Seg s{ be(o), be(o + 4), be64(*this, o + 8), be64(*this, o + 16), be64(*this, o + 32) };
        if (s.off + s.fsz > d.size()) die("segment %u outside the file", i);
        segs.push_back(s); if (s.type == 0x60000002 && s.fsz >= 32) param = s.off;
    }
    text = ~0u;
    for (u32 i = 0; i < sn; i++) {
        size_t o = sh + i * 64; if (be(o + 4) != 1 || !(be64(*this, o + 8) & 4)) continue;
        u32 va = (u32)be64(*this, o + 16), n = (u32)be64(*this, o + 32); if (!n) continue;
        text = std::min(text, va); text_end = std::max(text_end, va + n);
    }
    if (!text_end) die("no code sections");
    text_end &= ~3u;
    if (!param) return;                               // not a console executable (tests)
    toc = w(entry + 4);
}

static void read_imports(Image& m) {
    for (auto& s : m.segs) if (s.type == 0x60000002) {
        u32 a = m.be(s.off + 24), end = m.be(s.off + 28);
        while (a < end) {
            size_t o = m.off(a); u32 size = m.d[o] ? m.d[o] : 0x2C, n = be16(m, o + 6);
            std::string lib = (const char*)&m.d[m.off(m.be(o + 16))];
            u32 nids = m.be(o + 20), slots = m.be(o + 24);
            for (u32 i = 0; i < n; i++) m.imports.push_back({ lib, m.w(nids + 4 * i), m.w(slots + 4 * i), slots + 4 * i });
            a += size;
        }
    }
}

// A switch: an offset is loaded with `lwzx` or `lwax`, or in code that was not optimised with `add` and a plain `lwz x,0(sum)`, added to the table's address and moved to CTR. The table lies right behind
// the bctr in every one of them, whatever register or TOC its address came from. It ends at the first word that is no offset
// to nearby code: what follows is an instruction, and those are far larger numbers.
static bool read_table(const Image& m, u32 at, Table& t) {
    u32 k = at - 4; while (k + 48 > at && (m.w(k) & 0xFC1FFFFF) != 0x7C0903A6) k -= 4;
    if (k + 48 <= at) return false;
    bool sum = false, load = false;
    for (u32 a = k - 4; a >= m.text && a + 80 > at; a -= 4) {
        u32 w = m.w(a); if (sum && f_op(w) == 32 && !f_imm(w)) { for (u32 b = a - 4; b >= m.text && b + 16 >= a; b -= 4) if (f_op(m.w(b)) == 31 && f_xo(m.w(b)) == 266 && f_d(m.w(b)) == f_a(w)) load = true; if (load) break; }
        if (f_op(w) != 31) continue;
        if (!sum) sum = f_xo(w) == 266 && f_d(w) == f_d(m.w(k)); else if (f_xo(w) == 23 || f_xo(w) == 341) { load = true; break; }
    }
    if (!load) return false;
    t.base = at + 4; u32 first = m.text_end;          // the table cannot reach past the nearest code it leads to
    for (u32 a = t.base; a < first; a += 4) {
        u32 to = t.base + m.w(a); if (!m.code(to) || (to > at ? to - at : at - to) >= 0x40000) break;
        if (to > at) first = std::min(first, to);
        t.targets.push_back(to);
    }
    return !t.targets.empty();
}

// A jump into a row of stores, as a fast memory fill has it: CTR is the address behind the bctr, a constant, plus or minus a value of which only a few bits can be set (rlwinm). Every value of those bits is a target.
// Only this shape is taken: straight code from the constant to the mtctr, nothing between the mtctr and the bctr that changes CTR or calls, and the lowest target right behind the bctr. Everything else stays a jump through
// a pointer, and the switch that is written has a loud default as well.
struct Masked { bool known = false; u32 base = 0, mask = 0; bool minus = false; };   // base + (x & mask), or base - (x & mask)
static bool read_row(const Image& m, u32 at, Table& t) {
    u32 k = at - 4;
    for (;; k -= 4) {                                 // a loop may lie in between, but none that counts with CTR
        if (k < m.text + 4 || k + 128 < at) return false;
        u32 w = m.w(k); if ((w & 0xFC1FFFFF) == 0x7C0903A6) break;
        if (is_jump(w) && (w & 1 || jump_always(w) || (f_op(w) != 18 && !(f_d(w) & 4)))) return false;
    }
    u32 b = k; while (b - 4 >= m.text && b + 96 > k && !is_jump(m.w(b - 4))) b -= 4;
    Masked r[32];
    for (u32 a = b; a < k; a += 4) {
        u32 w = m.w(a), o = f_op(w), d = f_d(w), x = f_a(w), y = f_b(w), to = d, mb = w >> 6 & 31, me = w >> 1 & 31; Masked v;
        if (o == 46 || (o == 31 && (f_xo(w) == 533 || f_xo(w) == 597))) return false;      // loads of several registers
        if ((o == 14 || o == 15) && (!x || r[x].known)) { if (x) v = r[x]; v.known = true; v.base += o == 15 ? (u32)f_imm(w) << 16 : (u32)f_imm(w); }
        else if (o == 8 && r[x].known) { v = r[x]; v.base = (u32)f_imm(w) - v.base; v.minus = !v.minus; }
        else if (o == 21) { to = x; if (mb <= me) v = { true, 0, ~0u >> mb & ~0u << (31 - me), false }; }
        else if (o == 31 && f_xo(w) == 266 && r[x].known && r[y].known && !(r[x].mask && r[y].mask)) v = { true, r[x].base + r[y].base, r[x].mask | r[y].mask, r[x].mask ? r[x].minus : r[y].minus };
        else r[x] = {};                               // some instructions write their second register
        r[to] = v;
    }
    const Masked& c = r[f_d(m.w(k))]; if (!c.known || !c.mask || c.mask & 3 || c.mask > 0xFC) return false;
    for (u32 x = c.mask;; x = (x - 1) & c.mask) {
        u32 to = c.minus ? c.base - x : c.base + x; if (!m.code(to) || to <= at) return false;
        t.targets.push_back(to); if (!x) break;
    }
    std::sort(t.targets.begin(), t.targets.end()); t.base = at + 4; return t.targets[0] == t.base;
}

static Function walk(const Program& p, u32 start, u32 end, std::vector<u32>& found) {
    const Image& m = p.im; Function f; f.start = start; f.end = end;
    std::vector<bool> seen((end - start) / 4); std::vector<u32> todo{ start };
    auto go = [&](u32 t) {
        if (t >= start && t < end) { f.labels.insert(t); todo.push_back(t); }
        else if (m.code(t)) found.push_back(t);
    };
    while (!todo.empty()) {
        u32 a = todo.back(); todo.pop_back();
        for (;; a += 4) {
            if (a >= end) { if (m.code(a)) found.push_back(a); break; } // runs into the next function
            if (seen[(a - start) / 4]) break;
            seen[(a - start) / 4] = true;
            u32 w = m.w(a); if (!is_jump(w)) continue;
            bool link = w & 1;
            if (f_op(w) != 19) {
                u32 t = jump_target(a, w);
                if (!link) go(t); else if (t != a + 4 && m.code(t)) found.push_back(t);
            } else if (auto t = p.tables.find(a); t != p.tables.end()) for (u32 x : t->second.targets) go(x);
            if (!link && jump_always(w)) break;
        }
    }
    for (u32 i = 0; i < seen.size(); i++) if (seen[i]) f.code.push_back(start + 4 * i);
    return f;
}

void find_code(Program& p, const std::set<u32>& extra) {
    Image& m = p.im;
    read_imports(m);
    for (u32 i = 0; i < m.imports.size(); i++) { p.stubs[m.imports[i].stub] = i; p.starts.insert(m.imports[i].stub); }
    p.starts.insert(extra.begin(), extra.end());
    // A descriptor is { function, TOC }. A program whose TOC outgrows 64 KB has several: the linker gives each part of it one of its own. The entry point's is known; another one is a word of the data
    // that stands behind at least 64 addresses of code and lies in the same segment as the first. The first program with three of them had 9,000 to 13,000 descriptors for each, and the next word of that segment 5; words from
    // elsewhere (SPU code that looks like it) came to 369. And most of the different addresses in front of it have to lie behind the end of a function: a program with a single TOC had tables of records in which two small
    // numbers in one word looked like an address of code and a pointer into the data followed, up to 2,017 times for the same pointer. That made 18 TOCs more, and functions cut into pieces, one every 4 bytes.
    std::map<u32, u32> tocs; std::map<u32, std::set<u32>> from; auto near = [&](u32 t) { for (auto& s : m.segs) if (s.type == 1 && m.toc >= s.va && m.toc < s.va + s.fsz + 0x10000) return t >= s.va && t < s.va + s.fsz + 0x10000; return false; };
    if (m.toc) for (auto& s : m.segs) if (s.type == 1) for (u64 o = s.off; o + 8 <= s.off + s.fsz; o += 4)
        if (m.code(m.be(o)) && s.va + (o - s.off) >= m.text_end) if (u32 t = m.be(o + 4); !(t & 3) && near(t)) tocs[t]++, from[t].insert(m.be(o));
    auto starts = [&](u32 t) { size_t n = 0; for (u32 a : from[t]) { u32 w = a > m.text ? m.w(a - 4) : 0; n += !w || w == 0x60000000 || w == 0x4E800020 || w == 0x4E800420 || (w & 0xFC000001) == 0x48000000; } return n * 2 > from[t].size(); };      // padding, blr, bctr, b
    // One with fewer is told by the code: a call into a part with another TOC goes through a stub `std r2, 28(r1); addis r2, r2, HIGH; addi r2, r2, LOW`, which adds the distance between the two. A word that lies such a
    // distance from a known TOC, either way, is one too (seen: a part with 34 descriptors, while a word of ordinary data stood behind 63 addresses)
    std::set<u32> steps, real; for (u32 a = m.text; a + 12 <= m.text_end; a += 4) if (m.w(a) == 0xF8410028 && m.w(a + 4) >> 16 == 0x3C42 && m.w(a + 8) >> 16 == 0x3842) steps.insert((m.w(a + 4) << 16) + (u32)(int32_t)(int16_t)m.w(a + 8));
    for (auto& t : tocs) if (t.first == m.toc || (t.second >= 64 && starts(t.first))) real.insert(t.first);
    for (bool more = true; more;) { more = false; for (auto& t : tocs) if (!real.count(t.first)) for (u32 r : real) if (steps.count(t.first - r) || steps.count(r - t.first)) { real.insert(t.first); more = true; break; } }
    for (auto t = tocs.begin(); t != tocs.end();) if (!real.count(t->first)) t = tocs.erase(t); else ++t;
    if (tocs.size() > 1) { printf("%zu TOCs:", tocs.size()); for (auto& t : tocs) printf(" %X (%u descriptors)", t.first, t.second); printf("\n"); }
    if (m.toc) for (auto& s : m.segs) if (s.type == 1) for (u64 o = s.off; o + 8 <= s.off + s.fsz; o += 4)
        if (tocs.count(m.be(o + 4)) && m.code(m.be(o)) && s.va + (o - s.off) >= m.text_end) { p.starts.insert(m.be(o)); p.descriptors++; }
    for (u32 a = m.text; a < m.text_end; a += 4) if (m.w(a) == 0x4E800420) {
        Table t; if ((m.toc && read_table(m, a, t)) || read_row(m, a, t)) { p.tables[a] = t; continue; }
        auto s = p.stubs.upper_bound(a); if (s == p.stubs.begin() || a - (--s)->first >= 32) p.loose.push_back(a);      // the last word of an import stub is none: it is written as a call of the import
    }
    // setjmp and longjmp: align the buffer in r3, then save or load r1, r2 and the rest
    for (u32 a = m.text; a + 16 <= m.text_end; a += 4) if (m.w(a) == 0x3863000F && m.w(a + 4) == 0x786306E4) {
        u32* to = m.w(a + 8) == 0xF8230000 && m.w(a + 12) == 0xF8430008 ? &p.set_jump : m.w(a + 8) == 0xE8230000 && m.w(a + 12) == 0xE8430008 ? &p.long_jump : nullptr;
        if (!to) continue;
        if (*to) die("two candidates for setjmp or longjmp: %08X and %08X", *to, a);
        *to = a; p.starts.insert(a);
    }
    if (!p.set_jump != !p.long_jump) die("setjmp without longjmp, or the other way round");
    // Every function shows further ones and may turn out to contain one; again until nothing is new.
    for (;;) {
        std::vector<u32> s(p.starts.begin(), p.starts.end());
        std::vector<Function> fs(s.size()); std::vector<std::vector<u32>> found(s.size());
        parallel(s.size(), [&](size_t i) { if (!p.stubs.count(s[i])) fs[i] = walk(p, s[i], i + 1 < s.size() ? s[i + 1] : m.text_end, found[i]); });
        size_t before = p.starts.size();
        for (auto& v : found) p.starts.insert(v.begin(), v.end());
        if (p.starts.size() != before) continue;
        for (auto& f : fs) if (f.start) p.functions.push_back(std::move(f));
        return;
    }
}
