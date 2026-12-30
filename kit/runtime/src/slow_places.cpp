// The slowest places: asks the game, the card and the window, and writes the file. The thread that shows the pictures counts, asks ten times a second and hands each second over through a ring; all else is done by a thread of low priority.
// What the asking may meet: in_play, paused, clock and place are the game's own, and some of them take a lock for a moment (the controllers' in one game). The kit itself adds none on that thread. The other thread takes the lock of the films to see whether one runs.
// The drive is written in a pause, in a menu, at a new level and at the end, not more often than every 20 seconds, and while somebody plays without a pause after the first minute and then every two: so much is lost when the PC fails.
#include "slow_places.h"
#include "game.h"
#include "gpu.h"
#include "rate.h"
#include "rt.h"
#include "upscale.h"
#include <cstdlib>
#include <cstring>
namespace tmx::rt {
namespace {
struct Handed { slow::Second s; }; constexpr u32 kRing = 64; Handed ring[kRing]; std::atomic<u32> put{ 0 }, taken{ 0 };
std::atomic<bool> playing, ends, film, vsync{ true };      /* film: a film of the library runs. Asked by the thread below, for the answer needs a lock */ std::atomic<u64> shown; HANDLE news, written;
const std::string& file() { static const std::string f = [] { const char* e = getenv("TMX_SLOW_PLACES"); return e && *e ? strcmp(e, "0") ? std::string(e) : std::string() : paths.user + "/slow_places.txt"; }(); return f; }
bool window_in_front() { static const bool hidden = getenv("TMX_HIDDEN_WINDOW") != nullptr; if (hidden) return true; DWORD id = 0; const HWND w = GetForegroundWindow(); return w && GetWindowThreadProcessId(w, &id) && id == GetCurrentProcessId(); }
std::string card_name;
u32 settings_now() {                                                   // a number out of [picture] of settings.ini, without the limit, which stands by itself: after a change what was usual before says nothing any more
    u32 h = 2166136261u; bool in = false; char l[512]; if (FILE* f = fopen((paths.user + "/settings.ini").c_str(), "rb")) { while (fgets(l, sizeof l, f)) if (*l == '[') in = !strncmp(l, "[picture]", 9); else if (in && *l != ';' && *l != '#' && strncmp(l, "fps", 3) && strncmp(l, "vsync", 5)) for (const char* c = l; *c && *c != '\r' && *c != '\n'; c++) h = (h ^ (u8)*c) * 16777619u; fclose(f); } return (h ^ h >> 16) & 0xFFFF;
}
void write(const std::string& text) {                                  // the old file stays whole until the new one is
    const std::string to = file(), part = to + ".new"; FILE* f = fopen(part.c_str(), "wb"); static bool told; bool ok = f && fwrite(text.data(), 1, text.size(), f) == text.size(); if (f) ok &= !fclose(f);
    if (ok) ok = MoveFileExA(part.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING); if (!ok && !told) told = true, log("slow places: %s cannot be written", to.c_str());
}
DWORD WINAPI keeps(void*) {
    SetThreadDescription(GetCurrentThread(), L"slow places"); SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST); auto& list = *new slow::List; bool begun = false, dirty = false, written_once = false; bool rested = true; u32 settings = 0; u64 wrote = 0; std::string level;
    for (;;) {
        WaitForSingleObject(news, 500); const bool last = ends, filmed = film, films = film_playing() != 0; film = films; bool other = false; { const char* v = getenv("TMX_VSYNC"); vsync = !v || atoi(v); } rested |= !playing;
        while (taken != put) {
            slow::Second s = ring[taken % kRing].s; taken++; if (filmed || films) continue; if (rested) rested = false, settings = settings_now();      // the first second after a menu: only there they can change
            s.settings = settings;
            if (!begun) {                                             // only now, so that a program of the game that ended just before has written
                begun = true; list.title = game_file().title; list.version = game_file().version; list.card = card_name; std::string t; if (FILE* f = fopen(file().c_str(), "rb")) { char b[4096]; for (size_t n; t.size() < 400000 && (n = fread(b, 1, sizeof b, f)) > 0;) t.append(b, n); fclose(f); }
                if (list.read(t)) log("slow places: %zu are known from earlier starts", list.slow_ones()); else if (!t.empty()) log("slow places: the list begins anew: another version, another graphics card, or it cannot be read"); wrote = micros(); level = s.spot.level;
            }
            list.add(s); dirty = true; other |= s.spot.level != level; level = s.spot.level;
        }
        const u64 now = micros(), since = now - wrote; if (dirty && (last || (since > 20000000 && (other || !playing || now - shown > 1000000)) || since > (written_once ? 120000000 : 60000000))) { write(list.text()); wrote = micros(); dirty = false; written_once = true; }
        if (last) { SetEvent(written); return 0; }
    }
}
void end() { ends = true; SetEvent(news); WaitForSingleObject(written, 300); }
void look(slow::Look& l) {
    l.plays = !game.in_play ? 2 : game.in_play() ? 1 : 0; l.front = window_in_front(); l.film = film || time_is_slowed(); if (game.clock) l.clock = game.clock(); l.noted = slow_noted; l.limit = rate_now(); u32 percent; gpu::size_now(l.size.width, l.size.height, percent); gpu::size_whole(l.size.shown_width, l.size.shown_height);
    l.paused = game.paused && game.paused(); l.vsync = vsync; static const bool told = getenv("TMX_STATS") != nullptr; l.card_told = told; l.spot.minute = seconds() / 60;
    if (const auto u = gpu::upscale::now(); u.maker != gpu::upscale::OFF) { static const char* const names[] = { "", "FSR 3", "FSR 4", "DLSS", "XeSS" }; const gpu::upscale::Step* s; const int n = gpu::upscale::steps(u.maker, s); l.size.up = names[u.maker]; if ((int)u.step < n) (l.size.up += " ") += s[u.step].name; }
    if (l.plays == 1 && game.place) { PlayerPlace p; if (game.place(p)) { p.level[sizeof p.level - 1] = 0; const float k = p.metre > 0 ? 1 / p.metre : 1; float d = std::fmod(p.look, 360.f); l.spot = { p.level, p.there, p.x * k, p.y * k, p.z * k, d < 0 ? d + 360 : d, l.spot.minute }; } }
}
}
bool copy_guest(u32 at, void* to, u32 n) { SIZE_T got = 0; return at >= 0x10000 && (u64)at + n <= 0x100000000ull && ReadProcessMemory(GetCurrentProcess(), g + at, to, n, &got) && got == n; }
bool slow_places_on() { static const bool on = !file().empty(); return on; }
void slow_places_picture(const slow::Counters& c) {
    static auto& meter = *new slow::Meter; static bool begun; if (!begun) { begun = true; card_name = gpu::device.properties.deviceName; news = CreateEventW(nullptr, FALSE, FALSE, nullptr); written = CreateEventW(nullptr, TRUE, FALSE, nullptr); if (const HANDLE t = CreateThread(nullptr, 0, keeps, nullptr, 0, nullptr)) CloseHandle(t), slow_places_end = end; }
    slow::Second s; const bool one = meter.picture(c, look, s); playing.store(meter.playing(), std::memory_order_relaxed); shown.store(c.us, std::memory_order_relaxed); if (one && put - taken < kRing) ring[put % kRing].s = std::move(s), put++;
}
}
