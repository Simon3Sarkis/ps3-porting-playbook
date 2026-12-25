// sound_watch.cpp: the sound goes before the pictures (made-up machines, one step a second), and the line in the player's log
#include "sound_watch.h"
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
static Test t1("soundbrake", brake), t2("soundline", line);
