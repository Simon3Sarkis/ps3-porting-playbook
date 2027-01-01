// See opened.h. All numbers in these files have the big end first. Every place and length comes from a file that somebody else has made: none is used before it was looked at.
#include "opened.h"
#include <algorithm>
#include <cstring>
#include <vector>
namespace tmx::ui::opened {
static uint64_t be(const std::string& b, size_t at, int n) { uint64_t v = 0; for (int i = 0; i < n; i++) v = v << 8 | (uint8_t)b[at + i]; return v; }
static bool inside(const std::string& b, uint64_t at, uint64_t n) { return at <= b.size() && n <= b.size() - at; }
static const char kElf[] = "\x7f" "ELF\2\2\1";                       // 64 bits, big end first
Head head_of(const void* first, size_t n) {
    const auto* b = (const uint8_t*)first; if (n >= 4 && !memcmp(b, "\x7f" "ELF", 4)) return Head::ELF; if (n < 4 || memcmp(b, "SCE\0", 4)) return Head::NONE; if (n < 32) return Head::LOCKED;
    return b[8] & 0x80 && !b[10] && b[11] == 1 ? Head::DEBUG : Head::LOCKED;      // the number of its key at 8: 0x8000 says that there is none. 1 at 10: a program
}
// ---- zlib's format: the maker's tool can pack the pieces of a debug SELF
struct Bits { const uint8_t *p, *end; uint32_t have = 0; int n = 0; bool bad = false; uint32_t get(int k) { while (n < k) { if (p == end) { bad = true; return 0; } have |= (uint32_t)*p++ << n; n += 8; } const uint32_t v = have & ((1u << k) - 1); have >>= k; n -= k; return v; } };
// How a Huffman code's table is built and a code is read bit by bit (Codes::make, Codes::get) follows construct() and decode() of puff 2.3, Copyright (C) 2002-2013 Mark Adler, zlib licence.
// This is an ALTERED version, rewritten and shortened in C++, and not the original software. The whole notice: launcher/packaging/licenses/puff.txt
struct Codes { uint16_t count[16]{}, sign[288]{}; void make(const uint8_t* length, int n) { memset(count, 0, sizeof count); for (int i = 0; i < n; i++) count[length[i]]++; count[0] = 0; uint16_t at[16]{}; for (int i = 1; i < 15; i++) at[i + 1] = at[i] + count[i]; for (int i = 0; i < n; i++) if (length[i]) sign[at[length[i]]++] = (uint16_t)i; }
    int get(Bits& b) const { int code = 0, first = 0, index = 0; for (int l = 1; l < 16; l++) { code |= (int)b.get(1); if (b.bad) return -1; const int c = count[l]; if (code - c < first) return sign[index + code - first]; index += c; first = (first + c) << 1; code <<= 1; } return -1; } };
static bool unpack(const uint8_t* from, size_t bytes, std::string& o, size_t should) {      // exactly `should` bytes, or it is damaged
    static const uint16_t lb[] = { 3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258 }, le[] = { 0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0 }, db[] = { 1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577 }, de[] = { 0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13 };
    if (bytes < 6 || (from[0] & 15) != 8 || from[1] & 32) return false; Bits b{ from + 2, from + bytes }; o.clear(); o.reserve(should);
    for (bool last = false; !last;) {
        last = b.get(1); const uint32_t kind = b.get(2); if (b.bad || kind == 3) return false;
        if (!kind) { b.have = 0; b.n = 0; if (b.end - b.p < 4) return false; const size_t n = b.p[0] | b.p[1] << 8; if ((n ^ 0xFFFF) != (size_t)(b.p[2] | b.p[3] << 8) || (size_t)(b.end - b.p) < 4 + n || o.size() + n > should) return false; o.append((const char*)b.p + 4, n); b.p += 4 + n; continue; }
        Codes signs, ways; uint8_t l[320]{}; if (kind == 1) { for (int i = 0; i < 288; i++) l[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8; signs.make(l, 288); memset(l, 5, 30); ways.make(l, 30); }
        else { const int n = (int)b.get(5) + 257, d = (int)b.get(5) + 1, c = (int)b.get(4) + 4; if (b.bad || n > 286 || d > 30) return false; static const uint8_t order[] = { 16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15 }; uint8_t k[19]{}; for (int i = 0; i < c; i++) k[order[i]] = (uint8_t)b.get(3); Codes of; of.make(k, 19);
            for (int i = 0; i < n + d;) { const int s = of.get(b); if (s < 0) return false; if (s < 16) { l[i++] = (uint8_t)s; continue; } if (s == 16 && !i) return false; const uint8_t what = s == 16 ? l[i - 1] : 0; int again = s == 16 ? 3 + (int)b.get(2) : s == 17 ? 3 + (int)b.get(3) : 11 + (int)b.get(7); if (b.bad || i + again > n + d) return false; while (again--) l[i++] = what; } signs.make(l, n); ways.make(l + n, d); }
        for (;;) { const int s = signs.get(b); if (s < 0) return false; if (s < 256) { if (o.size() >= should) return false; o += (char)s; continue; } if (s == 256) break; if (s > 285) return false; size_t n = lb[s - 257] + b.get(le[s - 257]); const int w = ways.get(b); if (w < 0 || w > 29) return false; const size_t far_ = db[w] + b.get(de[w]); if (b.bad || far_ > o.size() || o.size() + n > should) return false; while (n--) o += o[o.size() - far_]; }
    }
    return o.size() == should;
}
// ---- the ELF and its tables
struct Piece { uint32_t kind, flags; uint64_t at, place, other, bytes, room, step; };      // one line of the program's table: bytes of the file from `at` on lie at `place` in the memory, which gets `room`
static bool pieces(const std::string& e, std::vector<Piece>& v) {
    v.clear(); if (e.size() < 64 || memcmp(e.data(), kElf, 7)) return false; const uint64_t at = be(e, 32, 8), n = be(e, 56, 2); if (be(e, 54, 2) != 56 || !n || n > 64 || !inside(e, at, n * 56)) return false;
    for (uint64_t i = 0; i < n; i++) { const size_t a = (size_t)(at + 56 * i); v.push_back({ (uint32_t)be(e, a, 4), (uint32_t)be(e, a + 4, 4), be(e, a + 8, 8), be(e, a + 16, 8), be(e, a + 24, 8), be(e, a + 32, 8), be(e, a + 40, 8), be(e, a + 48, 8) }); } return true;
}
static uint64_t sections(const std::string& e, uint64_t& at) { at = be(e, 40, 8); const uint64_t n = be(e, 60, 2); return at && be(e, 58, 2) == 64 ? n * 64 : 0; }      // bytes of the second table
// The head of a debug SELF says where the two tables are and where each piece of the first one is: behind the head lies the whole ELF as it was, or its pieces lie apart, packed or not
static bool from_pieces(const std::string& f, std::string& e, bool& whole) {
    if (f.size() < 0x50 || be(f, 32, 8) != 3) return false; const uint64_t head = be(f, 16, 8), elf = be(f, 48, 8), table = be(f, 56, 8), second = be(f, 64, 8), where = be(f, 72, 8); if (!inside(f, elf, 64)) return false; e = f.substr((size_t)elf, 64); if (memcmp(e.data(), kElf, 7)) return false;
    const uint64_t at = be(e, 32, 8), n = be(e, 56, 2); uint64_t at2, n2 = sections(e, at2); if (be(e, 54, 2) != 56 || !n || n > 64 || at > kMost || !inside(f, table, n * 56) || !inside(f, where, n * 32)) return false; if (!second || !inside(f, second, n2)) n2 = 0;
    auto lay = [&](uint64_t to, const char* from, size_t k) { if (to > kMost || k > kMost) return false; if (e.size() < to + k) e.resize((size_t)(to + k)); memcpy(&e[(size_t)to], from, k); return true; };
    if (!lay(at, &f[(size_t)table], (size_t)n * 56)) return false; std::vector<Piece> v; if (!pieces(e, v)) return false; whole = true;
    for (size_t i = 0; i < v.size(); i++) { if (!v[i].bytes) continue; const size_t w = (size_t)(where + 32 * i); const uint64_t from = be(f, w, 8), k = be(f, w + 8, 8); const uint32_t how = (uint32_t)be(f, w + 16, 4); if (!inside(f, from, k) || v[i].bytes > kMost) return false; whole &= how != 2 && from == head + v[i].at;
        if (how == 2) { std::string t; if (!unpack((const uint8_t*)&f[(size_t)from], (size_t)k, t, (size_t)v[i].bytes) || !lay(v[i].at, t.data(), t.size())) return false; } else if (k != v[i].bytes || !lay(v[i].at, &f[(size_t)from], (size_t)k)) return false; }
    if (n2 && !lay(at2, &f[(size_t)second], (size_t)n2)) return false; if (!n2) memset(&e[40], 0, 8), memset(&e[60], 0, 4); return true;
}
bool unwrap(std::string& f) {
    const Head h = head_of(f.data(), f.size()); if (h == Head::ELF) return true; if (h != Head::DEBUG || f.size() > kMost) return false; std::string e; bool whole = false; const bool made = from_pieces(f, e, whole); if (made && !whole) { f = std::move(e); return true; }
    const uint64_t head = be(f, 16, 8); std::string all; std::vector<Piece> v; bool right = inside(f, head, 64); if (right) all = f.substr((size_t)head), right = pieces(all, v); for (auto& p : v) right &= !p.bytes || inside(all, p.at, p.bytes); if (right) { f = std::move(all); return true; }
    if (made) f = std::move(e); return made;
}
// The tables as text (tools/program_frame.py): "elf HEX", then "piece HEX" and "section HEX" for each line of the two
static bool tables(const std::string& t, std::string& head, std::string& first, std::string& second) {
    for (size_t a = 0; a < t.size();) { const size_t b = std::min(t.find('\n', a), t.size()); std::string l = t.substr(a, b - a); a = b + 1; if (!l.empty() && l.back() == '\r') l.pop_back(); const size_t k = l.find(' '); if (l.empty() || l[0] == ';' || k == l.npos) continue; std::string* to = l.compare(0, k, "elf") == 0 ? &head : l.compare(0, k, "piece") == 0 ? &first : l.compare(0, k, "section") == 0 ? &second : nullptr; if (!to) return false;
        for (size_t i = k + 1; i + 1 < l.size(); i += 2) { int v = 0; for (int j : { 0, 1 }) { const char c = l[i + j]; const int x = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; if (x < 0) return false; v = v << 4 | x; } *to += (char)v; } }
    return head.size() == 64 && !first.empty() && first.size() == be(head, 56, 2) * 56 && second.size() == be(head, 60, 2) * 64;
}
std::string laid(const std::string& e, const std::string& frame) {
    std::vector<Piece> have; if (!pieces(e, have)) return {}; for (auto& p : have) if (p.bytes > kMost || (p.bytes && !inside(e, p.at, p.bytes))) return {}; std::string head, first, second; std::vector<Piece> want;
    if (frame.empty()) { head = e.substr(0, 64); first = e.substr((size_t)be(e, 32, 8), have.size() * 56); uint64_t at, n = sections(e, at); if (!n || !inside(e, at, n)) return {}; second = e.substr((size_t)at, (size_t)n); want = have; }
    else { if (!tables(frame, head, first, second) || be(head, 24, 8) != be(e, 24, 8) || be(head, 16, 4) != be(e, 16, 4)) return {};      // it begins at another place, or is of another kind
        std::string t = head; const uint64_t at = be(head, 32, 8); if (at > kMost) return {}; t.resize((size_t)at + first.size()); memcpy(&t[(size_t)at], first.data(), first.size()); if (!pieces(t, want)) return {}; }
    uint64_t end = std::max(be(head, 32, 8) + first.size(), second.empty() ? 0 : be(head, 40, 8) + second.size()); for (auto& p : want) if (p.bytes) end = std::max(end, p.at + p.bytes); if (end > kMost) return {}; std::string o((size_t)end, '\0');
    auto loaded = [](const Piece& p) { return p.kind == 1 && p.room; }; size_t n = 0, k = 0; for (auto& p : have) n += loaded(p); for (auto& p : want) k += loaded(p); if (n != k) return {};      // something was put in, or is gone
    for (auto& p : want) {
        if (!loaded(p)) { if (!frame.empty()) continue; if (p.bytes) memcpy(&o[(size_t)p.at], &e[(size_t)p.at], (size_t)p.bytes); continue; }      // the others lie inside of those that are loaded; by its own tables each is taken as it is
        const Piece* h = nullptr; for (auto& x : have) if (loaded(x) && x.place == p.place && x.room == p.room) h = &x; if (!h) return {};
        memcpy(&o[(size_t)p.at], &e[(size_t)h->at], (size_t)std::min(p.bytes, h->bytes)); for (uint64_t i = p.bytes; i < h->bytes; i++) if (e[(size_t)(h->at + i)]) return {}; }      // what the file does not bring the console fills with zeros
    memcpy(&o[0], head.data(), 64); memcpy(&o[(size_t)be(head, 32, 8)], first.data(), first.size()); if (!second.empty()) memcpy(&o[(size_t)be(head, 40, 8)], second.data(), second.size()); return o;
}
}
