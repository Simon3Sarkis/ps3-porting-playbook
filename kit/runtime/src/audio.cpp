// cellAudio: ports whose blocks the game writes into guest memory, 256 samples of big-endian float for each channel, 187.5 blocks a second.
// Each period the clock takes the block at the read index, clears it, moves the index on and sends an event. It follows the PC's timer, never the sound
// device; the output thread brings both together (SoundBridge) and may come, go and change devices without the game noticing.
#include "game.h"
#include "sound.h"
#include "sound_watch.h"
#include "sound_device.h"
#include "night_mode.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <utility>
#ifdef _WIN32
#include <audioclient.h>
#include <avrt.h>
#include <initguid.h>
#include <mmdeviceapi.h>
#pragma comment(lib, "avrt.lib")
#pragma comment(lib, "ole32.lib")
#else
#include "game_file.h"
#endif

namespace tmx::rt {
enum : u64 { ALREADY_INIT = 0xFFFFFFFF80310701ull, NOT_INIT = 0xFFFFFFFF80310703ull, PARAM = 0xFFFFFFFF80310704ull, PORT_FULL = 0xFFFFFFFF80310705ull, ALREADY_RUN = 0xFFFFFFFF80310706ull, NOT_OPEN = 0xFFFFFFFF80310707ull,
    NOT_RUN = 0xFFFFFFFF80310708ull, TRANS_EVENT = 0xFFFFFFFF80310709ull, TAG_NOT_FOUND = 0xFFFFFFFF8031070Full };
enum : u32 { CLOSED = 0x1010, READY = 1, RUN = 2, PORTS = 8, MOST_BLOCKS = 32 };
enum : u64 { SECONDARY = 1, WITH_LEVEL = 0x1000, KNOWN = 0x0F101011 };   // port attributes
struct SoundPort { bool begun = false; u64 missing = 0; u32 state = CLOSED, channels = 0, blocks = 0; u64 attributes = 0; float level = 1; u32 at = 0; u64 position = 0, tag = 0, stamp = 0; };
static SRWLOCK lock = SRWLOCK_INIT; struct Guard { Guard() { AcquireSRWLockExclusive(&lock); } ~Guard() { ReleaseSRWLockExclusive(&lock); } };
static bool ready, output_on; static SoundPort ports[PORTS]; static u32 indices; static std::vector<std::pair<u64, u32>> queues; static SoundBridge bridge; static SoundReport report_{};   // queues: key and number

std::atomic<void (*)(const float*)> sound_tap; std::atomic<u32> sound_out{ SOUND_CHANNELS };

// ---- the clock
static void take(const SoundPort& p, float* mix) {                    // adds the block at the read index
    const u8* from = g + p.at + p.position * SOUND_BLOCK * 4 * p.channels;
    for (u32 i = 0; i < SOUND_BLOCK; i++) for (u32 c = 0; c < p.channels; c++, from += 4) { if (c >= sound_out) continue; u32 x = (u32)ld32(from); if ((x & 0x7F800000) == 0x7F800000) continue; float f; memcpy(&f, &x, 4); mix[i * SOUND_CHANNELS + c] += f * p.level; }   // infinity and NaN count as silence
}
// A block that was played is filled with -0.0: silence, also if the game should add something to it, and one that it writes itself never looks like that from end to end. So it can be seen when nobody wrote it in time
static const u32 UNTOUCHED = 0x80;                                    // 80000000 in the game's byte order
static void clear(u32 at, u32 words) { std::fill_n((u32*)(g + at), words, UNTOUCHED); }
static bool late_now;                                                 // the clock waited for this period's block, 3 ms or more
static bool missed_now;                                               // the first port's block of this period was not done in time
static u64 count(SoundPort& p) {                                      // gives the length of a gap that has just ended
    const u32* w = (const u32*)(g + p.at + p.position * SOUND_BLOCK * 4 * p.channels); if (std::find_if(w, w + SOUND_BLOCK * p.channels, [](u32 x) { return x != UNTOUCHED; }) == w + SOUND_BLOCK * p.channels) {
        if (p.begun) { missed_now = true; report_.due++; report_.missed++; report_.gaps += !p.missing++; report_.longest = std::max(report_.longest, p.missing); } return 0; }
    p.begun = true; report_.due++; return std::exchange(p.missing, 0);
}
static bool ending; static u64 starved, pulls, latest_clock, latest_output;               // how often the device had played everything before more came; microseconds the two threads came late at most
static void tell() {
    if (static bool ended; std::exchange(ending, false) && !ended) ended = true, sound::last();      // sound_watch.cpp
    if (pulls) log("sound: the way to the device: ran dry %llu times, over %llu times, kept for late threads at the end: %.0f ms; the device had nothing left %llu times in %llu; the clock came %.1f ms late at most, the output %.1f ms", bridge.dry, bridge.spilled, (bridge.reserve - SoundBridge::AFTER) / 48 + 2, starved, pulls, latest_clock / 1e3, latest_output / 1e3);
    if (const SoundReport r = report_; r.waited) log("sound: the clock waited %llu times for a late block, %.0f ms in all, at most %.0f ms; it was set anew %llu times", r.waited, r.waited_us / 1e3, r.waited_most / 1e3, r.late);
    if (const SoundReport r = report_; r.due) log("sound: %llu of %llu blocks were not done in time, in %llu gaps, the longest %.0f ms", r.missed, r.due, r.gaps, r.longest * 16 / 3.0); }
static void period(u64 stamp) {
    static float mix[SOUND_BLOCK * SOUND_CHANNELS]; bool on; u64 gap = 0; memset(mix, 0, sizeof mix);
    {
        Guard g_; if (!ready) return; on = output_on; report_.blocks++;
        for (u32 i = 0; i < PORTS; i++) if (SoundPort& p = ports[i]; p.state == RUN) {
            if (!(p.attributes & SECONDARY)) gap = std::max(gap, count(p)), take(p, mix);   // the second output (a headset) repeats what the first one plays: nobody hears it
            clear(p.at + (u32)p.position * SOUND_BLOCK * 4 * p.channels, SOUND_BLOCK * p.channels);   // a game that is late is silent instead of repeating itself
            p.position = (p.position + 1) % p.blocks; p.tag++; p.stamp = stamp; InterlockedExchange64((volatile LONG64*)(g + indices + i * 16), (LONG64)_byteswap_uint64(p.position));
        }
        for (auto& q : queues) if (!event_send(q.second, q.first, 0, 0, 0)) report_.sent++;   // a full queue misses the event
    }
    if (static const bool stats = getenv("TMX_STATS"); stats && gap) log("sound: a gap of %llu blocks", gap);
    sound::watch(std::exchange(missed_now, false), std::exchange(late_now, false));
    if (static u32 told; gap >= 38 && told < 100) told++, log("sound: the game had nothing ready for %.0f ms", gap * 16 / 3.0);   // 0.2 s
    if (auto tap = sound_tap.load()) tap(mix); if (on) bridge.push(mix);
    static FILE* const record = [] { const char* n = getenv("TMX_SOUND_FILE"); return n ? fopen(n, "wb") : nullptr; }();             // what the game plays: 8 channels, 48 kHz, 32 bit floating point, no header
    if (record) fwrite(mix, 1, sizeof mix, record);
}
// The game works a whole round of the ring ahead. Once its sound engine comes later than that, it writes behind the reader, and what it writes is heard a round later at the earliest: 5 ms too late cost 43 ms of silence, or 85 with 16 blocks.
// So the clock waits for a late block. The store before the device lives through short waits, longer ones leave a hole of about the delay (and the store then keeps more). When nothing comes at all (the game loads or stands still) it waits once and goes on as the console does, until a block is in time again
// Windows too since 25 December 2026: the sound engine made to stand still for 45 to 100 ms left a hole of 42 to 85 ms each time without it. With it the hole is only as long as the engine is really late, less what is in store.
// 70 ms: a block that comes later than the limit costs the wait AND a round of the ring (84 ms with a limit of 40). Two rounds of 22 delays: 1,080 ms of silence without it, 620 to 780 with 40, 530 to 560 with 70. No delay while every block is in time
#ifdef _WIN32
constexpr u32 kWaits = 70000;
#else
constexpr u32 kWaits = 40000;                                         // Linux (Steam Deck): the store there holds 22 ms more (SoundBridge::patient)
#endif
u32 sound_waits = [] { const char* e = getenv("TMX_SOUND_WAIT"); return e && *e ? std::min((u32)atoi(e), 100u) * 1000 : kWaits; }();
static bool late_block() {                                            // a port that is being served has nothing at the read index
    Guard g_; if (!ready) return false;
    for (SoundPort& p : ports) if (p.state == RUN && p.begun && !(p.attributes & SECONDARY)) { const u32* w = (const u32*)(g + p.at + p.position * SOUND_BLOCK * 4 * p.channels); const u32 n = SOUND_BLOCK * p.channels; if (w[0] == UNTOUCHED && w[n - 1] == UNTOUCHED && std::all_of(w, w + n, [](u32 x) { return x == UNTOUCHED; })) return true; } return false;
}
static bool half_block() {                                            // a block that is being written: the engine never writes -0.0
    Guard g_; for (SoundPort& p : ports) if (p.state == RUN && p.begun && !(p.attributes & SECONDARY)) { const u32* w = (const u32*)(g + p.at + p.position * SOUND_BLOCK * 4 * p.channels); if (std::find(w, w + SOUND_BLOCK * p.channels, (u32)UNTOUCHED) != w + SOUND_BLOCK * p.channels) return true; } return false;
}
static u64 wait_for_block() {                                           // microseconds it waited in vain, 0: the block is there
    static bool given_up; if (!sound_waits) return 0; if (!late_block()) { given_up = false; return 0; } if (given_up) return 0;
    const u64 from = micros(); while (given_up = late_block(), given_up && micros() - from < sound_waits) sleep_micros(300); if (!given_up) for (int i = 0; i < 10 && half_block(); i++) sleep_micros(100);   // the rest of it
    u64 t = micros() - from; late_now = t >= 3000; Guard g_; report_.waited++; report_.waited_us += t; report_.waited_most = std::max(report_.waited_most, t); return given_up ? t : 0;
}
#ifdef _WIN32
constexpr u64 kLeast = 4600;                                           // microseconds between two blocks at least. A block is 5333. Faster than its sound engine can follow (it was 2000), the clock runs into the next hole at once, and so on for seconds: 37 gaps in 2 s were counted in the port of the second game
#else
constexpr u64 kLeast = 2000;                                          // ... and there the clock comes back quickly after a late block
#endif
static DWORD WINAPI clock_main(void*) {
    SetThreadDescription(GetCurrentThread(), L"sound clock"); DWORD task = 0; AvSetMmThreadCharacteristicsW(L"Pro Audio", &task); u64 begin = micros(), last = 0;
    for (u64 n = 1;; n++) {
        if (sound_stands) { while (sound_stands) sleep_micros(3000); begin = last = micros(); n = 1; }      // the photo mode: the console's sound clock stands, nothing is asked of the game and nothing of its sound is lost
        static const u64 slow = [] { const char* e = getenv("TMX_SOUND_SLOW"); return e ? (u64)atoi(e) : 0ull; }();      // tests: the clock is slower by so many percent
        u64 due = begin + n * 16000 * (100 + slow) / 300, wait = std::max(due, last + kLeast), now = micros(); if (now < wait) { sleep_micros(wait - now); now = micros(); }   // behind schedule: catch up gently
        if (now > due + 100000) { begin = now; n = 0; due = now; Guard g_; report_.late++; }   // the PC slept or stood still: go on from here
        if (now > due && n > 200) latest_clock = std::max(latest_clock, now - due);
#ifdef _WIN32
        begin += wait_for_block(); last = micros(); period(due);          // nothing came: the beat begins anew from here, no race after time that is lost
#else
        wait_for_block(); last = micros(); period(due);
#endif
    }
}

// ---- the store between the two clocks
void SoundBridge::push(const float* block) {
    AcquireSRWLockExclusive(&lock); for (u32 i = 0; i < SOUND_BLOCK; i++) memcpy(store[(in + i) % SIZE], block + i * SOUND_CHANNELS, sizeof store[0]); in += SOUND_BLOCK;
    ReleaseSRWLockExclusive(&lock);
}
void SoundBridge::pull(float* out, u32 frames) {
    static const u32 STEPS = 128; static const auto kFilter = [] {    // low pass at 22.5 kHz (sinc under a Kaiser window) for each of 128 places between two samples
        std::vector<std::array<float, TAPS>> t(STEPS + 1); auto bessel = [](double x) { double s = 1, t = 1; for (int k = 1; k < 40; k++) { t *= x / 2 / k * (x / 2 / k); s += t; } return s; };
        for (u32 s = 0; s <= STEPS; s++) { double sum = 0, v[TAPS]; for (u32 i = 0; i < TAPS; i++) { double x = i - (TAPS / 2 - 1.0) - (double)s / STEPS, r = x / (TAPS / 2), a = 3.14159265358979 * x * 0.9375; sum += v[i] = (a ? std::sin(a) / a : 1) * (std::fabs(r) < 1 ? bessel(7 * std::sqrt(1 - r * r)) : 0); } for (u32 i = 0; i < TAPS; i++) t[s][i] = (float)(v[i] / sum); }
        return t; }();
    AcquireSRWLockExclusive(&lock); double have = (double)(in - out_at) - TAPS - part;
    if (!flowing && have >= frames + reserve) { flowing = true; rise = 0; level = reserve; out_at += (u64)(have - frames - reserve); have = (double)(in - out_at) - TAPS - part; }
    u64 skip = 0; if (flowing && have > frames + reserve + 1500) { skip = (u64)(have - frames - reserve); level = reserve; spilled++; have -= (double)skip; }   // the device paused, perhaps longer than the store lasts: do not stay behind
    if (flowing) { level += (have - frames - level) * std::min(1.0, frames / 24000.0); double e = (level - reserve) / 48000; drift = std::clamp(drift + e * frames / 480000, -0.003, 0.003); speed = 1 + std::clamp(e + drift, -0.004, 0.004); }   // an error goes away within some seconds, too slowly to be heard; drift learns the lasting difference of the clocks
    for (u32 n = 0; n < frames; n++, out += SOUND_CHANNELS) {
        if (flowing && in - out_at < TAPS + 2) { flowing = false; if (++dry > 1) reserve = std::min(reserve + step, most); } if (!flowing) { memset(out, 0, sizeof store[0]); continue; }
        double at = part * STEPS; u32 s = (u32)at; float f = (float)(at - s), up = rise < 128 ? (float)++rise / 128 : 1, k[TAPS]; if (skip) { if (const u32 all = std::min(64u, frames); n + 1 < all) up *= (float)(all - 1 - n) / all; else { up = 0; out_at += skip; skip = 0; rise = 0; } }   // fade out, jump, fade in
        if (double left = (double)(in - out_at) - TAPS - 2; left < 64 && frames - n > left / speed) up *= (float)(left / 64);   // it runs dry within this pull: fade out instead of breaking off
        for (u32 i = 0; i < TAPS; i++) k[i] = (kFilter[s][i] + (kFilter[s + 1][i] - kFilter[s][i]) * f) * up;
        float x[SOUND_CHANNELS]{}; for (u32 i = 0; i < TAPS; i++) { const float* from = store[(out_at + i) % SIZE]; for (u32 c = 0; c < SOUND_CHANNELS; c++) x[c] += from[c] * k[i]; } memcpy(out, x, sizeof x);
        part += speed; u32 whole = (u32)part; part -= whole; out_at += whole;
    }
    ReleaseSRWLockExclusive(&lock);
}

// ---- which speaker gets what. A speaker that is missing is shared among its neighbours
void sound_matrix(u32 channels, u32 mask, float gain[][SOUND_CHANNELS]) {
    static const u32 kUsual[9] = { 0, 4, 3, 7, 0x33, 0x37, 0x3F, 0x13F, 0x63F }; if (!mask && channels <= 8) mask = kUsual[channels];
    int place[18]; std::fill(place, place + 18, -1); u32 n = 0; for (int b = 0; b < 18 && n < channels; b++) if (mask >> b & 1) place[b] = (int)n++; if (!n) { place[0] = 0; if (channels > 1) place[1] = 1; }
    enum { FL, FR, FC, LOW, BL, BR, SL = 9, SR }; memset(gain, 0, channels * sizeof gain[0]); const float HALF = 0.70710678f; auto add = [&](int speaker, u32 from, float x) { if (place[speaker] < 0) return false; gain[place[speaker]][from] += x; return true; };
    auto front = [&](u32 from, float l, float r) { bool a = add(FL, from, l), b = add(FR, from, r); if (!a && !b) add(FC, from, std::max(l, r) * HALF); };
    front(0, 1, 0); front(1, 0, 1); if (!add(FC, 2, 1)) front(2, HALF, HALF); if (!add(LOW, 3, 1)) { if (!add(FL, 3, 0.5f)) add(FC, 3, 0.5f); add(FR, 3, 0.5f); }
    for (u32 side = 0; side < 2; side++) { bool s = place[SL + side] >= 0, b = place[BL + side] >= 0; float l = side ? 0 : HALF, r = side ? HALF : 0; if (!s && !b) { front(4 + side, l, r); front(6 + side, l, r); } else { add(s ? SL + side : BL + side, 4 + side, 1); add(b ? BL + side : SL + side, 6 + side, s && b ? 1 : HALF); } }
}

#ifdef _WIN32
// ---- the PC's sound device: WASAPI, shared, woken by its events
template <class T> struct Com { T* p = nullptr; ~Com() { if (p) p->Release(); } T* operator->() const { return p; } T** operator&() { return &p; } operator bool() const { return p; } };
static bool open_device(Com<IMMDeviceEnumerator>& all, Com<IAudioClient>& client, WAVEFORMATEXTENSIBLE& f) {   // f: the device's format as 32-bit float
    Com<IMMDevice> device; if (!all || !sound_device_open(all.p, &device) || FAILED(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void**)&client))) return false;
    WAVEFORMATEX* w = nullptr; if (FAILED(client->GetMixFormat(&w))) return false; f = {}; f.Format = *w; f.Format.cbSize = 22; if (w->wFormatTag == WAVE_FORMAT_EXTENSIBLE) f.dwChannelMask = ((WAVEFORMATEXTENSIBLE*)w)->dwChannelMask; CoTaskMemFree(w); if (!f.Format.nChannels || f.Format.nChannels > 32) return false;
    f.Format.wFormatTag = WAVE_FORMAT_EXTENSIBLE; f.Format.wBitsPerSample = f.Samples.wValidBitsPerSample = 32; f.Format.nBlockAlign = (WORD)(f.Format.nChannels * 4); f.SubFormat = { 3, 0, 0x10, { 0x80, 0, 0, 0xAA, 0, 0x38, 0x9B, 0x71 } }; return true;   // KSDATAFORMAT_SUBTYPE_IEEE_FLOAT
}
#endif
std::atomic<bool> sound_quiet, sound_paused; static std::atomic<bool> sound_off, late_test; static float loud = 1;                  // sound_quiet: the program is about to end: fades out within 20 ms
// The last way of the sound, the same for every device: from the console's eight channels to the speakers there are, night mode, the volume. Night mode off: not a bit is different
static std::atomic<bool> night_on = [] { const char* e = getenv("TMX_NIGHT_MODE"); return e && *e == '1'; }(); void sound_night(bool on) { if (night_on.exchange(on) != on) log("sound: night mode %s", on ? "on" : "off"); }
static std::atomic<int> click{ -1 }; void sound_click() { click = 0; }      // the shutter of the photo mode: two short soft taps, also while the game is silent
static void shutter(float* out, u32 frames, u32 n) {
    int at = click; for (u32 i = 0; i < frames && at >= 0; i++, out += n) { static u32 dice = 1; static float low; dice = dice * 1664525u + 1013904223u; const float noise = (float)(s32)dice / 2147483648.f; low += (noise - low) * .35f; float x = 0; for (int k : { 0, 3600 }) if (const int t = at - k; t >= 0) x += low * std::exp(-(float)t / (k ? 520.f : 300.f)) * std::min((float)t / 24, 1.f); for (u32 c = 0; c < std::min(n, 2u); c++) out[c] = std::clamp(out[c] + x * .3f, -1.f, 1.f); if (++at > 9600) at = -1; } click = at;
}
static void speak(const float* in, float* out, u32 frames, u32 n, const float (*gain)[SOUND_CHANNELS]) {
    static NightMode night; float* const first = out; for (u32 i = 0; i < frames; i++, in += SOUND_CHANNELS) for (u32 c = 0; c < n; c++) { float x = 0; for (u32 k = 0; k < SOUND_CHANNELS; k++) x += in[k] * gain[c][k]; *out++ = x; }
    night.process(first, frames, n, night_on); out = first; for (u32 i = 0; i < frames; i++, loud = std::clamp(loud + (sound_quiet || sound_paused || sound_off || late_test ? -1.0f : 1.0f) / 960, 0.0f, 1.0f)) for (u32 c = 0; c < n; c++, out++) *out = std::clamp(*out * loud, -1.0f, 1.0f); if (click >= 0 && !sound_quiet && !sound_off) shutter(first, frames, n);
}
#ifdef _WIN32
static bool play(Com<IMMDeviceEnumerator>& all, HANDLE changed) {      // until the device goes away or another one is to be used. false: it never played
    struct Tell { bool ok = false; ~Tell() { if (!ok) sound_device_failed(); } } tell_;      // every way out before it plays
    Com<IAudioClient> client; WAVEFORMATEXTENSIBLE f; if (!open_device(all, client, f)) return false; u32 rate = f.Format.nSamplesPerSec, n = f.Format.nChannels; f.Format.nSamplesPerSec = SOUND_RATE; f.Format.nAvgBytesPerSec = SOUND_RATE * f.Format.nBlockAlign;
    DWORD flags = AUDCLNT_STREAMFLAGS_EVENTCALLBACK | (rate == SOUND_RATE ? 0 : AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY); if (FAILED(client->Initialize(AUDCLNT_SHAREMODE_SHARED, flags, 0, 0, &f.Format, nullptr))) return false;
    struct Event { HANDLE h = CreateEventW(nullptr, FALSE, FALSE, nullptr); ~Event() { CloseHandle(h); } } wake; Com<IAudioRenderClient> render; UINT32 size = 0; REFERENCE_TIME step = 0; if (FAILED(client->SetEventHandle(wake.h)) || FAILED(client->GetBufferSize(&size)) || FAILED(client->GetDevicePeriod(&step, nullptr)) || FAILED(client->GetService(__uuidof(IAudioRenderClient), (void**)&render))) return false;
    u32 period = (u32)(step * SOUND_RATE / 10000000), keep = std::min<u32>(size, period + period / 2); std::vector<std::array<float, SOUND_CHANNELS>> gain(n); sound_matrix(n, f.dwChannelMask, (float(*)[SOUND_CHANNELS])gain.data()); std::vector<float> frames;   // half a period more than the device takes at once, for a late thread
    BYTE* to; if (FAILED(render->GetBuffer(keep, &to)) || FAILED(render->ReleaseBuffer(keep, AUDCLNT_BUFFERFLAGS_SILENT)) || FAILED(client->Start())) return false; tell_.ok = true;
    { Guard g_; report_.device = true; report_.opened++; report_.channels = n; report_.rate = rate; report_.period = period; report_.queued = keep; } log("sound: %u channels (speakers %X), %u Hz, period %u samples, about %.0f ms from the game's block to the device's end", n, (u32)f.dwChannelMask, rate, period, (SOUND_BLOCK + SoundBridge::AFTER + period / 2.0 + keep) * 1000 / SOUND_RATE);
    HANDLE events[2] = { changed, wake.h };
    for (;;) {
        if (WaitForMultipleObjects(2, events, FALSE, 1000) != WAIT_OBJECT_0 + 1) break;   // another device is the usual one now, or this one stands still
        UINT32 queued; if (FAILED(client->GetCurrentPadding(&queued))) break; if (queued >= keep) continue; u32 want = keep - queued; if (pulls++ > 20 && !queued) starved++, keep = std::min<u32>(size, keep + period / 2); if (FAILED(render->GetBuffer(want, &to))) break;
        frames.resize(want * SOUND_CHANNELS); bridge.pull(frames.data(), want); speak(frames.data(), (float*)to, want, n, (const float(*)[SOUND_CHANNELS])gain.data());
        if (FAILED(render->ReleaseBuffer(want, 0))) break;
    }
    client->Stop(); { Guard g_; report_.device = false; } log("sound: the device is gone, or another one is to be used"); return true;
}
static void pretend() {                                                // a device for tests: takes 480 frames every 10 ms, as Windows' mixer does, and nobody hears it
    AvSetMmThreadCharacteristicsW(L"Pro Audio", [] { static DWORD task; return &task; }()); const char* name = getenv("TMX_SOUND_OUT_FILE"); FILE* out = name ? fopen(name, "wb") : nullptr; HANDLE t = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    static float frames[720 * SOUND_CHANNELS], two[1440], gain[2][SOUND_CHANNELS]; sound_matrix(2, 3, gain); u64 begin = micros(), taken = 0; s64 queued = 720; log("sound: a device that only pretends to play");
    for (;;) {
        u64 due = begin + (taken + 1) * 10000, now = micros(); if (now < due) { LARGE_INTEGER w; w.QuadPart = -(s64)(due - now) * 10; SetWaitableTimer(t, &w, 0, nullptr, nullptr, FALSE); WaitForSingleObject(t, INFINITE); now = micros(); if (now < due) continue; }
        latest_output = std::max(latest_output, now - due); while (begin + (taken + 1) * 10000 <= now) { taken++; queued -= 480; if (queued < 0) { queued = 0; starved++; } }
        u32 want = (u32)(720 - queued); bridge.pull(frames, want); queued += want; if (!(++pulls % 1000)) tell(); if (!out) continue;
        speak(frames, two, want, 2, gain); fwrite(two, 8, want, out);
    }
}
static DWORD WINAPI output_main(void*) {
    if (getenv("TMX_SOUND_PRETEND")) { SetThreadDescription(GetCurrentThread(), L"sound output"); pretend(); return 0; }
    SetThreadDescription(GetCurrentThread(), L"sound output"); if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return 0; DWORD task = 0; AvSetMmThreadCharacteristicsW(L"Pro Audio", &task); Com<IMMDeviceEnumerator> all; if (sound_devices_made_up) all.p = sound_devices_made_up();
    if (!all && FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), (void**)&all))) { log("sound: Windows has no sound service, the game stays silent"); return 0; } const HANDLE changed = sound_device_news(all.p);
    for (;;) { if (play(all, changed)) Sleep(10); else if (!sound_device_try_now()) WaitForSingleObject(changed, 1000); }   // without a device: try again when one appears, at the latest after a second
}
#else
#include "../linux/sound_device.inl"
#endif
static std::atomic<bool> output_there;
void sound_set(bool on) {                                             // [sound] on while the game runs. Off: silent, the device stays open. On after a silent start: now the device is opened
    SetEnvironmentVariableA("TMX_SOUND", on ? "1" : "0"); sound_off = !on; log("sound: %s", on ? "on" : "off"); { Guard g_; if (!on || !ready || output_there.exchange(true)) return; output_on = true; }
    late_test = GetEnvironmentVariableA("TMX_HIDDEN_WINDOW", nullptr, 0) != 0; if (late_test) loud = 0; if (HANDLE t = CreateThread(nullptr, 0, output_main, nullptr, 0, nullptr)) CloseHandle(t);       // a test in a hidden window is never heard
}
static bool wanted() { char b[8]; return !(GetEnvironmentVariableA("TMX_SOUND", b, sizeof b) == 1 && *b == '0'); }
// TMX_SOUND_CHANNELS=2|6|8 (tests): as if this PC had so many speakers, whatever the device has
static u32 channels_asked() { static const u32 n = [] { const char* e = getenv("TMX_SOUND_CHANNELS"); int x = e ? atoi(e) : 0; if (const char* s = getenv("TMX_SPEAKERS"); !x && s) x = !strcmp(s, "stereo") ? 2 : !strcmp(s, "5.1") ? 6 : !strcmp(s, "7.1") ? 8 : 0;      /* the player's setting [sound] speakers */ return x == 2 || x == 6 || x == 8 ? (u32)x : 0u; }(); return n; }
#ifndef _WIN32
u32 sound_channels() { if (const u32 n = channels_asked()) return n; if (surround_is_chosen) return 2; static const u32 count = [] { u32 n = wanted() ? device_channels() : 0; return n >= 8 ? 8u : n >= 6 ? 6u : 2u; }(); return count; }
#else
u32 sound_channels() {
    if (const u32 n = channels_asked()) return n; if (surround_is_chosen) return 2; static const u32 count = [] { u32 n = 0; if (!wanted()) return 2u; HANDLE t = CreateThread(nullptr, 0, [](void* p) -> DWORD { if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return 0; { Com<IMMDeviceEnumerator> all; Com<IAudioClient> client; WAVEFORMATEXTENSIBLE f; if (sound_devices_made_up) all.p = sound_devices_made_up(); else CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), (void**)&all); if (open_device(all, client, f)) *(u32*)p = f.Format.nChannels; } CoUninitialize(); return 0; }, &n, 0, nullptr);
        if (t) { WaitForSingleObject(t, INFINITE); CloseHandle(t); } return n >= 8 ? 8u : n >= 6 ? 6u : 2u; }(); return count;   // on a thread of its own, because the caller's use of COM is not ours to set
}
#endif
SoundHeard sound_heard(bool at_end) { if (at_end) return { bridge.dry, report_.late, report_.waited_us }; Guard g_; return { bridge.dry, report_.late, report_.waited_us }; }      // at_end: from the last words, where the failing thread may hold this lock; plain numbers, one of them may be a moment old
SoundReport sound_report() { Guard g_; SoundReport r = report_; r.dry = bridge.dry; r.spilled = bridge.spilled; r.level = bridge.level; return r; }

// ---- the library
#define PORT(i) if (!ready) return NOT_INIT; if ((i) >= PORTS) return PARAM; SoundPort& p = ports[i]
LIB(cellAudioInit) {
    Guard g_; if (ready) return ALREADY_INIT; static bool started; if (!indices) { indices = library_memory.take(PORTS * 16, 128); if (!indices) stop("cellAudioInit: no memory"); } output_on = wanted() || getenv("TMX_SOUND_PRETEND"); last_words = [] { ending = true; tell(); }; ready = true;
    if (!started) { started = true; HANDLE t = CreateThread(nullptr, 0, clock_main, nullptr, 0, nullptr); if (!t) stop("cellAudioInit: Windows gives no more threads"); CloseHandle(t); output_there = output_on; if (output_on && (t = CreateThread(nullptr, 0, output_main, nullptr, 0, nullptr))) CloseHandle(t); } return OK;
}
LIB(cellAudioQuit) { Guard g_; if (!ready) return NOT_INIT; for (auto& p : ports) p.state = CLOSED; queues.clear(); ready = false; return OK; }
LIB(cellAudioPortOpen) {  // ({ channels(8), blocks(8), attributes(8), level }, port*)
    Guard g_; if (!ready) return NOT_INIT; u32 a = A(0); if (!a || !A(1)) return PARAM; u64 channels = ld64(m + a), blocks = ld64(m + a + 8), attributes = ld64(m + a + 16); if ((channels != 2 && channels != 8) || (blocks != 8 && blocks != 16 && blocks != 32) || attributes & ~KNOWN) return PARAM;
    u32 i = 0; while (i < PORTS && ports[i].state != CLOSED) i++; if (i == PORTS) return PORT_FULL; SoundPort& p = ports[i]; u32 at = p.at; if (!at && !(at = library_memory.take(MOST_BLOCKS * SOUND_BLOCK * 4 * SOUND_CHANNELS, 0x10000))) stop("cellAudioPortOpen: no memory");   // a port's memory stays its own: a late writer must not hit something else
    p = { false, 0, READY, (u32)channels, (u32)blocks, attributes, attributes & WITH_LEVEL ? (float)ldf(m + a + 24) : 1.0f, at, 0, report_.blocks, micros() }; clear(at, MOST_BLOCKS * SOUND_BLOCK * SOUND_CHANNELS); st64(m + indices + i * 16, 0); st32(m + A(1), i);
    log("sound port %u: %u channels, %u blocks, attributes %llX, level %.2f", i, p.channels, p.blocks, attributes, p.level); return OK;
}
LIB(cellAudioGetPortConfig) {  // (port, { read index*, state, channels(8), blocks(8), size, blocks* })
    Guard g_; if (!A(1)) return PARAM; PORT(A(0)); u32 a = A(1); bool open = p.state != CLOSED; memset(m + a, 0, 32); st32(m + a + 4, p.state); if (!open) return OK;
    st32(m + a, indices + A(0) * 16); st64(m + a + 8, p.channels); st64(m + a + 16, p.blocks); st32(m + a + 24, p.channels * p.blocks * SOUND_BLOCK * 4); st32(m + a + 28, p.at); return OK;
}
LIB(cellAudioPortStart) { Guard g_; PORT(A(0)); if (p.state == CLOSED) return NOT_OPEN; if (p.state == RUN) return ALREADY_RUN; clear(p.at, p.channels * p.blocks * SOUND_BLOCK); p.begun = false; p.missing = 0; p.state = RUN; return OK; }
LIB(cellAudioPortStop) { Guard g_; PORT(A(0)); if (p.state != RUN) return p.state == CLOSED ? NOT_OPEN : NOT_RUN; p.state = READY; return OK; }
LIB(cellAudioSetPortLevel) { Guard g_; PORT(A(0)); if (p.state == CLOSED) return NOT_OPEN; p.level = (float)c.f[1]; return OK; }      // (port, how loud)
LIB(cellAudioPortClose) { Guard g_; PORT(A(0)); if (p.state == CLOSED) return NOT_OPEN; p.state = CLOSED; return OK; }
LIB(cellAudioGetPortBlockTag) { Guard g_; PORT(A(0)); if (p.state == CLOSED) return NOT_OPEN; if (A64(1) >= p.blocks || !A(2)) return PARAM; st64(m + A(2), p.tag + A64(1) - p.position); return OK; }   // (port, block, tag*): blocks counted since the start
LIB(cellAudioGetPortTimestamp) { Guard g_; PORT(A(0)); if (p.state == CLOSED) return NOT_OPEN; if (!A(2)) return PARAM; if (A64(1) > p.tag) return TAG_NOT_FOUND; st64(m + A(2), p.stamp - (p.tag - A64(1)) * 16000 / 3); return OK; }   // (port, tag, microseconds*)
// A queue for the clock of the blocks, made by the library: { id*, key* }. 32 places, its key is free. From memory
LIB(cellAudioCreateNotifyEventQueue) { for (u64 k = 0x80004D494F323221ull; k < 0x80004D494F323221ull + 0x100; k++) if (!event_queue_by_key(k)) { u32 id; if (u64 r = event_queue_create(&id, 32, k, "sound blocks")) return r; st32(m + A(0), id); st64(m + A(1), k); return OK; } return 0xFFFFFFFF80310704ull; }
// Sound added to what lies in the block behind the one that is read next: (port, samples*, how many (256), loudness). A sample that nobody has written yet is -0.0, so adding is right for it too
static u64 add_sound(Ppu& c, u32 from) {
    Guard g_; if (!ready) return NOT_INIT; if (A(0) >= PORTS || !A(1) || A(2) != SOUND_BLOCK) return PARAM; SoundPort& p = ports[A(0)]; if (p.state == CLOSED) return NOT_OPEN; if (from > p.channels) return PARAM; const float k = (float)c.f[1];
    u32 to = p.at + (u32)((p.position + 1) % p.blocks) * SOUND_BLOCK * 4 * p.channels, in = A(1); for (u32 i = 0; i < SOUND_BLOCK; i++) for (u32 n = 0; n < from; n++) { u32 a = to + (i * p.channels + n) * 4; stf(g + a, ldf(g + a) + ldf(g + in + (i * from + n) * 4) * k); } return OK;
}
LIB(cellAudioAddData) { if (A(0) >= PORTS) return PARAM; return add_sound(c, ports[A(0)].channels); }
LIB(cellAudioAdd2chData) { return add_sound(c, 2); }
LIB(cellAudioAdd6chData) { return add_sound(c, 6); }
LIB(cellAudioSetNotifyEventQueue) {  // the game's surround mixer makes its queue on a thread of its own and does not wait for it (95A174, 958DFC): a queue that is not there yet may still come
    u64 key = A64(0); if (!key) key = 0x8000CAFE02460300ull; u32 q = 0; for (int i = 0; !(q = event_queue_by_key(key)) && i < 100; i++) { { Guard g_; if (!ready) return NOT_INIT; } sleep_micros(1000); }   // 0: that thread has not even written the key, which is always this one first
    Guard g_; if (!ready) return NOT_INIT; if (!q) return TRANS_EVENT; for (auto& x : queues) if (x.first == key) { if (x.second == q) return TRANS_EVENT; x.second = q; return OK; } queues.push_back({ key, q }); return OK;   // the same key may belong to a new queue by now
}
LIB(cellAudioRemoveNotifyEventQueue) { Guard g_; if (!ready) return NOT_INIT; for (auto i = queues.begin(); i != queues.end(); ++i) if (i->first == A64(0)) { queues.erase(i); return OK; } return TRANS_EVENT; }
}
