// Which sound output on Linux, included by sound_device.cpp. SDL's numbers for the devices are new at every start, so settings.ini keeps the name in small letters
#include <SDL3/SDL.h>
#include <mutex>
namespace tmx::rt {
std::atomic<u32> sound_device_changes{ 1 };
static std::mutex m; static HANDLE news() { static HANDLE h = CreateEventW(nullptr, FALSE, FALSE, nullptr); return h; }
static std::string key(const char* s) { std::string r; for (; s && *s; s++) r += strchr(";=[]\r\n\"", *s) ? ' ' : *s >= 'A' && *s <= 'Z' ? (char)(*s + 32) : *s; while (!r.empty() && r.back() == ' ') r.pop_back(); while (!r.empty() && r.front() == ' ') r.erase(0, 1); return r; }
static std::string wanted = [] { const char* e = getenv("TMX_SOUND_DEVICE"); std::string s = key(e); return s.empty() ? std::string("auto") : s; }(), name; static bool failed; static u32 turn = 1;
struct There { u32 id; std::string key, name; };
static std::vector<There> there() {                                    // what is plugged in now. Two with the same name: the second is "name (2)", so that each can be chosen; SDL lists them in the same order as long as both stay in
    std::vector<There> v; static const bool on = SDL_InitSubSystem(SDL_INIT_AUDIO); if (!on) return v; int n = 0; SDL_AudioDeviceID* d = SDL_GetAudioPlaybackDevices(&n); if (!d) return v;
    for (int i = 0; i < n && v.size() < 32; i++) { const char* s = SDL_GetAudioDeviceName(d[i]); std::string k = key(s); if (k.empty()) continue; if (k == "auto") k = "auto (1)"; std::string name = s, one = k; for (int same = 2; std::any_of(v.begin(), v.end(), [&](auto& x) { return x.key == k; }); same++) { const std::string more = " (" + std::to_string(same) + ")"; k = one + more; name = s + more; } v.push_back({ (u32)d[i], k, name }); }
    SDL_free(d); return v;
}
std::vector<SoundDevice> sound_devices() { std::vector<SoundDevice> v; for (auto& x : there()) v.push_back({ x.key, x.name }); return v; }
void sound_device_set(const std::string& id) { std::string n = key(id.c_str()); if (n.empty()) n = "auto"; { std::lock_guard l(m); if (n == wanted && !failed) return; wanted = n; failed = false; turn++; } log("sound: %s", n == "auto" ? "the system chooses the device" : "the player has chosen a device"); SetEvent(news()); }
void sound_device_failed() { { std::lock_guard l(m); if (failed) return; failed = true; } log("sound: the chosen device does not open, the usual one is used"); SetEvent(news()); }      // and at once, not after a second
bool sound_device_try_now() { return false; }
std::string sound_device_name() { std::lock_guard l(m); return name; }
void sound_device_plays(const char* n) { std::lock_guard l(m); name = n ? n : ""; }
void sound_device_wait(u32 ms) { WaitForSingleObject(news(), ms); }
DeviceNow sound_device_choice() {                                     // once a second. 0: the usual one
    static std::string before; static bool begun, stand_in; static u32 was; std::string all, want; { std::lock_guard l(m); want = wanted; } u32 id = 0; for (auto& x : there()) { all += x.key + "\n"; if (want != "auto" && x.key == want) id = x.id; }
    if (std::exchange(begun, true) && all != before) sound_device_changes++; before = all;
    std::lock_guard l(m); if (id && id != was && failed) { failed = false; turn++; log("sound: the chosen device is there again"); } was = id; if (failed) id = 0;      // plugged in anew it gets another number: then it is tried again, although it did not open before
    const bool x = want != "auto" && !id; if (x != stand_in) { stand_in = x; if (x && !failed) log("sound: the chosen device is not there, the usual one is used until it is back"); } return { id, turn };
}
}
