// The frame rate: [picture] fps = 30 (as on the console), any number up to RATE_MOST, display, unlimited (TMX_FPS). With 30 nothing is different: the game keeps two vertical syncs between its pictures itself.
// Otherwise the group FPS of the game's changes (tools/ppu/patches.txt) is on: the game does not wait, what it counts in pictures goes by time, and rate_wait() holds the distance between two pictures.
// The game measures the time of every picture, so most of it runs right at any rate. TMX_SLOW=4 or 4@75 (tests): from second 0 or 75 on the time of the whole program goes 4 times slower, so every picture is ready in time.
#include "places.h"
#include "rt.h"
#include "rate.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <mutex>

namespace tmx::rt::gpu { extern std::atomic<float> post_time; }       // post_game.cpp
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
// Only between two pictures, by the thread of the game: a step of the physics that began with one rate must end with it (slow_bodies).
void rate_set(u32 fps) { wanted = fps; code_state().on[FPS] = fps != 30; code_state().part = 1; gpu::post_time = 1; log(fps == 30 ? "30 pictures a second, by the game's own clock" : fps ? "up to %u pictures a second" : "as many pictures a second as possible, at most %u", fps ? fps : RATE_MOST); }
bool rate_set(const char* text) { bool ok; u32 n = rate_from(text, ok); if (!ok) log("fps=%s is not a frame rate from 30 to %u, `display` or `unlimited`: 30 is used", text, RATE_MOST); rate_set(n); return ok; }
void rate_start() { { const char* e = getenv("TMX_SOUND_RING"); code_state().on[RING] = e && atoi(e) == 16; } rate_set(getenv("TMX_FPS")); }
static std::mutex ask_lock; static std::string ask_text; static int ask_vsync = -1; static std::atomic<bool> ask_there;
void rate_ask(const char* text, int vsync) { std::lock_guard l(ask_lock); if (vsync >= 0) ask_vsync = vsync; ask_text = text; ask_there = true; }
static void rate_turn() { if (!ask_there) return; std::string t; { std::lock_guard l(ask_lock); t.swap(ask_text); ask_there = false; if (ask_vsync >= 0) _putenv_s("TMX_VSYNC", ask_vsync ? "1" : "0"); ask_vsync = -1; } rate_set(t.c_str()); }       // 4EE04C, at every rate: the picture before is done, the next one has not begun
// Even motion. Car and camera in a picture stand where they were when the picture before it began: `moment_before`. To the eye they move evenly if every picture comes out the same time after its moment.
// The delay is what 46 of the last 48 pictures needed until the card was done, at most 5 ms more than the middle one, and it changes by .2 ms a picture at most, unless it is wrong by more than 3 ms. Who comes later than that is shown at once.
static double moment, moment_before; static std::atomic<double> moments[64];
static double clock_now() { return (double)micros() / 1e6; }
static void moment_begins() { moment_before = moment; moment = clock_now(); }
void rate_asked(u32 number) { moments[number % 64] = moment_before; }
double rate_moment(u32 number) { static const bool even = [] { const char* e = getenv("TMX_EVEN_PACE"); return !e || strcmp(e, "0"); }(); return wanted == 30 ? 0 : !even ? 0 : moments[number % 64].load(); }
void rate_hold(double from) {                                          // only one thread asks
    static double late[48], delay; static u32 n; double now = clock_now(), l = now - from; if (!(l > 0 && l < .1)) return; late[n++ % 48] = l; if (n < 48) return;
    double s[48]; std::copy(late, late + 48, s); std::sort(s, s + 48); double d = std::min(s[46], s[24] + .005); delay = std::abs(d - delay) > .003 ? d : delay + std::clamp(d - delay, -.0002, .0002);
    double at = from + delay; if (at - now > .0008) sleep_micros((u64)((at - now) * 1e6) - 700); while (clock_now() < at) _mm_pause();
}
static std::atomic<u64> wish{ 0 };                                     // (until, in ms of micros()) << 16 | pictures a second
void rate_wish(u32 most, u32 milliseconds) { wish = most ? (micros() / 1000 + std::min(milliseconds, 10000u)) << 16 | std::clamp(most, 30u, 1000u) : 0; }
static u64 give_way(u64 step, u64 now) {                              // microseconds from picture to picture: those of the limit, or of a wish for fewer pictures
    static double given, before; static u64 last; if ((double)step != before) given = 0; before = (double)step; u64 w = wish; double want = w && now / 1000 < w >> 16 ? std::max((double)step, 1e6 / (double)(w & 0xFFFF)) : (double)step, time = std::min((double)(now - last) / 1e6, .1); last = now;
    if (given <= 0 || want >= given) given = want; else given = std::max(want, given / (1 + .1 * time)); return (u64)given;
}
// The thread of the graphics commands, before the game hears that the picture is shown. The next picture is due one step after the last was due, or now if that has passed: a late picture does not make the next one short.
void rate_wait() {
    flips_shown++; static u64 due; u32 n = wanted; if (n == 30) { due = 0; return; } u64 now = micros(); u64 step = n ? 1000000 / n : 1000000 / RATE_MOST; step = give_way(step, now);
    if (due > now + step) due = now;                                  // the rate was raised, or the clock is another
    if (due > now) { if (due - now > 1500) sleep_micros(due - now - 1000); while ((now = micros()) < due) _mm_pause(); }
    due = (now > due + step / 2 ? now : due) + step;
}
void (*test_call)(Ppu& c, u8* m, u32 at) = nullptr;                   // tests: places of the group TEST
}
namespace tmx {
static double passed;                                                 // 1/30 s so far
// Tasks of the game that wait more than two pictures. The number of the picture they wait for stays in the game's memory too: it counts when the option goes back to 30.
struct Task { u32 task, due; double at; }; static Task tasks[64]; static std::mutex tasks_lock; static u32 tasks_next;
// seconds as the original has them at 29.97 pictures a second: up to the end of the picture in which they run out. left: what the timer had before (0 or below: it ran too long by that, at most a picture)
static double whole_pictures(double seconds, double left) { double n = ceil(seconds * 29.97 - .001) / 30; return left <= 0 && left > -code_state().part / 30 - 1e-6 && n > .04 ? n + left : n; }
// Havok brakes bodies under 0.64 units a second: they lose a share in every step of the solver, 8 times a picture (four classes from world + 2BC, +8), and stand still below a speed that is a gain per step (+C).
// Both go by the time here. A hovering helicopter swings by more than that at 30 and is never braked; above 100 it always was. So its class is 1 (no brake).
// Its own brake (+198, 7 a second) is taken after the push of the picture is in: .77 of a push is left at 30, .95 at 144, so it turned 14 to 24 % faster. The brake here lets it turn as fast as at 30.
// All of it only while the step runs (world: before it, 0: after it): outside of it, and at 30 always, the world is the original.
static struct { u32 world, own[8], hover[16], found, body[16], brake[16], bodies; } slow;
static void slow_bodies(u8* m, u32 world) {
    auto at = [&](u32 i) { return m + slow.world + 0x2C4 + 0x1C * (i / 2) + 4 * (i & 1); };
    if (slow.world) { for (u32 i = 0; i < 8; i++) st32(at(i), slow.own[i]); while (slow.bodies) { u32 b = slow.body[--slow.bodies]; m[b + 0x19E] = 2; st32(m + b + 0x198, slow.brake[slow.bodies]); } }
    slow.world = world; if (!world) return; double part = code_state().part;
    for (u32 i = 0; i < 8; i++) { float f = std::bit_cast<float>(slow.own[i] = ld32(at(i))); if (f > 0 && f < 1) st32(at(i), std::bit_cast<u32>((float)(i & 1 ? f * part : pow(f, part)))); }
    while (slow.found) { u32 b = slow.hover[--slow.found]; if (m[b + 0x19E] != 2) continue; m[b + 0x19E] = 1; double loss = std::bit_cast<float>(slow.brake[slow.bodies] = ld32(m + b + 0x198)) / 30.; if (loss < 1) st32(m + b + 0x198, std::bit_cast<u32>((float)((1 - 1 / (1 + part * loss / (1 - loss))) * 30 / part))); slow.body[slow.bodies++] = b; }
}
// A number that a computer driver throws in every picture: within one 1/30 s the first one stays.
static double thrown(int die, u32 who, double x) { static struct { u32 who, number; double x; } kept[5][61]; auto& k = kept[die][who / 16 % 61]; if (k.who != who || k.number != code_state().number) k = { who, code_state().number, x }; return k.x; }
static void later(u64 task, u64 now, u64 wait) { std::lock_guard l(tasks_lock); for (auto& t : tasks) if (t.task == (u32)task) t = {}; if ((s32)wait > 2) tasks[tasks_next++ % 64] = { (u32)task, (u32)(now + wait), passed + (s32)wait }; }
static double since;                                                  // seconds between the last two pictures with `tick`
// Wheels near the ground: 0.9 of the speed along its normal stays per picture. A car that leaves the ground fast (a jump: 70 units a second) was too high for that after one picture of the original, at 200 pictures a second after nine:
// so such a car loses only as much as in the pictures the original would have needed to rise by 2.2 units; a quarter of a picture less, because at 30 the car starts 2 units a second
// faster (a whole step of gravity that the springs hold): with that a jump is 15 units high at every rate.
static double ground_share(u32 body, double up) {
    struct Leaving { u32 body; double left; }; static Leaving all[16]; Leaving& l = all[(body >> 4 ^ body >> 9) % 16]; double part = code_state().part; if (!(up > 20)) { if (l.body == body) l.body = 0; return rate_mix(.1); }
    if (l.body != body) l = { body, std::max(1., ceil(2.2 / (up / 30))) - .25 }; double w = std::min(part, l.left); l.left -= w; return w > 0 ? 1 - pow(.9, w) : 0;
}
// Brakes: their force follows the wheels of the picture before, so shorter pictures brake harder. Each kind of car gets as much less as its way and its time to a tenth of its speed need to be those at 30 (measured at 60, 144 and 240 pictures a second);
// a number that is not here (39C, the helicopter, 399) needs nothing. Squared: at 60 three quarters of the difference are there already.
static double brakes(u32 kind) {
    static const struct { u32 kind; double less; } all[]{ { 0x384, .03 }, { 0x385, .065 }, { 0x386, .08 }, { 0x388, .19 }, { 0x389, .05 }, { 0x38C, .035 }, { 0x38E, .16 }, { 0x390, .125 }, { 0x391, .055 }, { 0x392, .045 }, { 0x393, .17 }, { 0x395, .03 }, { 0x396, .06 }, { 0x397, .03 } };
    for (auto& k : all) if (k.kind == kind) return 1 - k.less * (1 - code_state().part * code_state().part); return 1;
}
static double part_before = 1;                                         // `part` of the picture before
u32 files_after, files_waited;                                          // not static: the test program tells them
// The sixth job queue (17DFD44: queue, port): nothing may be open when that memory changes hands. Port: +0 done, +10 pushed. Both only count: four SPUs work on the queue and a later job can overtake an older one,
// so it is not enough that as many are done as had been pushed by the picture before (tried, and seen to fail at 144 with jobs held back). The jobs take far less than a picture; only a PC with too much to do is
// late. A queue that has stopped with an error (+F00) never goes on: say it once and wait no more. Jobs that
// are not done after a second get 2 ms a picture from then on, until they are done.
static void blend_done(u8* m) {
    static u32 before; static bool stopped; static u64 patience = 1000000; u32 queue = ld32(m + AT(0x17DFD44)), port = ld32(m + AT(0x17DFD48)); if (!queue || !port || stopped) return; u32 pushed = ldv32(m + port + 16); u64 from = 0;
    while (ldv32(m + port) != pushed) {
        if (u32 e = ldv32(m + queue + 0xF00)) { stopped = true; rt::log("car textures: their job queue has stopped (error %X, job %X)", e, ld32(m + queue + 0xF0C)); return; }
        u64 now = rt::micros(); if (!from) from = now; if (now - from > patience) { if (patience > 2000) rt::log("car textures: %u jobs are not done after a second; going on", pushed - ldv32(m + port)); patience = 2000; before = pushed; return; } rt::sleep_micros(50);
    }
    static u32 times, quiet; static u64 most, sum; if (from) { u64 t = rt::micros() - from; times++; sum += t; most = std::max(most, t); }                    // told once for each loading, when no more jobs come
    quiet = pushed == before ? quiet + 1 : 0; if (quiet == 100 && times) { rt::log("car textures: waited %u times for late jobs, %.1f ms in all, the longest %.1f ms", times, sum / 1e3, most / 1e3); times = 0; sum = most = 0; }
    patience = 1000000; before = pushed;
}
// A button pressed twice: turbo (5C0BF0 for the pedal), the quick reverse, the helicopter's. The game goes back through its last 40 looks at the pad, one a picture: this look is the first of a press, the gap before it has at most 17 looks and the press before that at most 9.
// That is 0.57 s and 0.3 s at 30, but 0.07 s and 0.04 s at 240, which no hand does. Here the same numbers are 1/30 s. The half: at 30 a press of 9.5/30 s is seen as 9 looks as often as 10.
struct Taps { u64 at; u32 down, twice; double from[25], to[25]; }; static Taps taps[7]; static u32 taps_asked;       // for each pad; down, twice: a bit for each button; from, to: its last press that has ended
static void taps_look(const u8* m, u32 pad, u32 look) {                 // pad: its history (1913578, seven of 5C4; +5B0 0: it begins anew); look: +1 25 buttons and directions, 0..255
    u32 n = (pad - AT(0x1913578)) / 0x5C4; if (n >= 7) return; Taps& t = taps[n]; u64 now = rt::micros(); if (now - t.at > 1000000 || !ld32(m + pad + 0x5B0)) t = {}; t.at = now; t.twice = 0;     // after a second without a look (30 pictures a second in between) nothing old counts
    for (u32 b = 0; b < 25; b++) { u32 bit = 1u << b; bool is = m[look + 1 + b] != 0; if (is == !!(t.down & bit)) continue; t.down ^= bit; if (!is) { t.to[b] = passed; continue; } if (t.to[b] > 0 && t.to[b] - t.from[b] <= 9.5 && passed - t.to[b] <= 17.5) t.twice |= bit; t.from[b] = passed; }
}
// `hit` in patches.txt: damage or a push for `who` (r3) as long as it is touched. The original gives it in every picture; a touch that is shorter than a picture still has one. So the first picture of a touch gives it at once, the next one 1/30 s later:
// a lasting touch has 30 a second, a short one is never lost. Several calls in one picture (wheels, places of contact) count together, as in the original.
static u32 pictures;
static bool rate_hit(u32 place, u32 who) {
    struct Touch { u32 place, who, picture; double next; }; static Touch all[96]; Touch* t = nullptr; Touch* old = all; for (auto& x : all) { if (x.place == place && x.who == who) { t = &x; break; } if (x.next < old->next) old = &x; }
    if (!t) { *old = { place, who, pictures, passed + 1 }; return true; }
    if (t->picture == pictures) return true;
    if (passed < t->next - 1e-6) return false;
    t->next = passed - t->next < 1 ? t->next + 1 : passed + 1; t->picture = pictures; return true;      // on time: the rest of the picture is not lost; later: another touch
}
// What the changed places call. The clock updates (4EF048) come once a picture, on the main thread.
static u32 next_bit(const u8* m, u32 list, u32 k) { return (u32)(m[list + 8 * k] << 8 | m[list + 8 * k + 1]); }
static bool list_there(u32 list, u32 n) { return list && n && n <= 96; }     // no list yet, or a number that cannot be: hands off, the game goes its own way
static bool nowhere(u64 next, u32 mine) { return (u32)next > 96 && (u32)next != 0xFFFF && mine < 8 * 96; }
static bool in_list(const u8* m, u32 list, u32 n, u32 mine) { for (u32 k = next_bit(m, list, n); k != 0xFFFF; k = next_bit(m, list, k)) if (k == mine) return true; return false; }      // only for a whole one
static bool list_whole(const u8* m, u32 list, u32 n) { u32 steps = 0; for (u32 k = next_bit(m, list, n); k != 0xFFFF; k = next_bit(m, list, k)) if (k >= n || ++steps > n) return false; return true; }      // leads to its end in at most n steps
static void list_anew(u8* m, u32 list, u32 n) {
    static u32 times; if (++times <= 5) rt::log("effects: a list of sorted bits was broken (%X, its first %X) and is set up anew", list, next_bit(m, list, n));
    n = std::min(n, 96u); for (u32 i = 0; i <= n; i++) { m[list + 8 * i] = 0xFF; m[list + 8 * i + 1] = i < n ? 0xFE : 0xFF; } m[list + 8 * n + 2] = m[list + 8 * n + 3] = 0xFF;
}
void code_hook(Ppu& c, u8* m, u32 at) {
    if (at >> 31) { c.pad0 = rate_hit(at & 0x7FFFFFFF, (u32)c.r[3]); return; }      // `hit`: the call is made if pad0 says so
    switch (at) {
    case 0x4EE04C: rt::rate_turn(); blend_done(m); return;
    case 0x4EE4A4: c.r[4] += 0x800; return;
    // One long picture (a file, another program): the game would move everything by up to 8/60 s at once, and the cars, pressed through their springs, jump and lose half their speed. It gets 1/20 s, the rest of the time is lost.
    case 0x4EF100: { pictures++; rt::moment_begins(); if (c.f[1] > rt::RATE_LONGEST) c.f[1] = rt::RATE_LONGEST; double dt = c.f[1], part = dt * 30; static double number; number += std::min(part, 8.0); passed = number; part_before = code_state().part; code_state().part = part < 0.05 ? 0.05 : part > 1 ? 1 : part; rt::gpu::post_time = (float)code_state().part; code_state().tick = (u32)number != code_state().number; code_state().number = (u32)number; static double sum; sum += dt; if (code_state().tick) { since = sum; sum = 0; } return; }   // f1 = seconds since the last picture
    case 0x4EF1F8: case 0x4EF2AC: { static double rest[2]; double& r = rest[at == 0x4EF2AC]; double x = (at == 0x4EF2AC ? c.f[4] : c.f[5]) + r; double n = floor(x); r = x - n; c.r[at == 0x4EF2AC ? 8 : 7] = (u32)(s32)n; return; }   // whole milliseconds, the rest is kept for the next picture
    case 0x4EEB1C: later(c.r[8], c.r[9], c.r[6]); return;             // tasks that run after a number of pictures; 1 and 2 mean the next pictures
    case 0x4EEBB0: later(c.r[9], c.r[10], c.r[7]); return;
    case 0x4EED84: { std::lock_guard l(tasks_lock); for (auto& t : tasks) if (t.task == (u32)c.r[3] && t.due == (u32)c.r[5]) { c.r[5] = passed + code_state().part / 2 >= t.at ? 0 : 0xFFFFFFFF; break; } return; }   // compared with the number of the picture
    case 0x8A054: case 0x88740: rate_step(c); [[fallthrough]]; case 0x8A9E4: case 0x88A08: c.f[1] = (double)(float)(c.f[1] * code_state().part / part_before); c.f[4] = rate_part(c.f[4]); return;     // f1: the angle of the last picture, as long as that was
    // Lists of an effect's bits, sorted by their distance (16 lists, 96 bits and an anchor, 8 bytes each: next, before, distance; next FFFF: the end, FFFE: not in the list). See patches.txt, 6989B4.
    case 0x6989B4: if (!(u32)c.r[3]) c.r[4] = 0; return;                // r3: bits there are, r4: bits noted as new
    // Where does the new bit belong (r3: the list, r5: how many, that is the anchor's number too, r4: the first one; the distance is f3 * f30 + f1, as the next line of the game makes it)? After this the game's own loop has nothing left to do.
    case 0x695FA0: {
        u32 list = (u32)c.r[3], n = (u32)c.r[5], before = n, k = (u32)c.r[4], mine = (u32)c.r[31]; if (!list_there(list, n) || mine >= n) return; float depth = (float)std::fma(c.f[3], c.f[30], c.f[1]);
        if (!list_whole(m, list, n) || in_list(m, list, n, mine)) { list_anew(m, list, n); k = 0xFFFF; }
        while (k != 0xFFFF && std::bit_cast<float>(ld32(m + list + 8 * k + 4)) > depth) { before = k; k = next_bit(m, list, k); }
        c.r[5] = before; c.r[4] = k; return; }
    case 0x69F0B4: { u32 which = (u32)c.r[3]; if (which < 64) if (u32 head = ld32(m + (u32)c.r[4] + which)) { u32 list = ld32(m + head), n = ld32(m + head + 4); if (list_there(list, n) && !list_whole(m, list, n)) list_anew(m, list, n); } return; }
    // A bit is taken out: its next one and the one before it are read, the place of the bit (8 bytes each) is in another register. Not in the list: then the game writes only into the bit itself.
    case 0x69CA94: case 0x69A53C: { u32 mine = (u32)c.r[at == 0x69CA94 ? 22 : 19]; if (nowhere(c.r[8], mine)) { c.r[4] = mine >> 3; c.r[8] = 0xFFFF; } return; }
    case 0x6991BC: { u32 mine = (u32)c.r[30]; if (nowhere(c.r[4], mine)) { c.r[5] = mine >> 3; c.r[4] = 0xFFFF; } return; }
    case 0x6986CC: { u32 mine = (u32)c.r[28]; if (nowhere(c.r[3], mine)) { c.r[8] = mine >> 3; c.r[3] = 0xFFFF; } return; }      // it gets a new number: that one is not in the list either
    case 0x8A104: case 0x1E94B4: c.f[2] = (double)(float)(c.f[2] / code_state().part); return;     // a speed that is set from a number of this picture alone (its angle, its length): as if that had been 1/30 s
    case 0x8CC08: { alignas(16) float n[4]; _mm_store_ps(n, _mm_castsi128_ps(c.v[3])); c.f[1] = (double)(float)(1 - ground_share((u32)c.r[31], n[1] < 0 ? -c.f[2] : c.f[2])); return; }     // n[1]: z of the normal (up), f2: speed along it
    case 0x8CC28: c.v[4] = _mm_castps_si128(_mm_set1_ps((float)(1 - c.f[1]))); return;
    // The store of near textures: files are read into the room that the copies of the picture before made free. The game waits one picture for that, which at 30 was always enough: here until the chip's queue has passed that picture.
    // Otherwise the file lies there before the old content was moved away, and what was moved is rubbish for as long as it stays loaded.
    case 0x3CB150: case 0x3CB1E0: files_after = rt::flips_asked + 1; files_waited = 0; return;
    case 0x3CB98C: if ((u32)c.r[7] == 5 && (s32)(rt::flips_shown - files_after) < 0 && files_waited++ < 60) c.r[7] = 7; return;      // 7: no state, nothing happens this time. 60: never for good
    // stfs of a moment in the future (now + time), all other stfs in the list: weapons may shoot again then. 17DFD70: the game's clock.
    default: { u32 w = ld32(m + rt::place_of(at)); if (w >> 26 != 52) break; u32 left = ld32(m + (u32)(c.r[w >> 16 & 31] + (s16)w)); double& f = c.f[w >> 21 & 31]; double now = std::bit_cast<double>(ld64(m + AT(0x17DFD70))), time = f - now; if (time > .002 && time < 60) f = (double)(float)(now + whole_pictures(time - .0005, std::bit_cast<float>(left) - now)); return; }
    // stfs of a short time that repeats (shots): it ran out at the end of a picture, 0.05 s after 2 pictures. The same here, and what the last one ran too long is taken off, so the number of shots is right at any rate.
    case 0x2EF998: case 0x2EFAA8: case 0x2F3E38: case 0x2F6868: case 0x2F68E0: case 0x2F6F20: case 0x300830: case 0x315A5C: case 0x317B60: case 0x317BA0: case 0x322400: case 0x323638: case 0x34CA30: case 0x352700: case 0x354164: case 0x1CF828: {
        u32 w = ld32(m + rt::place_of(at)), left = ld32(m + (u32)(c.r[w >> 16 & 31] + (s16)w)); double& f = c.f[w >> 21 & 31]; f = (double)(float)whole_pictures(f, std::bit_cast<float>(left)); return; }
    // The same store when it needs room: it sorts the textures that lie far away by their age in whole 1/60 s and takes each into the count, but one with an age of 0 not into the list. At 30 a picture is two of them; above 60 a texture can have been used in the same one:
    // the empty line was followed as a pointer and the game stopped. Each age is one more here: none is 0, the order stays.
    case 0x3CB2E4: c.r[26] -= 1; return;
    case 0x9D094: { u32 car = ld32(m + (u32)(c.r[28] + 0x1D8)); if (car && ld32(m + car + CAR(0xAA40)) << 1) c.f[30] = (double)(float)(c.f[30] * brakes(ld32(m + car + 0x68))); return; }     // f30: the force of the wheels; AA40: how far the brake is pressed
    // A special that counts pictures: 2B0 to the next shot, 2B4 to the next missile. Between two 1/30 s both counts stay and no shot is due. A missile goes in any picture: it needs a fresh press as well, and that of a computer driver lasts one picture.
    case 0x2FD304: case 0x30A17C: case 0x30A2A0: case 0x30ADF8: if (!code_state().tick) c.r[4] = 1; return;     // 30A17C, 30A2A0, 30ADF8: a light that changes every 10 pictures (r4: the rest)
    case 0x2FD514: if (!code_state().tick) c.r[3] = 2; return;
    case 0x2FD40C: if (!code_state().tick) c.r[4] = (u64)(s64)(s32)ld32(m + (u32)(c.r[31] + 0x2B0)) + 1; return;
    // The dash pushes a car (r29) in every picture for 0.2 s, a special for as long as it charges (4CE0 & 200): f3 is the strength. Computer drivers (8E94 & 2) give one push of one picture, that one stays whole.
    case 0x8D9B0: { u32 car = (u32)c.r[29], who = ld32(m + car + CAR(0x41F0)); if ((ld32(m + car + CAR(0x4CE0)) & 0x200) || !who || !(ld32(m + who + PLAYER_(0x8E94)) & 2)) c.f[3] = (double)(float)(c.f[3] * code_state().part); return; }
    case 0x549524: if (!code_state().tick) { c.r[4] = c.r[6]; c.r[3] = 1; } return;       // r6: whose turn it is; between two 1/30 s it stays and is nobody's
    // Dice of the computer drivers, thrown in every picture: within one 1/30 s the first number stays, so each decision comes as often and lasts as long as in the original.
    case 0x4FC0D8: c.f[3] = thrown(0, (u32)c.r[31], c.f[3]); return;
    case 0x5371CC: c.f[1] = thrown(1, (u32)c.r[31], c.f[1]); return;
    case 0x50FFAC: c.f[1] = thrown(2, (u32)c.r[31], c.f[1]); return;
    case 0x529FD0: case 0x52A190: c.r[3] = (u64)thrown(at == 0x529FD0 ? 3 : 4, (u32)c.r[31], (double)c.r[3]); return;
    case 0x115C68: slow_bodies(m, (u32)c.r[3]); return;
    case 0x115C6C: slow_bodies(m, 0); return;
    case 0x5C09C0: taps_look(m, (u32)c.r[3], (u32)c.r[4]); return;
    case 0x5C0BF0: taps_asked = ((u32)c.r[3] - AT(0x1913578)) / 0x5C4 << 8 | ((u32)c.r[4] & 0xFF); return;
    case 0x5C0DDC: if (u32 n = taps_asked >> 8, b = taps_asked & 0xFF; n < 7 && b < 25) c.r[3] = taps[n].twice >> b & 1; return;      // another pad than the seven: the game's own answer stays
    case 0x131FA0: if (u32 body = ld32(m + (u32)c.r[3] + 4)) if (slow.found < 16) slow.hover[slow.found++] = body; return;
    // A gun that ends up shooting in every 1/30 s: two pictures of 60 are 0.033332 s, so it often waited for a third one and shot 20 to 30 times a second. The time over is taken off here too.
    case 0x2F7BA0: { double now = std::bit_cast<double>(ld64(m + AT(0x17DFD70))), n = ceil((c.f[1] - now - .0005) * 29.97 - .001) / 30, left = std::bit_cast<float>(ld32(m + (u32)c.r[31] + 0x284)) - now; c.f[1] = (double)(float)(now + (left <= 0 && left * 30 > -code_state().part - 3e-5 ? n + left : n)); return; }
    // Path of a thrown weapon: its 128 points were as far apart as the picture was long in which the player took aim: 4.3 s at 30, 0.9 s at 144. Now 1/30 s as in the original, and between two points it goes straight.
    // The point is counted on after the weapon was set: in the picture of the tick it is one behind, so the share is above 1 there.
    case 0xFEA60: c.f[1] = (double)(1 / 30.f); return;
    case 0x100E18: case 0x100E28: case 0x100E34: { double next = std::bit_cast<float>(ld32(m + (u32)c.r[4] + (at == 0x100E18 ? 0x250 : at == 0x100E28 ? 0x254 : 0x258))); int left = (s32)ld32(m + (u32)c.r[29] + 0x70) - 1 - (int)(((u32)c.r[4] - (u32)c.r[29]) / 0x50);
        c.f[1] = (double)(float)(c.f[1] + std::min(passed - floor(passed) + (code_state().tick ? 1 : 0), (double)left) * (next - c.f[1])); return; }       // not over the last point: that is where it hits
    // The flame of boss 3 and the other streams: a list of points (r4: +1665 how many), the last one at the nozzle. Every picture added one; now each 1/30 s does. In the pictures between them the end at the nozzle is a point that the next picture takes away again,
    // so what stays is born at the same moments as at 30 and the stream always begins at the nozzle. With one point only the stream has just begun: nothing of it is taken.
    case 0x578520: { static bool extra[16]; bool& e = extra[(u32)c.r[31] / 0xB0 % 16]; u8& points = m[(u32)c.r[4] + 0x1665]; if (e && points > 1) points--; e = !code_state().tick; return; }
    // How the stream bends: the angle between the nozzle's direction now (+80: its matrix, second line) and in the last picture (+10). For the sum the direction of 1/30 s ago lies there, out of the pictures kept here; then the own one again, because speeds are made from it.
    case 0x578098: case 0x578180: {
        struct Way { double at; float to[3]; }; static Way kept[16][64]; static u32 count[16]; static u32 own[3]; u32 e = (u32)c.r[31], k = e / 0xB0 % 16; u8* old = m + e + 0x10; auto& w = kept[k]; u32& n = count[k];
        if (at == 0x578180) { for (int i = 0; i < 3; i++) st32(old + 4 * i, own[i]); return; }
        auto add = [&](double t, const u8* p) { Way& x = w[n++ % 64]; x.at = t; for (int i = 0; i < 3; i++) x.to[i] = std::bit_cast<float>(ld32(p + 4 * i)); };
        for (int i = 0; i < 3; i++) own[i] = ld32(old + 4 * i); if (m[(u32)c.r[27] + 0x1665] < 2 || !n) { n = 0; add(passed - 1, old); }      // one point: the stream has just begun
        add(passed, m + ld32(m + e + 0x80) + 0x10); double t = passed - 1; u32 b = n - 1; while (b && n - b < 63 && w[(b - 1) % 64].at >= t) b--;      // b: the first one that is not older than t
        const Way& y = w[b % 64]; const Way& x = b ? w[(b - 1) % 64] : y; double s = y.at > x.at ? std::clamp((t - x.at) / (y.at - x.at), 0., 1.) : 1, v[3], l = 0; for (int i = 0; i < 3; i++) { v[i] = x.to[i] + s * (y.to[i] - x.to[i]); l += v[i] * v[i]; }
        if (l > .5) for (int i = 0; i < 3; i++) st32(old + 4 * i, std::bit_cast<u32>((float)(v[i] / sqrt(l)))); return; }
    // Its smoke: no new object to be had. The rest of the function reads from the stream's own object, gives out nothing and leaves; the emitter has none (+90 = 0) and asks again next time.
    case 0x57641C: if (!(u32)c.r[3]) { c.r[3] = ld32(m + (u32)c.r[31] + 0x84); c.r[30] = 0; } return;
    // Speeds in units per 1/30 s that are made from the way of one picture.
    case 0x576520: c.f[28] = (double)(float)(c.f[28] / code_state().part); return;
    case 0x576C64: c.f[6] = (double)(float)(c.f[6] / code_state().part); return;
    case 0x576EEC: for (int i : { 29, 30, 31 }) c.f[i] = (double)(float)(c.f[i] / code_state().part); return;
    case 0x577680: for (int i : { 15, 16, 26 }) c.f[i] = (double)(float)(c.f[i] / code_state().part); return;
    case 0x2D8F64: case 0x2D8FB8: case 0x2D9274: case 0x2D92C8: if (!code_state().tick) c.f[1] = 0; return;     // what a steered bullet trembles by
    // Bits of an effect (r31) in this picture: f1 = rate * time - 1/2, rounded next. At 30 that is one whole number in every picture; here a share of it, and what is left over waits for the next picture of the same object (128 of them, 1670 bytes each).
    case 0x6BD0C4: { static double rest[128]; double& r = rest[(u32)c.r[31] / 0x1670 % 128]; double x = std::max(0., std::nearbyint((double)std::bit_cast<float>(ld32(m + (u32)c.r[31] + 0x15F0)) * 1.001 - .5)) * code_state().part + r, n = floor(x + 1e-6); r = std::max(0., x - n); c.f[1] = n; return; }
    // Pressing to shake off ice and fire: each press adds dt * (dt * 5 / time since the last press). At 144 that was 23 times less, and only the time freed the car. dt is 1/30 s here, the time since the last press goes on by the real one.
    case 0x1CF744: case 0x1D01D4: c.f[1] = (double)(float)(c.f[1] / code_state().part); return;
    case 0x93974: c.r[5] = (u64)((u32)c.r[5] * code_state().part); return;        // pictures since the match began, compared with 300 and with 30
    case 0x10B35C: c.r[3] = (u64)((u32)c.r[3] * code_state().part); return;
    case 0x3CB81C: case 0x3CB858: if (!code_state().tick) c.r[8] += 16; return;   // a new texture fades in: the 16 are not taken this time
    case 0x46AB64: if (!code_state().tick) c.r[6] = m[(u32)c.r[31] + 0x21C]; return;   // the value from before the step
    case 0x13ADA8: if (!code_state().tick) c.f[2] = 0; return;        // what the speed grows by
    case 0x13ADB8: if (!code_state().tick) c.f[1] = c.f[3]; return;   // the place without the speed
    case 0x13AE14: if (!code_state().tick) c.r[3] += 4; return;
    case 0xF462C: c.f[3] += c.f[1] * (code_state().part - 1); return;   // height + speed becomes height + speed * k
    case 0x60364C: case 0x6042C8: case 0x6042F4: case 0x60490C: case 0x604978: // sounds of an arena: 1 = the dice say no, or it is playing already
    case 0x6171EC: if (!code_state().tick) c.r[3] = 1; return;        // sound of a car: 1 = nothing to do this time
    case 0x617630: c.f[4] = since; return;
    case 0x617688: case 0x617D8C: c.f[3] = since; return;
    }
    if (rt::test_call) return rt::test_call(c, m, at);
    rt::stop("the game's code calls the runtime at %X, where nothing is planned", at);
}
}
