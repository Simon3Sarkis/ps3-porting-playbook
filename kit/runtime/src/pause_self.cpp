#include "pause_self.h"
#include "input.h"
#include "pads.h"
#include "game.h"
namespace tmx::rt {
static std::atomic<u32> reasons; static std::atomic<bool> allowed = [] { const char* e = getenv("TMX_PAUSE_BACKGROUND"); return !e || *e != '0'; }(), holds; static HANDLE news() { static HANDLE h = CreateEventW(nullptr, FALSE, FALSE, nullptr); return h; }
static int player() { return game.first_port ? game.first_port() : -1; }
static bool whole() { return game.paused && game.in_play; }             // the game can say both. Else only START is pressed for the player, while they play: in a menu nothing has to stop, and in a film START would skip it
PauseHost pause_host{ [] { return game.in_play && game.in_play(); }, [] { return game.paused && game.paused(); }, [] { if (int p = player(); p >= 0) pads_tap(PAD_START, (u32)p); } };
static bool (*const ours)() = pause_host.in_play;                       // tests put their own host there: that one is whole
static void simple(PauseWhy why) {
    if (why == PAUSE_BACKGROUND && (!allowed || input::works_behind())) return; const int p = game.first_port ? player() : 0; if (!game.where || p < 0 || game.where((u32)p) == (u32)input::IN_MENU) return;
    log("the game is paused: %s", why == PAUSE_CONTROLLER ? "the controller is gone" : "its window is in the background"); pads_send(PAD_START);
}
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
void pause_self(PauseWhy why, bool on) {
    if (!whole() && pause_host.in_play == ours) { if (on) simple(why); return; }
    static std::atomic<bool> there; const u32 was = on ? reasons.fetch_or(why) : reasons.fetch_and(~(u32)why); if (!!(was & why) == on) return; if (!there.exchange(true)) if (HANDLE t = CreateThread(nullptr, 0, main_, nullptr, 0, nullptr)) CloseHandle(t); SetEvent(news());
}
void pause_background(bool x) { allowed = x; SetEvent(news()); }
bool pause_holds() { return holds; }
}
