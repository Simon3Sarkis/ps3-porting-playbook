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

// A switch: an offset is loaded with `lwzx` or `lwax`, added to the table's address and moved to CTR. The table lies right behind
// the bctr in every one of them, whatever register or TOC its address came from. It ends at the first word that is no offset
// to nearby code: what follows is an instruction, and those are far larger numbers.
static bool read_table(const Image& m, u32 at, Table& t) {
    u32 k = at - 4; while (k + 48 > at && (m.w(k) & 0xFC1FFFFF) != 0x7C0903A6) k -= 4;
    if (k + 48 <= at) return false;
    bool sum = false, load = false;
    for (u32 a = k - 4; a >= m.text && a + 80 > at; a -= 4) {
        u32 w = m.w(a); if (f_op(w) != 31) continue;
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
    if (m.toc) for (auto& s : m.segs) if (s.type == 1) for (u64 o = s.off; o + 8 <= s.off + s.fsz; o += 4)
        if (m.be(o + 4) == m.toc && m.code(m.be(o)) && s.va + (o - s.off) >= m.text_end) { p.starts.insert(m.be(o)); p.descriptors++; }
    if (m.toc) for (u32 a = m.text; a < m.text_end; a += 4) if (m.w(a) == 0x4E800420) {
        Table t; if (read_table(m, a, t)) p.tables[a] = t; else p.loose.push_back(a);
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
