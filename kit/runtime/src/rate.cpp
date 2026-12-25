// The frame rate: [picture] fps = 30 (as on the console), any number up to RATE_MOST, display, unlimited (TMX_FPS). With 30 nothing is different: the game keeps two vertical syncs between its pictures itself.
// Otherwise the group FPS of the game's changes (patches.txt) is on: the game does not wait, what it counts in pictures goes by time, and rate_wait() holds the distance between two pictures.
// The game measures the time of every picture, so most of it runs right at any rate. TMX_SLOW=4 or 4@75 (tests): from second 0 or 75 on the time of the whole program goes 4 times slower, so every picture is ready in time.
#include "game.h"
#include "rt.h"
#include "rate.h"
#include <bit>
#include <mutex>

namespace tmx::rt {
namespace { struct Slow { s64 real = INT64_MAX, game = 0; u32 before = 1, times = 1; }; }   // since the moment `real` the clock goes on from `game`, `times` slower; `before`: for a thread that read the clock just before the change
static const Slow* slow_first() { static Slow s; const char* e = getenv("TMX_SLOW"); u32 n = 1; double at = 0; if (!e || sscanf(e, "%u@%lf", &n, &at) < 1 || n < 2 || n > 16) return &s; LARGE_INTEGER f, t; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t); s.real = s.game = t.QuadPart + (s64)(at * f.QuadPart); s.times = n; return &s; }
static std::atomic<const Slow*>& slow() { static std::atomic<const Slow*> s{ slow_first() }; return s; }
static s64 slowed(const Slow& s, s64 ticks) { return ticks < s.real ? s.real == INT64_MAX ? ticks : s.game - (s.real - ticks) / s.before : s.game + (ticks - s.real) / s.times; }
s64 slowed(s64 ticks) { return slowed(*slow().load(), ticks); }
u32 time_slow() { const Slow& s = *slow().load(); if (s.times == 1 && s.before == 1) return 1; LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart < s.real ? s.before : s.times; }
void slow_set(u32 times) { LARGE_INTEGER t; QueryPerformanceCounter(&t); const Slow& s = *slow().load(); slow() = new Slow{ t.QuadPart, slowed(s, t.QuadPart), t.QuadPart < s.real ? s.before : s.times, times }; }   // a few times in a test
static std::atomic<u32> wanted{ 30 }; std::atomic<u32> flips_asked{ 0 }, flips_shown{ 0 };
static u32 display_rate() { DEVMODEW m{}; m.dmSize = sizeof m; u32 n = EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &m) && m.dmDisplayFrequency > 1 ? m.dmDisplayFrequency : 60; const char* v = getenv("TMX_VSYNC"); return !v || atoi(v) ? n + std::max(1u, n / 50) : n; }   // with vertical sync the display itself holds the pictures back, and our limit lies just above it: two clocks of nearly the same speed would drop a picture now and then
static u32 rate_from(const char* s, bool& ok) { ok = true; if (!s || !*s) return 30; if (!_stricmp(s, "unlimited")) return 0; u32 n = !_stricmp(s, "display") ? display_rate() : (u32)std::max(0, atoi(s)); if (n > RATE_MOST) { log("%s: more than %u pictures a second are not drawn", s, RATE_MOST); return RATE_MOST; } ok = n >= 30; return ok ? n : 30; }
u32 rate_now() { return wanted; }
// Only between two pictures, by the thread of the game: a step of the physics that began with one rate must end with it.
void rate_set(u32 fps) { wanted = fps; code_state().on[FPS] = fps != 30; code_state().part = 1; if (game.rate_changed) game.rate_changed(fps); log(fps == 30 ? "30 pictures a second, by the game's own clock" : fps ? "up to %u pictures a second" : "as many pictures a second as possible, at most %u", fps ? fps : RATE_MOST); }
bool rate_set(const char* text) { bool ok; u32 n = rate_from(text, ok); if (!ok) log("fps=%s is not a frame rate from 30 to %u, `display` or `unlimited`: 30 is used", text, RATE_MOST); rate_set(n); return ok; }
void rate_start() { rate_set(getenv("TMX_FPS")); }
// The thread of the graphics commands, before the game hears that the picture is shown. The next picture is due one step after the last was due, or now if that has passed: a late picture does not make the next one short.
void rate_wait() {
    flips_shown++; static u64 due; u32 n = wanted; if (n == 30) { due = 0; return; } u64 now = micros(); u64 step = n ? 1000000 / n : 1000000 / RATE_MOST;
    if (due > now + step) due = now;                                  // the rate was raised, or the clock is another
    if (due > now) { if (due - now > 1500) sleep_micros(due - now - 1000); while ((now = micros()) < due) _mm_pause(); }
    due = (now > due + step / 2 ? now : due) + step;
}
void (*test_call)(Ppu& c, u8* m, u32 at) = nullptr;                   // tests: places of the group TEST
}
// What the changed places call (patches.txt: `first` and `instead`): the game knows them.
void tmx::code_hook(Ppu& c, u8* m, u32 at) {
    if (rt::game.code_hook && rt::game.code_hook(c, m, at)) return;
    if (rt::test_call) return rt::test_call(c, m, at);
    rt::stop("the game's code calls the runtime at %X, where nothing is planned", at);
}
