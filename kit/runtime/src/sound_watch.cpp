// Watches over the sound, always: a line in the player's log after every match and every three minutes of a match, so that a complaint comes with its number; and the rule that the sound goes before the pictures.
// watch() is called once per block (187.5 a second) by the thread of the sound clock and by nobody else. Nothing here waits for anything.
// Only the beat of the pictures (rate.cpp) moves the rate: rate_wish() hands it a wish that ends by itself.
#include "sound_watch.h"
#include "sound.h"
#include <algorithm>
#include "game.h"
namespace tmx::rt::sound {
constexpr bool GIVE_WAY = false;                                        // true needs rate_wish() of the part `even`: parts/sound/give_way.py turns it on. false: nothing is asked for, and the log does not speak of it
static u32 limit;                                                       // pictures a second that the sound asks for, 0: as the player wants it
u32 Brake::second(u32 holes, double shown) {                             // once a second: holes that began in it, pictures shown in it; gives the limit
    recent = recent * 3 / 4 + holes * 4;                                 // one hole alone is no reason: two within about three seconds are
    if (holes && recent >= 6 && shown > 31) {
        if (!now) from = shown; double floor = std::max(30., from / 2); now = std::max(floor, std::min(now ? now : shown, shown) * .85); calm = 0; }
    else if (now && ++calm > 5) { now = now * 1.04 + 1; if (now >= from * 1.1) now = 0; }      // back up slowly: some 15 s from half
    return (u32)(now + .5);
}
void Part::add(const Second& s) { seconds++; pictures += s.pictures; if (s.pictures > 0) least = std::min(least, s.pictures); busy += s.busy; most = std::max(most, s.busy); braked += s.braked; }
std::string Part::text(const char* what) const {
    char b[300]; double n = std::max(1u, seconds);
    snprintf(b, sizeof b, "sound, %s of %.0f:%02.0f min: %u holes, %u of %u blocks missing (%.2f %%), the longest %.0f ms; its engine %.0f %% busy, at most %.0f %%; %.0f pictures a second, the slowest %.0f",
        what, floor(seconds / 60.), fmod(seconds, 60.), holes, missing, blocks, blocks ? 100. * missing / blocks : 0, longest * 16 / 3., busy / n, most, pictures / n, least < 1e8 ? least : 0); std::string s = b;
    if (broke || behind) { snprintf(b, sizeof b, "; HEARD: it broke off %llu times and fell behind %llu times (%.1f s), because it comes late: fewer pictures a second or a smaller resolution leave it more of the processor", (unsigned long long)broke, (unsigned long long)behind, behind / 10.); s += b; }
    else if (waited_ms >= 1000) { snprintf(b, sizeof b, "; nothing of it was heard, but it came late for %.1f s in all", waited_ms / 1000.); s += b; }
    if (braked) s += "; the pictures gave way for " + std::to_string(braked) + " s"; return s;
}
static Part part; static Brake brake; static bool playing; static u32 in_second, holes_now, gap; static const u32 KEEP = 180;
static SoundHeard before;                                               // at the beginning of this part
static void say(const char* what, bool at_end = false) { const SoundHeard h = sound_heard(at_end); part.broke = h.broke - before.broke; part.behind = h.behind - before.behind; part.waited_ms = (h.waited_us - before.waited_us) / 1000; before = h; if (part.seconds >= 5 && (playing || part.holes || part.behind)) log("%s", part.text(what).c_str()); part = {}; }
void last() { say(playing ? "the end of a match" : "the menus", true); }      // when the program ends
void watch(bool missed, bool late) {
    static const bool first = [] { const char* e = getenv("TMX_SOUND_FIRST"); return !(e && *e == '0'); }(); part.blocks++;
    if (missed) { part.missing++; if (!gap++) { part.holes++; holes_now++; } part.longest = std::max(part.longest, gap); } else gap = 0; if (late && !missed) holes_now++;   // nothing is missing, but the clock had to wait for it: for the pictures that is the same sign
    if (++in_second < 188) return; in_second = 0;
    static u64 at, idle, shown; u64 now = micros(), i = engine_idle(), f = flips_shown; Second s; double t = at ? (now - at) / 1e6 : 0; bool good = t > .2 && t < 5; if (good) { s.pictures = (f - shown) / t; s.busy = std::clamp(100 - (i - idle) / 1e4 / t, 0., 100.); } at = now; idle = i; shown = f;
    bool here = false; for (u32 p = 0; p < 7 && !here; p++) here = game.in_match && game.in_match(p); if (here != playing) { say(playing ? "a match" : "the menus"); playing = here; brake = {}; if constexpr (GIVE_WAY) if (limit) rate_wish(0, 0); limit = 0; }
    if (good) { u32 l = GIVE_WAY && playing && first && rate_now() != 30 ? brake.second(holes_now, s.pictures) : 0; if (l && !limit) log("sound: it comes late, the pictures give way: %u a second instead of %.0f", l, s.pictures); if constexpr (GIVE_WAY) { if (l) rate_wish(l, 1500); else if (limit) rate_wish(0, 0); } limit = l; s.braked = l != 0; part.add(s); } holes_now = 0;
    if (part.seconds >= KEEP) say(playing ? "a part of a match" : "the menus");
}
}
