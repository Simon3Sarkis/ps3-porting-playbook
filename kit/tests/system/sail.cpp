// cellSail: a film made here (two pieces behind each other as large films are, one track of pictures without any, two of silence in MP3) is opened, played and ended the way a game does it, through the game's own functions for files. Needs Windows' MP3 decoder
#include "test.h"
#include <mutex>
static std::vector<u8> film; static u64 film_at; static std::atomic<u32> opened, closed, taken, given; static std::mutex said_lock; static std::vector<std::array<u64, 3>> said; static u32 result;      // said: { event, first, second }
static u64 f_open(Ppu& c, u8* m) { opened++; CHECK(!strcmp(text(m, A(0)), "source:films/a.avi")); st32(m + A(2), 77); film_at = 0; return 0; }
static u64 f_close(Ppu& c, u8*) { closed++; CHECK(A(0) == 77); return 0; }
static u64 f_read(Ppu& c, u8* m) { const u64 n = std::min<u64>(A64(2), film.size() - film_at); memcpy(m + A(1), film.data() + film_at, n); film_at += n; st64(m + A(3), n); return 0; }
static u64 f_seek(Ppu& c, u8* m) { CHECK(A(2) == 0); film_at = std::min<u64>(A64(1), film.size()); st64(m + A(3), film_at); return 0; }
static u64 f_take(Ppu& c, u8*) { taken++; CHECK(A(0) == 5); return mem(A(2)); } static u64 f_give(Ppu& c, u8*) { given++; return 0; }
static u64 f_event(Ppu& c, u8* m) { CHECK(A(0) == 9); { std::lock_guard l(said_lock); said.push_back({ A64(1), A64(2), A64(3) }); } if (A64(1) >> 32 == 2 && A(3)) { static Native* set = find_library("cellSailFutureSet"); Ppu& k = c; const u64 r = A64(2); k.r[3] = A(3); k.r[4] = r; set(k, m); } return 0; }
static u64 f_none(Ppu&, u8*) { return 0; } static u64 f_frames(Ppu& c, u8* m) { for (u32 i = 0; i < 2; i++) st32(m + A(3) + 4 * i, mem(A(1))); return 2; }
static void le(std::vector<u8>& v, u32 x, int n = 4) { for (int i = 0; i < n; i++) v.push_back((u8)(x >> 8 * i)); } static void id(std::vector<u8>& v, const char* s) { v.insert(v.end(), s, s + 4); }
static std::vector<u8> chunk(const char* n, const std::vector<u8>& d) { std::vector<u8> v; id(v, n); le(v, (u32)d.size()); v.insert(v.end(), d.begin(), d.end()); if (d.size() & 1) v.push_back(0); return v; }
static std::vector<u8> list(const char* n, const char* kind, const std::vector<u8>& d) { std::vector<u8> v; id(v, kind); v.insert(v.end(), d.begin(), d.end()); return chunk(n, v); }
static void add(std::vector<u8>& to, const std::vector<u8>& x) { to.insert(to.end(), x.begin(), x.end()); }
constexpr u32 FRAMES = 60;                                             // of MP3, 1152 samples each, half of them in the second piece
static void make_film() {
    auto stream = [](const char* type, const char* handler, u32 scale, u32 rate, u32 length, const std::vector<u8>& format) { std::vector<u8> h; id(h, type); if (*handler) id(h, handler); else le(h, 0); for (int i = 0; i < 3; i++) le(h, 0); le(h, scale); le(h, rate); le(h, 0); le(h, length); for (int i = 0; i < 5; i++) le(h, 0); std::vector<u8> v = chunk("strh", h); add(v, chunk("strf", format)); return list("LIST", "strl", v); };
    std::vector<u8> main; for (u32 x : { 40000u, 16000u, 0u, 16u, 25u, 0u, 3u, 1234u, 320u, 180u, 0u, 0u, 0u, 0u }) le(main, x); std::vector<u8> pic; le(pic, 40); le(pic, 320); le(pic, 180); le(pic, 1, 2); le(pic, 24, 2); id(pic, "DX50"); for (int i = 0; i < 5; i++) le(pic, 0);
    std::vector<u8> wave; le(wave, 0x55, 2); le(wave, 2, 2); le(wave, 48000); le(wave, 16000); le(wave, 1, 2); le(wave, 0, 2); le(wave, 12, 2); for (int i = 0; i < 3; i++) le(wave, 1);
    std::vector<u8> h = chunk("avih", main); add(h, stream("vids", "DIVX", 1001, 30000, 90, pic)); add(h, stream("auds", "", 1, 16000, 1000, wave)); add(h, stream("auds", "", 1, 16000, 1000, wave));
    std::vector<u8> silence(384, 0); silence[0] = 0xFF; silence[1] = 0xFB; silence[2] = 0x94; silence[3] = 0x40;
    auto movie = [&](u32 n) { std::vector<u8> v; for (u32 i = 0; i < n; i++) { add(v, chunk("00dc", {})); add(v, chunk("01wb", silence)); add(v, chunk("02wb", i % 7 == 3 ? std::vector<u8>{} : silence)); if (i % 7 == 3) add(v, chunk("02wb", silence)); } return list("LIST", "movi", v); };
    std::vector<u8> one = list("LIST", "hdrl", h); add(one, chunk("JUNK", std::vector<u8>(33))); add(one, movie(FRAMES / 2)); add(one, chunk("idx1", std::vector<u8>(48))); film = list("RIFF", "AVI ", one); add(film, list("RIFF", "AVIX", movie(FRAMES / 2)));
}
static void play_film(Ppu& c) {
    make_film(); said.clear(); u32 player = mem(0x400), sound = mem(0x100), pictures = mem(0x100), alloc = mem(16), future = mem(32), t = mem(256), out = mem(64); auto table = [&](std::initializer_list<Native*> f) { u32 a = mem(64), i = 0; for (Native* x : f) st32(g + a + 4 * i++, x ? native_descriptor(x) : 0); return a; };
    CHECK(!L(cellSailFutureInitialize, future)); CHECK(!L(cellSailFutureIsDone, future, out)); CHECK(!L(cellSailMemAllocatorInitialize, alloc, table({ f_take, f_give }), 5)); CHECK(!L(cellSailPlayerInitialize2, player, alloc, native_descriptor(f_event), 9, t, t)); CHECK(L(cellSailPlayerBoot, player + 64, future));
    u32 files = mem(64); st32(g + files, 1); u32 k = 1; for (Native* x : { f_open, f_open, f_close, f_none, f_read, f_seek, f_none }) st32(g + files + 4 * k++, native_descriptor(x)); CHECK(!L(cellSailPlayerSetParameter, player, 0x21, files, 40));
    CHECK(!L(cellSailSoundAdapterInitialize, sound, table({ nullptr, nullptr, f_none }), 0)); CHECK(!L(cellSailPlayerSetSoundAdapter, player, 0, sound)); CHECK(!L(cellSailGraphicsAdapterInitialize, pictures, table({ nullptr, nullptr, f_none, f_frames, f_none }), 0)); memset(g + t, 0xFF, 32); g[t] = 1; CHECK(!L(cellSailGraphicsAdapterSetPreferredFormat, pictures, t)); CHECK(!L(cellSailPlayerSetGraphicsAdapter, player, 0, pictures));
    auto wait = [&] { CHECK(!L(cellSailFutureGet, future, 5000000, out)); CHECK(rd(out) == 0); CHECK(!L(cellSailFutureReset, future, 0)); }; CHECK(!L(cellSailPlayerBoot, player, future)); wait(); CHECK(L(cellSailFutureGet, future, 20000, out) == 0xFFFFFFFF8001000Bull);
    CHECK(!L(cellSailPlayerCreateDescriptor, player, 2, 0, str("x-cell-fs://source:films/a.avi"), out)); u32 d = rd(out), room = mem(128), stream = mem(128); CHECK(!L(cellSailDescriptorSetAutoSelection, d, 0)); CHECK(!L(cellSailDescriptorOpen, d)); CHECK(!L(cellSailDescriptorCreateDatabase, d, room, 128, 0));
    CHECK(!L(cellSailAviMovieGetMovieInfo, room, t)); CHECK(rd(t) == 16000 && rd(t + 12) == 3 && rd(t + 16) == 1234 && rd(t + 20) == 320 && rd(t + 24) == 180 && rd(t + 28) == 1001 && rd(t + 32) == 30000 && rd(t + 36) == 90);
    for (u32 i = 0; i < 3; i++) { CHECK(!L(cellSailAviMovieGetStreamByIndex, room, i, stream)); CHECK(!L(cellSailAviStreamGetMediaType, stream, out)); CHECK(rd(out) == (i ? 0x61756473u : 0x76696473u)); if (i != 1) CHECK(!L(cellSailDescriptorSetEs, d, i ? 0 : 1, 0, 1, stream)); } CHECK(L(cellSailAviMovieGetStreamByIndex, room, 3, stream));      // the second track of sound
    CHECK(!L(cellSailDescriptorClose, d)); CHECK(!L(cellSailDescriptorDestroyDatabase, d, room)); CHECK(!L(cellSailPlayerAddDescriptor, player, d)); CHECK(L(cellSailSoundAdapterGetFrame, sound, 256, out) == 0xFFFFFFFF80610705ull); CHECK(!L(cellSailPlayerOpenStream, player, future)); wait(); CHECK(!L(cellSailPlayerStart, player, t, future)); wait();
    CHECK(!L(cellSailSoundAdapterGetFormat, sound, t)); CHECK(g[t] == 1 && g[t + 1] == 2 && rd(t + 4) == 48000); u64 samples = 0, first = micros(), before = ~0ull; bool paused = false; auto state = [&] { std::lock_guard l(said_lock); u64 s = 0; for (auto& x : said) if (x[0] >> 32 == 3) s = x[1]; return s; };
    while (state() == 6 && micros() - first < 8000000) {
        const u64 n = L(cellSailSoundAdapterGetFrame, sound, 256, out); if (n == 256) { const u64 pts = ld64(g + out + 16); CHECK(before == ~0ull || pts - before == 480); before = pts; samples += 256; float x = (float)ldf(g + rd(out)); CHECK(std::abs(x) < 0.001f); CHECK(rd(out + 8) == samples); } else { CHECK(n == 0xFFFFFFFF80610705ull); Sleep(1); }
        if (samples == 256 * 40 && !paused) { paused = true; CHECK(!L(cellSailPlayerSetPaused, player, 1)); CHECK(L(cellSailPlayerIsPaused, player)); CHECK(L(cellSailSoundAdapterGetFrame, sound, 256, out) == 0xFFFFFFFF80610705ull); CHECK(!L(cellSailPlayerSetPaused, player, 0)); }
    }
    if (samples + 3 * 1152 < FRAMES * 1152 || samples > FRAMES * 1152 + 1152 + 256) printf("  %llu samples of %u, %zu events\n", samples, FRAMES * 1152, said.size());
    CHECK(state() == 4); CHECK(samples + 3 * 1152 >= FRAMES * 1152 && samples <= FRAMES * 1152 + 1152 + 256);      // both pieces were played, to the end, once
    st64(g + t, 90000); CHECK(!L(cellSailSoundAdapterPtsToTimePosition, sound, 90000, out)); CHECK(ld64(g + out) == 1000);
    CHECK(!L(cellSailPlayerDestroyDescriptor, player, d)); CHECK(!L(cellSailPlayerFinalize, player)); CHECK(!L(cellSailSoundAdapterFinalize, sound)); CHECK(!L(cellSailGraphicsAdapterFinalize, pictures)); CHECK(opened == closed && opened == 2); CHECK(taken == given);
    std::vector<std::array<u64, 2>> want = { { 3ull << 32, 2 }, { 2ull << 32 | 1, 0 }, { 3ull << 32, 4 }, { 2ull << 32 | 2, 0 }, { 3ull << 32, 6 }, { 2ull << 32 | 13, 0 }, { 7ull << 32, 1 }, { 7ull << 32, 0 }, { 3ull << 32, 4 } }; CHECK(said.size() == want.size()); for (size_t i = 0; i < std::min(said.size(), want.size()); i++) CHECK(said[i][0] == want[i][0] && said[i][1] == want[i][1]);
}
static Test t1("film", play_film);
