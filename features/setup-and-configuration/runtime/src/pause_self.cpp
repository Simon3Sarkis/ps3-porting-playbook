#include "pause_self.h"
#include "input.h"
#include "pads.h"
#include "places.h"
namespace tmx::input { uint32_t game_vehicle(uint32_t port); }           // input_game.cpp
namespace tmx::rt {
static std::atomic<u32> reasons; static std::atomic<bool> allowed = [] { const char* e = getenv("TMX_PAUSE_BACKGROUND"); return !e || *e != '0'; }(), holds; static HANDLE news() { static HANDLE h = CreateEventW(nullptr, FALSE, FALSE, nullptr); return h; }
static int driver() { int who = -1; for (u32 p = 0; p < input::PORTS; p++) if (input::game_vehicle(p)) { if (who >= 0) return -1; who = (int)p; } return who; }       // the port of the only player of this PC who drives; -1: nobody, or several
static bool game_paused() { return g && driver() >= 0 && g[AT(0x17DFD98)]; }
static bool game_in_play() {                                          // the game's clock (seconds, as a double) stands while it loads, in films and in its pause. In play: it has moved twice within a fifth of a second
    static u64 seen, moved; static u32 times; if (driver() < 0 || g[AT(0x17DFD98)]) { seen = times = 0; return false; } const u64 c = ld64(g + AT(0x17DFD70)), now = micros(); if (seen && c != seen) times = now - moved > 200000 ? 1 : times + 1, moved = now; seen = c; return times >= 2;
}
PauseHost pause_host{ game_in_play, game_paused, [] { if (int p = driver(); p >= 0) pads_tap(PAD_START, (u32)p); } };
static u32 wanted() { u32 r = reasons; if (!allowed || input::works_behind()) r &= ~(u32)PAUSE_BACKGROUND; return r; }      // somebody who lets controllers work behind other windows wants to play there
static DWORD WINAPI main_(void*) {
    SetThreadDescription(GetCurrentThread(), L"pauses by itself"); for (;;) {
        const u32 why = wanted(); if (!why) { if (holds) input::forget(), holds = false, log("the game goes on");      /* what was pressed meanwhile was not for the game */ sound_paused = false; WaitForSingleObject(news(), INFINITE); continue; }
        if (holds || (!pause_host.paused() && !pause_host.in_play())) { WaitForSingleObject(news(), 10); continue; }
        log("the game pauses by itself: %s", why & PAUSE_CONTROLLER ? "the player's controller is gone" : "another window is in front"); sound_paused = true; if (!pause_host.paused()) pause_host.start();       // the player may have paused it already: then it only stands still and is silent
        const u64 from = micros(); while (wanted() && !pause_host.paused() && micros() - from < 1000000) Sleep(5); const bool menu = pause_host.paused(); if (menu) for (int i = 0; i < 40 && wanted(); i++) Sleep(10);       // its menu slides in
        if (!menu && wanted()) log("the game does not open its pause menu here: it only stands still"); if (wanted()) holds = true;       // from here on the clock stands, so it is not in play any more until the player goes on
    }
}
void pause_self(PauseWhy why, bool on) { static std::atomic<bool> there; const u32 was = on ? reasons.fetch_or(why) : reasons.fetch_and(~(u32)why); if (!!(was & why) == on) return; if (!there.exchange(true)) if (HANDLE t = CreateThread(nullptr, 0, main_, nullptr, 0, nullptr)) CloseHandle(t); SetEvent(news()); }
void pause_background(bool x) { allowed = x; SetEvent(news()); }
bool pause_holds() { return holds; }
}
