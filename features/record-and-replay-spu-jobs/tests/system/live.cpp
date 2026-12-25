// The frame rate chosen in the menu while the game runs (rate.cpp: rate_ask): the game's own thread takes it over between two pictures (4EE04C, at every rate), never whoever asked.
#include "test.h"
#include "rate.h"
static void live(Ppu&) {
    Ppu d{}; u8* m = (u8*)VirtualAlloc(nullptr, 0x1800000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE); if (!m) stop("no memory"); auto picture = [&] { code_hook(d, m, 0x4EE04C); }; const char* was = getenv("TMX_VSYNC"); std::string old = was ? was : "";
    rate_set(30); rate_ask("144", 0); CHECK(rate_now() == 30 && !code_state().on[FPS]); Sleep(30); CHECK(rate_now() == 30); picture(); CHECK(rate_now() == 144 && code_state().on[FPS]); CHECK(getenv("TMX_VSYNC") && !strcmp(getenv("TMX_VSYNC"), "0")); picture(); CHECK(rate_now() == 144);
    rate_ask("60"); rate_ask("unlimited", 1); picture(); CHECK(rate_now() == 0 && code_state().on[FPS]); CHECK(!strcmp(getenv("TMX_VSYNC"), "1")); code_state().part = 0.3; rate_ask("30"); CHECK(code_state().on[FPS]); picture(); CHECK(rate_now() == 30 && !code_state().on[FPS] && code_state().part == 1);
    DEVMODEW v{}; v.dmSize = sizeof v; if (EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &v) && v.dmDisplayFrequency >= 60 && v.dmDisplayFrequency < 200) { rate_ask("display", 0); picture(); CHECK(rate_now() == v.dmDisplayFrequency); rate_ask("display", 1); picture(); CHECK(rate_now() > v.dmDisplayFrequency); }      // with vertical sync the display holds the pictures back, our own limit lies a little higher
    for (int i = 0; i < 200; i++) { std::atomic<bool> end{ false }; HANDLE t = CreateThread(nullptr, 0, [](void*) -> DWORD { for (int k = 0; k < 50; k++) rate_ask(k & 1 ? "60" : "240", k & 1); return 0; }, nullptr, 0, nullptr); while (WaitForSingleObject(t, 0)) picture(); CloseHandle(t); picture(); CHECK(rate_now() == 60); (void)end; if (i > 20 && rate_now() != 60) break; }
    rate_set(30); _putenv_s("TMX_VSYNC", old.c_str()); VirtualFree(m, 0, MEM_RELEASE);
}
static Test t1("live", live);
