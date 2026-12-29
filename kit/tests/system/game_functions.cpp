// What a game adds (game.h), with a made-up game: every function that the system layer asks is asked where it should be, and without it everything goes its ordinary way
#include "test.h"
#include "game.h"
static u32 flips, displays, waits_, looks; static bool lies_there; static std::string asked;
struct Without { GameFunctions was = game; Without() { game = {}; } ~Without() { game = was; } Without(const Without&) = delete; };      // no game at all while this lives
static void nothing_there(Ppu& c) {
    Without none; code_state().on[TEST] = 0; CHECK(!somebody_in_match()); std::wstring w; CHECK(host_path("/dev_bdvd/no_such_file", false, w) == OK && w.ends_with(L"/no_such_file")); u32 a = attr(1, 1), id = mem(16); CHECK(!S(128, id, a, 0, 32)); u32 q = rd(id); CHECK(S(130, q, 0, 5000) == ETIMEDOUT_); CHECK(!S(129, q, 0));
}
static void files_(Ppu&) {
    Without none; game.file = [](const std::string& guest, std::wstring& host) { asked = guest; if (guest.ends_with("/one")) host = L"another/one"; }; std::wstring w; CHECK(host_path("/dev_bdvd/one", false, w) == OK && w == L"another/one" && asked == "/dev_bdvd/one"); CHECK(host_path("/dev_bdvd/two", false, w) == OK && w != L"another/one");
    asked.clear(); CHECK(host_path("/dev_hdd0/game/X/one", true, w) == OK && asked.empty() && w != L"another/one");             // what is written goes where it belongs
}
struct Louder : FileView { u64 bytes; u64 size() const override { return bytes + 3; } u64 read(const Read& f, u64 at, void* to, u64 n) const override { u8* o = (u8*)to; const u64 own = at < bytes ? f(at, o, std::min(n, bytes - at)) : 0; for (u64 i = 0; i < own; i++) o[i] ^= 0x20; for (u64 i = own; i < n; i++) o[i] = '!'; return n; } };
static void view_(Ppu& c) {                                           // a file of the disc that the game's own part changes: every way to read it and to ask for its size
    Without none; static u32 asked_; static bool right; asked_ = 0; const Paths was = paths; paths.disc = place("view"); CreateDirectoryA(paths.disc.c_str(), nullptr); for (const char* n : { "/loud", "/plain" }) { FILE* f = fopen((paths.disc + n).c_str(), "wb"); if (!f) stop("cannot write %s", n); fwrite("abcdefgh", 1, 8, f); fclose(f); }
    game.view = [](const std::string& guest, u64 bytes, const FileView::Read& file) -> std::shared_ptr<const FileView> { asked_++; char x[4]{}; if (guest != "/dev_bdvd/loud") return nullptr; right = bytes == 8 && file(6, x, 4) == 2 && !memcmp(x, "gh", 2); auto v = std::make_shared<Louder>(); v->bytes = bytes; return v; };
    const u32 name = str("/dev_bdvd//./loud"), p = mem(16), st = mem(64), at = mem(64); CHECK(!L(cellFsStat, name, st)); CHECK(ld64(g + st + 36) == 11); CHECK(right && asked_ == 1); CHECK(!L(cellFsOpen, name, 0, p, 0, 0)); u32 fd = rd(p); CHECK(!L(cellFsFstat, fd, st)); CHECK(ld64(g + st + 36) == 11); CHECK(asked_ == 1);
    CHECK(!L(cellFsRead, fd, at, 5, p)); CHECK(ld64(g + p) == 5 && !memcmp(g + at, "ABCDE", 5)); memset(g + at, 0, 64); CHECK(!L(cellFsRead, fd, at, 60, p)); CHECK(ld64(g + p) == 6 && !memcmp(g + at, "FGH!!!\0", 7)); CHECK(!L(cellFsRead, fd, at, 5, p)); CHECK(!ld64(g + p)); CHECK(!L(cellFsLseek, fd, (u64)-4, 2, p)); CHECK(ld64(g + p) == 7); CHECK(!L(cellFsReadWithOffset, fd, 1, at, 2, p)); CHECK(ld64(g + p) == 2 && !memcmp(g + at, "BC", 2)); CHECK(!L(cellFsReadWithOffset, fd, 11, at, 2, p)); CHECK(!ld64(g + p)); CHECK(!L(cellFsClose, fd));
    CHECK(!L(cellFsStat, str("/dev_bdvd/plain"), st)); CHECK(ld64(g + st + 36) == 8 && asked_ == 2); CHECK(!L(cellFsOpen, str("/dev_bdvd/plain"), 0, p, 0, 0)); fd = rd(p); CHECK(!L(cellFsRead, fd, at, 20, p)); CHECK(ld64(g + p) == 8 && !memcmp(g + at, "abcdefgh", 8)); CHECK(!L(cellFsClose, fd)); CHECK(asked_ == 2); paths = was;
}
static void jobs_(Ppu& c) {                                           // a wait without a limit that the game knows is looked at again and again, any other is not
    Without none; u32 a = attr(1, 1), id = mem(16); CHECK(!S(128, id, a, 0, 32)); u32 q = rd(id); waits_ = looks = 0; lies_there = false;
    game.waits_for_job = [](const Ppu& c) { waits_++; return (u32)c.lr == 0x1234; }; game.job_left_behind = [](Ppu&, u8*) { looks++; return looks >= 5; };
    std::atomic<int> back{ 0 }; u64 got[4]{}, result = 1; Thread* t = thread_create("waits", 0, 0, 1000, 0x4000, true, [&](Thread& y) { Ppu& c = y.cpu; c.lr = 0x1234; result = S(130, q, 0, 0); for (int i = 0; i < 4; i++) got[i] = y.cpu.r[4 + i]; back = 1; }); u32 tid = t->id; thread_start(t);
    u64 from = micros(); while (!back && micros() - from < 3000000) Sleep(1); CHECK(back && !result && looks == 5 && waits_ == 1); for (u64 x : got) CHECK(!x); CHECK(!S(44, tid, 0));      // an empty event ends it
    c.lr = 0x1238; CHECK(S(130, q, 0, 5000) == ETIMEDOUT_); CHECK(looks == 5); c.lr = 0x1234; CHECK(S(130, q, 0, 5000) == ETIMEDOUT_); CHECK(looks == 5); CHECK(!S(129, q, 0));                 // a wait with a limit is never one of them
}
static void code(Ppu& c) {
    Without none; static u32 at_; game.code_hook = [](Ppu& c, u8*, u32 at) { at_ = at; c.r[3] = 7; return true; }; code_hook(c, g, 0x4444); CHECK(at_ == 0x4444 && c.r[3] == 7);
    game.in_match = [](u32 p) { return p == 6; }; CHECK(somebody_in_match()); game.in_match = [](u32 p) { return p > 6; }; CHECK(!somebody_in_match());
}
static Test t1("gamenone", nothing_there), t2("gamefile", files_), t5("gameview", view_), t3("gamejobs", jobs_), t4("gamecode", code);
