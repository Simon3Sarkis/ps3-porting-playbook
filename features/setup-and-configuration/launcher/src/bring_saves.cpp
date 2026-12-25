#include "bring_saves.h"
#include "options.h"
#include <algorithm>
#include <cstring>
#include <ctime>
#include <windows.h>
namespace tmx::ui {
static const char* const kName = "BCUS98106-FIXED-"; static const char* const kData = "SYS-DATA"; static const char* const kSet = "NPWR00295_00"; static constexpr size_t kSize = 0x8000;      // the game has one save for everything: options, unlocks, story
static const char* const kFiles[] = { "PARAM.SFO", "SYS-DATA", "ICON0.PNG" };
static int64_t unix_time(FILETIME f) { int64_t x = (int64_t)((uint64_t)f.dwHighDateTime << 32 | f.dwLowDateTime); return x > 116444736000000000 ? (x - 116444736000000000) / 10000000 : 0; }
static uint64_t be(const std::string& d, size_t at, int n) { uint64_t x = 0; for (int i = 0; i < n; i++) x = x << 8 | (unsigned char)d[at + (size_t)i]; return x; }
bool save_is_whole(const std::string& sfo, const std::string& data) { if (data.size() != kSize || memcmp(data.data(), "TwkBin\0", 8)) return false; auto s = read_sfo(sfo); auto i = s.find("SAVEDATA_DIRECTORY"); return i != s.end() && i->second == kName; }
// How far the story is, of the game's own places for it the one that got farthest. They lie 1D2 bytes apart from +308A on and begin with 0B 00 CE 01; +6 counts what has been won of the 18 parts, six for each of the three drivers.
// Seen in the game: 6 is 33 % on its page "Story saved games", 12 is 66 %
static int story_of(const std::string& d) { int best = -1; for (size_t at = 0x308A; at + 8 <= d.size() && !memcmp(&d[at], "\x0B\0\xCE\x01", 4); at += 0x1D2) if (int n = (unsigned char)d[at + 6]; n <= 18) best = std::max(best, n * 100 / 18); return best; }
// TROPUSR.DAT, all big-endian: 818F54AD, at +8 how many tables, at +30 a line of 32 bytes for each: kind, size, number of the table, count, where (8). Kind 6 has a line of size + 16 for each trophy: its number at +8, 1 at +14 when it is won, the time at +20
std::map<int, uint64_t> won_trophies(const std::string& d) {
    std::map<int, uint64_t> r; if (d.size() < 0x50 || be(d, 0, 4) != 0x818F54AD) return r; uint64_t tables = be(d, 8, 4); if (tables > 16) return r;
    for (size_t t = 0x30; tables-- && t + 32 <= d.size(); t += 32) { if (be(d, t, 4) != 6) continue; uint64_t step = be(d, t + 4, 4) + 16, n = be(d, t + 12, 4), at = be(d, t + 16, 8); if (step < 0x30 || step > 0x1000 || n > 128 || at > d.size() || n * step > d.size() - at) return {};
        for (; n--; at += step) if (be(d, at + 0x14, 4) == 1 && be(d, at + 8, 4) < 128) r[(int)be(d, at + 8, 4)] = be(d, at + 0x20, 8); }
    return r;
}
std::string day_of(int64_t t) { std::tm m{}; __time64_t x = t; if (_localtime64_s(&m, &x)) return "?"; char b[32]; strftime(b, sizeof b, "%Y-%m-%d %H:%M", &m); return b; }
static bool look(const fs::path& at, OldSave& o) {
    std::string sfo, data; if (!read_file((at / "PARAM.SFO").wstring(), sfo) || !read_file((at / kData).wstring(), data) || !save_is_whole(sfo, data)) return false; WIN32_FILE_ATTRIBUTE_DATA a{}; GetFileAttributesExW((at / kData).c_str(), GetFileExInfoStandard, &a);
    auto s = read_sfo(sfo); o.at = at; o.name = kName; o.title = s["TITLE"]; o.written = unix_time(a.ftLastWriteTime); o.bytes = data.size() + sfo.size(); o.story = story_of(data); std::error_code e; if (auto n = fs::file_size(at / "ICON0.PNG", e); !e) o.bytes += n; return true;
}
std::vector<OldSave> old_saves(const std::vector<fs::path>& drives) {
    std::vector<OldSave> v; std::error_code e; std::vector<fs::path> seen; for (auto& d : drives) for (fs::directory_iterator i(d / "home", e), end; !e && i != end; i.increment(e)) {
        std::string user = utf8(i->path().filename()); std::error_code no; if (user.size() != 8 || user.find_first_not_of("0123456789") != user.npos) continue; fs::path real = fs::weakly_canonical(i->path(), no); if (no) real = i->path(); if (std::find(seen.begin(), seen.end(), real) != seen.end()) continue; seen.push_back(real);
        OldSave o; o.user = user; if (!look(i->path() / "savedata" / kName, o)) continue; std::string t; if (fs::path p = i->path() / "trophy" / kSet / "TROPUSR.DAT"; read_file(p.wstring(), t)) if ((o.won = (int)won_trophies(t).size()) > 0) o.trophies = p; v.push_back(o); }
    std::stable_sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.written > b.written; }); return v;
}
std::vector<fs::path> old_drives(const fs::path& decrypt, const std::vector<fs::path>& beside) {
    std::vector<fs::path> v; std::error_code e; auto add = [&](const fs::path& p) { fs::path exe = fs::is_regular_file(p, e) ? p : p / "rpcs3.exe"; if (!fs::is_regular_file(exe, e) || _stricmp(utf8(exe.filename()).c_str(), "rpcs3.exe")) return; fs::path d = rpcs3_drive(exe, "/dev_hdd0/"); if (fs::is_directory(d, e) && std::find(v.begin(), v.end(), d) == v.end()) v.push_back(d); };
    if (!decrypt.empty()) add(decrypt); if (v.empty() && !beside.empty()) if (fs::path r = find_rpcs3(beside); !r.empty()) add(r); return v;
}
std::vector<OldSave> old_saves_of(const fs::path& user) {              // a place below our data folder is kept relative to it (app.cpp: Memory)
    std::string t, v; Ini i; if (!read_file((user / "setup.ini").wstring(), t)) return {}; i.parse(t); std::vector<fs::path> all; for (const char* n : { "rpcs3_from", "decrypt" }) { if (!i.find("setup", n, v) || v.empty()) continue; fs::path p = fs::u8path(v); for (auto& d : old_drives(p.is_absolute() ? p : user.parent_path() / p)) all.push_back(d); } return old_saves(all);      // rpcs3_from: the player's own, when what decrypts is only our copy of it
}
static fs::path savedata(const fs::path& user) { return user / "dev_hdd0/home/00000001/savedata"; }
static fs::path coming(const fs::path& user) { return savedata(user) / (std::string(kName) + "~coming"); }
static fs::path trophies_coming(const fs::path& user) { return user / "dev_hdd0/home/00000001/trophy" / kSet / "COMING.TXT"; }
bool own_save(const fs::path& user, OldSave& o) { o = {}; return look(savedata(user) / kName, o); }
bool brought(const fs::path& user) { std::error_code e; return fs::exists(coming(user), e); }
void take_back(const fs::path& user) { std::error_code e; for (auto p : { coming(user), fs::path(coming(user)) += "~part" }) { for (auto n : kFiles) fs::remove(p / n, e); fs::remove(p, e); } fs::remove(trophies_coming(user), e); }      // only what bring() has made
std::string bring(const OldSave& o, const fs::path& user) {
    static const char kGone[] = "The saved game cannot be read. Close RPCS3 and try again.", kFull[] = "The saved game cannot be copied: there is no room, or the folder is write-protected."; take_back(user); std::error_code e; fs::path to = coming(user), part = fs::path(to) += "~part"; fs::create_directories(part, e); if (e) return kFull;
    std::string files[3], again; for (int i = 0; i < 3; i++) if (!read_file((o.at / kFiles[i]).wstring(), files[i]) && i < 2) { take_back(user); return kGone; }       // no picture is no reason to stop
    if (!save_is_whole(files[0], files[1])) { take_back(user); return kGone; } for (int i = 0; i < 3; i++) if (!files[i].empty() && (!write_file((part / kFiles[i]).wstring(), files[i]) || !read_file((part / kFiles[i]).wstring(), again) || again != files[i])) { take_back(user); return kFull; }
    for (int i = 0; i < 2; i++) if (!read_file((o.at / kFiles[i]).wstring(), again) || again != files[i]) { take_back(user); return kGone; }       // RPCS3 was just writing it
    if (std::string t, list; !o.trophies.empty() && read_file(o.trophies.wstring(), t)) { for (auto& [n, when] : won_trophies(t)) list += std::to_string(n) + " " + std::to_string(when) + "\n"; fs::create_directories(trophies_coming(user).parent_path(), e); if (!list.empty() && !write_file(trophies_coming(user).wstring(), list)) { take_back(user); return kFull; } }
    if (!MoveFileExW(part.c_str(), to.c_str(), MOVEFILE_WRITE_THROUGH)) { take_back(user); return kFull; } return "";
}
}
