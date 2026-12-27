// Finds the game's vertex and fragment programs in its files: see programs.h.
#include "programs.h"
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <thread>
#include <unordered_set>
namespace tmx::rt::gpu {
// ---- zlib, written after RFC 1950 and 1951
namespace {
struct Bits {
    const u8 *p, *end; u64 hold = 0; u32 count = 0; bool over = false;
    void fill() { while (count <= 56) { if (p < end) hold |= (u64)*p++ << count; else if (p++ > end + 16) { over = true; p--; } count += 8; } }      // zeros behind the end: counted, so that a damaged piece ends
    u32 take(u32 n) { fill(); u32 x = (u32)(hold & ((1ull << n) - 1)); hold >>= n; count -= n; return x; }
};
struct Code {                                                         // a set of prefix codes: 10 bits at once from a table, the rare longer ones bit by bit
    u16 quick[1024], symbol[320]; u16 number[16], first[16], index[16];
    bool make(const u8* length, u32 n) {
        memset(number, 0, sizeof number); for (u32 i = 0; i < n; i++) number[length[i]]++; number[0] = 0; u32 code = 0, at = 0; for (u32 l = 1; l < 16; l++) { code <<= 1; first[l] = (u16)code; index[l] = (u16)at; code += number[l]; at += number[l]; if (code > 1u << l) return false; }
        u16 next[16]; memcpy(next, index, sizeof next); for (u32 i = 0; i < n; i++) if (length[i]) symbol[next[length[i]]++] = (u16)i; memset(quick, 0, sizeof quick);
        for (u32 l = 1; l <= 10; l++) for (u32 k = 0; k < number[l]; k++) { u32 c = first[l] + k, r = 0; for (u32 b = 0; b < l; b++) r |= (c >> b & 1) << (l - 1 - b); for (; r < 1024; r += 1u << l) quick[r] = (u16)(symbol[index[l] + k] << 4 | l); } return true;
    }
    int get(Bits& b) const { b.fill(); if (u16 q = quick[b.hold & 1023]) { b.hold >>= q & 15; b.count -= q & 15; return q >> 4; } u32 c = 0; for (u32 l = 1; l < 16; l++) { c = c << 1 | (u32)(b.hold >> (l - 1) & 1); if (c < (u32)first[l] + number[l] && c >= first[l]) { b.hold >>= l; b.count -= l; return symbol[index[l] + c - first[l]]; } } return -1; }
};
}
bool inflate(const u8* from, size_t bytes, u8* to, size_t room) {
    if (bytes < 6 || (from[0] & 15) != 8 || (from[0] << 8 | from[1]) % 31 || from[1] & 32) return false; Bits b{ from + 2, from + bytes }; u8 *o = to, *end = to + room; Code letters, distances;
    static const u16 base[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 }, far_base[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
    static const u8 more[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 }, order[19] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };
    for (bool last = false; !last;) {
        last = b.take(1); u32 kind = b.take(2); u8 length[320]{};
        if (kind == 0) { b.take(b.count & 7); u32 n = b.take(16), not_n = b.take(16); if ((n ^ not_n) != 0xFFFF || (size_t)(end - o) < n) return false; while (n && b.count) { *o++ = (u8)b.take(8); n--; if (b.over) return false; if (b.count <= 56 && b.count % 8 == 0 && n) { b.p -= b.count / 8; b.hold = 0; b.count = 0; if (b.p > b.end || (size_t)(b.end - b.p) < n) return false; memcpy(o, b.p, n); o += n; b.p += n; n = 0; } } continue; }
        if (kind == 1) { for (u32 i = 0; i < 288; i++) length[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8; letters.make(length, 288); memset(length, 5, 30); distances.make(length, 30); }
        else if (kind == 2) {
            u32 n = b.take(5) + 257, d = b.take(5) + 1, c = b.take(4) + 4; if (n > 286) return false; for (u32 i = 0; i < c; i++) length[order[i]] = (u8)b.take(3); Code codes; if (!codes.make(length, 19)) return false; memset(length, 0, sizeof length);
            for (u32 i = 0; i < n + d;) { int x = codes.get(b); if (x < 0 || b.over) return false; if (x < 16) { length[i++] = (u8)x; continue; } u32 r = x == 16 ? 3 + b.take(2) : x == 17 ? 3 + b.take(3) : 11 + b.take(7); u8 v = 0; if (x == 16) { if (!i) return false; v = length[i - 1]; } if (i + r > n + d) return false; while (r--) length[i++] = v; }
            u8 far_length[32]{}; memcpy(far_length, length + n, d); if (!letters.make(length, n) || !distances.make(far_length, d)) return false;
        } else return false;
        for (;;) {
            int x = letters.get(b); if (x < 0 || b.over) return false; if (x < 256) { if (o == end) return false; *o++ = (u8)x; continue; } if (x == 256) break; if (x > 285) return false;
            u32 n = base[x - 257] + b.take(more[x - 257]); int d = distances.get(b); if (d < 0 || d > 29) return false; u32 back = far_base[d] + b.take(d < 2 ? 0 : (u32)d / 2 - 1); if (back > (size_t)(o - to) || n > (size_t)(end - o)) return false; if (back >= n) { memcpy(o, o - back, n); o += n; } else for (; n; n--, o++) *o = *(o - back);
        }
    }
    if (o != end || b.over) return false; b.take(b.count & 7); u32 sum = 0; for (int i = 0; i < 4; i++) sum = sum << 8 | b.take(8); u32 x = 1, y = 0; for (size_t i = 0; i < room;) { size_t stop = std::min(room, i + 5552); for (; i < stop; i++) { x += to[i]; y += x; } x %= 65521; y %= 65521; } return sum == (y << 16 | x);
}

// ---- archives: a head, a table of files (hash, first block, size, place), a table of block sizes. File 0 is the list of names. A block of size 0 or of its full size is stored as it is
static std::wstring wide(const std::string& s) { std::wstring w(MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0), 0); MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), (int)w.size()); return w; }
static std::string narrow(const std::wstring& w) { std::string s(WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr), 0); WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), (int)s.size(), nullptr, nullptr); return s; }
static u64 big(const u8* p, u32 n) { u64 x = 0; while (n--) x = x << 8 | *p++; return x; }
bool read_archive(const std::string& file, const std::function<bool(const std::string&)>& wanted, const std::function<bool(const std::string&, u64, const u8*, size_t)>& take, std::string* trouble) {
    auto bad = [&](const std::string& why) { if (trouble) *trouble = file + ": " + why; return false; }; struct Closed { FILE* f; ~Closed() { if (f) fclose(f); } } f{ _wfopen(wide(file).c_str(), L"rb") }; if (!f.f) return bad("cannot be opened");
    u8 h[32]; if (fread(h, 1, 32, f.f) != 32 || memcmp(h, "PSAR", 4)) return bad("is not an archive"); if (memcmp(h + 8, "zlib", 4)) return bad("is packed in a way that is not known"); u32 toc = (u32)big(h + 12, 4), row = (u32)big(h + 16, 4), n = (u32)big(h + 20, 4), block = (u32)big(h + 24, 4);
    if (toc < 32 || toc > 64u << 20 || row != 30 || (u64)n * row > toc - 32 || block < 0x1000 || block > 16u << 20) return bad("has a wrong table"); std::vector<u8> t(toc - 32), in(block), out(block); if (fread(t.data(), 1, t.size(), f.f) != t.size()) return bad("is too short");
    u32 w = block <= 0x10000 ? 2 : block <= 0x1000000 ? 3 : 4; const u8* sizes = t.data() + (size_t)n * row; size_t blocks = (t.size() - (size_t)n * row) / w; std::vector<std::string> names; bool all = true; std::string what;
    auto one = [&](u32 i, const std::function<bool(u64, const u8*, size_t)>& to) {
        const u8* e = &t[(size_t)i * row]; u64 k = big(e + 16, 4), size = big(e + 20, 5), at = big(e + 25, 5); if (_fseeki64(f.f, (long long)at, SEEK_SET)) return false;
        for (u64 got = 0; got < size; k++) { if (k >= blocks) return false; u32 full = (u32)std::min<u64>(block, size - got), packed = (u32)big(sizes + k * w, w); if (!packed) packed = full == block ? block : full; if (packed > block || fread(in.data(), 1, packed, f.f) != packed) return false; const u8* p = in.data(); if (packed != full) { p = out.data(); if (!inflate(in.data(), packed, out.data(), full)) { all = false; what = "a damaged block in " + (i && i <= names.size() ? names[i - 1] : "the list of names"); memset(out.data(), 0, full); } } if (!to(got, p, full)) return true; got += full; }
        return true;
    };
    std::string list; if (!n || !one(0, [&](u64, const u8* p, size_t k) { list.append((const char*)p, k); return true; })) return bad("has no list of names"); for (size_t i = 0; i <= list.size();) { size_t e = std::min(list.find('\n', i), list.size()); names.push_back(list.substr(i, e - i)); i = e + 1; }
    for (u32 i = 1; i < n; i++) { const std::string name = i <= names.size() ? names[i - 1] : ""; if (!wanted(name)) continue; bool go = true; if (!one(i, [&](u64 at, const u8* p, size_t k) { go = take(name, at, p, k); return go; })) return bad("ends inside " + name); if (!go) return true; } return all || bad(what);
}

// ---- programs
// The older form (CgBinaryProgram, what sce-cgc writes and cellGcmCgInitProgram opens): profile 7003 vertex, 7004 fragment; revision, whole size, number of parameters, their place, place of the part below, size of the text, its place.
// The part below: a vertex program has its number of instructions first; a fragment program has that, its inputs, ..., and from byte 18 on: registers, half precision results, writes a depth, drops pixels. It gets the head of the newer form, so that nobody else has to know both
// Layout and bits as RPCS3 describes them (CgBinaryProgram.h, gcm_enums.h; facts only, no code of theirs). Games also set 0x8000 in register 0x1D60 (seen); nothing here reads it, so it is left out
static bool older_program_at(const u8* p, size_t bytes, size_t& whole, Program* to) {
    whole = 0; if (bytes < 32) return false; const bool fragment = p[3] == 0x5C; auto w = [&](u32 i) { return (u32)big(p + i * 4, 4); }; const u32 all = w(2), part = w(5), n = w(6), text = w(7);
    if (all > 1u << 18 || !n || n & 15 || n > (fragment ? 1024u : 512u) * 16 || part < 32 || part > all || all - part < 24 || text < 32 || text > all || n > all - text) return false; whole = text + (size_t)n; if (bytes < std::max<size_t>(whole, part + 24)) return false;
    const u8 *q = p + part, *t = p + text; if (big(q, 4) * 16 != n) return whole = 0, false; if (!fragment) { for (u32 i = 0; i < n; i += 16) if ((t[i + 15] & 1) != (i + 16 == n)) return whole = 0, false; }
    if (to) {
        to->fragment = fragment; memset(to->head, 0, 32); memcpy(to->head, "CGB", 4); to->head[8] = (u8)(n >> 8); to->head[9] = (u8)n; to->head[10] = fragment; to->text.assign(t, t + n);
        if (fragment) { memcpy(to->head + 12, q + 4, 4); const u32 control = (u32)q[18] << 24 | 0x400 | (q[19] ? 0 : 0x40) | (q[20] ? 0xE : 0) | (q[21] ? 0x80 : 0); for (int i = 0; i < 4; i++) to->head[24 + i] = (u8)(control >> (24 - i * 8)); }
    }
    return true;
}
static bool older_head(const u8* p) { return !p[0] && !p[1] && p[2] == 0x1B && (p[3] == 0x5B || p[3] == 0x5C); }
static bool program_at(const u8* p, size_t bytes, size_t& whole, Program* to) {          // whole: how many bytes would be needed, 0 = no program starts here
    whole = 0; if (older_head(p)) return older_program_at(p, bytes, whole, to); if (memcmp(p, "CGB", 4) || big(p + 4, 4) || p[10] > 1 || p[11] != 3) return false; u32 n = (u32)big(p + 8, 2); if (!n || n & 15 || (p[10] ? n > 1024 * 16 : n > 512 * 16)) return false; whole = 32 + (size_t)n; if (bytes < whole) return false;
    const u8* t = p + 32; if (!p[10]) { for (u32 i = 0; i < n; i += 16) if ((t[i + 15] & 1) != (i + 16 == n)) return whole = 0, false; }                     // only the last instruction ends the program
    if (to) { to->fragment = p[10]; memcpy(to->head, p, 32); to->text.assign(t, t + n); } return true;
}
void programs_in(const u8* d, size_t bytes, std::vector<Program>& to) {
    Program x; size_t whole; const u8* end = d + bytes; auto next = [&](const u8* p, u8 mark) { const u8* q = p < end ? (const u8*)memchr(p, mark, (size_t)(end - p)) : nullptr; return q ? q : end; };
    for (const u8 *p = d, *c = next(d, 'C'), *o = next(d, 0x1B);;) {                                     // the next one of either form: "CGB", or 00 00 1B 5B or 5C
        while (c < p) c = next(p, 'C'); while (o < end && (o < p + 2 || end - o < 2 || !older_head(o - 2))) o = next(o + 1, 0x1B); const u8* q = std::min(c, o < end ? o - 2 : end); if (end - q < 32) return;
        if (program_at(q, (size_t)(end - q), whole, &x)) { to.push_back(x); p = q + whole; } else p = q + 1;
    }
}
std::vector<std::string> archives_below(const std::vector<std::string>& folders) {
    std::vector<std::string> r; auto look = [&](auto& self, const std::string& folder) -> void { WIN32_FIND_DATAW d; HANDLE h = FindFirstFileW(wide(folder + "/*").c_str(), &d); if (h == INVALID_HANDLE_VALUE) return; do { std::string n = narrow(d.cFileName); if (n == "." || n == "..") continue; std::string all = folder + "/" + n; if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) self(self, all); else if (n.size() > 6 && !_stricmp(n.c_str() + n.size() - 6, ".psarc")) r.push_back(all); } while (FindNextFileW(h, &d)); FindClose(h); };
    for (auto& f : folders) if (!f.empty()) look(look, f); std::sort(r.begin(), r.end()); return r;
}
Found find_programs(const std::vector<std::string>& own, const std::vector<std::string>& folders, u32 threads, const std::function<bool(u64, u64)>& step) {
    Found r; struct Job { std::string name; u64 bytes; }; std::vector<Job> jobs; u64 total = 0;
    auto look = [&](auto& self, const std::string& folder) -> void { WIN32_FIND_DATAW d; HANDLE h = FindFirstFileW(wide(folder + "/*").c_str(), &d); if (h == INVALID_HANDLE_VALUE) return; do { std::string n = narrow(d.cFileName); if (n == "." || n == "..") continue; std::string all = folder + "/" + n; if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) self(self, all); else if (n.size() > 6 && !_stricmp(n.c_str() + n.size() - 6, ".psarc")) { u64 b = (u64)d.nFileSizeHigh << 32 | d.nFileSizeLow; jobs.push_back({ all, b }); total += b; } } while (FindNextFileW(h, &d)); FindClose(h); };
    for (auto& f : folders) look(look, f); std::sort(jobs.begin(), jobs.end(), [](const Job& a, const Job& b) { return a.bytes != b.bytes ? a.bytes > b.bytes : a.name < b.name; }); r.archives = (u32)jobs.size();     // the longest first
    std::vector<std::vector<Program>> found(jobs.size() + own.size()); std::atomic<size_t> next{ 0 }; std::atomic<u64> done{ 0 }; std::atomic<bool> stop{ false }; std::atomic<u32> files{ 0 }; SRWLOCK lock = SRWLOCK_INIT;
    for (size_t k = 0; k < own.size(); k++) if (FILE* f = _wfopen(wide(own[k]).c_str(), L"rb")) { std::vector<u8> d; _fseeki64(f, 0, SEEK_END); d.resize((size_t)_ftelli64(f)); _fseeki64(f, 0, SEEK_SET); if (fread(d.data(), 1, d.size(), f) == d.size()) { programs_in(d.data(), d.size(), found[jobs.size() + k]); files++; } fclose(f); } else r.trouble.push_back(own[k] + ": cannot be opened");
    auto work = [&] { SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL); for (size_t i; !stop && (i = next++) < jobs.size();) {
        std::vector<u8> d; std::string why, now; constexpr size_t kMost = 32 + 1024 * 16; auto& to = found[i];                          // a program may lie across two blocks: the last bytes are looked at again with the next one
        auto finish = [&] { programs_in(d.data(), d.size(), to); d.clear(); };
        bool ok = read_archive(jobs[i].name, [](const std::string& n) { return n.size() > 4 && !_stricmp(n.c_str() + n.size() - 4, ".ngp"); }, [&](const std::string& n, u64, const u8* p, size_t k) {
            if (n != now) { finish(); now = n; files++; } d.insert(d.end(), p, p + k); size_t whole, at = 0; Program x; while (d.size() - at >= 32) { const u8* q = (const u8*)memchr(&d[at], 'C', d.size() - at); if (!q) { at = d.size(); break; } at = (size_t)(q - d.data()); if (d.size() - at < 32) break; if (program_at(q, d.size() - at, whole, &x)) { to.push_back(x); at += whole; } else if (whole && d.size() - at < kMost) break; else at++; }
            d.erase(d.begin(), d.begin() + (ptrdiff_t)at); return !stop.load(); }, &why); finish(); if (!ok) { AcquireSRWLockExclusive(&lock); r.trouble.push_back(why); ReleaseSRWLockExclusive(&lock); } u64 x = done += jobs[i].bytes; if (step) { AcquireSRWLockExclusive(&lock); if (!step(x, total)) stop = true; ReleaseSRWLockExclusive(&lock); } } };
    std::vector<std::thread> pool; for (u32 i = 1; i < std::max(1u, threads); i++) pool.emplace_back(work); work(); for (auto& t : pool) t.join(); r.files = files;
    std::unordered_set<std::string> seen; for (auto& f : found) for (auto& p : f) { std::string k((const char*)p.head, 32); k.append((const char*)p.text.data(), p.text.size()); if (seen.insert(std::move(k)).second) r.programs.push_back(std::move(p)); }
    std::sort(r.programs.begin(), r.programs.end(), [](const Program& a, const Program& b) { return a.fragment != b.fragment ? a.fragment < b.fragment : a.text.size() != b.text.size() ? a.text.size() > b.text.size() : a.text != b.text ? a.text < b.text : memcmp(a.head, b.head, 32) < 0; }); std::sort(r.trouble.begin(), r.trouble.end()); return r;   // the same order every time
}
std::vector<u32> pack_programs(const std::vector<Program>& all) { std::vector<u32> w{ (u32)all.size() }; for (auto& p : all) { w.push_back((u32)p.text.size()); size_t at = w.size(); w.resize(at + 8 + p.text.size() / 4); memcpy(&w[at], p.head, 32); memcpy(&w[at + 8], p.text.data(), p.text.size()); } return w; }
std::vector<Program> unpack_programs(const std::vector<u32>& w) { std::vector<Program> r; for (size_t at = 1; !w.empty() && r.size() < w[0];) { if (at + 9 > w.size() || w[at] & 15 || w[at] > 1024 * 16 || at + 9 + w[at] / 4 > w.size()) return {}; Program p; memcpy(p.head, &w[at + 1], 32); p.fragment = p.head[10]; const u8* t = (const u8*)&w[at + 9]; p.text.assign(t, t + w[at]); at += 9 + w[at] / 4; r.push_back(std::move(p)); } return r; }
void place_program(State& s, const Program& p, u8* text) {
    if (!p.fragment) { for (size_t i = 0; i < p.text.size() / 4 && i < 2048; i++) s.program[i / 4][i % 4] = (u32)big(&p.text[i * 4], 4); return; }
    memcpy(text, p.text.data(), p.text.size()); memset(text + p.text.size(), 0, 1024 * 16 - p.text.size()); s.reg[0x8E4 >> 2] = 1;                   // offset 0 of graphics memory
}
}
