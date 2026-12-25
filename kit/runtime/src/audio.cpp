// cellAudio: ports whose blocks the game writes into guest memory, 256 samples of big-endian float for each channel, 187.5 blocks a second.
// Each period the clock takes the block at the read index, clears it, moves the index on and sends an event. It follows the PC's timer, never the sound
// device; the output thread brings both together (SoundBridge) and may come, go and change devices without the game noticing.
#include "sound.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <audioclient.h>
#include <avrt.h>
#include <initguid.h>
#include <mmdeviceapi.h>
#pragma comment(lib, "avrt.lib")
#pragma comment(lib, "ole32.lib")

namespace tmx::rt {
enum : u64 { ALREADY_INIT = 0xFFFFFFFF80310701ull, NOT_INIT = 0xFFFFFFFF80310703ull, PARAM = 0xFFFFFFFF80310704ull, PORT_FULL = 0xFFFFFFFF80310705ull, ALREADY_RUN = 0xFFFFFFFF80310706ull, NOT_OPEN = 0xFFFFFFFF80310707ull,
    NOT_RUN = 0xFFFFFFFF80310708ull, TRANS_EVENT = 0xFFFFFFFF80310709ull, TAG_NOT_FOUND = 0xFFFFFFFF8031070Full };
enum : u32 { CLOSED = 0x1010, READY = 1, RUN = 2, PORTS = 8, MOST_BLOCKS = 32 };
enum : u64 { SECONDARY = 1, WITH_LEVEL = 0x1000, KNOWN = 0x0F101011 };   // port attributes
struct SoundPort { bool begun = false; u64 missing = 0; u32 state = CLOSED, channels = 0, blocks = 0; u64 attributes = 0; float level = 1; u32 at = 0; u64 position = 0, tag = 0, stamp = 0; };
static SRWLOCK lock = SRWLOCK_INIT; struct Guard { Guard() { AcquireSRWLockExclusive(&lock); } ~Guard() { ReleaseSRWLockExclusive(&lock); } };
static bool ready, output_on; static SoundPort ports[PORTS]; static u32 indices; static std::vector<std::pair<u64, u32>> queues; static SoundBridge bridge; static SoundReport report_{};   // queues: key and number

std::atomic<void (*)(const float*)> sound_tap;

// ---- the clock
static void take(const SoundPort& p, float* mix) {                    // adds the block at the read index
    const u8* from = g + p.at + p.position * SOUND_BLOCK * 4 * p.channels;
    for (u32 i = 0; i < SOUND_BLOCK; i++) for (u32 c = 0; c < p.channels; c++, from += 4) { u32 x = (u32)ld32(from); if ((x & 0x7F800000) == 0x7F800000) continue; float f; memcpy(&f, &x, 4); mix[i * SOUND_CHANNELS + c] += f * p.level; }   // infinity and NaN count as silence
}
// A block that was played is filled with -0.0: silence, also if the game should add something to it, and one that it writes itself never looks like that from end to end. So it can be seen when nobody wrote it in time
static const u32 UNTOUCHED = 0x80;                                    // 80000000 in the game's byte order
static void clear(u32 at, u32 words) { std::fill_n((u32*)(g + at), words, UNTOUCHED); }
static u64 count(SoundPort& p) {                                      // gives the length of a gap that has just ended
    const u32* w = (const u32*)(g + p.at + p.position * SOUND_BLOCK * 4 * p.channels); if (std::find_if(w, w + SOUND_BLOCK * p.channels, [](u32 x) { return x != UNTOUCHED; }) == w + SOUND_BLOCK * p.channels) {
        if (p.begun) { report_.due++; report_.missed++; report_.gaps += !p.missing++; report_.longest = std::max(report_.longest, p.missing); } return 0; }
    p.begun = true; report_.due++; return std::exchange(p.missing, 0);
}
static void tell() { if (const SoundReport r = report_; r.due) log("sound: %llu of %llu blocks were not done in time, in %llu gaps, the longest %.0f ms", r.missed, r.due, r.gaps, r.longest * 16 / 3.0); }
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
    if (static u32 told; gap >= 38 && told < 100) told++, log("sound: the game had nothing ready for %.0f ms", gap * 16 / 3.0);   // 0.2 s
    if (auto tap = sound_tap.load()) tap(mix); if (on) bridge.push(mix);
    static FILE* const record = [] { const char* n = getenv("TMX_SOUND_FILE"); return n ? fopen(n, "wb") : nullptr; }();             // what the game plays: 8 channels, 48 kHz, 32 bit floating point, no header
    if (record) fwrite(mix, 1, sizeof mix, record);
}
static DWORD WINAPI clock_main(void*) {
    SetThreadDescription(GetCurrentThread(), L"sound clock"); DWORD task = 0; AvSetMmThreadCharacteristicsW(L"Pro Audio", &task); u64 begin = micros(), last = 0;
    for (u64 n = 1;; n++) {
        u64 due = begin + n * 16000 / 3, wait = std::max(due, last + 2000), now = micros(); if (now < wait) { sleep_micros(wait - now); now = micros(); }   // behind schedule: catch up, but leave the game time between two blocks
        if (now > due + 100000) { begin = now; n = 0; due = now; Guard g_; report_.late++; }   // the PC slept or stood still: go on from here
        last = now; period(due);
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
    if (!flowing && have >= frames + AFTER) { flowing = true; rise = 0; level = AFTER; out_at += (u64)(have - frames - AFTER); have = (double)(in - out_at) - TAPS - part; }
    if (flowing && have > frames + AFTER + 1500) { out_at += (u64)(have - frames - AFTER); rise = 0; level = AFTER; spilled++; have = (double)(in - out_at) - TAPS - part; }   // the device paused, perhaps longer than the store lasts: do not stay behind
    if (flowing) { level += (have - frames - level) * std::min(1.0, frames / 24000.0); double e = (level - AFTER) / 48000; drift = std::clamp(drift + e * frames / 480000, -0.003, 0.003); speed = 1 + std::clamp(e + drift, -0.004, 0.004); }   // an error goes away within some seconds, too slowly to be heard; drift learns the lasting difference of the clocks
    for (u32 n = 0; n < frames; n++, out += SOUND_CHANNELS) {
        if (flowing && in - out_at < TAPS + 2) { flowing = false; dry++; } if (!flowing) { memset(out, 0, sizeof store[0]); continue; }
        double at = part * STEPS; u32 s = (u32)at; float f = (float)(at - s), up = rise < 128 ? (float)++rise / 128 : 1, k[TAPS]; for (u32 i = 0; i < TAPS; i++) k[i] = (kFilter[s][i] + (kFilter[s + 1][i] - kFilter[s][i]) * f) * up;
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

// ---- the PC's sound device: WASAPI, shared, woken by its events
template <class T> struct Com { T* p = nullptr; ~Com() { if (p) p->Release(); } T* operator->() const { return p; } T** operator&() { return &p; } operator bool() const { return p; } };
struct Watch : IMMNotificationClient {                                // Windows tells here when another device becomes the usual one
    HANDLE changed = CreateEventW(nullptr, FALSE, FALSE, nullptr); STDMETHODIMP_(ULONG) AddRef() override { return 1; } STDMETHODIMP_(ULONG) Release() override { return 1; }
    STDMETHODIMP QueryInterface(REFIID id, void** p) override { if (id == __uuidof(IUnknown) || id == __uuidof(IMMNotificationClient)) { *p = this; return S_OK; } *p = nullptr; return E_NOINTERFACE; }
    STDMETHODIMP OnDefaultDeviceChanged(EDataFlow flow, ERole role, LPCWSTR) override { if (flow == eRender && role == eConsole) SetEvent(changed); return S_OK; }
    STDMETHODIMP OnDeviceStateChanged(LPCWSTR, DWORD) override { return S_OK; } STDMETHODIMP OnDeviceAdded(LPCWSTR) override { return S_OK; } STDMETHODIMP OnDeviceRemoved(LPCWSTR) override { return S_OK; } STDMETHODIMP OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY) override { return S_OK; }
};
static bool open_device(Com<IMMDeviceEnumerator>& all, Com<IAudioClient>& client, WAVEFORMATEXTENSIBLE& f) {   // f: the device's format as 32-bit float
    Com<IMMDevice> device; if (!all || FAILED(all->GetDefaultAudioEndpoint(eRender, eConsole, &device)) || FAILED(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void**)&client))) return false;
    WAVEFORMATEX* w = nullptr; if (FAILED(client->GetMixFormat(&w))) return false; f = {}; f.Format = *w; f.Format.cbSize = 22; if (w->wFormatTag == WAVE_FORMAT_EXTENSIBLE) f.dwChannelMask = ((WAVEFORMATEXTENSIBLE*)w)->dwChannelMask; CoTaskMemFree(w); if (!f.Format.nChannels || f.Format.nChannels > 32) return false;
    f.Format.wFormatTag = WAVE_FORMAT_EXTENSIBLE; f.Format.wBitsPerSample = f.Samples.wValidBitsPerSample = 32; f.Format.nBlockAlign = (WORD)(f.Format.nChannels * 4); f.SubFormat = { 3, 0, 0x10, { 0x80, 0, 0, 0xAA, 0, 0x38, 0x9B, 0x71 } }; return true;   // KSDATAFORMAT_SUBTYPE_IEEE_FLOAT
}
std::atomic<bool> sound_quiet; static float loud = 1;                  // the menu over the game is open: fades out within 20 ms, and in again
static void play(Com<IMMDeviceEnumerator>& all, Watch& watch) {       // until the device goes away
    Com<IAudioClient> client; WAVEFORMATEXTENSIBLE f; if (!open_device(all, client, f)) return; u32 rate = f.Format.nSamplesPerSec, n = f.Format.nChannels; f.Format.nSamplesPerSec = SOUND_RATE; f.Format.nAvgBytesPerSec = SOUND_RATE * f.Format.nBlockAlign;
    DWORD flags = AUDCLNT_STREAMFLAGS_EVENTCALLBACK | (rate == SOUND_RATE ? 0 : AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY); if (FAILED(client->Initialize(AUDCLNT_SHAREMODE_SHARED, flags, 0, 0, &f.Format, nullptr))) return;
    struct Event { HANDLE h = CreateEventW(nullptr, FALSE, FALSE, nullptr); ~Event() { CloseHandle(h); } } wake; Com<IAudioRenderClient> render; UINT32 size = 0; REFERENCE_TIME step = 0; if (FAILED(client->SetEventHandle(wake.h)) || FAILED(client->GetBufferSize(&size)) || FAILED(client->GetDevicePeriod(&step, nullptr)) || FAILED(client->GetService(__uuidof(IAudioRenderClient), (void**)&render))) return;
    u32 period = (u32)(step * SOUND_RATE / 10000000), keep = std::min<u32>(size, period + period / 2); std::vector<std::array<float, SOUND_CHANNELS>> gain(n); sound_matrix(n, f.dwChannelMask, (float(*)[SOUND_CHANNELS])gain.data()); std::vector<float> frames;   // half a period more than the device takes at once, for a late thread
    BYTE* to; if (FAILED(render->GetBuffer(keep, &to)) || FAILED(render->ReleaseBuffer(keep, AUDCLNT_BUFFERFLAGS_SILENT)) || FAILED(client->Start())) return;
    { Guard g_; report_.device = true; report_.opened++; report_.channels = n; report_.rate = rate; report_.period = period; report_.queued = keep; } log("sound: %u channels (speakers %X), %u Hz, period %u samples, about %.0f ms from the game's block to the device's end", n, (u32)f.dwChannelMask, rate, period, (SOUND_BLOCK + SoundBridge::AFTER + period / 2.0 + keep) * 1000 / SOUND_RATE);
    HANDLE events[2] = { watch.changed, wake.h };
    for (;;) {
        if (WaitForMultipleObjects(2, events, FALSE, 1000) != WAIT_OBJECT_0 + 1) break;   // another device is the usual one now, or this one stands still
        UINT32 queued; if (FAILED(client->GetCurrentPadding(&queued))) break; if (queued >= keep) continue; u32 want = keep - queued; if (FAILED(render->GetBuffer(want, &to))) break;
        frames.resize(want * SOUND_CHANNELS); bridge.pull(frames.data(), want); float* out = (float*)to; const float* in = frames.data();
        for (u32 i = 0; i < want; i++, in += SOUND_CHANNELS, loud = std::clamp(loud + (sound_quiet ? -1.0f : 1.0f) / 960, 0.0f, 1.0f)) for (u32 c = 0; c < n; c++) { float x = 0; for (u32 k = 0; k < SOUND_CHANNELS; k++) x += in[k] * gain[c][k]; *out++ = std::clamp(x * loud, -1.0f, 1.0f); }
        if (FAILED(render->ReleaseBuffer(want, 0))) break;
    }
    client->Stop(); { Guard g_; report_.device = false; } log("sound: the device is gone or no longer the usual one");
}
static DWORD WINAPI output_main(void*) {
    SetThreadDescription(GetCurrentThread(), L"sound output"); if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return 0; DWORD task = 0; AvSetMmThreadCharacteristicsW(L"Pro Audio", &task); static Watch watch; Com<IMMDeviceEnumerator> all;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), (void**)&all))) { log("sound: Windows has no sound service, the game stays silent"); return 0; } all->RegisterEndpointNotificationCallback(&watch);
    for (;;) { play(all, watch); WaitForSingleObject(watch.changed, 1000); }   // without a device: try again when one appears, at the latest after a second
}
static bool wanted() { char b[8]; return !(GetEnvironmentVariableA("TMX_SOUND", b, sizeof b) == 1 && *b == '0'); }
u32 sound_channels() {
    static const u32 count = [] { u32 n = 0; if (!wanted()) return 2u; HANDLE t = CreateThread(nullptr, 0, [](void* p) -> DWORD { if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return 0; { Com<IMMDeviceEnumerator> all; Com<IAudioClient> client; WAVEFORMATEXTENSIBLE f; CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), (void**)&all); if (open_device(all, client, f)) *(u32*)p = f.Format.nChannels; } CoUninitialize(); return 0; }, &n, 0, nullptr);
        if (t) { WaitForSingleObject(t, INFINITE); CloseHandle(t); } return n >= 8 ? 8u : n >= 6 ? 6u : 2u; }(); return count;   // on a thread of its own, because the caller's use of COM is not ours to set
}
SoundReport sound_report() { Guard g_; SoundReport r = report_; r.dry = bridge.dry; r.spilled = bridge.spilled; r.level = bridge.level; return r; }

// ---- the library
#define PORT(i) if (!ready) return NOT_INIT; if ((i) >= PORTS) return PARAM; SoundPort& p = ports[i]
LIB(cellAudioInit) {
    Guard g_; if (ready) return ALREADY_INIT; static bool started; if (!indices) { indices = library_memory.take(PORTS * 16, 128); if (!indices) stop("cellAudioInit: no memory"); } output_on = wanted(); last_words = tell; ready = true;
    if (!started) { started = true; HANDLE t = CreateThread(nullptr, 0, clock_main, nullptr, 0, nullptr); if (!t) stop("cellAudioInit: Windows gives no more threads"); CloseHandle(t); if (output_on && (t = CreateThread(nullptr, 0, output_main, nullptr, 0, nullptr))) CloseHandle(t); } return OK;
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
LIB(cellAudioSetPortLevel) { Guard g_; PORT(A(0)); if (p.state == CLOSED) return NOT_OPEN; p.level = (float)c.f[1]; return OK; }      // (port, how loud)
LIB(cellAudioPortStop) { Guard g_; PORT(A(0)); if (p.state != RUN) return p.state == CLOSED ? NOT_OPEN : NOT_RUN; p.state = READY; return OK; }
LIB(cellAudioPortClose) { Guard g_; PORT(A(0)); if (p.state == CLOSED) return NOT_OPEN; p.state = CLOSED; return OK; }
LIB(cellAudioGetPortBlockTag) { Guard g_; PORT(A(0)); if (p.state == CLOSED) return NOT_OPEN; if (A64(1) >= p.blocks || !A(2)) return PARAM; st64(m + A(2), p.tag + A64(1) - p.position); return OK; }   // (port, block, tag*): blocks counted since the start
LIB(cellAudioGetPortTimestamp) { Guard g_; PORT(A(0)); if (p.state == CLOSED) return NOT_OPEN; if (!A(2)) return PARAM; if (A64(1) > p.tag) return TAG_NOT_FOUND; st64(m + A(2), p.stamp - (p.tag - A64(1)) * 16000 / 3); return OK; }   // (port, tag, microseconds*)
LIB(cellAudioSetNotifyEventQueue) {  // the game's surround mixer makes its queue on a thread of its own and does not wait for it: a queue that is not there yet may still come
    u64 key = A64(0); if (!key) key = 0x8000CAFE02460300ull; u32 q = 0; for (int i = 0; !(q = event_queue_by_key(key)) && i < 100; i++) { { Guard g_; if (!ready) return NOT_INIT; } sleep_micros(1000); }   // 0: that thread has not even written the key, which is always this one first
    Guard g_; if (!ready) return NOT_INIT; if (!q) return TRANS_EVENT; for (auto& x : queues) if (x.first == key) { if (x.second == q) return TRANS_EVENT; x.second = q; return OK; } queues.push_back({ key, q }); return OK;   // the same key may belong to a new queue by now
}
LIB(cellAudioRemoveNotifyEventQueue) { Guard g_; if (!ready) return NOT_INIT; for (auto i = queues.begin(); i != queues.end(); ++i) if (i->first == A64(0)) { queues.erase(i); return OK; } return TRANS_EVENT; }
}
