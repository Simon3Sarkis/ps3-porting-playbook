// cellAudio's ports and clock, the store between console and device, the AC-3 decoder and cellAdec, driven the way the game does. Nothing is heard:
// TMX_SOUND=0, only "silence" opens the real device when TMX_TEST_DEVICE is set (alone), and plays zeros.
#include "ac3.h"
#include "sound.h"
#include "test.h"
#include <cmath>
static const int quiet = (_putenv(GetEnvironmentVariableA("TMX_TEST_DEVICE", nullptr, 0) ? "TMX_SOUND=" : "TMX_SOUND=0"), 0);
namespace tmx::rt { struct Ac3Probe { static void transform(Ac3& a, const float* x, bool two, float* out, u32 ch = 0) { a.transform(ch, x, two, out); } }; }

// ---- ports
static u32 open_port(Ppu& c, u32 channels, u32 blocks, u64 attributes = 0, f64 level = 1) { u32 p = mem(64); st64(g + p, channels); st64(g + p + 8, blocks); st64(g + p + 16, attributes); stf(g + p + 24, level); CHECK(!L(cellAudioPortOpen, p, p + 32)); return rd(p + 32); }
struct Config { u32 index, state, size, at; u64 channels, blocks; }; static Config config(Ppu& c, u32 port) { u32 a = mem(32); CHECK(!L(cellAudioGetPortConfig, port, a)); return { rd(a), rd(a + 4), rd(a + 24), rd(a + 28), ld64(g + a + 8), ld64(g + a + 16) }; }
static u32 make_queue(Ppu& c, u32 size, u64 key) { u32 q = mem(16), a = mem(64); st32(g + a, 1); st32(g + a + 4, 1); CHECK(!S(128, q, a, key, size)); return rd(q); }
static bool receive(Ppu& c, u32 q, u64 timeout) { return S(130, q, 0, timeout) == OK; }
static void ports(Ppu& c) {
    const u64 E = 0xFFFFFFFF80310700ull; u32 p = mem(64); CHECK(L(cellAudioQuit) == E + 3); CHECK(L(cellAudioPortOpen, p, p + 32) == E + 3); CHECK(!L(cellAudioInit)); CHECK(L(cellAudioInit) == E + 1);
    st64(g + p, 6); st64(g + p + 8, 8); CHECK(L(cellAudioPortOpen, p, p + 32) == E + 4); st64(g + p, 8); st64(g + p + 8, 9); CHECK(L(cellAudioPortOpen, p, p + 32) == E + 4); CHECK(L(cellAudioPortOpen, 0, p) == E + 4); CHECK(L(cellAudioPortStart, 9) == E + 4); CHECK(L(cellAudioPortStart, 0) == E + 7);
    u32 a = open_port(c, 8, 8), b = open_port(c, 2, 32), i = 0; Config x = config(c, a), y = config(c, b); CHECK(a != b); CHECK(x.state == 1 && x.channels == 8 && x.blocks == 8 && x.size == 65536 && x.at && x.index); CHECK(y.size == 65536 && y.blocks == 32 && y.channels == 2); CHECK(!(x.index & 7) && x.index != y.index); CHECK(config(c, 7).state == 0x1010);
    CHECK(L(cellAudioPortStop, a) == E + 8); CHECK(!L(cellAudioPortStart, a)); CHECK(L(cellAudioPortStart, a) == E + 6); CHECK(config(c, a).state == 2); u32 first = 9; for (; i < 8; i++) { u32 q = mem(64); st64(g + q, 2); st64(g + q + 8, 8); u64 r = L(cellAudioPortOpen, q, q + 32); if (r) { first = i; CHECK(r == E + 5); break; } } CHECK(first == 6);
    // the index moves on 187.5 times a second and nothing disturbs that
    sleep_micros(20000); u64 last = ld64(g + x.index), moves = 0, t0 = micros(), start = sound_report().blocks; while (micros() - t0 < 1500000) { u64 now = ld64(g + x.index); moves += (now - last) & 7; last = now; sleep_micros(300); }   // sleeps: Windows would treat a busy thread worse in the tests after this one
    double t = (double)(micros() - t0) / 1e6, n = (double)(sound_report().blocks - start); CHECK(std::fabs(n - t * 187.5) < 2.5); CHECK(std::fabs((double)moves - t * 187.5) < 2.5); CHECK(ld64(g + y.index) == 0);
    // tags count blocks, a block's time goes back from the newest
    u32 r = mem(32); u64 at = ld64(g + x.index); CHECK(!L(cellAudioGetPortBlockTag, a, at, r)); u64 tag = ld64(g + r); CHECK(tag > 280); CHECK(!L(cellAudioGetPortBlockTag, a, 0, r)); CHECK(!L(cellAudioGetPortBlockTag, a, 7, r + 8)); CHECK(ld64(g + r + 8) - ld64(g + r) == 7 || ld64(g + r + 8) - ld64(g + r) == 6 + 9); CHECK(L(cellAudioGetPortBlockTag, a, 8, r) == E + 4);
    CHECK(!L(cellAudioGetPortTimestamp, a, tag, r)); CHECK(!L(cellAudioGetPortTimestamp, a, tag - 30, r + 8)); u64 newest = ld64(g + r), older = ld64(g + r + 8), wall = micros(); CHECK(wall - newest < 8000 + 5334 && wall >= newest); CHECK(newest - older >= 160000 - 5334 - 1 && newest - older <= 160000 + 5334 * 2); CHECK(L(cellAudioGetPortTimestamp, a, tag + 1000, r) == E + 0xF);
    CHECK(!L(cellAudioPortStop, a)); at = ld64(g + x.index); sleep_micros(20000); CHECK(ld64(g + x.index) == at); CHECK(!L(cellAudioPortClose, a)); CHECK(L(cellAudioPortClose, a) == E + 7); CHECK(L(cellAudioPortStop, a) == E + 7); CHECK(!L(cellAudioQuit)); CHECK(L(cellAudioGetPortConfig, b, r) == E + 3);
}
// what the clock takes out of the ports, one entry per block
static SRWLOCK heard_lock = SRWLOCK_INIT; static std::vector<std::array<float, 16>> heard;
static void hear(const float* b) { AcquireSRWLockExclusive(&heard_lock); std::array<float, 16> x; for (int i = 0; i < 8; i++) { x[i] = b[i]; x[8 + i] = b[255 * 8 + i]; } heard.push_back(x); ReleaseSRWLockExclusive(&heard_lock); }
static std::vector<std::array<float, 16>> stop_hearing() { sound_tap = nullptr; sleep_micros(2000); AcquireSRWLockExclusive(&heard_lock); auto x = heard; heard.clear(); ReleaseSRWLockExclusive(&heard_lock); return x; }
static void fill(u32 at, u32 channels, float x) { for (u32 i = 0; i < 256; i++) for (u32 k = 0; k < channels; k++) stf(g + at + (i * channels + k) * 4, x + (float)k * 1000); }
// the movies' mixer: a queue for two events, found by its key; at each event the thread fills the block at the read index
static void mixer(Ppu& c) {
    const u64 E = 0xFFFFFFFF80310700ull, KEY = 0x8000CAFE02460300ull; CHECK(L(cellAudioSetNotifyEventQueue, KEY) == E + 3); CHECK(!L(cellAudioInit)); u32 port = open_port(c, 8, 8); Config f = config(c, port); CHECK(L(cellAudioSetNotifyEventQueue, KEY) == E + 9); u32 q = make_queue(c, 2, KEY);
    CHECK(!L(cellAudioPortStart, port)); CHECK(!L(cellAudioSetNotifyEventQueue, KEY)); CHECK(L(cellAudioSetNotifyEventQueue, KEY) == E + 9); std::atomic<u32> made{ 0 }; sound_tap = hear;
    go(c, 1, [&](Ppu& c, int) { SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST); u32 tag = mem(8); u64 before = 0; for (int i = 0; i < 300; i++) { CHECK(receive(c, q, 100000)); u64 at = ld64(g + f.index); CHECK(!L(cellAudioGetPortBlockTag, port, at, tag)); if (i > 2) CHECK(ld64(g + tag) >= before); before = ld64(g + tag); fill(f.at + (u32)at * 8192, 8, (float)++made); } });
    sleep_micros(12000); auto x = stop_hearing(); u32 next = 1, missed = 0, zero = 0; for (auto& b : x) { if (b[0] == 0) { zero++; continue; } missed += (u32)b[0] - next; CHECK(b[0] >= next); next = (u32)b[0] + 1; for (int k = 0; k < 8; k++) CHECK(b[k] == b[0] + k * 1000 && b[8 + k] == b[k]); } CHECK(next >= 298); CHECK(missed <= 12); CHECK(zero < 24);   // on a busy PC a few come too late, and two events waiting together lead to the same block; none is heard twice
    // nobody takes the events: the clock goes on, the queue keeps two; after the removal no event comes
    u64 n = sound_report().blocks, sent = sound_report().sent; sleep_micros(200000); n = sound_report().blocks - n; CHECK(n >= 22 && n <= 40); CHECK(sound_report().sent - sent <= 2); CHECK(receive(c, q, 1000) && receive(c, q, 1000)); CHECK(!L(cellAudioRemoveNotifyEventQueue, KEY)); while (receive(c, q, 1000)) {} CHECK(!receive(c, q, 30000)); CHECK(L(cellAudioRemoveNotifyEventQueue, KEY) == E + 9); CHECK(!L(cellAudioQuit));
}
// the game's own engine: no events, it looks at the read index from a timer of its own and fills the blocks that were just played, seven blocks ahead
static void driver(Ppu& c) {
    struct NoWait { u32 was = sound_waits; NoWait() { sound_waits = 0; } ~NoWait() { sound_waits = was; } } none;      // what is missing is counted here, so the clock must not wait for it
    CHECK(!L(cellAudioInit)); u32 port = open_port(c, 8, 8), second = open_port(c, 2, 8, 1), loud = open_port(c, 2, 8, 0x1000, 0.5); Config f = config(c, port), s = config(c, second), h = config(c, loud); SoundReport before = sound_report(); CHECK(!L(cellAudioPortStart, port)); CHECK(!L(cellAudioPortStart, second)); CHECK(!L(cellAudioPortStart, loud)); sound_tap = hear; u32 at = (u32)ld64(g + f.index), made = 0; u64 end = micros() + 1200000;
    while (micros() < end) { sleep_micros(1500); for (u32 now = (u32)ld64(g + f.index); at != now; at = (at + 1) % 8) fill(f.at + at * 8192, 8, (float)++made); for (u32 k = 0; k < 8; k++) fill(s.at + k * 2048, 2, 77777); }
    for (u32 i = 0; i < 8 * 256; i++) { st32(g + h.at + i * 8 + 4, 0x7FC00000); stf(g + h.at + i * 8, 0.25); } sleep_micros(60000); auto x = stop_hearing(); u32 next = 1, zero = 0, extra = 0; for (auto& b : x) { float v = b[2] - 2000; if (b[2] == 0) { zero++; continue; } CHECK(v == next); next = (u32)v + 1; CHECK(b[7] == v + 7000); if (b[0] != v) { extra++; CHECK(b[0] == v + 0.125f); CHECK(b[1] == v + 1000); } } CHECK(next > 220 && next >= made); CHECK(zero <= 14); CHECK(extra >= 1 && extra <= 8);
    { SoundReport r = sound_report(); u64 due = r.due - before.due, missed = r.missed - before.missed; CHECK(due > 220 && due < 520); CHECK(missed > 0 && missed < due); CHECK(r.gaps > before.gaps); }   // two ports: one is served, the other once
    // quiet is not late: a block of zeros counts as done, one that nobody wrote does not; before the first one nothing is due
    { u32 late = open_port(c, 2, 8, 0x1000, 1); Config l = config(c, late); CHECK(ld32(g + l.at) == 0x80000000); CHECK(!L(cellAudioPortStop, port)); CHECK(!L(cellAudioPortStop, loud)); CHECK(!L(cellAudioPortStart, late)); SoundReport a = sound_report(); sleep_micros(60000); CHECK(sound_report().due == a.due);
      u64 end = micros() + 300000; while (micros() < end) { memset(g + l.at, 0, l.size); sleep_micros(1500); } SoundReport b = sound_report(); CHECK(b.due - a.due >= 50); CHECK(b.missed == a.missed); sleep_micros(250000); SoundReport e = sound_report(); CHECK(e.missed - b.missed >= 30); CHECK(e.gaps == b.gaps + 1); CHECK(e.longest >= 30);
      memset(g + l.at, 0, l.size); sleep_micros(120000); CHECK(sound_report().gaps == b.gaps + 2); }
    CHECK(!L(cellAudioQuit)); CHECK(!S(129, event_queue_by_key(0x8000CAFE02460300ull), 1));
}

// ---- the store between the clocks, simulated: 100 s of a tone with a device that runs too fast or too slow and threads that come late.
// Up to 500 millionths off (more than real devices) nothing is ever missing; 2,000 is learnt within 40 s
static void bridge(Ppu&) {
    for (double off : { 0.0, 150e-6, -500e-6, 500e-6, 2e-3, -2e-3 }) {
        static SoundBridge b; b.~SoundBridge(); new (&b) SoundBridge; static float in[256 * 8], out[480 * 8]; double push = 0, pull = 0.004, phase = 0; u32 x = 5; auto late = [&] { x = x * 69069 + 1; return (x >> 12) % 1000 * 1.2e-6; }; std::vector<float> got; u64 n = 0, dry = 0; double low = 1e9, high = 0;
        for (u32 k = 0, j = 0; pull < 100;) if (push + late() < pull + late()) { for (u32 i = 0; i < 256; i++, n++) { phase = std::fmod((double)n * 1000 / 48000, 1); for (u32 q = 0; q < 8; q++) in[i * 8 + q] = (float)(0.5 * std::sin(phase * 6.283185307179586) * (q + 1) / 8); } b.push(in); push = ++k * 256.0 / 48000; } else { b.pull(out, 480); if (pull <= 40) dry = std::fabs(off) > 1e-3 ? b.dry : 0; else { low = std::min(low, b.level); high = std::max(high, b.level); for (u32 i = 0; i < 480 * 8; i += 8) { got.push_back(out[i + 7]); CHECK(std::fabs(out[i] * 8 - out[i + 7]) < 1e-5); } } pull = 0.004 + ++j * 0.01 / (1 + off); }
        CHECK(b.dry == dry && b.spilled == 0); CHECK(low > 20 && high < 460); double jump = 0, worst = 0; for (size_t i = 2; i < got.size(); i++) { double w = 6.283185307179586 * 1000 / 48000 * (1 - off), d = got[i] - 2 * std::cos(w) * got[i - 1] + got[i - 2]; jump = std::max(jump, std::fabs(d)); worst = std::max(worst, (double)std::fabs(got[i])); }   // a pure tone obeys x[n] = 2 cos(w) x[n-1] - x[n-2]
        CHECK(jump < 1e-4); CHECK(worst > 0.499 && worst < 0.501); if (GetEnvironmentVariableA("TMX_TEST_SHOW", nullptr, 0)) printf("  store: device off by %.0f ppm: level %.0f to %.0f samples, roughest step %.7f, dry %llu, over %llu\n", off * 1e6, low, high, jump, b.dry, b.spilled);
        for (int i = 0; i < 400; i++) b.push(in); for (int i = 0; i < 40; i++) { b.pull(out, 480); b.push(in); b.push(in); if (i & 1) b.pull(out, 64); } CHECK(b.spilled == 1 && b.level < 900);   // the device stood still for two seconds: it does not stay behind
        for (int i = 0; i < 20; i++) b.pull(out, 480); CHECK(b.dry >= 1); for (float v : out) CHECK(v == 0); dry = b.dry; for (int i = 0; i < 25; i++) b.push(in); b.pull(out, 480); b.push(in); b.push(in); b.pull(out, 480); CHECK(b.level < 260 + b.reserve - SoundBridge::AFTER && b.dry == dry);   // no blocks: silence, and a new start is as close as the first
    }
}
// Threads that come late by more than the 2 ms kept for them: after a few breaks the store holds more, and it stays whole. One break alone changes nothing, and it never grows without end
static void late_clock(Ppu&) {
    for (int most : { 1, 6, 150 }) {
        static SoundBridge b; b.~SoundBridge(); new (&b) SoundBridge; static float in[256 * 8], out[480 * 8]; std::fill_n(in, 256 * 8, .5f); u32 x = 5; auto late = [&] { x = x * 69069 + 1; u32 r = x >> 12; return r % 50 ? r % 1000 * 1e-6 : r % 1000 * 1e-6 * most; }; u64 half = 0; double push = 0, pull = .004;
        for (u64 k = 0, j = 0; pull < 200;) { double p = push + late(), q = pull + late(); if (p < q) { b.push(in); push = ++k * 256. / 48000; } else { b.pull(out, 480); pull = .004 + ++j * .01; } if (pull < 100) half = b.dry; }
        if (most == 1) CHECK(!b.dry && b.reserve == SoundBridge::AFTER); if (most == 6) { CHECK(b.dry > 1 && b.dry < 12); CHECK(b.dry - half <= 1); } CHECK(b.reserve <= SoundBridge::AFTER + 720); if (most == 150) CHECK(b.reserve > SoundBridge::AFTER + 600);
    }
    { static SoundBridge s; static float x[256 * 8], y[480 * 8]; for (int i = 0; i < 5; i++) s.push(x); for (int i = 0, in = 5; i < 30; i++) { s.pull(y, 480); while (in * 256 < 5 * 256 + (i + 1) * 480) s.push(x), in++; } CHECK(s.level < 420); }      // a start with more in the store than needed throws the rest away
    static SoundBridge b; static float in[256 * 8], out[480 * 8]; for (int i = 0; i < 10; i++) b.push(in); for (int i = 0; i < 9; i++) b.pull(out, 480); CHECK(b.dry == 1 && b.reserve == SoundBridge::AFTER);
}
// An engine that works a round of 16 blocks ahead and stands still for once. Longer than its lead by some milliseconds: with the wait every block is heard, in its order; without it a round is lost. Much longer: the clock waits once and goes on, and it waits again when the engine is late another time after that
static void lateengine(Ppu& c) {
    const u32 was = sound_waits;
    for (int k = 0; k < 3; k++) {
        sound_waits = k ? 40000 : 0; CHECK(!L(cellAudioInit)); u32 port = open_port(c, 8, 16); Config f = config(c, port); CHECK(!L(cellAudioPortStart, port)); sound_tap = hear; SoundReport a = sound_report();
        const u64 begin = micros(), from = begin + 400000, to = from + (k == 2 ? 400000 : 92000); u32 made = 0; std::vector<u32> orders; u32 seen = (u32)ld64(g + f.index), at = (seen + 1) % 16; for (int i = 0; i < 15; i++, at = (at + 1) % 16) orders.push_back(at);
        while (micros() - begin < 1400000) {                          // the game orders a block for every one that was read, in time; only the engine that carries the orders out stands still
            for (u32 now = (u32)ld64(g + f.index); seen != now; seen = (seen + 1) % 16, at = (at + 1) % 16) orders.push_back(at);
            if (u64 t = micros(); !orders.empty() && (t < from || t > to) && !(k == 2 && t > begin + 1100000 && t < begin + 1192000)) { fill(f.at + orders[0] * 8192, 8, (float)++made); orders.erase(orders.begin()); if (t > to) sleep_micros(k == 2 ? 300 : 4000); } else sleep_micros(500);   // 4 ms of work for 5.3 ms of sound, as in a big fight
        }
        CHECK(!L(cellAudioPortStop, port)); auto x = stop_hearing(); SoundReport b = sound_report(); u32 next = 0, wrong = 0; for (auto& h : x) if (h[0] != 0) { wrong += next && h[0] != (float)next; next = (u32)h[0] + 1; }
        u64 missed = b.missed - a.missed, blocks = b.blocks - a.blocks; if (GetEnvironmentVariableA("TMX_TEST_SHOW", nullptr, 0)) printf("  the engine stands still for %llu ms, wait %u ms: %llu blocks missing, %u out of order, %llu waits, at most %.1f ms, %llu blocks played\n", (to - from) / 1000, sound_waits / 1000, missed, wrong, b.waited - a.waited, b.waited_most / 1e3, blocks);
        if (k == 0) CHECK(missed >= 1 && wrong >= 1); if (k == 1) { CHECK(!missed && !wrong); CHECK(b.waited > a.waited); CHECK(blocks > 255 && blocks < 268); } if (k == 2) { CHECK(missed > 40); CHECK(b.waited_most < 90000);      // the longest since the program began: tests before this one wait up to 70 ms
             CHECK(b.waited - a.waited >= 2 && b.waited - a.waited < 12); CHECK(blocks > 245 && blocks < 268); } CHECK(!L(cellAudioQuit));
    }
    sound_waits = was;
}
// How the clock gets back into its beat after a wait. The engine stands still for longer than its lead, then it is quick, so nothing but the clock itself sets the pace.
// A block that came late: the lost time is made up gently, no two blocks closer than 4.6 ms (measured from the clock's own steps; some are allowed, a full PC delays single ones). A wait in vain: the beat of 5.33 ms goes on from there and nothing is made up
static std::vector<u64> steps; static void step_seen(const float*) { u64 t = micros(); AcquireSRWLockExclusive(&heard_lock); steps.push_back(t); ReleaseSRWLockExclusive(&heard_lock); }
static void clockbeat(Ppu& c) {
    const u32 was = sound_waits; sound_waits = 40000;
    for (int k = 0; k < 2; k++) {
        CHECK(!L(cellAudioInit)); u32 port = open_port(c, 8, 8); Config f = config(c, port); CHECK(!L(cellAudioPortStart, port)); steps.clear(); steps.reserve(2000); sound_tap = step_seen; SoundReport a = sound_report();
        const u64 begin = micros(), from = begin + 500000, to = from + (k ? 600000 : 64000); u32 seen = (u32)ld64(g + f.index), at = (seen + 1) % 8, made = 0; std::vector<u32> orders; for (int i = 0; i < 7; i++, at = (at + 1) % 8) orders.push_back(at);
        while (micros() - begin < 1100000) {
            for (u32 now = (u32)ld64(g + f.index); seen != now; seen = (seen + 1) % 8, at = (at + 1) % 8) orders.push_back(at);
            if (u64 t = micros(); !orders.empty() && (t < from || t > to)) { fill(f.at + orders[0] * 8192, 8, (float)++made); orders.erase(orders.begin()); } else sleep_micros(300);
        }
        sound_tap = nullptr; sleep_micros(2000); CHECK(!L(cellAudioPortStop, port)); SoundReport b = sound_report(); size_t w = 0; for (size_t i = 1; i + 60 < steps.size(); i++) if (steps[i] > from && steps[i] - steps[i - 1] > (steps[w ? w : 1] - steps[(w ? w : 1) - 1])) w = i;      // the longest step after the engine stopped: the wait
        CHECK(w > 0); if (!w) { CHECK(!L(cellAudioQuit)); continue; } u32 close = 0; for (size_t i = w + 1; i < w + 60; i++) close += steps[i] - steps[i - 1] < 4000; const double next = (steps[w + 40] - steps[w]) / 40e3, waited = (steps[w] - steps[w - 1]) / 1e3;
        if (GetEnvironmentVariableA("TMX_TEST_SHOW", nullptr, 0)) printf("  the engine stands still for %llu ms: longest step %.1f ms, %llu waits, afterwards %u of 59 steps under 4 ms, the next 40 every %.2f ms\n", (to - from) / 1000, waited, b.waited - a.waited, close, next);
        CHECK(b.waited > a.waited); CHECK(waited > 12); CHECK(close < 6); if (k) CHECK(next > 5.1); CHECK(!L(cellAudioQuit));
    }
    sound_waits = was;
}
// The device asks 512 samples every 10.67 ms, and both sides come up to 3 ms late, sometimes 7 (about as on a Steam Deck): 2 ms in store break again and again, the setting of linux/sound_device.inl never does. And where a store does run dry, the sound fades out
static void uneven(Ppu&) {
    for (int k = 0; k < 2; k++) {
        static SoundBridge b; b.~SoundBridge(); new (&b) SoundBridge; if (k) b.patient(); else b.most = b.reserve;
        static float in[256 * 8], out[512 * 8]; std::fill_n(in, 256 * 8, .5f); u32 x = 5; auto late = [&](double most) { x = x * 69069 + 1; u32 r = x >> 12; return r % 1000 * 1e-6 * (r / 1000 % 40 ? most - 1 : most + 3); }; double push = 0, pull = .004, p = late(4), q = late(4);
        for (u64 i = 0, j = 0; pull < 100;) if (push + p < pull + q) { b.push(in); push = ++i * 256. / 48000; p = late(4); } else { b.pull(out, 512); pull = .004 + ++j * 512. / 48000; q = late(4); }
        if (GetEnvironmentVariableA("TMX_TEST_SHOW", nullptr, 0)) printf("  uneven requests, %.0f samples kept: dry %llu times in 100 s\n", b.reserve, b.dry); if (k) CHECK(b.dry == 0); else CHECK(b.dry > 20);
    }
    static SoundBridge b; static float in[256 * 8], out[512 * 8]; std::fill_n(in, 256 * 8, .5f); for (int i = 0; i < 8; i++) b.push(in); float was = 0, step = 0, top = 0; for (int i = 0; i < 8; i++) { b.pull(out, 512); for (int n = 0; n < 512; n++) step = std::max(step, std::fabs(out[n * 8] - was)), was = out[n * 8], top = std::max(top, was); }
    CHECK(b.dry == 1 && was == 0 && top > .49f); if (GetEnvironmentVariableA("TMX_TEST_SHOW", nullptr, 0)) printf("  the store runs dry: the greatest step from sample to sample %.4f of %.2f\n", step, top); CHECK(step < .02f);
    for (int i = 0; i < 12; i++) b.push(in), b.push(in), b.pull(out, 512); was = out[511 * 8]; CHECK(was > .49f); for (int i = 0; i < 14; i++) b.push(in); step = 0; const u64 over = b.spilled; for (int i = 0; i < 6; i++) { b.pull(out, 512); for (int n = 0; n < 512; n++) step = std::max(step, std::fabs(out[n * 8] - was)), was = out[n * 8]; b.push(in); b.push(in); }
    if (GetEnvironmentVariableA("TMX_TEST_SHOW", nullptr, 0)) printf("  too much in store: jumped %llu times, the greatest step %.4f, afterwards %.2f\n", b.spilled - over, step, was); CHECK(b.spilled == over + 1 && step < .02f && was > .49f);
}
static void speakers(Ppu&) {
    float k[8][8]; const float H = 0.70710678f; auto near_ = [](float a, float b) { return std::fabs(a - b) < 1e-6f; }; sound_matrix(2, 3, k); const float stereo[8] = { 1, 0, H, 0.5f, H, 0, H, 0 }; for (int i = 0; i < 8; i++) { CHECK(near_(k[0][i], stereo[i])); CHECK(near_(k[1][i], stereo[i < 2 ? 1 - i : i < 4 ? i : i ^ 1])); }
    for (u32 mask : { 0x3Fu, 0x60Fu }) { sound_matrix(6, mask, k); for (int i = 0; i < 6; i++) for (int j = 0; j < 8; j++) CHECK(near_(k[i][j], i == j ? 1 : j == i + 2 && i > 3 ? H : 0.0f)); }
    sound_matrix(8, 0x63F, k); for (int i = 0; i < 8; i++) for (int j = 0; j < 8; j++) CHECK(k[i][j] == (i < 4 ? i == j : j == (i ^ 2)));   // Windows has the back before the side
    sound_matrix(1, 4, k); CHECK(near_(k[0][0], H) && near_(k[0][1], H) && k[0][2] == 1); sound_matrix(4, 0, k); CHECK(k[2][4] == 1 && near_(k[2][6], H) && near_(k[0][2], H)); CHECK(sound_channels() == 2 || !quiet);
}
static void silence(Ppu& c) {  // the real device, with zeros
    if (!GetEnvironmentVariableA("TMX_TEST_DEVICE", nullptr, 0)) return; CHECK(!L(cellAudioInit)); u32 port = open_port(c, 8, 8); CHECK(!L(cellAudioPortStart, port)); sleep_micros(1500000); SoundReport a = sound_report(); sleep_micros(8000000); SoundReport b = sound_report();
    printf("  device %s: opened %llu times, %u channels, %u Hz, period %u, kept %u, ran dry %llu, over %llu, level %.0f to %.0f, blocks %llu, clock restarted %llu times; the game would mix for %u channels\n", b.device ? "plays" : "is missing", b.opened, b.channels, b.rate, b.period, b.queued, b.dry - a.dry, b.spilled - a.spilled, a.level, b.level, b.blocks - a.blocks, b.late, sound_channels());
    CHECK(b.blocks - a.blocks >= 1498 && b.blocks - a.blocks <= 1502); if (b.device) { CHECK(b.dry == a.dry && b.spilled == a.spilled); CHECK(b.level > 60 && b.level < 420); } CHECK(!L(cellAudioQuit));
}

// ---- AC-3
static std::vector<u8> track(const char* movie, const char* id) {
    FILE* f = fopen((std::string("game/disc/PS3_GAME/USRDIR/movies/") + movie).c_str(), "rb"); std::vector<u8> d, out; if (!f) { CHECK(!"the movie is missing"); return out; } _fseeki64(f, 0, SEEK_END); d.resize(_ftelli64(f)); rewind(f); CHECK(fread(d.data(), 1, d.size(), f) == d.size()); fclose(f);
    std::function<void(size_t, size_t)> walk = [&](size_t a, size_t e) { while (a + 8 <= e) { u32 n; memcpy(&n, &d[a + 4], 4); bool list = !memcmp(&d[a], "RIFF", 4) || !memcmp(&d[a], "LIST", 4); if (list) walk(a + 12, std::min(a + 8 + n, e)); else { if (d[a] < '0') return; if (!memcmp(&d[a], id, 4)) out.insert(out.end(), &d[a + 8], &d[a + 8] + n); } a += 8 + n + (n & 1); } }; walk(0, d.size()); return out;
}
// A frame written here: some blocks have coefficients of 16 bits, the others nothing at all. way: 1 = sums and differences, 2 = a shared part, 4 = the second block too, and there the same strategy again without coordinates, 8 = the last block too, 16 = the strategy that comes again says "no signs". want: what belongs on each of the six places in pcm, block by block
static std::vector<u8> ac3_frame(u32 mode, u32 lfe, u32 way, float (&want)[6][6][256]) {
    static u32 r = 5; auto roll = [&] { r = r * 69069 + 1; return (s32)(r >> 16) - 32768; }; static const std::vector<int> where[8] = { {}, { 1 }, { 0, 2 }, { 0, 1, 2 }, { 0, 2, 3 }, { 0, 1, 2, 3 }, { 0, 2, 3, 4 }, { 0, 1, 2, 3, 4 } };
    const bool sums = way & 1, shared = way & 2; const u32 full = (u32)where[mode].size(), end = shared ? 37 : 73; std::vector<u8> f(2560); size_t at = 0; auto put = [&](u32 v, u32 n) { while (n--) { if (v >> n & 1) f[at >> 3] |= 128 >> (at & 7); at++; } }; auto flat = [&](u32 groups) { for (u32 i = 0; i < groups; i++) put(62, 7); }; memset(want, 0, sizeof want);
    put(0x0B77, 16); put(0, 16); put(37, 8); put(8, 5); put(0, 3); put(mode, 3); if (mode & 1 && mode != 1) put(1, 2); if (mode & 4) put(1, 2); if (mode == 2) put(0, 2); put(lfe, 1); put(31, 5); put(0, 3); put(0, 2); put(0, 3);
    for (u32 k = 0; k < 6; k++) {
        const bool again = way & 4 && k == 1; auto loud = [&](u32 k) { return !k || (way & 4 && k == 1) || (way & 8 && k == 5); }; const bool turn = !k || loud(k) != loud(k - 1); float x[7][256]{}; auto value = [&](u32 set, u32 n) { const s32 v = roll() / 8; x[set][n] = (float)v / 32768; put((u32)v & 0xFFFF, 16); };      // 5 shared, 6 LFE
        put(0, full * 2); put(0, 1);                                  // long blocks, no noise, no range control
        put(!k || again, 1); if (!k || again) { put(shared, 1); if (shared) { put(3, 2); put(!k || !(way & 16), 1); put(0, 4); put(0, 4); put(3, 2); } }      // both channels take part, one band from 37 to 73, with signs
        if (shared) for (u32 c = 0; c < 2; c++) { put(!k, 1); if (!k) { put(0, 2); put(c ? 2 : 3, 4); put(0, 4); } } if (shared && !k) put(1, 1);      // halves for the left, wholes for the right, and that upside down
        if (mode == 2) { put(!k, 1); if (!k) put(sums ? 15 : 0, shared ? 2 : 4); }
        if (shared) put(!k, 2); put(k ? 0 : full == 1 ? 1 : full == 2 ? 5 : full == 3 ? 21 : full == 4 ? 85 : 341, 2 * full); if (lfe) put(!k, 1); if (!k) { if (!shared) put(0, 6 * full); if (shared) { put(0, 4); flat(12); } for (u32 c = 0; c < full; c++) { put(0, 4); flat((end - 1) / 3); put(0, 2); } if (lfe) { put(0, 4); flat(2); } }
        put(!k, 1); if (!k) { put(0, 8); put(7, 3); } const u32 fine = loud(k) ? 15 << 3 : 0; put(turn, 1); if (turn) { put(loud(k) ? 63 : 0, 6); for (u32 i = 0; i < full + lfe + shared; i++) put(fine, 7); } if (shared) { put(!k, 1); if (!k) put(0, 6); } put(0, 2);
        if (loud(k)) { for (u32 c = 0; c < full; c++) { for (u32 n = 0; n < end; n++) value(c, n); if (!c && shared) for (u32 n = 37; n < 73; n++) value(5, n); } if (lfe) for (u32 n = 0; n < 7; n++) value(6, n); }
        if (shared) for (u32 n = 37; n < 73; n++) { x[0][n] = x[5][n] / 2; x[1][n] = k && way & 16 ? x[5][n] : -x[5][n]; } if (sums) for (u32 n = 13; n < end; n++) { const float l = x[0][n], y = x[1][n]; x[0][n] = l + y; x[1][n] = l - y; }
        for (u32 c = 0; c < full; c++) memcpy(want[k][where[mode][c]], x[c], 1024); if (mode == 4 || mode == 5) for (u32 n = 0; n < 256; n++) want[k][4][n] = want[k][3][n] *= 0.70710678f; memcpy(want[k][5], x[6], 1024);
    }
    CHECK(at < 2540 * 8); auto check = [&](u32 bytes) { return ac3_crc(&f[2], bytes - 2); };      // the first checksum stands before what it covers: one equation for each bit
    { u16 row[16], bit[16], left = check(1600); std::vector<u8> z(2560); for (u32 i = 0; i < 16; i++) { z[2] = (u8)(0x8000 >> i >> 8); z[3] = (u8)(0x8000 >> i); row[i] = ac3_crc(&z[2], 1598); bit[i] = (u16)(0x8000 >> i); } u16 v = 0; for (u32 b = 0; b < 16; b++) { u32 i = b; while (i < 16 && !(row[i] >> b & 1)) i++; CHECK(i < 16); if (i == 16) return f; std::swap(row[i], row[b]); std::swap(bit[i], bit[b]); for (u32 j = 0; j < 16; j++) if (j != b && row[j] >> b & 1) row[j] ^= row[b], bit[j] ^= bit[b]; } for (u32 b = 0; b < 16; b++) if (left >> b & 1) v ^= bit[b]; f[2] = (u8)(v >> 8); f[3] = (u8)v; } { const u16 v = ac3_crc(&f[2], 2556); f[2558] = (u8)(v >> 8); f[2559] = (u8)v; }
    return f;
}
// Every channel mode but 1+1. What must come out is the transform of what was put in, on the right channel and nowhere else
static void ac3_modes(Ppu&) {
    static Ac3 a, plain; static float want[6][6][256], out[256]; auto fresh = [&] { a.reset(); plain.reset(); a.dither = 0; };
    auto frame = [&](u32 mode, u32 lfe, u32 way) {                    // continues what came before it: plain knows no modes, each of its channels always gets its block
        const std::vector<u8> f = ac3_frame(mode, lfe, way, want); CHECK(a.decode(f.data(), 2560) == Ac3::GOOD); CHECK(a.info.acmod == mode && a.info.lfe == lfe && a.info.bytes == 2560); double worst = 0; int spot = 0;
        for (int k = 0; k < 6; k++) for (int c = 0; c < 6; c++) { Ac3Probe::transform(plain, want[k][c], false, out, c); for (int n = 0; n < 256; n++) if (const double d = std::fabs(out[n] - a.pcm[c][k * 256 + n]); d > worst) worst = d, spot = c * 10 + k; } return std::pair(worst, spot);
    };
    for (u32 mode = 1; mode < 8; mode++) for (u32 lfe = 0; lfe < 2; lfe++) for (u32 way : { 0u, 1u, 2u, 3u, 6u, 7u, 30u, 31u }) if (!way || mode == 2) {      // 6, 7: the sign of the right channel's shared part stays when the strategy comes again without coordinates. 30, 31: it comes again with the signs switched off, and those of the first block count no more, up to the last block
        fresh(); auto [worst, spot] = frame(mode, lfe, way); CHECK(worst < 1e-5); if (worst >= 1e-5) printf("  mode %u lfe %u way %u: off by %g, channel %d block %d\n", mode, lfe, way, worst, spot / 10, spot % 10);
        for (int c = 0; c < 6; c++) { float top = 0, put = 0; for (float v : a.pcm[c]) top = std::max(top, std::fabs(v)); for (float v : want[0][c]) put = std::max(put, std::fabs(v)); CHECK(put ? top > 0.01f : top == 0); }
    }
    // the mode changes and changes back within a stream, 5.1, 2.0, 5.1 or LFE on, off, on: a channel that goes fades out once, at once, and nothing of it is left when it comes back
    int wrong = 0; for (u32 i = 2; i < 16; i++) for (u32 j = 2; j < 16; j++) { fresh(); for (u32 n = 0; n < 3; n++) { const u32 x = n == 1 ? j : i; auto [worst, spot] = frame(x >> 1, x & 1, 8); if (worst >= 1e-5 && wrong++ < 12) printf("  mode %u lfe %u, then %u %u, and back: frame %u off by %g, channel %d block %d\n", i >> 1, i & 1, j >> 1, j & 1, n, worst, spot / 10, spot % 10); } } CHECK(!wrong); if (wrong) printf("  %d frames wrong\n", wrong);
}
static void ac3(Ppu&) {
    // the transforms against the formulas of 7.9.5, slowly; the window from 7.9.5 overlaps to one
    static Ac3 a; float x[256], out[256], next[256]; const double PI = 3.14159265358979323846; double w[256], sum = 0, part[257]; auto bessel = [](double v) { double s = 1, t = 1; for (int k = 1; k < 80; k++) { t *= v * v / 4 / k / k; s += t; } return s; }; for (int i = 0; i <= 256; i++) part[i] = sum += bessel(5 * PI * std::sqrt(1 - std::pow((i - 128) / 128.0, 2))); for (int i = 0; i < 256; i++) w[i] = std::sqrt(part[i] / sum); for (int i = 0; i < 256; i++) CHECK(std::fabs(w[i] * w[i] + w[255 - i] * w[255 - i] - 1) < 1e-12);
    u32 r = 3; for (bool two : { false, true }) { for (float& v : x) { r = r * 69069 + 1; v = (float)(s32)r / 2147483648.0f; } a.reset(); Ac3Probe::transform(a, x, two, out); float none[256]{}; Ac3Probe::transform(a, none, false, next); double worst = 0;
        for (int n = 0; n < 512; n++) { double y = 0; if (!two) for (int k = 0; k < 256; k++) y -= x[k] * std::cos(2 * PI / 2048 * (2 * n + 1) * (2 * k + 1) + PI / 4 * (2 * k + 1)); else for (int k = 0; k < 128; k++) y -= n < 256 ? x[2 * k] * std::cos(2 * PI / 1024 * (2 * n + 1) * (2 * k + 1)) : x[2 * k + 1] * std::cos(2 * PI / 1024 * (2 * (n - 256) + 1) * (2 * k + 1) + PI / 2 * (2 * k + 1)); y *= 2 * (n < 256 ? w[n] : w[511 - n]); worst = std::max(worst, std::fabs(y - (n < 256 ? out[n] : next[n - 256]))); }
        CHECK(worst < 3e-5); }
    // whole tracks: every checksum right, nothing over full scale. The energies of the channels, without the noise, are those of the decoder that agreed with FFmpeg's
    // coefficient by coefficient (139 dB and better) on 21 December 2026
    struct { const char *movie, *id; u32 frames; double energy[6], noise[6]; } k[] = { { "unlock.avi", "03wb", 1385, { 3336.37216, 294.91874, 3421.3486, 315.704219, 342.600474, 16.8615011 }, { 0.93956, 0.070509, 0.76308, 0.098433, 0.082222, 0 } }, { "ep_2.avi", "02wb", 3730, { 6875.79138, 7392.36981, 7139.55971, 1814.04165, 1878.2211, 1795.70009 }, { 0.18732, 0.24249, 0.14938, 0.032621, 0.035545, 0 } } };
    for (auto& t : k) { auto s = track(t.movie, t.id); if (s.size() < 1792 * 601) { printf("  %s is not here: only what needs no film was tried\n", t.movie); continue; } a.reset(); a.dither = 0; u32 frames = 0; double e[6]{}; bool fine = true; size_t i = 0; for (; i + 1792 <= s.size(); i += 1792) { if (a.decode(&s[i], (u32)(s.size() - i)) != Ac3::GOOD) { CHECK(!"a frame is damaged"); break; } frames++; for (int c = 0; c < 6; c++) for (float v : a.pcm[c]) { fine = fine && std::fabs(v) < 1; e[c] += (double)v * v; } } CHECK(fine); CHECK(frames == t.frames); CHECK(s.size() - i < 1792); for (int c = 0; c < 6; c++) { CHECK(std::fabs(e[c] / t.energy[c] - 1) < 1e-5); if (GetEnvironmentVariableA("TMX_TEST_SHOW", nullptr, 0)) printf("%.9g, ", e[c]); }
        // the noise in empty places has the power that FFmpeg's has (within 2 %)
        static Ac3 noisy; noisy.reset(); a.reset(); double d[6]{}; for (size_t j = 0; j < i; j += 1792) { a.decode(&s[j], 1792); noisy.decode(&s[j], 1792); for (int c = 0; c < 6; c++) for (u32 n = 0; n < 1536; n++) d[c] += std::pow((double)noisy.pcm[c][n] - a.pcm[c][n], 2); } for (int c = 0; c < 6; c++) { CHECK(std::fabs(d[c] - t.noise[c]) <= 0.02 * t.noise[c]); if (GetEnvironmentVariableA("TMX_TEST_SHOW", nullptr, 0)) printf("noise %.5g, ", d[c]); }
        // the down-mix, and damaged or cut frames: silence, and the next good frame goes on
        std::vector<u8> broken(&s[0], &s[0] + 1792); a.decode(&s[1792 * 600], 1792); float l[1536], q[1536]; a.stereo(l, q); for (int n = 0; n < 1536; n++) CHECK(std::fabs(l[n] - (a.pcm[0][n] + 0.70710678 * (a.pcm[1][n] + a.pcm[3][n]))) < 1e-5 && std::fabs(q[n] - (a.pcm[2][n] + 0.70710678 * (a.pcm[1][n] + a.pcm[4][n]))) < 1e-5);
        CHECK(a.decode(broken.data(), 1791) == Ac3::SHORT); for (u32 at : { 2u, 100u, 1119u, 1120u, 1500u, 1791u }) { broken[at] ^= 16; CHECK(a.decode(broken.data(), 1792) == Ac3::BAD_CRC); for (auto& c : a.pcm) for (float v : c) CHECK(v == 0); broken[at] ^= 16; } CHECK(a.decode(broken.data(), 1792) == Ac3::GOOD); broken[0] = 0; CHECK(a.decode(broken.data(), 1792) == Ac3::NO_SYNC); }
}

// ---- cellAdec, used like the game's movie player
struct Player { std::vector<std::pair<u32, u64>> calls; std::vector<std::vector<u8>> pcm; std::vector<u32> size, code; std::vector<std::array<u32, 6>> input; u32 handle = 0; std::atomic<int> taken{ 0 }, hold{ 0 }, inside{ 0 }; bool take = true; u32 item = 0, buffer = 0; };
static Player* player;
static u64 on_call(Ppu& c, u8*) {
    Player& p = *player; u32 handle = A(0), what = A(1); u64 data = A64(2); CHECK(A(3) == 0x1234); if (!p.handle) p.handle = handle; CHECK(handle == p.handle); p.inside = 1; while (p.hold) sleep_micros(500);
    if (what == 1 && p.take) { CHECK(!L(cellAdecGetPcmItem, handle, p.item)); u32 i = rd(p.item); p.size.push_back(rd(i + 12)); CHECK(rd(rd(i + 16) + 20) == rd(i + 12)); p.code.push_back(rd(rd(i + 16) + 28)); p.input.push_back({ rd(i + 24), rd(i + 28), rd(i + 32), rd(i + 36), rd(i + 40), rd(i + 44) }); memset(g + p.buffer, 0xEE, 40000); CHECK(!L(cellAdecGetPcm, handle, p.buffer)); u32 n = p.size.back(); CHECK(g[p.buffer + n] == 0xEE); p.pcm.push_back({ g + p.buffer, g + p.buffer + n }); CHECK(L(cellAdecGetPcm, handle, p.buffer) == 0xFFFFFFFF80610005ull); }
    p.calls.push_back({ what, data }); p.taken += what == 1; p.inside = 0; return 0;
}
static void adec(Ppu& c) {
    const u64 E = 0xFFFFFFFF80610000ull; auto s = track("unlock.avi", "02wb"); if (s.empty()) { printf("  unlock.avi is not here: NOT TRIED\n"); return; } u32 k = mem(256); st32(g + k, 2); CHECK(L(cellAdecQueryAttr, 0, k) == E + 3); CHECK(!L(cellAdecQueryAttr, k, k + 16)); u32 need = rd(k + 16); CHECK(need > 0 && need < 0x80000);
    static u32 callback = native_descriptor(on_call); u32 res = k + 32, cb = k + 64, par = k + 96, au = k + 160, work = mem(need) , input = mem(1792 * 700); memcpy(g + input, &s[0], 1792 * 700); st32(g + res, need); st32(g + res + 4, work); st32(g + res + 8, 1000); st32(g + res + 12, 0x4000); st32(g + cb, callback); st32(g + cb + 4, 0x1234);
    auto params = [&](bool stereo) { memset(g + par, 0, 64); g[par] = 1; g[par + 1] = stereo ? 2 : 7; g[par + 2] = !stereo; stf(g + par + 4, 1); stf(g + par + 8, 1); g[par + 12] = 2; g[par + 13] = stereo ? 2 : 6; stf(g + par + 20, 1); const u32 five[6] = { 0, 1, 2, 3, 4, 5 }, two[6] = { 0, 2, 1, 3, 4, 5 }; for (int i = 0; i < 6; i++) st32(g + par + 24 + i * 4, stereo ? two[i] : five[i]); };
    auto give = [&](u32 h, u32 i, u32 up, u32 low) { st32(g + au, input + i * 1792); st32(g + au + 4, 1792); st32(g + au + 8, up); st32(g + au + 12, low); st64(g + au + 16, i); int tries = 0; u64 r; while ((r = L(cellAdecDecodeAu, h, au)) == E + 4 && tries++ < 20000) sleep_micros(200); return r; };
    auto until = [&](auto f) { u64 end = micros() + 5000000; while (!f() && micros() < end) sleep_micros(300); return f(); };
    for (bool stereo : { false, true }) {
        Player p; p.item = mem(16); p.buffer = mem(40000); player = &p; CHECK(L(cellAdecOpenEx, k, res, 0, k + 24) == E + 3); CHECK(!L(cellAdecOpenEx, k, res, cb, k + 24)); u32 h = rd(k + 24); p.handle = h; params(stereo); CHECK(give(h, 0, 0, 0) == E + 2); CHECK(L(cellAdecEndSeq, h) == E + 2); st32(g + par + 24, 9); CHECK(L(cellAdecStartSeq, h, par) == E + 0x2502); params(stereo); CHECK(!L(cellAdecStartSeq, h, par)); CHECK(L(cellAdecStartSeq, h, 0) == E + 3); CHECK(L(cellAdecDecodeAu, h + 1, au) == E + 3);
        g[input + 1792 * 650 + 900] ^= 1; for (u32 i = 0; i < 100; i++) CHECK(!give(h, 600 + i, i < 10 ? ~0u : i == 10 ? 0u : i == 50 ? 1u : ~0u, i < 10 ? ~0u : i == 10 ? 5000u : i == 50 ? 0xFFFFFFF0u : ~0u)); CHECK(!L(cellAdecEndSeq, h)); CHECK(give(h, 0, 0, 0) == E + 2); CHECK(until([&] { return !p.calls.empty() && p.calls.back().first == 3; })); g[input + 1792 * 650 + 900] ^= 1;
        CHECK(p.pcm.size() == 100); CHECK(p.calls.size() == 202); u32 at = 0; for (u32 i = 0; i < 100; i++) { if (i == 50) { CHECK(p.calls[at].first == 2 && p.calls[at].second == E + 0x2503); at++; } CHECK(p.calls[at].first == 0); CHECK(p.calls[at + 1].first == 1 && p.calls[at + 1].second == (i == 50 ? E + 0x2503 : 0)); at += 2; }
        static Ac3 a; a.~Ac3(); new (&a) Ac3; u32 channels = stereo ? 2 : 6; for (u32 i = 0; i < 100; i++) { CHECK(p.size[i] == (i == 50 ? 0 : 6144 * channels)); CHECK(p.code[i] == (i == 50 ? 0x80612503 : 0)); auto& t = p.input[i]; CHECK(t[0] == input + (600 + i) * 1792 && t[1] == 1792 && t[5] == 600 + i); if (i < 10) CHECK(t[2] == ~0u && t[3] == ~0u); else if (i < 50) CHECK(t[2] == 0 && t[3] == 5000 + (i - 10) * 2880); else CHECK(t[2] == (i == 50 ? 1u : 0u) && t[3] == 0xFFFFFFF0u + (i - 50) * 2880);
            if (i == 50) { a.reset(); continue; } a.decode(g + input + (600 + i) * 1792, 1792); static float l[1536], r[1536]; a.stereo(l, r); bool same = true; for (u32 n = 0; n < 1536; n++) for (u32 q = 0; q < channels; q++) same = same && ldf(&p.pcm[i][(n * channels + q) * 4]) == (stereo ? (q ? r : l)[n] : a.pcm[q][n]); CHECK(same); }
        // a second sequence; the game takes nothing for a while, so the decoder is busy; closing ends it in the middle
        p.calls.clear(); p.pcm.clear(); CHECK(!L(cellAdecStartSeq, h, par)); CHECK(!give(h, 0, ~0u, ~0u)); CHECK(!L(cellAdecEndSeq, h)); CHECK(until([&] { return !p.calls.empty() && p.calls.back().first == 3; })); CHECK(p.input.back()[2] == ~0u && p.input.back()[3] == ~0u); a.reset(); a.decode(g + input, 1792); { static float l[1536], r[1536]; a.stereo(l, r); bool same = p.pcm.size() == 1; for (u32 n = 0; n < 1536 && same; n++) same = ldf(&p.pcm[0][n * channels * 4]) == (stereo ? l : a.pcm[0])[n]; CHECK(same); }   // nothing is left of the sequence before
        p.calls.clear(); p.pcm.clear(); p.take = false; p.taken = 0; CHECK(!L(cellAdecStartSeq, h, par)); for (u32 i = 0; i < 4; i++) CHECK(!give(h, i, ~0u, ~0u)); CHECK(until([&] { return p.taken == 4; })); st32(g + au, input); CHECK(L(cellAdecDecodeAu, h, au) == E + 4); CHECK(!L(cellAdecGetPcm, h, 0)); p.hold = 1; CHECK(!L(cellAdecDecodeAu, h, au)); CHECK(until([&] { return p.inside == 1; })); CHECK(!L(cellAdecEndSeq, h));
        HANDLE t = CreateThread(nullptr, 0, [](void* v) -> DWORD { sleep_micros(60000); ((Player*)v)->hold = 0; return 0; }, &p, 0, nullptr); u64 t0 = micros(); CHECK(!L(cellAdecClose, h)); CHECK(micros() - t0 > 30000); size_t n = p.calls.size(); CHECK(p.calls.back().first == 0); sleep_micros(20000); CHECK(p.calls.size() == n); WaitForSingleObject(t, INFINITE); CloseHandle(t); CHECK(L(cellAdecClose, h) == E + 3); CHECK(L(cellAdecEndSeq, h) == E + 3);
    }
}
// A player that closes first asks for the items until there is no more, then drops their samples. The input is no sound at all: such items come too, each in its turn
static void adec_items(Ppu& c) {
    const u64 E = 0xFFFFFFFF80610000ull, EMPTY = E + 5; static u32 callback = native_descriptor(on_call); u32 k = mem(256), item = mem(16), au = k + 160, input = mem(256); st32(g + k, 2); CHECK(!L(cellAdecQueryAttr, k, k + 16)); const u32 need = rd(k + 16), work = mem(need); Player p; p.take = false; player = &p;
    st32(g + k + 32, need); st32(g + k + 36, work); st32(g + k + 40, 1000); st32(g + k + 44, 0x4000); st32(g + k + 64, callback); st32(g + k + 68, 0x1234); CHECK(!L(cellAdecOpenEx, k, k + 32, k + 64, k + 24)); const u32 h = rd(k + 24); g[k + 96] = 1; g[k + 97] = 2; stf(g + k + 116, 1); g[k + 108] = 2; const u32 two[6] = { 0, 2, 1, 3, 4, 5 }; for (u32 i = 0; i < 6; i++) st32(g + k + 120 + i * 4, two[i]); CHECK(!L(cellAdecStartSeq, h, k + 96));
    u32 given = 0; auto give = [&](u32 n) { p.taken = 0; for (u32 i = 0; i < n; i++) { st32(g + au, input); st32(g + au + 4, 256); st64(g + au + 16, ++given); CHECK(!L(cellAdecDecodeAu, h, au)); } const u64 end = micros() + 5000000; while (p.taken != (int)n && micros() < end) sleep_micros(300); CHECK(p.taken == (int)n); };
    auto next = [&] { const u64 r = L(cellAdecGetPcmItem, h, item); CHECK(!r || r == EMPTY); return r ? 0u : rd(rd(item) + 44); };
    CHECK(!next()); give(4); for (u32 i = 1; i <= 4; i++) CHECK(next() == i); CHECK(!next() && !next()); for (u32 i = 0; i < 4; i++) CHECK(!L(cellAdecGetPcm, h, 0)); CHECK(L(cellAdecGetPcm, h, 0) == EMPTY);
    give(2); CHECK(next() == 5); give(1); CHECK(next() == 6 && next() == 7 && !next()); for (u32 i = 0; i < 3; i++) CHECK(!L(cellAdecGetPcm, h, 0));       // more comes in between, and in slots that were told before
    give(2); CHECK(!L(cellAdecGetPcm, h, 0)); CHECK(next() == 9 && !next()); CHECK(!L(cellAdecGetPcm, h, 0)); CHECK(!L(cellAdecEndSeq, h)); CHECK(!L(cellAdecClose, h));      // samples dropped unseen
}
// two channels without mix-down: only a port's first two are heard, also after another choice in between; with mix-down, or with more channels, all of them
static void outputs(Ppu& c) {
    u32 p = mem(16); auto choose = [&](u32 channels, u32 down) { memset(g + p, 0, 16); g[p] = (u8)channels; st32(g + p + 4, down); CHECK(!L(cellAudioOutConfigure, 0, p, 0, 0)); };
    CHECK(!L(cellAudioInit)); u32 port = open_port(c, 8, 8); Config f = config(c, port); CHECK(!L(cellAudioPortStart, port)); struct { u32 channels, down, heard; } k[] = { { 2, 0, 2 }, { 2, 1, 8 }, { 2, 0, 2 }, { 8, 0, 8 }, { 6, 0, 8 } };
    for (auto& t : k) {
        choose(t.channels, t.down); sleep_micros(12000); sound_tap = hear; for (int n = 0; n < 3; n++) { for (u32 b = 0; b < 8; b++) fill(f.at + b * 8192, 8, 1); sleep_micros(16000); } auto x = stop_hearing(); u32 loud = 0;
        for (auto& b : x) if (b[0] != 0) { loud++; for (u32 i = 0; i < 8; i++) CHECK(b[i] == (i < t.heard ? 1 + (float)i * 1000 : 0) && b[8 + i] == b[i]); } CHECK(loud >= 4);
    }
    choose(2, 1); CHECK(!L(cellAudioPortStop, port)); CHECK(!L(cellAudioPortClose, port)); CHECK(!L(cellAudioQuit));      // as it is before a game has chosen
}
// An engine with a ring of 8 blocks that is only just faster than the sound (5.2 ms for 5.33) and stands still once, much longer than the clock waits: afterwards it must be in time again soon. A clock that hurries after the lost time is faster than the engine, which is late again, and so on
static void race(Ppu& c) {
    const u32 was = sound_waits; sound_waits = 40000; CHECK(!L(cellAudioInit)); u32 port = open_port(c, 8, 8); Config f = config(c, port); CHECK(!L(cellAudioPortStart, port)); SoundReport a = sound_report(), b = a; const u64 begin = micros(), from = begin + 400000, to = from + 170000; bool settled = false;
    std::vector<u32> orders; u32 seen = (u32)ld64(g + f.index), at = (seen + 1) % 8, made = 0; for (int i = 0; i < 7; i++, at = (at + 1) % 8) orders.push_back(at);
    while (micros() - begin < 1900000) {
        for (u32 now = (u32)ld64(g + f.index); seen != now; seen = (seen + 1) % 8, at = (at + 1) % 8) orders.push_back(at); u64 t = micros(); if (t > to + 330000 && !settled) { settled = true; b = sound_report(); }
        if (!orders.empty() && (t < from || t > to)) { fill(f.at + orders[0] * 8192, 8, (float)++made); orders.erase(orders.begin()); if (t > to) sleep_micros(5200); } else sleep_micros(500);
    }
    SoundReport e = sound_report(); if (GetEnvironmentVariableA("TMX_TEST_SHOW", nullptr, 0)) printf("  after standing still: %llu blocks missing at once, %llu later\n", b.missed - a.missed, e.missed - b.missed); CHECK(b.missed > a.missed); CHECK(e.missed - b.missed <= 8); CHECK(!L(cellAudioPortStop, port)); CHECK(!L(cellAudioQuit)); sound_waits = was;
}
static Test kTests[] = { { "ports", ports }, { "mixer", mixer }, { "outputs", outputs }, { "driver", driver }, { "bridge", bridge }, { "lateclock", late_clock }, { "uneven", uneven }, { "lateengine", lateengine }, { "clockbeat", clockbeat }, { "race", race }, { "speakers", speakers }, { "silence", silence }, { "ac3modes", ac3_modes }, { "ac3", ac3 }, { "adec", adec }, { "adecitems", adec_items } };

// queues of the game that come late or change: the surround mixer's thread makes its queue while the game already asks for it (95A174, 958DFC)
static void notify(Ppu& c) {
    const u64 KEY = 0x8000CAFE02460300ull; auto make = [&](Ppu& c, u64 key) { u32 q = mem(16), a = mem(64); st32(g + a, 1); st32(g + a + 4, 1); CHECK(!S(128, q, a, key, 2)); return rd(q); }; auto comes = [&](u32 q) { return S(130, q, 0, 50000) == OK; };
    CHECK(!L(cellAudioInit)); u32 a = make(c, KEY); CHECK(!L(cellAudioSetNotifyEventQueue, KEY)); CHECK(L(cellAudioSetNotifyEventQueue, KEY) == 0xFFFFFFFF80310709ull); CHECK(comes(a)); CHECK(!S(129, a, 1)); a = make(c, KEY); CHECK(!L(cellAudioSetNotifyEventQueue, KEY)); CHECK(comes(a)); CHECK(!L(cellAudioRemoveNotifyEventQueue, KEY)); CHECK(!S(129, a, 1));
    for (u64 key : { KEY, (u64)0 }) { std::atomic<u32> q{ 0 }; go(c, 2, [&](Ppu& c, int me) { if (me) { Sleep(30); q = make(c, KEY); } else CHECK(!L(cellAudioSetNotifyEventQueue, key)); }); CHECK(comes(q)); CHECK(!L(cellAudioRemoveNotifyEventQueue, KEY)); CHECK(!S(129, q, 1)); }
    CHECK(L(cellAudioSetNotifyEventQueue, 0x1234) == 0xFFFFFFFF80310709ull); CHECK(!L(cellAudioQuit));
}
static Test t_notify("notify", notify);
