// Small system libraries: modules, game data and PARAM.SFO, system settings and events, the clock library.
#include "tape.h"
#include "game.h"
#include "rt.h"
#include <algorithm>
#include <filesystem>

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
static bool update() { return game_file().has_update; }               // the game has one, and then it is installed: the setup sees to that
static void load_sfo(const std::filesystem::path& at, std::map<std::string, std::string>& text, std::map<std::string, u32>& number) {      // a PARAM.SFO that has to be there
    std::vector<u8> d; FILE* f = _wfopen(at.c_str(), L"rb"); if (!f) stop("%s is missing", at.string().c_str()); u8 b[4096]; size_t n; while ((n = fread(b, 1, sizeof b, f))) d.insert(d.end(), b, b + n); fclose(f);
    auto u = [&](size_t i) { u32 x = 0; if (i + 4 <= d.size()) memcpy(&x, &d[i], 4); return x; }; u32 keys = u(8), data = u(12), count = u(16); d.push_back(0);
    for (u32 i = 0; i < count; i++) { size_t e = 20 + 16 * i, k = keys + (u(e) & 0xFFFF), v = data + u(e + 12); if (e + 16 > d.size() || k >= d.size() || v >= d.size()) stop("PARAM.SFO is damaged"); if (u(e) >> 16 == 0x404) number[(char*)&d[k]] = u(v); else text[(char*)&d[k]] = (char*)&d[v]; }
}
static void read_sfo() {                                              // of the update, which is what the console shows; of the disc if there is none
    if (sfo_read) return; sfo_read = true; load_sfo((update() ? paths.update : paths.disc + "/PS3_GAME") + "/PARAM.SFO", sfo_text, sfo_number); title = sfo_text["TITLE_ID"];
}
static void put_text(u8* m, u32 at, const std::string& s, u32 size) { if (!at || !size) return; memset(m + at, 0, size); memcpy(m + at, s.data(), std::min<size_t>(s.size(), size - 1)); }
static void put_size(u8* m, u32 at) { if (!at) return; ULARGE_INTEGER n{}; GetDiskFreeSpaceExA(".", &n, nullptr, nullptr); st32(m + at, (u32)std::min<u64>(n.QuadPart >> 10, 100u << 20)); st32(m + at + 4, 0); st32(m + at + 8, 4); }  // { free, used by the game, used by the system }, KB
static std::string content;
// Which disc was started: { title id[10], -, -, parental level, reserved[16] }, 32 bytes. The places of the title id and of the number are read in a game that uses them, and so is the size: its next variable begins there. That the number is
// the parental level, and that the reserved bytes are 0, is from memory and not checked. Always the disc's own PARAM.SFO, also with an update
LIB(cellDiscGameGetBootDiscInfo) {
    if (!A(0)) return 0xFFFFFFFF8002BD03ull;                          // CELL_DISCGAME_ERROR_PARAM, as the game's own text names it
    std::map<std::string, std::string> t; std::map<std::string, u32> n; load_sfo(paths.disc + "/PS3_GAME/PARAM.SFO", t, n); memset(m + A(0), 0, 32); put_text(m, A(0), t["TITLE_ID"], 10); st32(m + A(0) + 12, n["PARENTAL_LEVEL"]); return OK;
}
LIB(cellGameBootCheck) { read_sfo(); if (A(0)) st32(m + A(0), 1); if (A(1)) st32(m + A(1), update()); put_size(m, A(2)); if (A(3)) put_text(m, A(3), "", 32); content = "/dev_bdvd/PS3_GAME"; return OK; }  // from the disc; attribute 1: with an update installed
LIB(cellGameGetBootGameInfo) { if (!A(0)) return 0xFFFFFFFF8002CB07ull; st32(m + A(0), 1); if (A(1)) put_text(m, A(1), "", 32); if (A(2)) st32(m + A(2), 0); return OK; }      // (kind*, folder*, data*): 1 = from the disc, then there is no folder; a game also knows 4, from HOME. The number of the error is from memory: CELL_GAME_ERROR_PARAM
LIB(cellGamePatchCheck) { if (!update()) { log("cellGamePatchCheck: the game has no update"); return 0xFFFFFFFF8002CB27ull; } read_sfo(); put_size(m, A(0)); content = "/dev_hdd0/game/" + title; return OK; }      // CELL_GAME_ERROR_NOTPATCH: the number is from memory, no game has asked yet
// Data the game keeps for itself: a folder counts from the moment it has a PARAM.SFO, which is written when the game says that the folder is complete
static std::string wanted; static bool creating, nothing_there; static std::map<std::string, std::string> created; static std::map<std::string, u32> created_numbers;
static void write_sfo(const std::string& dir) {
    struct One { std::string data; u32 kind; }; std::map<std::string, One> all; for (auto& [k, x] : created) all[k] = { x + '\0', 0x02040000 }; for (auto& [k, x] : created_numbers) all[k] = { std::string((const char*)&x, 4), 0x04040000 };
    std::string keys, data; std::vector<u32> index; for (auto& [k, x] : all) { u32 n = (u32)x.data.size(), room = (n + 3) & ~3u; index.insert(index.end(), { x.kind | (u32)keys.size(), n, room, (u32)data.size() }); keys += k + '\0'; data += x.data + std::string(room - n, '\0'); } while (keys.size() & 3) keys += '\0';
    u32 at = 20 + (u32)all.size() * 16, head[5] = { 0x46535000, 0x101, at, at + (u32)keys.size(), (u32)all.size() }; std::wstring w; if (host_path(dir + "/PARAM.SFO", true, w)) return; FILE* f = _wfopen(w.c_str(), L"wb"); if (!f) { log("%s/PARAM.SFO cannot be written", dir.c_str()); return; }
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
LIB(cellGameGetSizeKB) {  // (KB*): what the folder of the last check holds; a folder that is not there holds nothing
    if (!A(0)) return 0xFFFFFFFF8002CB07ull; st32(m + A(0), 0); if (content.empty()) return 0xFFFFFFFF8002CB22ull; std::wstring w; if (host_path(content, false, w)) return OK;
    u64 kb = 0; std::vector<std::wstring> open{ w }; while (!open.empty()) {
        std::wstring d = open.back(); open.pop_back(); WIN32_FIND_DATAW f; HANDLE h = FindFirstFileW((d + L"/*").c_str(), &f); if (h == INVALID_HANDLE_VALUE) continue;
        do { std::wstring n = f.cFileName; if (n == L"." || n == L"..") continue; if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) open.push_back(d + L"/" + n); else kb += (((u64)f.nFileSizeHigh << 32 | f.nFileSizeLow) + 1023) >> 10; } while (FindNextFileW(h, &f)); FindClose(h); }
    st32(m + A(0), std::min<u64>(kb, 0x7FFFFFFF)); return OK;
}
// The player's own music behind the game: there is none, so allowing or forbidding it changes nothing, and it always stands still
LIB(cellSysutilEnableBgmPlayback) { return OK; }
LIB(cellSysutilDisableBgmPlayback) { return OK; }
LIB(cellSysutilGetBgmPlaybackStatus2) { if (!A(0)) return 0xFFFFFFFF8002D301ull; memset(m + A(0), 0, 8); m[A(0)] = 1; return OK; }      // ({ 0 = plays, 1 = stands still; 7 reserved }*)
LIB(cellGameContentPermit) {
    if (content.empty()) return 0xFFFFFFFF8002CB07ull; if (creating) write_sfo(content); if (nothing_there) { put_text(m, A(0), "", 128); put_text(m, A(1), "", 128); } else { put_text(m, A(0), content, 128); put_text(m, A(1), content + "/USRDIR", 128); log("content folder: %s", content.c_str()); }
    creating = nothing_there = false; content.clear(); return OK;
}
// ---- game data as the first games ask for it: a function of the game hears what is known about the folder and says what is to be done.
// Read in the two functions of a game that it hands over here (places): result +0 { result, ..., +C cleared by the game }; what is known +0 free KB, +4 new or not, +8 path of the folder[1055], +427 path of its USRDIR[1055], +860 the parameters
// { title[128], title in 20 languages[128 each], +A80 title id[10], +A8C version[6], +A94 a number that it sets to 0, +A98 a number to which it gives the parental level of the disc }; what is to be set +0 the parameters or 0, +4 cleared.
// From memory and not checked: the names of the answers (0 go on, 1 go on without doing anything and answer 1, below 0 an error); the three times at +848; the number at +A94 is the attribute; the size of the folder behind the parameters;
// the error numbers; that a new folder without parameters to set is an error
static const u64 GAMEDATA_CBRESULT = 0xFFFFFFFF8002B601ull, GAMEDATA_ACCESS = 0xFFFFFFFF8002B602ull, GAMEDATA_PARAM = 0xFFFFFFFF8002B604ull;
static u64 game_data_check(Ppu& c, u8* m, const char* who) {          // (version, folder, whether errors are shown, function, memory container)
    std::string name = string_at(A(1), 64); u32 f = A(3), box = library_memory.take(0x10 + 0x10 + 0x1500, 16); if (!box) return ENOMEM_; struct Give { u32 at; ~Give() { library_memory.give(at); } } give{ box };
    if (A(0) || A(2) > 1) log("%s: version %X, show errors %u: only 0 and 0 or 1 are known", who, A(0), A(2));
    if (name.empty() || name.size() > 32 || name.find_first_of("/\\.: ") != std::string::npos || !f) { log("%s: the folder \"%s\" or the function %X cannot be used", who, name.c_str(), f); return GAMEDATA_PARAM; }
    const std::string dir = "/dev_hdd0/game/" + name; std::wstring w; WIN32_FILE_ATTRIBUTE_DATA a{}; bool have = !host_path(dir + "/PARAM.SFO", false, w) && GetFileAttributesExW(w.c_str(), GetFileExInfoStandard, &a); u32 result = box, get = box + 0x20, set = box + 0x10, par = get + 0x860;
    std::map<std::string, std::string> t; std::map<std::string, u32> n; if (have) load_sfo(w, t, n);
    ULARGE_INTEGER free{}; GetDiskFreeSpaceExA(".", &free, nullptr, nullptr); st32(m + get, (u32)std::min<u64>(free.QuadPart >> 10, 100u << 20)); st32(m + get + 4, !have); put_text(m, get + 8, dir, 1055); put_text(m, get + 0x427, dir + "/USRDIR", 1055);
    if (have) { auto time = [](FILETIME x) { return (((u64)x.dwHighDateTime << 32 | x.dwLowDateTime) - 116444736000000000ull) / 10000000; }; st64(m + get + 0x848, time(a.ftLastAccessTime)); st64(m + get + 0x850, time(a.ftLastWriteTime)); st64(m + get + 0x858, time(a.ftLastWriteTime)); }
    put_text(m, par, t["TITLE"], 128); for (u32 i = 0; i < 20; i++) { char k[16]; snprintf(k, sizeof k, "TITLE_%02u", i); put_text(m, par + 128 + 128 * i, t[k], 128); } put_text(m, par + 0xA80, t["TITLE_ID"], 10); put_text(m, par + 0xA8C, t["VERSION"], 6); st32(m + par + 0xA94, n["ATTRIBUTE"]); st32(m + par + 0xA98, n["PARENTAL_LEVEL"]);
    st32(m + par + 0xA9C + 256, ~0u); st32(m + par + 0xAA0 + 256, 0);        // { size of the folder, of what the system adds }, KB; -1: not counted
    log("%s \"%s\": %s", who, name.c_str(), have ? "there" : "new"); guest_call(c, f, { result, get, set }); s32 r = (s32)ld32(m + result); u32 p = (u32)ld32(m + set);
    if (r == 1) return OK;                                            // "leave it as it is" is no failure: one game answers 1 whenever its folder is there, and takes everything but 0 from here for a broken one
    if (r < 0 && r >= -4) { log("%s: the game's function answers with error %d (%u KB are missing)", who, r, (u32)ld32(m + result + 4)); return GAMEDATA_CBRESULT; }
    if (r) stop("%s: the game's function answers %d, which is not known", who, r);
    if (!p) { if (!have) log("%s: a new folder, but no parameters for it", who); return have ? OK : GAMEDATA_PARAM; }
    if (host_path(dir + "/USRDIR/x", true, w)) return GAMEDATA_ACCESS; for (size_t k = w.find(L'/'); k != std::wstring::npos; k = w.find(L'/', k + 1)) if (k) CreateDirectoryW(w.substr(0, k).c_str(), nullptr);
    created = { { "CATEGORY", "GD" }, { "TITLE", string_at(p, 127) }, { "TITLE_ID", string_at(p + 0xA80, 9) }, { "VERSION", string_at(p + 0xA8C, 5) } }; created_numbers = { { "ATTRIBUTE", (u32)ld32(m + p + 0xA94) }, { "PARENTAL_LEVEL", (u32)ld32(m + p + 0xA98) } };
    for (u32 i = 0; i < 20; i++) if (g[p + 128 + 128 * i]) { char k[16]; snprintf(k, sizeof k, "TITLE_%02u", i); created[k] = string_at(p + 128 + 128 * i, 127); }
    write_sfo(dir); created.clear(); created_numbers.clear(); log("%s: %s is %s", who, dir.c_str(), have ? "kept" : "made"); return host_path(dir + "/PARAM.SFO", false, w) || GetFileAttributesW(w.c_str()) == INVALID_FILE_ATTRIBUTES ? GAMEDATA_ACCESS : OK;
}
LIB(cellGameDataCheckCreate) { return game_data_check(c, m, "cellGameDataCheckCreate"); }
LIB(cellGameDataExitBroken) { stop("the game says that its data on the hard disk are broken (cellGameDataExitBroken)"); }      // the console shows a message and ends the game
LIB(cellGameDataCheckCreate2) { return game_data_check(c, m, "cellGameDataCheckCreate2"); }      // the same but for how it takes its memory (from memory)
static const u64 GAME_NO_SUCH_ID = 0xFFFFFFFF8002CB25ull;
static const std::map<u32, const char*> kNumbers{ { 102, "PARENTAL_LEVEL" }, { 103, "RESOLUTION" }, { 104, "SOUND_FORMAT" } }, kTexts{ { 0, "TITLE" }, { 100, "TITLE_ID" }, { 101, "VERSION" }, { 105, "PS3_SYSTEM_VER" }, { 106, "APP_VER" } };   // 1 to 21: the title in one language
LIB(cellGameGetHomeLaunchOptionPath) { return 0xFFFFFFFF8002CB04ull; }      // the game was not started from a place of the network with words of its own: not found (the number is from memory)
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
// Setting 122, the area in which the console was sold: 0 Japan, 1 North America, 2 Europe, 3 Hong Kong, 4 Korea, 5 China. From memory: the names of the numbers (those of cellSysutilGetLicenseArea); not checked against a console.
// What speaks for it: a game that asks takes 0 to 5 only and has a rule of its own for 2. Ours is a console of the area for which the disc was made: the third letter of the title id
static u32 area_of_console() { const std::string& t = game_file().title_id; switch (t.size() > 2 ? t[2] : 0) { case 'J': case 'P': return 0; case 'E': return 2; case 'A': case 'H': return 3; case 'K': return 4; case 'C': return 5; } return 1; }
LIB(cellSysutilGetSystemParamInt) {
    if (A(0) == 0x122) { st32(m + A(1), area_of_console()); return OK; }
    static const std::map<u32, u32> k{ { 0x111, game.language ? game.language() : 1 }, { 0x112, 1 }, { 0x114, 2 }, { 0x115, 0 }, { 0x116, 0 }, { 0x117, 0 }, { 0x121, 0 }, { 0x123, 0 }, { 0x141, 0 }, { 0x151, 4 }, { 0x152, 1 }, { 0x154, 0 }, { 0x155, 0 }, { 0x156, 0 }, { 0x157, 0 }, { 0x158, 0 } };
    auto i = k.find(A(0)); if (i == k.end()) stop("cellSysutilGetSystemParamInt: setting %X is not known", A(0)); st32(m + A(1), i->second); return OK;   // US English, French or Spanish, cross confirms, month/day/year, no parental lock, vibration on
}
LIB(cellSysutilGetSystemParamString) { if (A(0) != 0x113 && A(0) != 0x131) stop("cellSysutilGetSystemParamString: setting %X is not known", A(0)); put_text(m, A(1), "Player", A(2)); return OK; }
static std::atomic<bool> cache_mounted;
LIB(cellSysCacheMount) { cache_mounted = true; std::wstring w; host_path("/dev_hdd1/cache/x", true, w); CreateDirectoryA(paths.user.c_str(), nullptr); CreateDirectoryA((paths.user + "/dev_hdd1").c_str(), nullptr); CreateDirectoryA((paths.user + "/dev_hdd1/cache").c_str(), nullptr); put_text(m, A(0) + 32, "/dev_hdd1/cache", 1055); return 1; }  // CELL_SYSCACHE_RET_OK_RELAYED: what was there is still there

LIB(cellSysCacheClear) {  // the files in the game's cache on the hard disk go, the folder stays: 0. Without a mount before: CELL_SYSCACHE_ERROR_NOTMOUNTED (the number is from memory)
    if (!cache_mounted) return 0xFFFFFFFF8002BC05ull; std::wstring w; if (host_path("/dev_hdd1/cache/x", true, w)) return OK; std::error_code e; u32 n = 0; for (auto& f : std::filesystem::directory_iterator(std::filesystem::path(w).parent_path(), e)) { std::error_code x; std::filesystem::remove_all(f.path(), x); n++; } if (n) log("cellSysCacheClear: %u files and folders of the cache are gone", n); return OK;
}

// ---- cellRtc: ticks are microseconds since the year 1
static u64 now_tick() { return tape_clock(); }                         // a tape that is played brings the clock of its day
LIB(cellRtcGetCurrentTick) { st64(m + A(0), now_tick()); return OK; }
static s64 days(s64 y, s64 mo, s64 d) { y -= mo <= 2; s64 e = y / 400, n = y - e * 400, k = (153 * (mo + (mo > 2 ? -3 : 9)) + 2) / 5 + d - 1; return e * 146097 + n * 365 + n / 4 - n / 100 + k - 306; }  // since 1 January of year 1
LIB(cellRtcGetCurrentClockLocalTime) { FILETIME f, l; const u64 now = (tape_clock() - 504911232000000000ull / 10) * 10; f.dwHighDateTime = (DWORD)(now >> 32); f.dwLowDateTime = (DWORD)now; SYSTEMTIME u, x; FileTimeToSystemTime(&f, &u); SystemTimeToTzSpecificLocalTime(nullptr, &u, &x); l = f; const u16 v[6] = { x.wYear, x.wMonth, x.wDay, x.wHour, x.wMinute, x.wSecond }; for (u32 i = 0; i < 6; i++) st16(m + A(0) + i * 2, v[i]); st32(m + A(0) + 12, (l.dwLowDateTime / 10) % 1000000 ); return OK; }
LIB(cellRtcGetDayOfWeek) { SYSTEMTIME x{}; x.wYear = (WORD)A(0); x.wMonth = (WORD)A(1); x.wDay = (WORD)A(2); FILETIME f; if (!SystemTimeToFileTime(&x, &f) || !FileTimeToSystemTime(&f, &x)) return 0xFFFFFFFF80010621ull; return x.wDayOfWeek; }      // (year, month, day): 0 = Sunday
LIB(cellRtcGetTick) { u32 p = A(0); s64 d = days((s64)ld16(m + p), (s64)ld16(m + p + 2), (s64)ld16(m + p + 4)); st64(m + A(1), (u64)((d * 86400 + (s64)ld16(m + p + 6) * 3600 + (s64)ld16(m + p + 8) * 60 + (s64)ld16(m + p + 10)) * 1000000 + (s64)ld32(m + p + 12))); return OK; }
LIB(cellRtcSetTick) {
    u32 p = A(0); u64 t = ld64(m + A(1)), us = t % 1000000, s = t / 1000000 % 86400; s64 z = (s64)(t / 86400000000ull) + 306, e = z / 146097, o = z - e * 146097, y = (o - o / 1460 + o / 36524 - o / 146096) / 365, n = o - (365 * y + y / 4 - y / 100), k = (5 * n + 2) / 153, mo = k < 10 ? k + 3 : k - 9;
    st16(m + p, (u32)(y + e * 400 + (mo <= 2))); st16(m + p + 2, (u32)mo); st16(m + p + 4, (u32)(n - (153 * k + 2) / 5 + 1)); st16(m + p + 6, (u32)(s / 3600)); st16(m + p + 8, (u32)(s / 60 % 60)); st16(m + p + 10, (u32)(s % 60)); st32(m + p + 12, (u32)us); return OK;
}
LIB(cellRtcGetCurrentClock) {  // (time*, minutes): the time of Greenwich and so many minutes more
    static Native* set = find_library("cellRtcSetTick"); if (!A(0)) return 0xFFFFFFFF80010601ull; const u32 at = A(0), box = library_memory.take(8, 8); st64(m + box, now_tick() + (u64)((s64)(s32)A(1) * 60000000)); c.r[3] = at; c.r[4] = box; const u64 r = set(c, m); library_memory.give(box); return r;
}
LIB(cellRtcGetDosTime) {  // (time*, DOS time*): years from 1980 on, seconds in steps of two
    const u32 p = A(0), y = (u32)ld16(m + p); if (y < 1980 || y > 2107) { st32(m + A(1), y < 1980 ? 0 : 0xFF9FBF7D); return 0xFFFFFFFF80010621ull; }
    st32(m + A(1), (y - 1980) << 25 | (u32)ld16(m + p + 2) << 21 | (u32)ld16(m + p + 4) << 16 | (u32)ld16(m + p + 6) << 11 | (u32)ld16(m + p + 8) << 5 | (u32)ld16(m + p + 10) >> 1); return OK;
}
LIB(cellRtcTickAddMicroseconds) { st64(m + A(0), ld64(m + A(1)) + A64(2)); return OK; }
LIB(cellRtcTickAddDays) { st64(m + A(0), ld64(m + A(1)) + (u64)((s64)(s32)A(2) * 86400000000ll)); return OK; }
LIB(cellRtcConvertUtcToLocalTime) { TIME_ZONE_INFORMATION z; u32 k = GetTimeZoneInformation(&z); s64 bias = z.Bias + (k == TIME_ZONE_ID_DAYLIGHT ? z.DaylightBias : 0); st64(m + A(1), ld64(m + A(0)) - (u64)(bias * 60000000)); return OK; }
}
