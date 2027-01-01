#include "one_folder.h"
#include "where.h"
#include <algorithm>
#include <cstring>
#include <map>
#include <mutex>
#include <set>
#include <windows.h>
#include <shobjidl.h>
#include <shlobj_core.h>
#include <shlguid.h>
namespace tmx::ui {
const char *const kDownloaded = "Downloaded", *const kUpdateFolder = "Update"; std::string (*cannot_unpack_here)() = nullptr;
const char* const kBrought = "downloaded by the setup.txt";
void drop_downloads(const fs::path& d) {
    std::error_code e; for (const fs::path& at : { d / kUpdateFolder, d }) { FILE* f = _wfopen((at / kBrought).c_str(), L"rb"); if (!f) continue; char line[512]; while (fgets(line, sizeof line, f)) { std::string n = line; while (!n.empty() && (unsigned char)n.back() <= ' ') n.pop_back(); const fs::path p = fs::u8path(n); if (!n.empty() && p == p.filename() && n != "." && n != "..") fs::remove(at / p, e); } fclose(f); fs::remove(at / kBrought, e); fs::remove(at, e); }      // a folder with anything else in it stays
}
static bool head_of(const fs::path& p, void* to, DWORD n, uint64_t& whole) {
    HANDLE h = CreateFileW(far_name(p).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr); if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER z{}; DWORD got = 0; const bool ok = GetFileSizeEx(h, &z) && ReadFile(h, to, n, &got, nullptr) && got == n; CloseHandle(h); whole = (uint64_t)z.QuadPart; return ok;
}
static uint64_t big(const uint8_t* p) { uint64_t v = 0; for (int i = 0; i < 8; i++) v = v << 8 | p[i]; return v; }
static std::string mb(uint64_t n) { return std::to_string((n + (1 << 19)) >> 20) + " MB"; }
static std::string named(const fs::path& p) { return "\"" + utf8(p.filename()) + "\""; }
// ---- PS3UPDAT.PUP: "SCEUF", then numbers with the big end first: how many parts at 24, length of the head at 32 and of the rest at 40; from 48 on a line of 32 bytes for each part, its number and place first. Part 0x100 is the version, as text
Found check_system(const fs::path& p) {
    Found f; if (p.empty()) return f; uint8_t b[0x400]; uint64_t whole = 0; f.bytes = 0;
    if (!head_of(p, b, sizeof b, whole) || memcmp(b, "SCEUF\0\0", 8)) { f.message = named(p) + " is not the PS3 system software, or it is damaged. Get it again."; return f; }
    const uint64_t should = big(b + 32) + big(b + 40), parts = big(b + 24); if (whole != should) { f.message = whole < should ? named(p) + " is not complete: " + mb(whole) + " of " + mb(should) + " are there. Get it again." : named(p) + " is damaged: it is longer than it should be. Get it again."; return f; }
    for (uint64_t i = 0; i < parts && 48 + 32 * i + 32 <= sizeof b; i++) if (const uint8_t* e = b + 48 + 32 * i; big(e) == 0x100 && big(e + 8) + 4 <= sizeof b) f.version.assign((const char*)b + big(e + 8), 4);
    if (f.version.size() != 4 || f.version[1] != '.') f.version.clear(); f.at = p; f.ok = true; f.bytes = whole; f.message = "Version " + (f.version.empty() ? "unknown" : f.version) + ". The setup installs it by itself, only for this game.";
    if (!tested_system(f.version)) { f.warning = true; f.message = "Version " + (f.version.empty() ? "unknown" : f.version) + ". The game is tested with " + tested_systems() + "; with this one it may not work."; } return f;
}
// ---- RPCS3 as it is downloaded. The head of a .7z says where its end is: so half a download is noticed at once
static bool ends(const std::wstring& a, const wchar_t* b) { const size_t n = wcslen(b); return a.size() > n && !_wcsicmp(a.c_str() + a.size() - n, b); }
bool looks_like_rpcs3(const std::wstring& n) { return !_wcsnicmp(n.c_str(), L"rpcs3", 5) && (ends(n, L".7z") || ends(n, L".zip")); }
Found check_rpcs3(const fs::path& p) {
    Found f; if (p.empty()) return f; if (const std::wstring n = p.filename().wstring(); ends(n, L".7z") || ends(n, L".zip")) {
        f.packed = f.bare = true; uint8_t b[32]; uint64_t whole = 0; if (!ends(n, L".7z")) { f.message = named(p) + " has to be unpacked first."; f.help = "Right click on it, choose Extract All, then press \"Look again\"."; return f; }
        if (!head_of(p, b, 32, whole) || memcmp(b, "7z\xBC\xAF\x27\x1C", 6)) { f.message = named(p) + " is damaged. Get it again."; return f; } uint64_t at, size; memcpy(&at, b + 12, 8); memcpy(&size, b + 20, 8);
        if (whole < 32 + at + size) { f.message = named(p) + " is not complete: " + mb(whole) + " of " + mb(32 + at + size) + " are there. Get it again."; return f; }
        if (std::string why = cannot_unpack_here ? cannot_unpack_here() : ""; !why.empty()) { f.message = named(p) + " has to be unpacked first. " + why; f.help = "Unpack it with a program for .7z files, then press \"Look again\"."; return f; }
        f.at = p; f.ok = true; f.bytes = whole; f.message = "Still packed. The setup unpacks it by itself."; return f; }
    f = check_decryption(p); if (f.ok || f.at.empty()) return f;       // else: there is rpcs3.exe, only without system software
    if (f.message.find("no PS3 system software") == f.message.npos) return f; f.ok = f.bare = true; f.help.clear(); f.message = "It decrypts the game's program, once. Nothing in it is changed."; return f;
}
static bool is_exe(const fs::path& p) { return !_wcsicmp(p.filename().c_str(), L"rpcs3.exe"); } static const char kOnce[] = "It decrypts the game's program, once. Nothing in it is changed.";
bool opened_files(const fs::path& p) { std::error_code e; return !p.empty() && (fs::is_directory(p, e) || system_file_name(p.filename().wstring())); }
Key key_of(const fs::path& rpcs3, const fs::path& pup, const Found& disc, const Found& update, bool unpack) {
    Key k; Decrypted loose, files, own; k.rpcs3 = check_rpcs3(rpcs3); const bool packed = k.rpcs3.packed, exe = k.rpcs3.ok && !packed && is_exe(k.rpcs3.at), folder = !rpcs3.empty() && !packed && !is_exe(k.rpcs3.at) && (k.rpcs3.ok || k.rpcs3.partial);
    if (folder) check_decryption(rpcs3, &loose); if (exe) check_decryption(rpcs3, &own); const Found lib = opened_files(pup) ? check_system_files(pup, &files) : Found{}; k.system = opened_files(pup) ? lib : check_system(pup); const bool ours = k.system.ok && !k.system.warning && !lib.ok;
    const bool lib_counts = lib.ok && (!lib.warning || !exe || k.rpcs3.bare || k.rpcs3.warning); bool system = false; k.programs = !update.packages.empty() || (unpack && (exe || packed));      // what is in packages only RPCS3 takes out
    for (auto* x : game_file().plain()) { if (auto i = loose.opened.find(x->file); i != loose.opened.end()) k.with.opened.insert(*i); else if (x->place_of != "system") k.programs |= !disc.open.count(x->file) && !update.open.count(x->file); else if (lib_counts) k.with.opened.insert(*files.opened.find(x->file)); else system = true; }
    if (!k.programs && !system) {                                      // everything is unlocked already
        k.how = Key::NOT_NEEDED; if (exe) k.with.rpcs3 = k.rpcs3.at; if (!folder && !exe) k.rpcs3 = {}, k.rpcs3.spare = true, k.rpcs3.message = "Not needed: the game's program is unlocked already."; if (folder) k.rpcs3.message = "The files are decrypted already."; k.rpcs3.ok = true; k.rpcs3.help.clear();
        if (!lib_counts) { const bool warn = folder && k.rpcs3.warning; k.system = {}; k.system.ok = k.system.spare = true; k.system.at = k.rpcs3.at; k.system.message = warn ? "" : folder ? "Not needed: the files are decrypted already." : "Not needed: the game takes nothing from it."; } return k; }
    if (lib_counts) k.system = lib; if (!k.rpcs3.ok) return k;
    if (!system) { k.how = packed ? Key::MAKE : Key::READY; if (exe) k.with.rpcs3 = k.rpcs3.at, k.with.firmware = own.firmware; k.rpcs3.bare = false; if (k.rpcs3.warning && exe) k.rpcs3.warning = false, k.rpcs3.help.clear(), k.rpcs3.message = kOnce; if (folder) k.system = {}, k.system.ok = k.system.spare = true, k.system.at = k.rpcs3.at, k.system.message = "Not needed: the files are decrypted already."; return k; }      // RPCS3 alone is enough
    if (k.rpcs3.bare) { k.how = k.system.ok ? Key::MAKE : Key::NO_SYSTEM; return k; }
    if (exe && k.rpcs3.warning && ours) { k.how = Key::MAKE; k.rpcs3.warning = false; k.rpcs3.help.clear(); k.rpcs3.message = kOnce; return k; }      // its own system software is one that nobody has tested, and a tested one lies here
    k.with = { own.rpcs3, own.firmware, k.with.opened, own.system }; k.how = Key::READY; k.system = {}; k.system.ok = true; k.system.version = own.system; k.system.at = own.firmware; k.system.message = "Already installed in your RPCS3" + (own.system.empty() ? std::string(".") : ", version " + own.system + ".");
    if (k.rpcs3.warning) { k.system.warning = true; k.system.message = "Your RPCS3 has version " + (own.system.empty() ? "unknown" : own.system) + ". The game is tested with " + tested_systems() + "; with this one it may not work."; k.system.help = k.rpcs3.help; k.rpcs3.warning = false; k.rpcs3.help.clear(); k.rpcs3.message = kOnce; } return k;
}
// ---- where to look
bool in_temp(const fs::path& p) { std::error_code e; std::wstring t = fs::temp_directory_path(e).wstring(), s = fs::absolute(p, e).wstring(); wchar_t b[1024]; for (std::wstring* x : { &t, &s }) { if (DWORD n = GetLongPathNameW(x->c_str(), b, 1024); n && n < 1024) *x = b; if (!x->ends_with(L'\\')) *x += L'\\'; } return !e && s.size() >= t.size() && !_wcsnicmp(s.c_str(), t.c_str(), t.size()); }
fs::path folder_above(const fs::path& home) {
    if (in_temp(home)) return {}; std::error_code e; fs::path d = fs::absolute(home, e).lexically_normal(); if (!d.has_filename()) d = d.parent_path(); std::vector<Entry> v;
    for (int i = 0; i < 3; i++) { fs::path up = d.parent_path(); if (up.empty() || up == d) return {}; if (list_folder(up, v)) return up; std::erase_if(v, [](auto& x) { return x.attributes & FILE_ATTRIBUTE_HIDDEN; }); if (v.size() != 1 || up == up.root_path()) return up; d = up; } return d.parent_path() == d ? fs::path() : d.parent_path();
}
// ---- an earlier version
static fs::path target_of(const fs::path& lnk) {
    fs::path r; std::error_code e; if (!fs::is_regular_file(lnk, e)) return r; const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED); IShellLinkW* l = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&l)))) { IPersistFile* f = nullptr; if (SUCCEEDED(l->QueryInterface(&f))) { wchar_t b[1024] = L""; if (SUCCEEDED(f->Load(lnk.c_str(), STGM_READ)) && l->GetPath(b, 1024, nullptr, SLGP_RAWPATH) == S_OK) r = b; f->Release(); } l->Release(); } if (SUCCEEDED(init)) CoUninitialize(); return r;
}
std::vector<fs::path> with_folders(const fs::path& d) {
    std::vector<fs::path> r{ d }; std::vector<Entry> v; if (d.empty() || list_folder(d, v)) return r; for (auto& x : v) if (x.folder() && !x.link() && !(x.attributes & FILE_ATTRIBUTE_HIDDEN) && r.size() < 2000) r.push_back(d / x.name); return r;
}
std::vector<fs::path> near_by(const fs::path& home) {
    std::vector<fs::path> r; const fs::path up = folder_above(home); if (up.empty()) return r; r = with_folders(up); if (up.has_relative_path()) for (auto& x : with_folders(up.parent_path())) r.push_back(x); std::error_code e; std::erase_if(r, [&](auto& x) { return fs::equivalent(x, home, e); }); return r;
}
Installed installed_before(const std::vector<fs::path>& places, const std::vector<fs::path>& shortcuts, bool only_there) {
    std::vector<fs::path> v = places; for (auto& s : shortcuts) if (fs::path t = target_of(s); !_wcsicmp(t.filename().c_str(), (program_name() + L".exe").c_str())) v.push_back(t.parent_path());
    Installed best; auto last = fs::file_time_type::min();
    for (size_t k = 0, more = 0; k < v.size() && more < 20; k++) {                  // the one that was used last: there are the player's saved games. An installation also says where a newer one was put beside it
        const fs::path d = v[k]; std::error_code e; if (d.empty() || !fs::is_regular_file(d / (program_name() + L".exe"), e)) continue; FILE* f = _wfopen((data_in(d) / "user/setup.ini").c_str(), L"rb"); if (!f) continue; char line[2048]; Installed i; while (fgets(line, sizeof line, f)) { if (char x[64]; sscanf(line, "installed = %63[^;\r\n]", x) == 1) { i.version = x; while (!i.version.empty() && i.version.back() == ' ') i.version.pop_back(); if (i.version.empty() || i.version[0] < '0' || i.version[0] > '9') i.version.clear(); }      // all of it: "1.0.0 test 1" and "1.0.0 test 2" are two versions
            if (!only_there && !strncmp(line, "moved_to = ", 11)) { std::string t = line + 11; while (!t.empty() && (unsigned char)t.back() <= ' ') t.pop_back(); const fs::path to = fs::u8path(t); if (std::find(v.begin(), v.end(), to) == v.end()) v.push_back(to), more++; } } fclose(f); if (i.version.empty()) continue;
        auto used = fs::file_time_type::min(); for (const char* n : { "build/run/log.txt", "logs/setup.txt" }) if (const auto t = fs::last_write_time(data_in(d) / n, e); !e) used = std::max(used, t); if (best.at.empty() || used > last) { i.at = d; best = i; last = used; } }
    return best;
}
// ---- our other games on this PC. What one of them has unlocked or set up is as good for this one; it is only read, and checked like everything else
std::vector<OurGame> our_games(const fs::path& home) {
    std::vector<fs::path> places; std::vector<OurGame> r; const char* only = getenv("TMX_OUR_GAMES"); if (only) places = with_folders(fs::u8path(only)); else if (getenv("TMX_LOOK_ONLY_HERE")) return r; else {
        auto known = [](REFKNOWNFOLDERID id) { PWSTR w = nullptr; fs::path p; if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &w))) p = w; CoTaskMemFree(w); return p; }; const fs::path programs = known(FOLDERID_LocalAppData); if (!programs.empty()) places = with_folders(programs / "Programs");
        for (const fs::path& d : { known(FOLDERID_Desktop), known(FOLDERID_Programs) }) { std::vector<Entry> v; if (d.empty() || list_folder(d, v)) continue; int n = 0; for (auto& x : v) if (!x.folder() && !x.away() && ends(x.name, L".lnk") && n++ < 300) if (const fs::path t = target_of(d / x.name); !t.empty()) places.push_back(t.parent_path()); }
        wchar_t d[] = L"A:\\"; const DWORD drives = GetLogicalDrives(); for (int i = 0; i < 26; i++) if (d[0] = (wchar_t)(L'A' + i); drives >> i & 1 && GetDriveTypeW(d) == DRIVE_FIXED) for (auto& x : with_folders(fs::path(d) / "Games")) places.push_back(x); for (auto& x : near_by(home)) places.push_back(x); }
    std::set<std::wstring> seen; for (auto& d : places) {
        std::error_code e; const fs::path data = data_in(d); if (d.empty() || !fs::is_regular_file(data / "user/setup.ini", e) || fs::equivalent(d, home, e) || !seen.insert(fs::weakly_canonical(d, e).wstring()).second) continue; OurGame g; g.at = d; g.data = data; g.name = utf8(d.filename()); std::vector<Entry> v; if (!list_folder(d, v)) for (auto& x : v) if (ends(x.name, L" Configuration.exe")) g.name = utf8(fs::path(x.name.substr(0, x.name.size() - 18)));
        for (const char* n : { "exe/system", "game/system" }) if (fs::is_directory(data / n, e)) g.system.push_back(data / n); if (fs::is_regular_file(data / "tools/rpcs3/rpcs3.exe", e)) g.rpcs3 = data / "tools/rpcs3/rpcs3.exe"; else if (FILE* f = _wfopen((data / "user/setup.ini").c_str(), L"rb")) { char line[2048]; while (fgets(line, sizeof line, f)) if (!strncmp(line, "decrypt = ", 10)) { std::string t = line + 10; while (!t.empty() && (unsigned char)t.back() <= ' ') t.pop_back(); if (const fs::path x = fs::u8path(t); is_exe(x) && fs::is_regular_file(x, e)) g.rpcs3 = x; } fclose(f); } r.push_back(g); }
    return r;
}
std::string from_our(const fs::path& p, const fs::path& home) { if (p.empty()) return {}; static std::map<fs::path, std::string> known; static std::mutex m; std::lock_guard l(m); const fs::path dir = p.parent_path(); if (auto i = known.find(dir); i != known.end()) return i->second; std::string r; const std::wstring a = fs::path(p).make_preferred().wstring(); for (auto& g : our_games(home)) if (std::wstring b = (g.at / "").make_preferred().wstring(); a.size() > b.size() && !_wcsnicmp(a.c_str(), b.c_str(), b.size())) r = g.name; return known[dir] = r; }
}
