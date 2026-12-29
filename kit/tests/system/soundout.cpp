// The choice of the sound output and night mode through the whole way from the game's blocks to the device. The devices are made up here (sound_devices_made_up): Windows' own are never opened, nothing is heard. What they are given is judged by numbers.
#include "game.h"
#include "sound.h"
#include "sound_device.h"
#include "test.h"
#include <audioclient.h>
#include <cmath>
#include <mutex>
#include <thread>
namespace tmx::rt { std::vector<std::string> settings_apply(const std::string& text, bool to_environment); void sound_set(bool on); void sound_night(bool on); extern std::atomic<bool> sound_quiet; }
namespace {
struct Made { std::wstring id, name; u32 channels, mask; bool there = true, broken = false; std::mutex m; std::vector<float> heard; std::atomic<int> opened{ 0 }, playing{ 0 }; Made(const wchar_t* i, const wchar_t* n, u32 c, u32 k) : id(i), name(n), channels(c), mask(k) {}
    std::vector<float> take() { std::lock_guard l(m); return std::exchange(heard, {}); } };
std::vector<std::unique_ptr<Made>> all; std::atomic<int> usual{ 0 }; IMMNotificationClient* listener;
template <class I> struct Base : I { std::atomic<ULONG> n{ 1 }; virtual ~Base() {} STDMETHODIMP_(ULONG) AddRef() override { return ++n; } STDMETHODIMP_(ULONG) Release() override { ULONG k = --n; if (!k) delete this; return k; } STDMETHODIMP QueryInterface(REFIID, void** p) override { *p = nullptr; return E_NOINTERFACE; } };
struct Client;
struct Render : Base<IAudioRenderClient> { Client* c; std::vector<float> b; explicit Render(Client* x) : c(x) {} STDMETHODIMP GetBuffer(UINT32 n, BYTE** to) override; STDMETHODIMP ReleaseBuffer(UINT32 n, DWORD flags) override; };
struct Client : Base<IAudioClient> {
    Made& d; HANDLE event = nullptr; std::atomic<bool> runs{ false }, over{ false }; std::atomic<s64> queued{ 0 }; std::thread t; explicit Client(Made& x) : d(x) {} ~Client() override { over = true; if (t.joinable()) t.join(); if (runs.exchange(false)) d.playing--; }
    STDMETHODIMP Initialize(AUDCLNT_SHAREMODE, DWORD, REFERENCE_TIME, REFERENCE_TIME, const WAVEFORMATEX* w, LPCGUID) override { d.opened++; return d.broken ? AUDCLNT_E_DEVICE_IN_USE : w->nChannels == d.channels && w->nSamplesPerSec == 48000 ? S_OK : E_FAIL; }
    STDMETHODIMP GetBufferSize(UINT32* n) override { *n = 2400; return S_OK; } STDMETHODIMP GetStreamLatency(REFERENCE_TIME*) override { return E_NOTIMPL; } STDMETHODIMP GetCurrentPadding(UINT32* n) override { *n = (UINT32)queued.load(); return d.there ? S_OK : AUDCLNT_E_DEVICE_INVALIDATED; } STDMETHODIMP IsFormatSupported(AUDCLNT_SHAREMODE, const WAVEFORMATEX*, WAVEFORMATEX**) override { return S_OK; }
    STDMETHODIMP GetMixFormat(WAVEFORMATEX** w) override { auto* f = (WAVEFORMATEXTENSIBLE*)CoTaskMemAlloc(sizeof(WAVEFORMATEXTENSIBLE)); *f = {}; f->Format = { WAVE_FORMAT_EXTENSIBLE, (WORD)d.channels, 48000, 48000 * 4 * d.channels, (WORD)(4 * d.channels), 32, 22 }; f->dwChannelMask = d.mask; *w = &f->Format; return S_OK; }
    STDMETHODIMP GetDevicePeriod(REFERENCE_TIME* a, REFERENCE_TIME*) override { *a = 100000; return S_OK; } STDMETHODIMP Stop() override { if (runs.exchange(false)) d.playing--; return S_OK; } STDMETHODIMP Reset() override { return S_OK; } STDMETHODIMP SetEventHandle(HANDLE h) override { event = h; return S_OK; } STDMETHODIMP GetService(REFIID, void** p) override { *p = new Render(this); return S_OK; }
    STDMETHODIMP Start() override { runs = true; d.playing++; t = std::thread([this] { while (!over) { Sleep(10); queued = std::max<s64>(0, queued - 480); if (d.there) SetEvent(event); } }); return S_OK; }
};
STDMETHODIMP Render::GetBuffer(UINT32 n, BYTE** to) { b.assign((size_t)n * c->d.channels, 0); *to = (BYTE*)b.data(); return c->d.there ? S_OK : AUDCLNT_E_DEVICE_INVALIDATED; }
STDMETHODIMP Render::ReleaseBuffer(UINT32 n, DWORD flags) { c->queued += n; if (!(flags & AUDCLNT_BUFFERFLAGS_SILENT)) { std::lock_guard l(c->d.m); c->d.heard.insert(c->d.heard.end(), b.begin(), b.end()); } return S_OK; }
struct Store : Base<IPropertyStore> { Made& d; explicit Store(Made& x) : d(x) {} STDMETHODIMP GetCount(DWORD*) override { return E_NOTIMPL; } STDMETHODIMP GetAt(DWORD, PROPERTYKEY*) override { return E_NOTIMPL; } STDMETHODIMP GetValue(REFPROPERTYKEY, PROPVARIANT* v) override { v->vt = VT_LPWSTR; v->pwszVal = (LPWSTR)CoTaskMemAlloc((d.name.size() + 1) * 2); wcscpy(v->pwszVal, d.name.c_str()); return S_OK; } STDMETHODIMP SetValue(REFPROPERTYKEY, REFPROPVARIANT) override { return E_FAIL; } STDMETHODIMP Commit() override { return S_OK; } };
struct Device : Base<IMMDevice> { Made& d; explicit Device(Made& x) : d(x) {} STDMETHODIMP Activate(REFIID, DWORD, PROPVARIANT*, void** p) override { *p = nullptr; if (!d.there) return AUDCLNT_E_DEVICE_INVALIDATED; *p = new Client(d); return S_OK; } STDMETHODIMP OpenPropertyStore(DWORD, IPropertyStore** s) override { *s = new Store(d); return S_OK; }
    STDMETHODIMP GetId(LPWSTR* s) override { *s = (LPWSTR)CoTaskMemAlloc((d.id.size() + 1) * 2); wcscpy(*s, d.id.c_str()); return S_OK; } STDMETHODIMP GetState(DWORD* s) override { *s = d.there ? DEVICE_STATE_ACTIVE : DEVICE_STATE_UNPLUGGED; return S_OK; } };
struct List : Base<IMMDeviceCollection> { std::vector<Made*> v; STDMETHODIMP GetCount(UINT* n) override { *n = (UINT)v.size(); return S_OK; } STDMETHODIMP Item(UINT i, IMMDevice** d) override { *d = new Device(*v[i]); return S_OK; } };
struct Enumerator : Base<IMMDeviceEnumerator> {
    STDMETHODIMP EnumAudioEndpoints(EDataFlow, DWORD, IMMDeviceCollection** c) override { auto* l = new List; for (auto& d : all) if (d->there) l->v.push_back(d.get()); *c = l; return S_OK; } STDMETHODIMP GetDefaultAudioEndpoint(EDataFlow, ERole, IMMDevice** d) override { if (usual < 0) { *d = nullptr; return E_FAIL; } *d = new Device(*all[(size_t)usual]); return S_OK; }
    STDMETHODIMP GetDevice(LPCWSTR id, IMMDevice** d) override { *d = nullptr; for (auto& x : all) if (!_wcsicmp(x->id.c_str(), id)) { *d = new Device(*x); return S_OK; } return E_FAIL; } STDMETHODIMP RegisterEndpointNotificationCallback(IMMNotificationClient* c) override { listener = c; return S_OK; } STDMETHODIMP UnregisterEndpointNotificationCallback(IMMNotificationClient*) override { return S_OK; } };
bool until(std::function<bool()> f, u32 ms = 3000) { for (u32 i = 0; i < ms / 5; i++) { if (f()) return true; Sleep(5); } return false; }
float loudness(const std::vector<float>& v, u32 channels, u32 c) { double s = 0; size_t n = 0; for (size_t i = c; i < v.size(); i += channels, n++) s += (double)v[i] * v[i]; return n ? (float)std::sqrt(s / (double)n) : 0; }
void there(int i, bool x) { all[(size_t)i]->there = x; if (listener) listener->OnDeviceStateChanged(all[(size_t)i]->id.c_str(), x ? DEVICE_STATE_ACTIVE : DEVICE_STATE_UNPLUGGED); }
void soundout(Ppu& c) {
    CHECK(sound_devices().empty() || !sound_devices_made_up); all.push_back(std::make_unique<Made>(L"{0.0.0.00000000}.{AAAA-1}", L"Speakers", 2, 3)); all.push_back(std::make_unique<Made>(L"{0.0.0.00000000}.{bbbb-2}", L"Surround receiver \x00FC", 6, 0x3F)); all.push_back(std::make_unique<Made>(L"{0.0.0.00000000}.{cccc-3}", L"Big receiver", 8, 0x63F));
    sound_devices_made_up = []() -> IMMDeviceEnumerator* { return new Enumerator; }; auto v = sound_devices(); CHECK(v.size() == 3); if (v.size() == 3) { CHECK(v[0].id == "{0.0.0.00000000}.{aaaa-1}"); CHECK(v[1].name == "Surround receiver \xC3\xBC"); }
    // the settings file takes what the menu writes, and nothing empty
    for (auto& x : v) CHECK(settings_apply("[sound]\ndevice = " + x.id + "\nnight_mode = 1\n[game]\npause_background = 0\n", false).empty()); CHECK(settings_apply("[sound]\ndevice = auto\n", false).empty()); CHECK(settings_apply("[sound]\ndevice =\n", false).size() == 1); CHECK(settings_apply("[sound]\nnight_mode = 2\n", false).size() == 1);
    // the game plays a tone of 0.05 on the left and 0.1 in the centre, all the time
    CHECK(!L(cellAudioInit)); u32 p = mem(64), a = mem(32); st64(g + p, 8); st64(g + p + 8, 8); st64(g + p + 16, 0); CHECK(!L(cellAudioPortOpen, p, p + 32)); u32 port = rd(p + 32); CHECK(!L(cellAudioGetPortConfig, port, a)); const u32 at = rd(a + 28), index = rd(a); std::atomic<bool> over{ false }; std::atomic<float> level{ 1 }; CHECK(!L(cellAudioPortStart, port));
    std::thread game([&] { SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST); u64 last = 99; double t = 0; while (!over) { u64 k = ld64(g + index); if (k == last) { sleep_micros(500); continue; } last = k; u32 to = at + (u32)((k + 4) % 8) * 8192; for (u32 i = 0; i < 256; i++, t += 440 * 2 * 3.14159265358979 / 48000) { float x = (float)std::sin(t) * 1.41421356f * level; for (u32 s = 0; s < 8; s++) stf(g + to + (i * 8 + s) * 4, s == 0 ? x * 0.05f : s == 2 ? x * 0.1f : 0); } } });
    sound_set(true); CHECK(until([] { return all[0]->playing == 1; })); auto settle = [&](int i) { Sleep(400); all[(size_t)i]->take(); Sleep(400); return all[(size_t)i]->take(); }; auto near_ = [](float x, float y) { return std::fabs(x - y) < y * 0.04f; };
    { auto s = settle(0); CHECK(near_(loudness(s, 2, 0), 0.05f + 0.0707f)); CHECK(near_(loudness(s, 2, 1), 0.0707f)); }
    // the player chooses another one: at once, and the first is let go
    u64 t0 = micros(); sound_device_set(v[1].id); CHECK(until([] { return all[1]->playing == 1 && !all[0]->playing; })); const double took = (double)(micros() - t0) / 1000; CHECK(took < 500); { auto s = settle(1); CHECK(near_(loudness(s, 6, 0), 0.05f)); CHECK(loudness(s, 6, 1) == 0); CHECK(near_(loudness(s, 6, 2), 0.1f)); }
    // Windows' choice changes: not our business now
    int before = all[1]->opened; usual = 2; listener->OnDefaultDeviceChanged(eRender, eConsole, all[2]->id.c_str()); Sleep(300); CHECK(all[1]->playing == 1 && all[1]->opened == before && !all[2]->opened);
    // it is pulled out: Windows' own takes over by itself, and gives the place back
    u32 told = sound_device_changes; there(1, false); CHECK(until([] { return all[2]->playing == 1 && !all[1]->playing; })); CHECK(sound_device_changes > told); CHECK(sound_devices().size() == 2); { auto s = settle(2); CHECK(near_(loudness(s, 8, 2), 0.1f)); }
    there(0, false); Sleep(200); CHECK(all[2]->playing == 1); there(0, true); usual = 0; listener->OnDefaultDeviceChanged(eRender, eConsole, all[0]->id.c_str()); CHECK(until([] { return all[0]->playing == 1 && !all[2]->playing; }));      // the stand-in follows Windows
    there(1, true); CHECK(until([] { return all[1]->playing == 1 && !all[0]->playing; }));
    // one that does not open (another program has it for itself): the usual one, without a second of silence, and no going round
    all[2]->broken = true; t0 = micros(); sound_device_set(v[2].id); CHECK(until([] { return all[0]->playing == 1; })); CHECK(micros() - t0 < 600000); before = all[2]->opened; Sleep(1500); CHECK(all[2]->opened == before); all[2]->broken = false; sound_device_set(v[2].id); CHECK(until([] { return all[2]->playing == 1; }));      // chosen once more: tried again
    // no device at all, then one appears
    there(2, false); usual = -1; there(0, false); there(1, false); CHECK(until([] { return !all[0]->playing && !all[1]->playing && !all[2]->playing; })); usual = 0; there(0, true); listener->OnDefaultDeviceChanged(eRender, eConsole, all[0]->id.c_str()); CHECK(until([] { return all[0]->playing == 1; }));
    sound_device_set("auto"); CHECK(until([] { return all[0]->playing == 1; }));
    // a PC that claims eight speakers: a game with surround_is_chosen mixes for two until the player says otherwise (counted once in a process: only alone, as the planted mistakes run, is this the first question)
    there(2, true); usual = 2; surround_is_chosen = true; CHECK(sound_channels() == 2); surround_is_chosen = false; usual = 0;
    // night mode on the way out: what is quiet gets louder, off it is as it was; quiet (a menu, a pause) goes to nothing and comes back
    level = 0.1f; float plain = loudness(settle(0), 2, 0); CHECK(near_(plain, 0.01207f)); sound_night(true); Sleep(1500); float night = loudness(settle(0), 2, 0); CHECK(night > plain * 1.9f && night < plain * 3); sound_night(false); CHECK(near_(loudness(settle(0), 2, 0), plain)); sound_quiet = true; CHECK(loudness(settle(0), 2, 0) == 0); sound_quiet = false; CHECK(near_(loudness(settle(0), 2, 0), plain));
    printf("  sound output: another device after %.0f ms; night mode lifts %.4f to %.4f\n", took, plain, night); over = true; game.join(); sound_set(false); CHECK(!L(cellAudioQuit));
}
Test t("soundout", soundout);
}
