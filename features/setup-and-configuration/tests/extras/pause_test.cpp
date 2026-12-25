// "The game pauses by itself": a made-up game with a clock, a car for each player, a menu and a pause of its own; the real pause_self.cpp decides. What is judged: when it holds, that Start is pressed once, that not a tick of the clock passes while it holds.
#include "runtime/src/pause_self.cpp"
#include "runtime/src/places.cpp"
#include <thread>
static int bad;
#define CHECK(x) do { if (!(x)) { bad++; printf("  WRONG line %d: %s\n", __LINE__, #x); } } while (0)
namespace tmx::rt { u8* g; std::atomic<bool> sound_paused; std::atomic<int> taps; std::atomic<bool> has_menu{ true }; void log(const char*, ...) {} u64 micros() { LARGE_INTEGER t, f; QueryPerformanceCounter(&t); QueryPerformanceFrequency(&f); return (u64)(t.QuadPart * 1000000 / f.QuadPart); } }
using namespace tmx; using namespace tmx::rt; static std::atomic<u32> cars; static std::atomic<bool> behind; static std::atomic<bool> clock_runs; static std::atomic<int> ticks;
namespace tmx::input { Host host; uint32_t game_vehicle(uint32_t p) { return cars >> p & 1 ? 0x10010 : 0; } bool works_behind() { return behind; } std::atomic<int> forgotten; void forget() { CHECK(pause_holds()); forgotten++; } }
void tmx::rt::pads_tap(PadInput i, u32 port) { CHECK(i == PAD_START); CHECK(cars == 1u << port); taps++; if (has_menu) std::thread([] { Sleep(60); g[AT(0x17DFD98)] = 1; }).detach(); }
static bool until(bool (*f)(), int ms) { const u64 end = micros() + (u64)ms * 1000; while (micros() < end) { if (f()) return true; Sleep(2); } return f(); }
static void play() { cars = 1; g[AT(0x17DFD98)] = 0; clock_runs = true; Sleep(350); taps = 0; }
int main() {
    g = (u8*)VirtualAlloc(nullptr, 0x2000000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    std::atomic<bool> over{ false }; std::thread game([&] { double t = 0; while (!over) { while (pause_holds() && !over) Sleep(1); if (clock_runs && !g[AT(0x17DFD98)]) { t += 1 / 60.; st64(g + AT(0x17DFD70), d2u(t)); ticks++; } Sleep(5); } });      // the game: a picture, its clock, held between two pictures
    auto on = [](PauseWhy w) { pause_self(w, true); }; auto off = [](PauseWhy w) { pause_self(w, false); };
    // in play: Start once, the menu is there, then it stands still and is silent; when the window is back it goes on, in its menu
    play(); on(PAUSE_BACKGROUND); CHECK(until(pause_holds, 1500)); CHECK(taps == 1); CHECK(sound_paused); CHECK(g[AT(0x17DFD98)] == 1); Sleep(20); int n = ticks; Sleep(300); CHECK(ticks == n); off(PAUSE_BACKGROUND); CHECK(until([] { return !pause_holds() && !sound_paused; }, 500)); Sleep(100); CHECK(ticks == n); CHECK(taps == 1); CHECK(input::forgotten == 1);
    // the player presses Continue, leaves again: again
    play(); on(PAUSE_BACKGROUND); CHECK(until(pause_holds, 1500)); CHECK(taps == 1); off(PAUSE_BACKGROUND); until([] { return !pause_holds(); }, 500);
    // no pause of its own at that moment (the board at the end of a match): it stands still all the same
    has_menu = false; play(); on(PAUSE_BACKGROUND); CHECK(!until(pause_holds, 700)); CHECK(until(pause_holds, 1500)); off(PAUSE_BACKGROUND); CHECK(until([] { return !pause_holds(); }, 500)); has_menu = true;
    // back before the menu is open: it does not hold
    play(); on(PAUSE_BACKGROUND); until([] { return taps > 0; }, 1000); off(PAUSE_BACKGROUND); Sleep(700); CHECK(!pause_holds() && !sound_paused);
    // the player has paused already: no second Start, which would end it; it stands still and is silent
    play(); g[AT(0x17DFD98)] = 1; Sleep(50); on(PAUSE_BACKGROUND); CHECK(until(pause_holds, 1500)); CHECK(!taps && sound_paused); off(PAUSE_BACKGROUND); CHECK(until([] { return !pause_holds(); }, 500)); CHECK(g[AT(0x17DFD98)] == 1);
    // not while loading or in a film (the clock stands), not without a car, not with two players here
    for (int k = 1; k < 4; k++) { play(); if (k == 1) clock_runs = false; if (k == 2) cars = 0; if (k == 3) cars = 5; Sleep(250); on(PAUSE_BACKGROUND); Sleep(900); if (pause_holds() || taps || sound_paused) printf("  case %d: holds %d, taps %d, silent %d, paused %d\n", k, (int)pause_holds(), (int)taps, (int)sound_paused, g[AT(0x17DFD98)]); CHECK(!pause_holds() && !taps && !sound_paused);
        if (k == 1) { clock_runs = true; CHECK(until(pause_holds, 2500)); CHECK(taps == 1); }      // the match begins while the player is still away
        off(PAUSE_BACKGROUND); CHECK(until([] { return !pause_holds(); }, 500)); }
    // the clock is set and stands again (loading): not in play
    play(); clock_runs = false; Sleep(200); on(PAUSE_BACKGROUND); Sleep(200); st64(g + AT(0x17DFD70), d2u(12345)); Sleep(900); CHECK(!taps && !pause_holds()); off(PAUSE_BACKGROUND);
    // both reasons: it goes on when the last one is gone, and is not paused a second time
    play(); on(PAUSE_CONTROLLER); CHECK(until(pause_holds, 1500)); on(PAUSE_BACKGROUND); off(PAUSE_CONTROLLER); Sleep(200); CHECK(pause_holds()); CHECK(taps == 1); off(PAUSE_BACKGROUND); CHECK(until([] { return !pause_holds(); }, 500));
    // switched off: the window does not matter, the controller does. Switched off while it holds: it goes on
    pause_background(false); play(); on(PAUSE_BACKGROUND); Sleep(700); CHECK(!pause_holds() && !taps); on(PAUSE_CONTROLLER); CHECK(until(pause_holds, 1500)); off(PAUSE_CONTROLLER); CHECK(until([] { return !pause_holds(); }, 500)); pause_background(true); play(); CHECK(until(pause_holds, 2500)); pause_background(false); CHECK(until([] { return !pause_holds(); }, 500)); off(PAUSE_BACKGROUND); pause_background(true);
    // controllers work behind other windows: somebody wants to play like that
    behind = true; play(); on(PAUSE_BACKGROUND); Sleep(700); CHECK(!pause_holds() && !taps); off(PAUSE_BACKGROUND); behind = false;
    // in and out a hundred times, faster than it can follow: it ends as it should
    play(); for (int i = 0; i < 100; i++) { on(PAUSE_BACKGROUND); if (i % 7 == 0) Sleep(3); off(PAUSE_BACKGROUND); } Sleep(1500); CHECK(!pause_holds() && !sound_paused); over = true; game.join();
    printf(bad ? "pause: %d WRONG\n" : "pause: all right\n", bad); fflush(stdout); TerminateProcess(GetCurrentProcess(), bad != 0);
}
