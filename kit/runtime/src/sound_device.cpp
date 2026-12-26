#ifndef _WIN32
#include "sound_device.h"
#include <algorithm>
#include "../linux/sound_devices.inl"
#else
#include "sound_device.h"
#include <functiondiscoverykeys_devpkey.h>
#include <propvarutil.h>
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "propsys.lib")
namespace tmx::rt {
std::atomic<u32> sound_device_changes{ 1 }; IMMDeviceEnumerator* (*sound_devices_made_up)() = nullptr;
static std::string narrow_id(const wchar_t* w) { std::string s; for (; w && *w; w++) s += *w < 128 ? (char)towlower(*w) : '?'; return s; }      // settings.ini is read in small letters
static SRWLOCK lock = SRWLOCK_INIT; struct Guard { Guard() { AcquireSRWLockExclusive(&lock); } ~Guard() { ReleaseSRWLockExclusive(&lock); } };
static std::string wanted = [] { const char* e = getenv("TMX_SOUND_DEVICE"); return e && *e ? narrow_id(std::wstring(e, e + strlen(e)).c_str()) : std::string("auto"); }(), playing, name; static bool failed, stand_in, try_now;      // playing, name: what sound_device_open gave last; failed: the wanted one did not open; stand_in: another one plays in its place
static HANDLE news() { static HANDLE h = CreateEventW(nullptr, FALSE, FALSE, nullptr); return h; }
static std::string read_wanted() { Guard g; if (wanted.empty()) wanted = "auto"; return wanted; }
struct Watch : IMMNotificationClient {                                // Windows tells here what has changed, on a thread of its own
    STDMETHODIMP_(ULONG) AddRef() override { return 1; } STDMETHODIMP_(ULONG) Release() override { return 1; }
    STDMETHODIMP QueryInterface(REFIID id, void** p) override { if (id == __uuidof(IUnknown) || id == __uuidof(IMMNotificationClient)) { *p = this; return S_OK; } *p = nullptr; return E_NOINTERFACE; }
    STDMETHODIMP OnDefaultDeviceChanged(EDataFlow flow, ERole role, LPCWSTR) override { if (flow == eRender && role == eConsole) { bool ours; { Guard g; ours = wanted == "auto" || stand_in; } if (ours) SetEvent(news()); } return S_OK; }
    void moved(LPCWSTR id) { sound_device_changes++; bool ours; { Guard g; const std::string n = narrow_id(id); ours = n == wanted || n == playing; if (n == wanted) failed = false; } if (ours) SetEvent(news()); }      // the wanted one is back, or the one that plays is gone
    STDMETHODIMP OnDeviceStateChanged(LPCWSTR id, DWORD) override { moved(id); return S_OK; } STDMETHODIMP OnDeviceAdded(LPCWSTR id) override { moved(id); return S_OK; } STDMETHODIMP OnDeviceRemoved(LPCWSTR id) override { moved(id); return S_OK; } STDMETHODIMP OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY) override { return S_OK; }
};
HANDLE sound_device_news(IMMDeviceEnumerator* all) { static Watch watch; static bool once; if (all && !std::exchange(once, true)) all->RegisterEndpointNotificationCallback(&watch); return news(); }
void sound_device_set(const std::string& id) { { Guard g; std::string n = id.empty() ? "auto" : narrow_id(std::wstring(id.begin(), id.end()).c_str()); if (n == wanted && !failed) return; wanted = n; failed = false; } log("sound: %s", id == "auto" ? "Windows chooses the device" : "the player has chosen a device"); SetEvent(news()); }
void sound_device_failed() { Guard g; if (!stand_in && wanted != "auto" && !failed) { failed = try_now = true; log("sound: the chosen device does not open, Windows' own is used"); } }
bool sound_device_try_now() { Guard g; return std::exchange(try_now, false); }
static std::string name_of(IMMDevice* d) {
    std::string r; IPropertyStore* s = nullptr; PROPVARIANT x; PropVariantInit(&x); if (SUCCEEDED(d->OpenPropertyStore(STGM_READ, &s)) && SUCCEEDED(s->GetValue(PKEY_Device_FriendlyName, &x)) && x.vt == VT_LPWSTR && x.pwszVal) { int k = WideCharToMultiByte(CP_UTF8, 0, x.pwszVal, -1, nullptr, 0, nullptr, nullptr); r.resize((size_t)std::max(k, 1)); WideCharToMultiByte(CP_UTF8, 0, x.pwszVal, -1, r.data(), k, nullptr, nullptr); r.pop_back(); }
    PropVariantClear(&x); if (s) s->Release(); return r;
}
std::string sound_device_name() { Guard g; return name; }
bool sound_device_open(IMMDeviceEnumerator* all, IMMDevice** out) {
    std::string want = read_wanted(); bool not_that; { Guard g; not_that = failed; } IMMDevice* d = nullptr; DWORD state = 0;
    if (want != "auto" && !not_that && (FAILED(all->GetDevice(std::wstring(want.begin(), want.end()).c_str(), &d)) || FAILED(d->GetState(&state)) || state != DEVICE_STATE_ACTIVE)) { if (d) d->Release(); d = nullptr; }
    const bool other = want != "auto" && !d; if (!d && FAILED(all->GetDefaultAudioEndpoint(eRender, eConsole, &d))) d = nullptr; LPWSTR id = nullptr; if (d) d->GetId(&id); const std::string called = d ? name_of(d) : ""; { Guard g; if (other && !stand_in) log("sound: the chosen device is not there, Windows' own is used until it is back"); stand_in = other; playing = narrow_id(id); name = called; } CoTaskMemFree(id); *out = d; return d != nullptr;
}
std::vector<SoundDevice> sound_devices() {
    std::vector<SoundDevice> v; HANDLE t = CreateThread(nullptr, 0, [](void* p) -> DWORD {
        auto& v = *(std::vector<SoundDevice>*)p; if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return 0; IMMDeviceEnumerator* all = nullptr; if (sound_devices_made_up) all = sound_devices_made_up(); else CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), (void**)&all);
        IMMDeviceCollection* c = nullptr; UINT n = 0; if (all && SUCCEEDED(all->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &c)) && SUCCEEDED(c->GetCount(&n))) for (UINT i = 0; i < n && i < 32; i++) {
            IMMDevice* d = nullptr; if (FAILED(c->Item(i, &d))) continue; LPWSTR id = nullptr; SoundDevice o; if (SUCCEEDED(d->GetId(&id))) o.id = narrow_id(id); CoTaskMemFree(id);
            o.name = name_of(d); d->Release();
            if (!o.id.empty() && o.id.find_first_of(";=[]\r\n") == o.id.npos) { if (o.name.empty()) o.name = "Sound output " + std::to_string(i + 1); v.push_back(o); } }
        if (c) c->Release(); if (all) all->Release(); CoUninitialize(); return 0; }, &v, 0, nullptr); if (t) { WaitForSingleObject(t, INFINITE); CloseHandle(t); } return v;
}
}
#endif
