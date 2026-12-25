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
static Test t1("gamenone", nothing_there), t2("gamefile", files_), t3("gamejobs", jobs_), t4("gamecode", code);
