// The movie decoder with MPEG-2, driven as a game does it, on the first films (.pam) of the game's disc; a game without such films skips it. What the pictures have to look like was
// checked outside of here, against another decoder; here: that they arrive whole, in the order in which they are shown, each with its own times and its own description.
#include "test.h"
#include "../../runtime/src/mpeg2.h"
#include <filesystem>
using Bytes = std::vector<u8>;
static std::vector<Bytes> film(const std::filesystem::path& at, size_t most) {  // the access units of the picture stream: packets of 2048 bytes behind the head, each with pieces of E0 to EF
    FILE* f = _wfopen(at.c_str(), L"rb"); if (!f) stop("a film is missing"); Bytes d(6 << 20); d.resize(fread(d.data(), 1, d.size(), f)); fclose(f); std::vector<Bytes> r; if (d.size() < 4096 || memcmp(d.data(), "PAMF", 4)) return r; Bytes v;
    for (size_t p = (size_t)ld32(&d[8]) * 2048; p + 2048 <= d.size() && ld32(&d[p]) == 0x1BA; p += 2048) for (size_t o = p + 14 + (d[p + 13] & 7); o + 6 <= p + 2048 && ld32(&d[o]) >> 8 == 1 && d[o + 3] != 0xB9;) { const size_t n = ld16(&d[o + 4]); if ((d[o + 3] & 0xF0) == 0xE0) v.insert(v.end(), d.begin() + o + 9 + d[o + 8], d.begin() + std::min(o + 6 + n, p + 2048)); o += 6 + n; }
    if (v.size() < 8 || ld32(v.data()) != 0x1B3) return r; size_t from = 0; bool had = false; for (size_t i = 0; i + 4 < v.size() && r.size() < most; i++) if (!v[i] && !v[i + 1] && v[i + 2] == 1) { const u8 k = v[i + 3]; if (had && (k == 0xB3 || k == 0xB8 || k == 0)) { r.emplace_back(v.begin() + from, v.begin() + i); from = i; had = false; } had |= k == 0; } return r;
}
namespace {
struct Got { u64 pts, dts, user; u32 width, height, type, kind, order; Bytes picture; };
struct Show { u32 handle = 0, out = 0; std::vector<Got> got; std::atomic<u32> done{ 0 }, ended{ 0 }, wrong{ 0 }; bool fetch = true; HANDLE event = CreateEventW(nullptr, FALSE, FALSE, nullptr); };
}
static Show* show;
static u64 on_message(Ppu& c, u8* m) {
    Show& p = *show; if (A(1) == 0) { p.wrong += A(2) != 0; p.done++; SetEvent(p.event); return 0; } if (A(1) == 2) { p.ended++; SetEvent(p.event); return 0; } if (!p.fetch) return 0;
    const u32 box = mem(32); CHECK(!L(cellVdecGetPicItem, p.handle, box)); const u32 i = rd(box), a = rd(i + 72); CHECK(rd(i) == 0 && m[i + 12] == 1 && !rd(i + 68)); st32(m + box, 3); st32(m + box + 4, 0); m[box + 8] = 0;
    Got n{ ld64(m + i + 16), ld64(m + i + 32), ld64(m + i + 48), ld16(m + a), ld16(m + a + 2), m[a + 18], m[a + 20], ld16(m + a + 14), {} }; CHECK(!L(cellVdecGetPicture, p.handle, box, p.out)); n.picture.assign(m + p.out, m + p.out + (size_t)n.width * n.height * 3 / 2); p.got.push_back(std::move(n)); library_memory.give(box); return 0;
}
static u32 record(std::initializer_list<u32> w) { u32 a = mem((u32)w.size() * 4), i = 0; for (u32 x : w) st32(g + a + 4 * i++, x); return a; }
static void old_movies(Ppu& c) {
    std::vector<std::filesystem::path> films; std::error_code e; for (auto& x : std::filesystem::recursive_directory_iterator("game/disc", e)) if (x.path().extension() == ".pam") films.push_back(x.path()); std::sort(films.begin(), films.end()); int seen = 0; std::map<std::pair<u32, u32>, int> sizes; Show p; show = &p; p.out = library_memory.take(1920 * 1088 * 2, 128);
    const u32 type = record({ 0, 0 }), need = mem(16), box = mem(4); CHECK(!L(cellVdecQueryAttr, type, need)); const u32 bytes = rd(need), room = library_memory.take(bytes, 128); CHECK(!L(cellVdecOpen, type, record({ room, bytes, 1000, 0x4000, 250, 4 }), record({ native_descriptor(on_message), 0 }), box)); p.handle = rd(box);
    for (auto& at : films) {
        if (seen == 4) break; auto in = film(at, 40); if (in.size() < 12) continue; mpeg2::Decoder d; std::vector<std::shared_ptr<mpeg2::Frame>> want; for (size_t i = 0; i < in.size(); i++) CHECK(d.feed(in[i].data(), in[i].size(), (s64)i, want)); d.drain(want); CHECK(want.size() == in.size());
        if (sizes[{ want[0]->info.width, want[0]->info.height }]++ > 1) continue; seen++; p.got.clear(); p.done = p.wrong = 0; const u32 ended = p.ended; CHECK(!L(cellVdecStartSeq, p.handle));      // the same decoder for every film, also of another size
        for (u32 i = 0; i < in.size(); i++) { const u32 at2 = library_memory.take((u32)in[i].size(), 128); memcpy(g + at2, in[i].data(), in[i].size()); const u32 u = record({ at2, (u32)in[i].size(), 0, i * 3003 + 5, 0, i * 3003 + 1, 0, i, 0, 0 });
            for (;;) { const u64 r = L(cellVdecDecodeAu, p.handle, 0, u); if (!r) break; CHECK(r == 0xFFFFFFFF80610103ull); if (WaitForSingleObject(p.event, 5000)) { CHECK(!"no word after BUSY"); return; } } memset(g + at2, 0xEE, in[i].size()); library_memory.give(at2); library_memory.give(u); }
        CHECK(!L(cellVdecEndSeq, p.handle)); for (int i = 0; i < 4000 && p.ended == ended; i++) Sleep(5); CHECK(p.ended == ended + 1 && p.done == in.size() && !p.wrong); CHECK(p.got.size() == want.size()); int off = 0, mixed = 0, later = 0;
        for (size_t i = 0; i < p.got.size() && i < want.size(); i++) { const Got& q = p.got[i]; const mpeg2::Frame& w = *want[i]; const u64 k = (u64)w.tag; mixed += q.user != k || q.pts != k * 3003 + 5 || q.dts != k * 3003 + 1 || q.type != w.info.type || q.kind != 3 || q.order != w.info.time_reference || q.width != w.info.width || q.height != w.info.height; later += k != i;
            const u8* s = q.picture.data(); for (int n = 0; n < 3; n++) for (u32 y = 0; y < (n ? q.height / 2 : q.height); y++) { const u32 l = n ? q.width / 2 : q.width; off += memcmp(s, &w.plane[n][(size_t)y * w.stride[n]], l) != 0; s += l; } }
        CHECK(!off); CHECK(!mixed); CHECK(later); printf("  %s: %zu pictures of %u x %u, %d lines differ, %d with a wrong description, %d not in the order of the stream\n", at.filename().string().c_str(), p.got.size(), want[0]->info.width, want[0]->info.height, off, mixed, later);
    }
    // A film that is skipped: the game asks for descriptions until there is none, and then for pictures until there is none. Each picture is described once, and the descriptions stay side by side
    for (auto& at : films) { auto in = film(at, 12); if (in.size() < 4) continue; in.resize(4); p.fetch = false; p.done = 0; const u32 ended = p.ended; CHECK(!L(cellVdecStartSeq, p.handle)); for (u32 i = 0; i < 4; i++) { const u32 at2 = library_memory.take((u32)in[i].size(), 128); memcpy(g + at2, in[i].data(), in[i].size()); const u32 u = record({ at2, (u32)in[i].size(), 0, i * 3003 + 5, 0, i * 3003 + 1, 0, i, 0, 0 }); while (L(cellVdecDecodeAu, p.handle, 0, u)) Sleep(1); library_memory.give(at2); library_memory.give(u); }
        CHECK(!L(cellVdecEndSeq, p.handle)); for (int i = 0; i < 4000 && p.ended == ended; i++) Sleep(5); u32 item[4]{}, n = 0, users = 0; while (n < 5 && !L(cellVdecGetPicItem, p.handle, box)) { if (n < 4) item[n] = rd(box); n++; } CHECK(n == 4); for (u32 i = 0; i < 4 && i < n; i++) users |= 1u << ld64(g + item[i] + 48); CHECK(users == 15); const u32 format = record({ 3, 0, 0 }); n = 0; while (n < 5 && !L(cellVdecGetPicture, p.handle, format, 0)) n++; CHECK(n == 4); break; }
    CHECK(!L(cellVdecClose, p.handle)); if (!seen) printf("  no MPEG-2 films on this game's disc: nothing tested\n");
}
static Test t1("oldmovies", old_movies);
// A film of three pictures written here, 32 x 32, so that no disc is needed: I, then P, then B, which is shown between them. Every block of the first is one grey; the second takes its left half from one point further right;
// the third is the middle of both. What has to come out is worked out from the standard, not by the decoder
namespace {
struct Writer { Bytes b; u32 n = 0; void put(u32 v, u32 bits) { while (bits--) { if (n % 8 == 0) b.push_back(0); b.back() |= (v >> bits & 1) << (7 - n++ % 8); } } void code(const char* t) { for (; *t; t++) put(*t == '1', 1); } void start(u8 k) { n = (u32)b.size() * 8; put(1, 24); put(k, 8); } };
struct Grey { u8 plane[3][32 * 32]; };
}
static std::vector<Bytes> made_film(Grey want[3], u32 rows) {                  // want: in the order in which they are shown
    std::vector<Bytes> r; const u32 greys[16] = { 16, 235, 100, 101, 60, 200, 128, 127, 90, 30, 220, 180, 17, 77, 143, 209 }, colours[2][4] = { { 128, 90, 200, 30 }, { 40, 128, 129, 220 } };
    auto picture = [&](Writer& w, u32 at, u32 type) { w.start(0); w.put(at, 10); w.put(type, 3); w.put(0xFFFF, 16); if (type > 1) w.put(7, 4); if (type > 2) w.put(7, 4); w.put(0, 1); w.start(0xB5); w.put(8, 4); w.put(type > 1 ? 0x11 : 0xFF, 8); w.put(type > 2 ? 0x11 : 0xFF, 8); w.put(0, 2); w.put(3, 2); w.put(1, 2); w.put(0, 5); w.put(3, 2); w.put(0, 1); };
    { Writer w; w.start(0xB3); w.put(32, 12); w.put(rows * 16, 12); w.put(0x34, 8); w.put(1000, 18); w.put(1, 1); w.put(20, 10); w.put(0, 3); w.start(0xB5); w.put(0x148, 12); w.put(1, 1); w.put(1, 2); w.put(0, 16); w.put(1, 1); w.put(0, 16); picture(w, 0, 1);
      static const char* const luma[] = { "100", "00", "01", "101", "110", "1110", "11110", "111110", "1111110" }; static const char* const chroma[] = { "00", "01", "10", "110", "1110", "11110", "111110", "1111110", "11111110" };
      for (u32 row = 0; row < rows; row++) { w.start((u8)(row + 1)); w.put(1, 5); w.put(0, 1); int last[3] = { 128, 128, 128 };
          for (u32 column = 0; column < 2; column++) { w.code("11"); for (u32 k = 0; k < 6; k++) { const u32 p = k < 4 ? 0 : k - 3; const int v = (int)(p ? colours[p - 1][row * 2 + column] : greys[(row * 2 + k / 2) * 4 + column * 2 + k % 2]), d = v - last[p]; last[p] = v;
              u32 size = 0; while (abs(d) >> size) size++; w.code(p ? chroma[size] : luma[size]); w.put(d < 0 ? d + (1 << size) - 1 : d, size); w.code("10"); } } }
      r.push_back(w.b); }
    { Writer w; picture(w, 2, 2); for (u32 row = 0; row < rows; row++) { w.start((u8)(row + 1)); w.put(1, 5); w.put(0, 1); w.code("1" "001" "0010" "1"); w.code("1" "001" "0011" "1"); } r.push_back(w.b); }      // two half points to the right, then back to none
    { Writer w; picture(w, 1, 3); for (u32 row = 0; row < rows; row++) { w.start((u8)(row + 1)); w.put(1, 5); w.put(0, 1); for (int k = 0; k < 2; k++) w.code("1" "10" "11" "11"); } r.push_back(w.b); }
    for (u32 y = 0; y < 32; y++) for (u32 x = 0; x < 32; x++) want[0].plane[0][y * 32 + x] = (u8)greys[y / 8 * 4 + x / 8]; for (u32 p = 1; p < 3; p++) for (u32 y = 0; y < 16; y++) for (u32 x = 0; x < 16; x++) want[0].plane[p][y * 16 + x] = (u8)colours[p - 1][y / 8 * 2 + x / 8];
    const Grey& a = want[0]; for (u32 y = 0; y < 32; y++) for (u32 x = 0; x < 32; x++) want[2].plane[0][y * 32 + x] = a.plane[0][y * 32 + x + (x < 16)];
    for (u32 p = 1; p < 3; p++) for (u32 y = 0; y < 16; y++) for (u32 x = 0; x < 16; x++) { const u32 k = y * 16 + x; want[2].plane[p][k] = x < 8 ? (u8)((a.plane[p][k] + a.plane[p][k + 1] + 1) / 2) : a.plane[p][k]; }      // colours have half the points, so half a point: the middle of two
    for (u32 p = 0; p < 3; p++) for (u32 k = 0; k < (p ? 256u : 1024u); k++) want[1].plane[p][k] = (u8)((a.plane[p][k] + want[2].plane[p][k] + 1) / 2); return r;
}
static void made_movie(Ppu& c) {
    static Grey want[3]; Show p; show = &p; p.out = library_memory.take(0x4000, 128); const u32 type = record({ 0, 0 }), need = mem(16), box = mem(4); CHECK(!L(cellVdecQueryAttr, type, need)); const u32 bytes = rd(need), room = library_memory.take(bytes, 128);
    CHECK(!L(cellVdecOpen, type, record({ room, bytes, 1000, 0x4000, 250, 4 }), record({ native_descriptor(on_message), 0 }), box)); p.handle = rd(box);
    for (int round = 0; round < 4; round++) {                          // fetched as they come; skipped: all descriptions first, each once, then the pictures; fetched again, by a decoder that has begun anew; and a film of half the height
        const u32 rows = round < 3 ? 2 : 1, points = rows * 512; const auto in = made_film(want, rows); p.fetch = round != 1; p.got.clear(); p.done = p.wrong = 0; const u32 ended = p.ended; CHECK(!L(cellVdecStartSeq, p.handle));
        for (u32 i = 0; i < 3; i++) { const u32 at = library_memory.take((u32)in[i].size(), 128); memcpy(g + at, in[i].data(), in[i].size()); const u32 u = record({ at, (u32)in[i].size(), 0, i * 3003 + 5, 0, i * 3003 + 1, 0, i, 0, 0 }); while (L(cellVdecDecodeAu, p.handle, 0, u)) Sleep(1); library_memory.give(u); }
        CHECK(!L(cellVdecEndSeq, p.handle)); for (int i = 0; i < 1000 && p.ended == ended; i++) Sleep(5); CHECK(p.ended == ended + 1 && p.done == 3 && !p.wrong); static const u32 shown[3] = { 0, 2, 1 };
        if (!p.fetch) { u32 item[3]{}, n = 0; while (n < 4 && !L(cellVdecGetPicItem, p.handle, box)) { if (n < 3) item[n] = rd(box); n++; } CHECK(n == 3); for (u32 i = 0; i < 3 && i < n; i++) CHECK(ld64(g + item[i] + 48) == shown[i]);
            const u32 format = record({ 3, 0, 0 }); n = 0; while (n < 4 && !L(cellVdecGetPicture, p.handle, format, 0)) n++; CHECK(n == 3); continue; }
        CHECK(p.got.size() == 3); for (u32 i = 0; i < 3 && i < p.got.size(); i++) { const Got& q = p.got[i]; CHECK(q.user == shown[i] && q.pts == shown[i] * 3003 + 5 && q.dts == shown[i] * 3003 + 1); CHECK(q.width == 32 && q.height == rows * 16 && q.order == i && q.kind == 3 && q.type == (i ? 4 - i : 1));
            CHECK(q.picture.size() == points * 3 / 2 && !memcmp(q.picture.data(), want[i].plane[0], points) && !memcmp(&q.picture[points], want[i].plane[1], points / 4) && !memcmp(&q.picture[points * 5 / 4], want[i].plane[2], points / 4)); }
    }
    CHECK(!L(cellVdecClose, p.handle));
}
static Test t2("mademovie", made_movie);
// Streams that a disc rarely has, and damaged ones, written here piece by piece. A picture is flat: grey 192, or taken from another picture without moving. Planes begin as 16, so what was not decoded shows
static void head(Writer& w, u32 width, u32 height, bool whole = true) { w.start(0xB3); w.put(width & 4095, 12); w.put(height & 4095, 12); w.put(0x34, 8); w.put(1000, 18); w.put(1, 1); w.put(20, 10); w.put(0, 3); w.start(0xB5); w.put(0x148, 12); w.put(whole, 1); w.put(1, 2); w.put(width >> 12, 2); w.put(height >> 12, 2); w.put(0, 12); w.put(1, 1); w.put(0, 16); }
static void group(Writer& w, bool closed) { w.start(0xB8); w.put(0, 25); w.put(closed, 1); w.put(0, 1); }
static void picture(Writer& w, u32 type, u32 order, u32 structure = 3, u32 vbv = 0xFFFF) {
    w.start(0); w.put(order, 10); w.put(type, 3); w.put(vbv, 16); if (type > 1) w.put(7, 4); if (type > 2) w.put(7, 4); w.put(0, 1); w.start(0xB5); w.put(8, 4); w.put(type > 1 ? 0x11 : 0xFF, 8); w.put(type > 2 ? 0x11 : 0xFF, 8); w.put(0, 2); w.put(structure, 2); w.put(structure == 3, 2); w.put(0, 5); w.put(structure == 3 ? 3 : 0, 2); w.put(0, 1);
}
static void slices(Writer& w, u32 columns, u32 rows, const char* first, const char* rest = nullptr) { for (u32 y = 0; y < rows; y++) { w.start((u8)(y + 1)); w.put(1, 5); w.put(0, 1); for (u32 x = 0; x < columns; x++) w.code(x && rest ? rest : first); } }
static void grey(Writer& w, u32 columns, u32 rows) { slices(w, columns, rows, "11" "111110" "1000000" "10" "10010" "10010" "10010" "0010" "0010", "11" "10010" "10010" "10010" "10010" "0010" "0010"); }
static const char *const FROM_BEFORE = "1" "0010" "11", *const FROM_BEHIND = "1" "010" "11", *const P_FROM_TOP = "1" "001" "01" "0" "11", *const B_FROM_TOP = "1" "010" "01" "0" "11";      // a B picture's, forward and backward; and of field pictures, from the top field
namespace {
struct Direct { mpeg2::Decoder d; std::vector<std::shared_ptr<mpeg2::Frame>> out; s64 n = 0; bool feed(const Writer& w) { return d.feed(w.b.data(), w.b.size(), n++, out); } size_t end() { d.drain(out); return out.size(); } bool flat(size_t i) { return i < out.size() && std::all_of(out[i]->plane[0].begin(), out[i]->plane[0].end(), [](u8 x) { return x == 192; }); } };
}
static void missing_references(Ppu&) {
    { Direct t; Writer a, b, e; head(a, 32, 32, false); group(a, true); picture(a, 1, 0, 1); grey(a, 2, 1); CHECK(t.feed(a)); head(b, 64, 64, false); picture(b, 3, 0); slices(b, 4, 4, FROM_BEFORE); CHECK(!t.feed(b));      // one field, then another size and a B picture: there is nothing left to look at (it read from address 0)
      picture(e, 1, 0); grey(e, 4, 4); CHECK(t.feed(e)); CHECK(t.end() == 2 && t.flat(1)); }
    { Direct t; Writer a; head(a, 32, 32, false); group(a, true); picture(a, 1, 0, 1); grey(a, 2, 1); picture(a, 3, 0, 2); slices(a, 2, 1, B_FROM_TOP); t.feed(a); CHECK(t.end() == 2); }      // a B field is not the other half of an I field
}
static Test t3("filmrefs", missing_references);
static void odd_sizes(Ppu&) {
    { Direct t; Writer a, b; head(a, 16, 16); for (u32 chroma = 2; chroma; chroma--) { a.start(0xB5); a.put(0x148, 12); a.put(1, 1); a.put(chroma, 2); a.put(chroma == 1 ? 3 : 0, 2); a.put(0, 14); a.put(1, 1); a.put(0, 16); } picture(a, 1, 0); grey(a, 1, 1); CHECK(!t.feed(a)); CHECK(!t.end()); for (auto& f : t.out) CHECK(f->info.width <= f->stride[0]);      // it was called 12304 wide and had one macroblock
      head(b, 16, 16); picture(b, 1, 0); grey(b, 1, 1); t.out.clear(); CHECK(t.feed(b)); CHECK(t.end() == 1 && t.flat(0)); }
    { Direct t; Writer a, b; head(a, 16, 16); a.start(0xB5); a.put(0x148, 12); a.put(1, 1); a.put(2, 2); a.put(0, 16); a.put(1, 1); a.put(0, 16); picture(a, 1, 0); CHECK(!t.feed(a)); a = {}; a.start(0xB5); a.put(0x148, 12); a.put(1, 1); a.put(1, 2); a.put(0, 16); a.put(1, 1); a.put(0, 16); picture(a, 1, 0); CHECK(!t.feed(a)); CHECK(!t.end()); }      // colours of another kind: a good extension alone does not make up for it
    static const u32 sizes[][2] = { { 1921, 1088 }, { 1920, 1089 }, { 6000, 32 }, { 32, 6000 } }; for (auto& s : sizes) { Direct t; Writer a; head(a, s[0], s[1]); for (u32 i = 0; i < 3; i++) picture(a, 1, i); CHECK(!t.feed(a)); CHECK(!t.end()); }
    Direct t; Writer a; head(a, 1920, 1088); picture(a, 1, 0); grey(a, 120, 68); CHECK(t.feed(a)); CHECK(t.end() == 1 && t.flat(0) && t.out[0]->plane[0].size() == 1920 * 1088);
}
static Test t4("filmsizes", odd_sizes);
static void leading_pictures(Ppu&) {                                   // I(1) B(0) P(2) at the very start: right in a closed group, whose B picture looks only behind itself; in an open one its reference is missing
    for (bool closed : { true, false }) { Direct t; Writer a, b, e; head(a, 32, 32); group(a, closed); picture(a, 1, 1); grey(a, 2, 2); CHECK(t.feed(a)); picture(b, 3, 0); slices(b, 2, 2, FROM_BEHIND); CHECK(t.feed(b) == closed); picture(e, 2, 2); slices(e, 2, 2, "1" "001" "11"); CHECK(t.feed(e));
        CHECK(t.end() == (closed ? 3u : 2u)); for (u32 i = 0; i < t.out.size(); i++) { CHECK(t.flat(i)); CHECK(t.out[i]->info.time_reference == i + !closed); } }
}
static Test t5("filmgroups", leading_pictures);
static void open_film(Ppu& c, Show& p) { show = &p; p.out = library_memory.take(0x8000, 128); const u32 type = record({ 0, 0 }), need = mem(16), box = mem(4); CHECK(!L(cellVdecQueryAttr, type, need)); const u32 bytes = rd(need), room = library_memory.take(bytes, 128); CHECK(!L(cellVdecOpen, type, record({ room, bytes, 1000, 0x4000, 250, 4 }), record({ native_descriptor(on_message), 0 }), box)); p.handle = rd(box); }
static void play(Ppu& c, Show& p, std::initializer_list<const Writer*> in) {      // one sequence, to its end
    p.got.clear(); p.done = p.wrong = 0; const u32 ended = p.ended; u32 i = 0; CHECK(!L(cellVdecStartSeq, p.handle)); for (auto* w : in) { const u32 at = library_memory.take((u32)w->b.size(), 128); memcpy(g + at, w->b.data(), w->b.size()); const u32 u = record({ at, (u32)w->b.size(), 0, i, 0, i, 0, i, 0, 0 }); i++; while (L(cellVdecDecodeAu, p.handle, 0, u)) Sleep(1); }
    CHECK(!L(cellVdecEndSeq, p.handle)); for (int k = 0; k < 1000 && p.ended == ended; k++) Sleep(5); CHECK(p.ended == ended + 1 && p.done == i);
}
static void two_fields(Ppu& c) {                                       // an I field and a P field that is taken from it, at the very start, in one access unit or in two; and a field that stays alone
    Writer a, b, both; head(a, 32, 32, false); picture(a, 1, 0, 1, 111); grey(a, 2, 1); picture(b, 2, 0, 2, 222); slices(b, 2, 1, P_FROM_TOP); both = a; both.b.insert(both.b.end(), b.b.begin(), b.b.end()); { Direct t; CHECK(t.feed(both)); CHECK(t.end() == 1 && t.flat(0)); } { Direct t; CHECK(t.feed(a) && t.feed(b)); CHECK(t.end() == 1 && t.flat(0)); } { Direct t; Writer dark; head(dark, 32, 32, false); picture(dark, 1, 0); CHECK(t.feed(dark) && t.feed(both)); CHECK(t.end() == 2 && !t.flat(0) && t.flat(1)); }      // the last: the P field looks at its own frame, not at the picture before
    for (u32 type : { 1, 3 }) for (bool code : { true, false }) { Direct t; Writer x, y, z; head(x, 32, 32, false); for (u32 i = 0; i < 2; i++) { picture(x, 1, i); grey(x, 2, 2); } picture(x, type, 2, 1); if (type == 1) grey(x, 2, 1); else slices(x, 2, 1, B_FROM_TOP); if (code) x.start(0xB7); CHECK(t.feed(x)); if (!code) CHECK(t.end() == 3);      // a field that stays alone before the end of the sequence: its frame is given out there, and the next field, of the other parity, is a picture of its own (it went into the old frame and was never shown)
        picture(y, type, 0, 2); if (type == 1) grey(y, 2, 1); else slices(y, 2, 1, B_FROM_TOP); CHECK(t.feed(y)); picture(z, 1, 1); grey(z, 2, 2); CHECK(t.feed(z)); CHECK(t.end() == 5); CHECK(t.flat(4)); }
    Show p; open_film(c, p); p.fetch = false; const u32 box = mem(4), format = record({ 3, 0, 0 }); for (int way = 0; way < 3; way++) { if (way == 0) play(c, p, { &both }); else if (way == 1) play(c, p, { &a, &b }); else play(c, p, { &a }); CHECK(!p.wrong); CHECK(!L(cellVdecGetPicItem, p.handle, box)); const u8* q = g + rd(rd(box) + 72);
        const bool pair = way < 2; CHECK(q[18] == 1 && q[19] == (pair ? 2 : 0) && q[20] == 1 && q[21] == (pair ? 2 : 0)); CHECK(ld16(q + 34) == 111 && ld16(q + 36) == (pair ? 222 : 0)); CHECK(!L(cellVdecGetPicture, p.handle, format, 0)); CHECK(L(cellVdecGetPicItem, p.handle, box) == 0xFFFFFFFF80610104ull); }
    CHECK(!L(cellVdecClose, p.handle));
}
static Test t6("filmfields", two_fields);
static void grown_film(Ppu& c) {                                       // the game's buffer fits the first size. The last I or P picture comes out only at the end of the sequence, and one of another size must not come there either
    Writer a, b, e; head(a, 32, 32); picture(a, 1, 0); grey(a, 2, 2); head(b, 128, 128); picture(b, 1, 0); grey(b, 8, 8); picture(e, 2, 1); slices(e, 8, 8, "1" "001" "11"); Show p; open_film(c, p); auto right = [&] { CHECK(p.got.size() == 1); for (auto& q : p.got) CHECK(q.user == 0 && q.width == 32 && q.height == 32); };
    play(c, p, { &a, &b }); right(); CHECK(!p.wrong); play(c, p, { &a, &b, &e }); right(); CHECK(p.wrong == 1);      // the large picture came out with the third access unit, whose AUDONE says so
    play(c, p, { &b }); CHECK(p.got.size() == 1 && p.got[0].width == 128 && !p.wrong); CHECK(!L(cellVdecClose, p.handle));      // a film of one picture: its size is the first one, also at the end
}
static Test t7("filmgrows", grown_film);
