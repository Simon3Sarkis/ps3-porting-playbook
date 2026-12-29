#include "input_inner.h"                                               // before Windows: its words "far" and "near" are names there
#include "input_haptics.h"
#include <atomic>
#include <string>
#include <thread>
#include <vector>
#include <utility>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <audioclient.h>
#include <endpointvolume.h>
#include <avrt.h>
#include <initguid.h>
#include <mmdeviceapi.h>
#include <functiondiscoverykeys_devpkey.h>
#pragma comment(lib, "avrt.lib")
#pragma comment(lib, "ole32.lib")
#endif
namespace tmx::input {
Line line; static std::atomic<bool> wanted{ false }, playing{ false }, ending{ false }; static std::thread* worker;
bool line_there() { return playing; } void line_pretend(bool on) { playing = on; }
std::atomic<int> line_motors{ 0 };
void line_record() {
    static bool began; const char* n = getenv("TMX_HAPTICS_TELL"); if (!n || std::exchange(began, true)) return; const std::string name = n;
    std::thread([name] {
        FILE* tell = fopen((name + ".txt").c_str(), "w"); FILE* wav = fopen((name + ".wav").c_str(), "wb"); if (!tell || !wav) return; Feeling f; say("haptics: the recording begins"); const double t0 = now(); uint32_t frames = 0; std::vector<float> two; std::vector<int16_t> out;
        auto head = [&] { const uint32_t d = frames * 4, h[11] = { 0x46464952, d + 36, 0x45564157, 0x20746D66, 16, 2 << 16 | 1, 8000, 32000, 16 << 16 | 4, 0x61746164, d }; fseek(wav, 0, SEEK_SET); fwrite(h, 4, 11, wav); fseek(wav, 0, SEEK_END); fflush(wav); fflush(tell); }; head();
        for (int i = 0;; i++) { std::this_thread::sleep_for(std::chrono::milliseconds(8)); const double t = now() - t0; Happens h; if (host.happens) host.happens(0, h); const int m = line_motors; f.motors(m >> 8 ? 1 : 0, (uint8_t)m); f.happens(h); const int c = std::clamp((int)(t * 8000) - (int)frames, 0, 8000); two.resize(2 * c); out.resize(2 * c); f.write(two.data(), c, 8000, Haptics::FULL, 1);
            for (int k = 0; k < 2 * c; k++) out[k] = (int16_t)(two[k] * 32767); fwrite(out.data(), 4, c, wav); frames += c; if (i % 4 == 0) fprintf(tell, "%.3f %.3f %.3f %.3f %.3f %u %u %u %.2f %.2f %d %.1f\n", t, h.engine, h.load, h.road, h.boost, h.shots, h.heavy, h.blows, h.blow, h.side, m, h.left_fires); if (i % 100 == 99) head(); }
    }).detach();
}
#ifdef _WIN32
template <class T> struct Ref { T* p = nullptr; ~Ref() { if (p) p->Release(); } T* operator->() const { return p; } T** operator&() { return &p; } explicit operator bool() const { return p; } };
static std::string name_of(IMMDevice* d) { std::string r; Ref<IPropertyStore> s; PROPVARIANT x; PropVariantInit(&x); if (SUCCEEDED(d->OpenPropertyStore(STGM_READ, &s)) && SUCCEEDED(s->GetValue(PKEY_Device_FriendlyName, &x)) && x.vt == VT_LPWSTR && x.pwszVal) for (const wchar_t* c = x.pwszVal; *c; c++) r += *c < 128 ? (char)*c : '?'; PropVariantClear(&x); return r; }
// The only output with four channels that bears the controller's name. Two of them: nobody knows which hand belongs to which player, so none
static bool find(IMMDeviceEnumerator* all, Ref<IMMDevice>& out, Ref<IAudioClient>& client, WAVEFORMATEX*& format, std::string& name) {
    Ref<IMMDeviceCollection> c; UINT n = 0, found = 0; if (FAILED(all->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &c)) || FAILED(c->GetCount(&n))) return false;
    for (UINT i = 0; i < n && i < 64; i++) { Ref<IMMDevice> d; if (FAILED(c->Item(i, &d))) continue; const std::string t = name_of(d.p); if (t.find("DualSense") == t.npos && t.find("Wireless Controller") == t.npos) continue;
        Ref<IAudioClient> a; WAVEFORMATEX* f = nullptr; if (FAILED(d->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void**)&a)) || FAILED(a->GetMixFormat(&f))) continue; if (f->nChannels != 4 || f->wBitsPerSample != 32) { CoTaskMemFree(f); continue; }
        { Ref<IAudioEndpointVolume> e; BOOL off = FALSE; float how = 1; if (SUCCEEDED(d->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr, (void**)&e)) && SUCCEEDED(e->GetMute(&off)) && SUCCEEDED(e->GetMasterVolumeLevelScalar(&how)) && (off || how < .1f)) { CoTaskMemFree(f); static bool told; if (!std::exchange(told, true)) say("haptics: the sound output of the DualSense is off or very low in Windows, so its motors are used"); continue; } }
        if (found++) { CoTaskMemFree(f); break; } out.p = std::exchange(d.p, nullptr); client.p = std::exchange(a.p, nullptr); format = f; name = t; }
    if (found == 1) return true; if (format) { CoTaskMemFree(format); format = nullptr; } if (found > 1) { static bool told; if (!std::exchange(told, true)) say("haptics: two DualSense controllers hang on a cable, their motors are used"); } return false;
}
static bool play(IMMDeviceEnumerator* all) {
    Ref<IMMDevice> device; Ref<IAudioClient> client; WAVEFORMATEX* f = nullptr; std::string name; if (!find(all, device, client, f, name)) return false; const float rate = (float)f->nSamplesPerSec; HANDLE event = CreateEventW(nullptr, FALSE, FALSE, nullptr); Ref<IAudioRenderClient> render; UINT32 room = 0;
    bool ok = SUCCEEDED(client->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_EVENTCALLBACK, 200000, 0, f, nullptr)) && SUCCEEDED(client->SetEventHandle(event)) && SUCCEEDED(client->GetBufferSize(&room)) && SUCCEEDED(client->GetService(__uuidof(IAudioRenderClient), (void**)&render)); CoTaskMemFree(f);
    if (ok) { BYTE* b; if (SUCCEEDED(render->GetBuffer(room, &b))) render->ReleaseBuffer(room, AUDCLNT_BUFFERFLAGS_SILENT); ok = SUCCEEDED(client->Start()); }
    if (ok) { say("haptics: \"%s\", %.0f Hz: the coils of the DualSense", name.c_str(), rate); playing = true; std::vector<float> two; const UINT32 most = (UINT32)(rate * .012f); float fade = 1; int quiet = 0;      // most: no more than 12 ms ahead, so that a blow is felt when it is seen
        while (quiet < 3) { WaitForSingleObject(event, 100); UINT32 there = 0; if (FAILED(client->GetCurrentPadding(&there))) break; const UINT32 aim = std::min(room, std::max(most, (UINT32)480)); if (there >= aim) { if (ending || !wanted) quiet++; continue; } const UINT32 n = aim - there; BYTE* b; if (FAILED(render->GetBuffer(n, &b))) break; two.resize(2 * n);
            { std::lock_guard l(line.lock); line.feeling.write(two.data(), (int)n, rate, line.how, line.strength); } const bool out = ending || !wanted; if (out) quiet++; float* o = (float*)b;
            for (UINT32 i = 0; i < n; i++, o += 4) { fade = std::clamp(fade + (out ? -1.f : 1.f) / (rate * .008f), 0.f, 1.f); o[0] = o[1] = 0; o[2] = two[2 * i] * fade; o[3] = two[2 * i + 1] * fade; } render->ReleaseBuffer(n, 0); }
        playing = false; client->Stop(); }
    CloseHandle(event); return ok;
}
static void work() {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED); SetThreadDescription(GetCurrentThread(), L"haptics"); DWORD task = 0; HANDLE pro = AvSetMmThreadCharacteristicsW(L"Pro Audio", &task);
    { Ref<IMMDeviceEnumerator> all; if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), (void**)&all))) while (!ending) { if (!wanted || !play(all.p)) for (int i = 0; i < (wanted ? 20 : 4) && !ending; i++) Sleep(50); } }
    if (pro) AvRevertMmThreadCharacteristics(pro); CoUninitialize();
}
void line_want(bool on) { wanted = on; if (on && !worker && !ending) worker = new std::thread(work); }
void line_stop() { ending = true; if (worker && worker->joinable()) { worker->join(); delete worker; worker = nullptr; } ending = false; wanted = false; }
#else
void line_want(bool) {} void line_stop() {}                            // Linux: PipeWire shows the controller with two channels as a rule, the coils are not reached that way
#endif
}
