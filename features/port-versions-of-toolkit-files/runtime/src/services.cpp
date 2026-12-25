// Small system libraries: modules, game data and PARAM.SFO, system settings and events, the clock library.
#include "places.h"
#include "rt.h"
#include "menu_texts.h"
#include <algorithm>

namespace tmx::rt {
// ---- modules: everything is built in, loading one is only noted
static std::atomic<u8> loaded[0x10000];
LIB(cellSysmoduleInitialize) { return OK; }
LIB(cellSysmoduleFinalize) { return OK; }
LIB(cellSysmoduleLoadModule) { modules_start(c); loaded[A(0) & 0xFFFF] = 1; return OK; }
LIB(cellSysmoduleUnloadModule) { return loaded[A(0) & 0xFFFF].exchange(0) ? OK : 0xFFFFFFFF80012002ull; }
LIB(cellSysmoduleIsLoaded) { return loaded[A(0) & 0xFFFF] ? OK : 0xFFFFFFFF80012002ull; }   // CELL_SYSMODULE_ERROR_UNLOADED

// ---- game data
static std::map<std::string, std::string> sfo_text; static std::map<std::string, u32> sfo_number; static std::string title; static bool sfo_read;
static void read_sfo() {
    if (sfo_read) return; sfo_read = true; const std::string sfo = (first_version ? paths.disc + "/PS3_GAME" : paths.update) + "/PARAM.SFO"; std::vector<u8> d; FILE* f = fopen(sfo.c_str(), "rb"); if (!f) stop("%s is missing", sfo.c_str()); u8 b[4096]; size_t n; while ((n = fread(b, 1, sizeof b, f))) d.insert(d.end(), b, b + n); fclose(f);
    auto u = [&](size_t i) { u32 x = 0; if (i + 4 <= d.size()) memcpy(&x, &d[i], 4); return x; }; u32 keys = u(8), data = u(12), count = u(16); d.push_back(0);
    for (u32 i = 0; i < count; i++) { size_t e = 20 + 16 * i, k = keys + (u(e) & 0xFFFF), v = data + u(e + 12); if (e + 16 > d.size() || k >= d.size() || v >= d.size()) stop("PARAM.SFO is damaged"); if (u(e) >> 16 == 0x404) sfo_number[(char*)&d[k]] = u(v); else sfo_text[(char*)&d[k]] = (char*)&d[v]; }
    title = sfo_text["TITLE_ID"];
}
static void put_text(u8* m, u32 at, const std::string& s, u32 size) { if (!at || !size) return; memset(m + at, 0, size); memcpy(m + at, s.data(), std::min<size_t>(s.size(), size - 1)); }
static void put_size(u8* m, u32 at) { if (!at) return; ULARGE_INTEGER n{}; GetDiskFreeSpaceExA(".", &n, nullptr, nullptr); st32(m + at, (u32)std::min<u64>(n.QuadPart >> 10, 100u << 20)); st32(m + at + 4, 0); st32(m + at + 8, 4); }  // { free, used by the game, used by the system }, KB
static std::string content;
LIB(cellGameBootCheck) { read_sfo(); if (A(0)) st32(m + A(0), 1); if (A(1)) st32(m + A(1), first_version ? 0 : 1); put_size(m, A(2)); if (A(3)) put_text(m, A(3), "", 32); content = "/dev_bdvd/PS3_GAME"; return OK; }  // from the disc, with an update installed
LIB(cellGamePatchCheck) { read_sfo(); if (first_version) return 0xFFFFFFFF8002CB27ull; put_size(m, A(0)); content = "/dev_hdd0/game/" + title; return OK; }
// Data the game keeps for itself: a folder counts from the moment it has a PARAM.SFO, which is written when the game says that the folder is complete
static std::string wanted; static bool creating, nothing_there; static std::map<std::string, std::string> created;
static void write_sfo(const std::string& dir) {
    std::string keys, data; std::vector<u32> index; for (auto& [k, x] : created) { u32 n = (u32)x.size() + 1, room = (n + 3) & ~3u; index.insert(index.end(), { 0x02040000u | (u32)keys.size(), n, room, (u32)data.size() }); keys += k + '\0'; data += x + std::string(room - x.size(), '\0'); } while (keys.size() & 3) keys += '\0';
    u32 at = 20 + (u32)created.size() * 16, head[5] = { 0x46535000, 0x101, at, at + (u32)keys.size(), (u32)created.size() }; std::wstring w; if (host_path(dir + "/PARAM.SFO", true, w)) return; FILE* f = _wfopen(w.c_str(), L"wb"); if (!f) { log("%s/PARAM.SFO cannot be written", dir.c_str()); return; }
    fwrite(head, 4, 5, f); fwrite(index.data(), 4, index.size(), f); fwrite(keys.data(), 1, keys.size(), f); fwrite(data.data(), 1, data.size(), f); fclose(f);
}
LIB(cellGameDataCheck) {  // (kind, folder, sizes*): 0 = there, 2 = not there
    std::string dir = string_at(A(1)); put_size(m, A(2)); std::wstring w; content = A(0) == 1 ? "/dev_bdvd/PS3_GAME" : "/dev_hdd0/game/" + dir; bool have = !host_path(content + "/PARAM.SFO", false, w) && GetFileAttributesW(w.c_str()) != INVALID_FILE_ATTRIBUTES;
    creating = false; nothing_there = !have; wanted = content; log("cellGameDataCheck %u \"%s\": %s", A(0), dir.c_str(), have ? "there" : "not there"); return have ? OK : 2;
}
LIB(cellGameCreateGameData) {  // ({ title[128], number[10], -, version[6] }, content folder*, data folder*)
    if (wanted.empty() || !nothing_there) return 0xFFFFFFFF8002CB05ull; u32 i = A(0); std::wstring w; if (u64 r = host_path(wanted + "/USRDIR/x", true, w)) return r; for (size_t k = w.find(L'/'); k != std::wstring::npos; k = w.find(L'/', k + 1)) if (k) CreateDirectoryW(w.substr(0, k).c_str(), nullptr);
    created = { { "CATEGORY", "GD" }, { "TITLE", string_at(i, 128) }, { "TITLE_ID", string_at(i + 128, 10) }, { "VERSION", string_at(i + 140, 6) } }; creating = true; nothing_there = false; put_text(m, A(1), wanted, 128); put_text(m, A(2), wanted + "/USRDIR", 128); log("new data folder %s", wanted.c_str()); return OK;
}
LIB(cellGameContentPermit) {
    if (content.empty()) return 0xFFFFFFFF8002CB07ull; if (creating) write_sfo(content); if (nothing_there) { put_text(m, A(0), "", 128); put_text(m, A(1), "", 128); } else { put_text(m, A(0), content, 128); put_text(m, A(1), content + "/USRDIR", 128); log("content folder: %s", content.c_str()); }
    creating = nothing_there = false; content.clear(); return OK;
}
static const u64 GAME_NO_SUCH_ID = 0xFFFFFFFF8002CB25ull;
static const std::map<u32, const char*> kNumbers{ { 102, "PARENTAL_LEVEL" }, { 103, "RESOLUTION" }, { 104, "SOUND_FORMAT" } }, kTexts{ { 0, "TITLE" }, { 100, "TITLE_ID" }, { 101, "VERSION" }, { 105, "PS3_SYSTEM_VER" }, { 106, "APP_VER" } };   // 1 to 21: the title in one language
LIB(cellGameGetParamInt) { read_sfo(); auto k = kNumbers.find(A(0)); if (k == kNumbers.end()) return GAME_NO_SUCH_ID; st32(m + A(1), sfo_number[k->second]); return OK; }
static bool text_key(u32 id, std::string& key) { char b[16]; if (id >= 1 && id <= 20) { snprintf(b, sizeof b, "TITLE_%02u", id); key = b; return true; } auto k = kTexts.find(id); if (k == kTexts.end()) return false; key = k->second; return true; }
LIB(cellGameGetParamString) { read_sfo(); std::string k; if (!text_key(A(0), k)) return GAME_NO_SUCH_ID; put_text(m, A(1), sfo_text[k], A(2)); return OK; }
LIB(cellGameSetParamString) { std::string k; if (!text_key(A(0), k)) return GAME_NO_SUCH_ID; if (!creating) return 0xFFFFFFFF8002CB07ull; created[k] = string_at(A(1)); return OK; }

// ---- settings and events of the system
static SRWLOCK event_lock = SRWLOCK_INIT; struct Callback { u32 f, user; }; static Callback callbacks[4]; static std::deque<std::pair<u64, u64>> events;
void system_event(u64 status, u64 param) { AcquireSRWLockExclusive(&event_lock); events.push_back({ status, param }); ReleaseSRWLockExclusive(&event_lock); }
LIB(cellSysutilRegisterCallback) { if (A(0) > 3) return 0xFFFFFFFF8002B102ull; AcquireSRWLockExclusive(&event_lock); callbacks[A(0)] = { A(1), A(2) }; ReleaseSRWLockExclusive(&event_lock); return OK; }
LIB(cellSysutilUnregisterCallback) { if (A(0) > 3) return 0xFFFFFFFF8002B102ull; AcquireSRWLockExclusive(&event_lock); callbacks[A(0)] = {}; ReleaseSRWLockExclusive(&event_lock); return OK; }
void net_callbacks(Ppu& c); void run_system_calls(Ppu& c);             // net.cpp, dialogs.cpp: both may add events, so they come first
LIB(cellSysutilCheckCallback) {
    net_callbacks(c); run_system_calls(c);
    for (;;) { AcquireSRWLockExclusive(&event_lock); if (events.empty()) { ReleaseSRWLockExclusive(&event_lock); return OK; } auto e = events.front(); events.pop_front(); Callback k[4]; memcpy(k, callbacks, sizeof k); ReleaseSRWLockExclusive(&event_lock); for (auto& x : k) if (x.f) guest_call(c, x.f, { e.first, e.second, x.user }); }
}
LIB(cellSysutilGetSystemParamInt) {
    static const std::map<u32, u32> k{ { 0x111, 1 + (u32)menus::game_language() }, { 0x112, 1 }, { 0x114, 2 }, { 0x115, 0 }, { 0x116, 0 }, { 0x117, 0 }, { 0x121, 0 }, { 0x123, 0 }, { 0x141, 0 }, { 0x151, 4 }, { 0x152, 1 }, { 0x154, 0 }, { 0x155, 0 }, { 0x156, 0 }, { 0x157, 0 }, { 0x158, 0 } };
    auto i = k.find(A(0)); if (i == k.end()) stop("cellSysutilGetSystemParamInt: setting %X is not known", A(0)); st32(m + A(1), i->second); return OK;   // US English, French or Spanish, cross confirms, month/day/year, no parental lock, vibration on
}
LIB(cellSysutilGetSystemParamString) { if (A(0) != 0x113 && A(0) != 0x131) stop("cellSysutilGetSystemParamString: setting %X is not known", A(0)); put_text(m, A(1), "Player", A(2)); return OK; }
LIB(cellSysCacheMount) { std::wstring w; host_path("/dev_hdd1/cache/x", true, w); CreateDirectoryA(paths.user.c_str(), nullptr); CreateDirectoryA((paths.user + "/dev_hdd1").c_str(), nullptr); CreateDirectoryA((paths.user + "/dev_hdd1/cache").c_str(), nullptr); put_text(m, A(0) + 32, "/dev_hdd1/cache", 1055); return 1; }  // CELL_SYSCACHE_RET_OK_RELAYED: what was there is still there

// ---- cellRtc: ticks are microseconds since the year 1
static u64 now_tick() { FILETIME f; GetSystemTimePreciseAsFileTime(&f); return ((u64)f.dwHighDateTime << 32 | f.dwLowDateTime) / 10 + 504911232000000000ull / 10; }  // 1601 after 1
LIB(cellRtcGetCurrentTick) { st64(m + A(0), now_tick()); return OK; }
static s64 days(s64 y, s64 mo, s64 d) { y -= mo <= 2; s64 e = y / 400, n = y - e * 400, k = (153 * (mo + (mo > 2 ? -3 : 9)) + 2) / 5 + d - 1; return e * 146097 + n * 365 + n / 4 - n / 100 + k - 306; }  // since 1 January of year 1
LIB(cellRtcGetTick) { u32 p = A(0); s64 d = days((s64)ld16(m + p), (s64)ld16(m + p + 2), (s64)ld16(m + p + 4)); st64(m + A(1), (u64)((d * 86400 + (s64)ld16(m + p + 6) * 3600 + (s64)ld16(m + p + 8) * 60 + (s64)ld16(m + p + 10)) * 1000000 + (s64)ld32(m + p + 12))); return OK; }
LIB(cellRtcSetTick) {
    u32 p = A(0); u64 t = ld64(m + A(1)), us = t % 1000000, s = t / 1000000 % 86400; s64 z = (s64)(t / 86400000000ull) + 306, e = z / 146097, o = z - e * 146097, y = (o - o / 1460 + o / 36524 - o / 146096) / 365, n = o - (365 * y + y / 4 - y / 100), k = (5 * n + 2) / 153, mo = k < 10 ? k + 3 : k - 9;
    st16(m + p, (u32)(y + e * 400 + (mo <= 2))); st16(m + p + 2, (u32)mo); st16(m + p + 4, (u32)(n - (153 * k + 2) / 5 + 1)); st16(m + p + 6, (u32)(s / 3600)); st16(m + p + 8, (u32)(s / 60 % 60)); st16(m + p + 10, (u32)(s % 60)); st32(m + p + 12, (u32)us); return OK;
}
LIB(cellRtcTickAddMicroseconds) { st64(m + A(0), ld64(m + A(1)) + A64(2)); return OK; }
LIB(cellRtcTickAddDays) { st64(m + A(0), ld64(m + A(1)) + (u64)((s64)(s32)A(2) * 86400000000ll)); return OK; }
LIB(cellRtcConvertUtcToLocalTime) { TIME_ZONE_INFORMATION z; u32 k = GetTimeZoneInformation(&z); s64 bias = z.Bias + (k == TIME_ZONE_ID_DAYLIGHT ? z.DaylightBias : 0); st64(m + A(1), ld64(m + A(0)) - (u64)(bias * 60000000)); return OK; }
}
