// sound_watch.cpp: the sound goes before the pictures (made-up machines, one step a second), and the line in the player's log
#include "sound_watch.h"
#include "waits.h"
#include "test.h"
using namespace tmx::rt::sound;
// A machine that shows `can` pictures a second and whose sound has `rate(shown)` holes in each second
template <class F> static void drive(Brake& b, double can, int seconds, F rate, double& shown, int& holes, double& least, int& slowed) {
    holes = slowed = 0; least = 1e9; for (int i = 0; i < seconds; i++) { shown = b.now ? std::min(can, b.now) : can; int h = rate(shown); holes += h; b.second((u32)h, shown); least = std::min(least, b.now ? b.now : can); slowed += b.now != 0; }
}
static void brake(Ppu&) {
    double shown, least; int holes, slowed;
    { Brake b; drive(b, 72, 300, [](double) { return 0; }, shown, holes, least, slowed); CHECK(!slowed); }                                              // nothing wrong: nothing changes
    { Brake b; int k = 0; drive(b, 72, 300, [&](double) { return k++ % 20 == 7; }, shown, holes, least, slowed); CHECK(!slowed); }                       // a hole now and then is no reason
    { Brake b; drive(b, 72, 300, [](double s) { return s > 50 ? 8 : 0; }, shown, holes, least, slowed); CHECK(holes < 300 && holes > 0); CHECK(least > 36 && least <= 50); CHECK(slowed > 200); }     // too many pictures for this machine: far fewer holes than 2400, and never below half
    { Brake b; int k = 0; drive(b, 72, 100, [&](double) { return k++ < 5 ? 6 : 0; }, shown, holes, least, slowed); CHECK(slowed > 5 && slowed < 60); CHECK(shown == 72 && !b.now); }                   // one bad moment: back at full speed within a minute
    { Brake b; drive(b, 72, 300, [](double) { return 4; }, shown, holes, least, slowed); CHECK(least >= 36 && b.now >= 36); }                             // it does not help: half stays
    { Brake b; drive(b, 40, 300, [](double) { return 4; }, shown, holes, least, slowed); CHECK(least >= 30); } { Brake b; drive(b, 30, 300, [](double) { return 4; }, shown, holes, least, slowed); CHECK(!slowed); }      // never below the console's 30
}
static void line(Ppu&) {
    Part p; for (int i = 0; i < 200; i++) p.add({ i == 50 ? 62. : 132., i == 9 ? 98. : 79., i < 7 }); p.blocks = 37500; p.missing = 1983; p.holes = 352; p.longest = 9; std::string s = p.text("a match"); printf("  %s\n", s.c_str());
    for (const char* x : { "a match of 3:20 min", " 352 holes", "1983 of 37500 blocks missing (5.29 %)", "longest 48 ms", "79 % busy, at most 98 %", "132 pictures a second, the slowest 62", "gave way for 7 s" }) CHECK(s.find(x) != s.npos);
    CHECK(Part().text("x").find("gave way") == std::string::npos); CHECK(Part().text("x").find("nan") == std::string::npos);
}
static void honest(Ppu&) {                                              // what the player hears stands in the line, also when no block was missing (a player's log, December 2026: "0 holes", and the sound was 32 s behind)
    Part p; for (int i = 0; i < 180; i++) p.add({ 24, 85, false }); p.blocks = 33840; std::string s = p.text("a part of a match"); CHECK(s.find("HEARD") == s.npos && s.find("late") == s.npos);
    p.waited_ms = 999; CHECK(p.text("x").find("late") == s.npos); p.waited_ms = 12400; s = p.text("x"); printf("  %s\n", s.c_str()); CHECK(s.find("nothing of it was heard, but it came late for 12.4 s in all") != s.npos && s.find("HEARD") == s.npos);
    p.behind = 61; s = p.text("x"); printf("  %s\n", s.c_str()); CHECK(s.find("HEARD: it broke off 0 times and fell behind 61 times (6.1 s)") != s.npos && s.find("nothing of it") == s.npos); p.behind = 0; p.broke = 3; CHECK(p.text("x").find("broke off 3 times") != s.npos);
}
static void quick(Ppu&) {
    std::vector<Cpu> a; auto add = [&](u32 kind, int n) { for (int i = 0; i < n; i++) { Cpu c{}; c.set = 0x100 + (u32)a.size(); c.kind = kind; a.push_back(c); } }; CHECK(quick_cores(a).empty()); add(1, 8); CHECK(quick_cores(a).empty());      // one kind: every core will do
    add(0, 8); auto q = quick_cores(a); CHECK(q.size() == 8 && q.front() == 0x100 && q.back() == 0x107); add(2, 2); q = quick_cores(a); CHECK(q.size() == 2 && q[0] == 0x110);
}
static Test t3("soundhonest", honest), t4("soundquick", quick);
static Test t1("soundbrake", brake), t2("soundline", line);
