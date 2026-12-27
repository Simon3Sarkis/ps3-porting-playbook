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
