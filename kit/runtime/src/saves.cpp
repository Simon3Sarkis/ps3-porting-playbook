// Saved games (cellSaveData) and the user of the console (cellUserInfo).
// A saved game is a folder user/dev_hdd0/home/00000001/savedata/NAME with PARAM.SFO and the game's files, not encrypted. An operation works on a copy in
// memory; at the end everything is written to NAME~new, then the folders change places. Whenever the PC stops, the old or the new state is complete.
#include "dialogs.h"
#include "game_file.h"
#include "launcher_channel.h"
#include <algorithm>
#include <set>

namespace tmx::rt {
using Bytes = std::vector<u8>;
// ---- whole files; also for trophies.cpp
static bool missing(DWORD e) { return e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND; }
FileState read_file(const std::wstring& name, Bytes& d) {             // a virus scanner, a backup or the like may hold a file for a moment: tried for a second. That is never the same as "not there"
    for (int i = 0;; i++) {
        HANDLE h = CreateFileW(name.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr); DWORD e = GetLastError(); if (h == INVALID_HANDLE_VALUE && missing(e)) return FileState::NOT_THERE;
        if (h != INVALID_HANDLE_VALUE) { LARGE_INTEGER n{}; DWORD k = 0; bool ok = GetFileSizeEx(h, &n) && n.QuadPart < 1 << 30; if (ok) { d.resize((size_t)n.QuadPart); ok = d.empty() || (ReadFile(h, d.data(), (DWORD)d.size(), &k, nullptr) && k == d.size()); } e = GetLastError(); CloseHandle(h); if (ok) return FileState::READ; }
        if (i == 50) { log("a file of the user folder cannot be read (Windows error %lu)", e); return FileState::HELD; } Sleep(20);
    }
}
bool write_file(const std::wstring& name, const void* data, size_t size) {   // on the disk when it returns, not only in Windows' memory
    HANDLE h = CreateFileW(name.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr); if (h == INVALID_HANDLE_VALUE) return false; DWORD k = 0; bool ok = WriteFile(h, data, (DWORD)size, &k, nullptr) && k == size && FlushFileBuffers(h); return CloseHandle(h) && ok;
}
void make_folders(const std::wstring& dir) { for (size_t i = dir.find(L'/'); i != std::wstring::npos; i = dir.find(L'/', i + 1)) if (i) CreateDirectoryW(dir.substr(0, i).c_str(), nullptr); CreateDirectoryW(dir.c_str(), nullptr); }
static bool there(const std::wstring& w) { return GetFileAttributesW(w.c_str()) != INVALID_FILE_ATTRIBUTES || !missing(GetLastError()); }

// ---- PARAM.SFO: a sorted table of names; text ends with 0, "raw" text does not
struct Param { u32 kind; Bytes data; u32 room; }; enum : u32 { RAW = 0x0004, TEXT = 0x0204, NUMBER = 0x0404 }; using Sfo = std::map<std::string, Param>;
static void put(Sfo& s, const char* key, const std::string& x, u32 room) { Bytes b(x.begin(), x.end()); if (b.size() >= room) b.resize(room - 1); b.push_back(0); s[key] = { TEXT, b, room }; }
static void put(Sfo& s, const char* key, u32 x) { Bytes b(4); memcpy(b.data(), &x, 4); s[key] = { NUMBER, b, 4 }; }
static std::string get(const Sfo& s, const char* key) { auto i = s.find(key); if (i == s.end()) return ""; auto& b = i->second.data; return std::string(b.begin(), std::find(b.begin(), b.end(), 0)); }
static u32 number(const Sfo& s, const char* key) { auto i = s.find(key); u32 x = 0; if (i != s.end() && i->second.data.size() == 4) memcpy(&x, i->second.data.data(), 4); return x; }
static Bytes pack(const Sfo& s) {
    std::string keys; Bytes data, out; std::vector<u32> t; for (auto& [k, p] : s) { t.insert(t.end(), { p.kind << 16 | (u32)keys.size(), (u32)p.data.size(), p.room, (u32)data.size() }); keys += k + '\0'; data.insert(data.end(), p.data.begin(), p.data.end()); data.resize(t.back() + p.room); }
    while (keys.size() & 3) keys += '\0'; u32 at = 20 + (u32)t.size() * 4, head[5] = { 0x46535000, 0x101, at, at + (u32)keys.size(), (u32)s.size() }; auto add = [&](const void* p, size_t n) { out.insert(out.end(), (const u8*)p, (const u8*)p + n); }; add(head, 20); add(t.data(), t.size() * 4); add(keys.data(), keys.size()); add(data.data(), data.size()); return out;
}
static bool unpack(const Bytes& d, Sfo& s) {
    auto u = [&](size_t i) { u32 x = 0; if (i + 4 <= d.size()) memcpy(&x, &d[i], 4); return x; }; s.clear(); if (d.size() < 20 || u(0) != 0x46535000 || !u(16) || u(16) > 256) return false;
    for (u32 i = 0; i < u(16); i++) { u64 e = 20 + 16 * i, k = (u64)u(8) + (u(e) & 0xFFFF), v = (u64)u(12) + u(e + 12), n = u(e + 4), room = u(e + 8); if (e + 16 > d.size() || k >= d.size() || n > room || v + room > d.size() || std::find(d.begin() + k, d.end(), 0) == d.end()) return false; s[(const char*)&d[k]] = { u(e) >> 16, Bytes(d.begin() + v, d.begin() + v + n), (u32)room }; }
    return true;
}

// ---- the folders
static const std::string kSaves = "/dev_hdd0/home/00000001/savedata/";
static const char kNameLetters[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_"; static bool good_name(const std::string& s, size_t room) { return !s.empty() && s.size() < room && s.find_first_not_of(kNameLetters) == std::string::npos; }
static bool good_file(const std::string& s) { size_t dot = s.find('.'); return good_name(s.substr(0, dot), 9) && (dot == std::string::npos || good_name(s.substr(dot + 1), 4)); }   // 8.3
static std::wstring folder(const std::string& name) { std::wstring w; if (u64 r = host_path(kSaves + name, true, w)) stop("the folder for saved games cannot be used: %llX", r); return w; }
static bool rename(const std::wstring& a, const std::wstring& b) { for (int i = 0; i < 50; i++) { if (MoveFileExW(a.c_str(), b.c_str(), MOVEFILE_WRITE_THROUGH)) return true; if (!there(a)) return false; Sleep(20); } return false; }   // a virus scanner may still look at a new file for a moment
static std::string plain(const wchar_t* w) { std::string s; for (; *w; w++) s += *w < 128 ? (char)*w : '?'; return s; }
bool save_is_link(DWORD attributes, DWORD tag) { return attributes & FILE_ATTRIBUTE_REPARSE_POINT && IsReparseTagNameSurrogate(tag); }      // a junction or symbolic link. Not every reparse point: the folders of OneDrive are such too, and they are the real ones
// Removes a folder of a saved game. What the player put there (folders, files with other names) goes to `heir` if there is one, and otherwise stays, folders at least
static bool drop(const std::wstring& dir, const std::wstring& heir = L"") {
    WIN32_FIND_DATAW self; if (const HANDLE s = FindFirstFileW(dir.c_str(), &self); s != INVALID_HANDLE_VALUE) if (FindClose(s); save_is_link(self.dwFileAttributes, self.dwReserved0)) { log("a folder of a saved game is a link: only the link goes, what lies behind it stays"); return RemoveDirectoryW(dir.c_str()); }      // a player keeps it elsewhere, perhaps in a folder that several PCs share
    for (int i = 0; there(dir); i++) {
        if (i == 50) { log("a folder of a saved game cannot be removed (Windows error %lu)", GetLastError()); return false; } if (i) Sleep(20); WIN32_FIND_DATAW d; HANDLE h = FindFirstFileW((dir + L"/*").c_str(), &d); if (h == INVALID_HANDLE_VALUE) continue; bool kept = false;
        do { std::wstring n = d.cFileName, p = dir + L"/" + n; if (n == L"." || n == L"..") continue; bool folder = d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY, ours = !folder && (good_file(plain(d.cFileName)) || n == L"PARAM.SFO" || n == L"PARAM.PFD"); bool moved = false; for (std::wstring to = heir + L"/" + n; !ours && !heir.empty() && !moved; to += L"~") { moved = MoveFileExW(p.c_str(), to.c_str(), 0); if (!moved && !there(to)) break; } if (moved) continue;
            if (folder) kept = true; else if (ours || heir.empty()) { if (d.dwFileAttributes & FILE_ATTRIBUTE_READONLY) SetFileAttributesW(p.c_str(), FILE_ATTRIBUTE_NORMAL); DeleteFileW(p.c_str()); } } while (FindNextFileW(h, &d)); FindClose(h);
        if (!RemoveDirectoryW(dir.c_str()) && kept && heir.empty()) return false;
    } return true;
}
// After a stop in the middle. NAME~old exists only while NAME~new is complete, so the new state can take over; a NAME~new alone may be half written.
// False: there is a state, but it cannot be put in its place now. Then nothing may be removed, it is the only one
static bool recover(const std::wstring& dir) {
    if (!there(dir) && there(dir + L"~old")) { bool fresh = there(dir + L"~new"); log("a saved game was being replaced when the program stopped: the %s state is used", fresh ? "new" : "old"); if (!rename(dir + (fresh ? L"~new" : L"~old"), dir)) { log("it cannot be put in place (Windows error %lu)", GetLastError()); return false; } }
    std::wstring heir = there(dir) ? dir : L""; drop(dir + L"~new", heir); drop(dir + L"~old", heir); drop(dir + L"~gone", heir); return true;
}
// Deletes a whole saved game after the player's yes, and says so if that is not possible. The folder changes its name first, which Windows refuses while a file in it is open: then nothing is lost yet.
// NAME~gone is never listed (a name has no ~); what another program keeps of it goes the next time that recover() looks at NAME
static bool delete_save(const std::string& name) {
    const std::wstring dir = folder(name), gone = dir + L"~gone"; bool ok = recover(dir); for (const wchar_t* rest : { L"~new", L"~old", L"~gone" }) ok = ok && !there(dir + rest);      // a state left over from saving would come back in its place
    if (!ok || !rename(dir, gone)) { log("saved game %s cannot be deleted (Windows error %lu), it stays as it is", name.c_str(), GetLastError()); Dialog d; d.text = "The saved game could not be deleted. Another program may be using it."; d.buttons = Buttons::OK; d.error = true; dialog_ask(d); return false; }
    if (!drop(gone) && !there(gone + L"/PARAM.SFO")) rename(gone, dir);      // a folder that the player put in there stays where it was, the saved game is gone all the same
    log("saved game %s is deleted", name.c_str()); return true;
}
struct Stored { Bytes data; u64 read = 0, written = 0, made = 0; };
struct Save {
    std::string name; std::wstring dir; bool exists = false, damaged = false, held = false, changed = false;   // held: it is there, but another program keeps it from being read
    Sfo sfo; std::map<std::string, Stored> files; u64 read = 0, written = 0, made = 0;
    explicit Save(const std::string& n, bool with_files = true) : name(n), dir(folder(n)) {
        held = !recover(dir); if (held) return; Bytes b; auto unix_time = [](FILETIME f) { u64 x = (u64)f.dwHighDateTime << 32 | f.dwLowDateTime; return x > 116444736000000000ull ? (x - 116444736000000000ull) / 10000000 : 0; };
        WIN32_FILE_ATTRIBUTE_DATA a; if (!GetFileAttributesExW(dir.c_str(), GetFileExInfoStandard, &a)) { held = there(dir); return; } FileState r = read_file(dir + L"/PARAM.SFO", b); held = r == FileState::HELD; if (r != FileState::READ) return; exists = unpack(b, sfo); damaged = !exists; read = unix_time(a.ftLastAccessTime); written = unix_time(a.ftLastWriteTime); made = unix_time(a.ftCreationTime); if (!with_files || damaged) return;
        WIN32_FIND_DATAW d; HANDLE h = FindFirstFileW((dir + L"/*").c_str(), &d); if (h == INVALID_HANDLE_VALUE) { held = true; return; }
        do { std::string f = plain(d.cFileName); if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY || f == "PARAM.SFO" || f == "PARAM.PFD" || !good_file(f)) continue;   // what Windows or the player put there does not count
            Stored s; FileState r = read_file(dir + L"/" + d.cFileName, s.data); if (r != FileState::READ) { (r == FileState::HELD ? held : damaged) = true; break; } s.read = unix_time(d.ftLastAccessTime); s.written = unix_time(d.ftLastWriteTime); s.made = unix_time(d.ftCreationTime); files[f] = std::move(s); } while (FindNextFileW(h, &d)); FindClose(h);
    }
    static std::set<std::string>& unread() { static std::set<std::string> s; return s; }   // saved games the game went on without, because they could not be read
    bool write() {
        std::wstring fresh = dir + L"~new", old = dir + L"~old"; if (!recover(dir) || there(fresh) || there(old)) { log("saved game %s: remains of an earlier one are in use, the old state stays", name.c_str()); return false; } make_folders(fresh); Bytes b = pack(sfo); bool ok = write_file(fresh + L"/PARAM.SFO", b.data(), b.size());
        for (auto& [n, f] : files) ok = ok && write_file(fresh + L"/" + std::wstring(n.begin(), n.end()), f.data.data(), f.data.size()); if (!ok) { log("saved game %s: cannot be written (Windows error %lu), the old state stays", name.c_str(), GetLastError()); drop(fresh); return false; }
        bool had = there(dir); if (had && !rename(dir, old)) { log("saved game %s: the folder is in use (Windows error %lu), the old state stays", name.c_str(), GetLastError()); drop(fresh); return false; }
        if (!rename(fresh, dir)) { log("saved game %s: cannot be put in place (Windows error %lu), the old state stays", name.c_str(), GetLastError()); if (had) rename(old, dir); drop(fresh); return false; }
        if (std::wstring k; had && (damaged || unread().count(name))) { int i = 1; do k = dir + L"~kept" + std::to_wstring(i++); while (there(k)); if (rename(old, k)) { unread().erase(name); log("saved game %s: the game has not seen the state before, it is kept as ~kept", name.c_str()); return true; } } drop(old, dir); return true;
    }
};
static std::vector<std::string> names() { std::set<std::string> v; WIN32_FIND_DATAW d; HANDLE h = FindFirstFileW((folder("") + L"/*").c_str(), &d); if (h == INVALID_HANDLE_VALUE) return {}; do if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { std::string n = plain(d.cFileName); if (n.size() > 4 && (n.ends_with("~old") || n.ends_with("~new"))) n.resize(n.size() - 4); if (good_name(n, 32)) v.insert(n); } while (FindNextFileW(h, &d)); FindClose(h); return { v.begin(), v.end() }; }

// ---- what was brought over from another place (launcher/src/bring_saves.cpp) lies beside the save as NAME~coming. It takes its place here, before the game reads anything; the own one that was there stays as NAME~kept.
// RPCS3 notes otherwise which files are secure: "*NAME" is a number, 1 or 0, ours are 16 bytes and only there when it is. Its own entries do not belong into ours
void saves_take_over() {
    WIN32_FIND_DATAW d; HANDLE h = FindFirstFileW((folder("") + L"/*~coming").c_str(), &d); if (h == INVALID_HANDLE_VALUE) return; std::vector<std::string> v; do { std::string n = plain(d.cFileName); n.resize(n.size() - 7); if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY && good_name(n, 32)) v.push_back(n); } while (FindNextFileW(h, &d)); FindClose(h);
    for (auto& n : v) {
        const std::wstring dir = folder(n), from = dir + L"~coming"; Bytes b; Sfo s; if (read_file(from + L"/PARAM.SFO", b) != FileState::READ || !unpack(b, s) || get(s, "SAVEDATA_DIRECTORY") != n) { log("saved game %s: what was brought over is not whole and stays where it is", n.c_str()); continue; }
        for (auto i = s.begin(); i != s.end();) { const bool mark = i->first[0] == '*' && i->second.kind == NUMBER; if (mark && number(s, i->first.c_str())) i->second = { RAW, Bytes(16), 16 }; else if (mark || i->first.starts_with("RPCS3_")) { i = s.erase(i); continue; } ++i; }
        b = pack(s); if (!write_file(from + L"/PARAM.SFO", b.data(), b.size()) || !recover(dir)) { log("saved game %s: what was brought over cannot be put in place", n.c_str()); continue; }
        std::wstring kept; if (there(dir)) { int i = 1; do kept = dir + L"~kept" + std::to_wstring(i++); while (there(kept)); if (!rename(dir, kept)) { log("saved game %s is in use: what was brought over waits for the next start", n.c_str()); continue; } }
        if (!rename(from, dir)) { log("saved game %s: what was brought over cannot be put in place (Windows error %lu)", n.c_str(), GetLastError()); if (!kept.empty()) rename(kept, dir); continue; } log("saved game %s was brought over%s", n.c_str(), kept.empty() ? "" : (", the one before is kept as " + plain(kept.substr(kept.rfind(L'/') + 1).c_str())).c_str());
    }
}

// ---- the talk with the game: it is called back on its own thread with { result, progress, missing KB, text of an error, the game's own }
static const u64 E_CBRESULT = 0xFFFFFFFF8002B401ull, E_ACCESS = 0xFFFFFFFF8002B402ull, E_PARAM = 0xFFFFFFFF8002B404ull, E_NOSPACE = 0xFFFFFFFF8002B405ull, E_BROKEN = 0xFFFFFFFF8002B406ull, E_FAILURE = 0xFFFFFFFF8002B407ull, E_BUSY = 0xFFFFFFFF8002B408ull; static const u32 CANCELLED = 1;
enum Result : s32 { LAST_QUIET = 2, LAST = 1, NEXT = 0, NOSPACE = -1, FAILED = -2, BROKEN = -3, NODATA = -4, INVALID = -5 };
static const char* const kKinds[] = { nullptr, nullptr, "ICON0.PNG", "ICON1.PAM", "PIC1.PNG", "SND0.AT3" };   // files with a fixed name
static u32 disk_kb() { ULARGE_INTEGER n{}; std::wstring w = folder(""); make_folders(w); if (!GetDiskFreeSpaceExW(w.c_str(), &n, nullptr, nullptr)) { log("the free space on the disk is not known (Windows error %lu)", GetLastError()); n.QuadPart = ~0ull; } return (u32)std::min<u64>(n.QuadPart >> 10, 100u << 20); }   // at most 100 GB, a size the console could have
static u32 kb(size_t n) { return (u32)((n + 1023) >> 10); }
static void put_text(u32 at, const std::string& s, u32 room) { memset(g + at, 0, room); memcpy(g + at, s.data(), std::min<size_t>(s.size(), room - 1)); }
struct Request { const char* what; bool save, automatic; std::string dir; u32 list = 0, errors = 0, buffer = 0, fixed = 0, stat = 0, file = 0, user = 0; bool away = false; };      // away: `fixed` says what stands in a list, and the player picks from it what is deleted
struct Paper { u32 at; explicit Paper(u32 size) : at(library_memory.take(size, 16)) { if (!at) stop("no memory for the structures of a saved game"); } ~Paper() { library_memory.give(at); } Paper(const Paper&) = delete; };
static const u32 SYSTEM_KB = 35;                                      // what the console's own files of a saved game take

static u64 show_error(const Request& q, u32 result_at, u64 error) {
    static std::string last; s32 r = error == E_CBRESULT ? (s32)ld32(g + result_at) : error == E_NOSPACE ? NOSPACE : error == E_BROKEN ? BROKEN : FAILED; log("%s \"%s\": %s%d, error %X", q.what, q.dir.c_str(), error == E_CBRESULT ? "the game says " : "", r, (u32)error);
    if (!q.errors) return error; std::string t = q.save ? "The game could not be saved." : q.away ? "An error occurred while deleting a saved game." : "The saved game could not be loaded."; s32 need = (s32)ld32(g + result_at + 8); u32 own = (u32)ld32(g + result_at + 12);
    if (r == NOSPACE) t += " There is not enough free space on the disk" + (need ? ": " + std::to_string(need < 0 ? -(s64)need : (s64)need) + " KB more are needed." : "."); if (r == BROKEN) t += " The data is damaged."; if (r == NODATA) t = "There is no saved game."; if (r == INVALID && own) t = string_at(own, 256);
    if (q.errors == 2 && t == last) return error; last = t; Dialog d; d.text = t; d.buttons = Buttons::OK; d.error = true; dialog_ask(d); return error;
}
// What the player deletes. The console shows a list; here one question per saved game, beginning with the one that the game wants marked, and the cursor stands on no. set: { mark: 0 the named one, 1 first, 2 last, 3 newest, 4 oldest,
// 5 a new one; its name*; how many; { name[32], list parameter[8], -[8] }*: only these; -; - }. What the game names is only looked for among the folders that are there (`v`): no name of its own ever becomes a path
static std::string day_and_time(u64 seconds) { std::tm x{}; const __time64_t t = (__time64_t)seconds; char b[32]; return _localtime64_s(&x, &t) || !strftime(b, sizeof b, "%Y-%m-%d %H:%M", &x) ? "?" : b; }
static u64 pick_to_delete(Request& q, std::vector<Save>& v, u32 set) {
    const u32 mark = (u32)ld32(g + set), named = (u32)ld32(g + set + 4), n = (u32)ld32(g + set + 8), of = (u32)ld32(g + set + 12); if (mark > 5 || n > 2048 || (n && !of) || (!mark && !named)) return E_PARAM;
    std::vector<Save*> w; for (auto& s : v) for (u32 i = 0; i < n; i++) if (string_at(of + 48 * i, 32) == s.name) { w.push_back(&s); break; }
    if (w.empty()) { Dialog d; d.text = "There is no saved game."; d.buttons = Buttons::OK; dialog_ask(d); return CANCELLED; }
    size_t first = mark == 2 ? w.size() - 1 : 0; const std::string name = mark ? "" : string_at(named, 32); for (size_t i = 0; i < w.size(); i++) if (mark == 0 ? w[i]->name == name : mark == 3 ? w[i]->written > w[first]->written : mark == 4 && w[i]->written < w[first]->written) first = i;
    for (size_t i = 0; i < w.size(); i++) {
        Save& s = *w[(first + i) % w.size()]; const std::string sub = get(s.sfo, "SUB_TITLE"); Dialog d; d.buttons = Buttons::YES_NO; d.cursor_on_no = d.can_cancel = d.destroys = true;
        d.text = "Do you want to delete \"" + get(s.sfo, "TITLE") + (sub.empty() ? "" : ", " + sub) + "\"" + (w.size() > 1 ? " (" + std::to_string(i + 1) + " of " + std::to_string(w.size()) + ")?" : "?") + "\n" + day_and_time(s.written) + "  " + s.name;      // the titles are often the same
        const Answer a = dialog_ask(d); if (a == Answer::YES) { q.dir = s.name; return OK; } if (a != Answer::NO) break;
    } return CANCELLED;
}
static u64 choose(Ppu& c, Request& q, const Paper& result) {          // the game picks a folder by name from what is there
    if (!q.list || !q.fixed) return E_PARAM; u32 kind = (u32)ld32(g + q.list), up = (u32)ld32(g + q.list + 4), prefix = (u32)ld32(g + q.list + 8), room = (u32)ld32(g + q.buffer), to = (u32)ld32(g + q.buffer + 36); if (kind > 1 || up > 1 || !prefix) return E_PARAM;
    std::vector<Save> v; std::string p = string_at(prefix, 256) + "|"; if (q.away && p == "*|") p = game_file().title_id + "|";      // to delete, a lone * means only what belongs to this game
    for (auto& n : names()) for (size_t i = 0, e; (e = p.find('|', i)) != std::string::npos; i = e + 1) if (e > i && n.starts_with(p.substr(i, e - i))) { Save s(n, false); if (s.exists) v.push_back(std::move(s)); break; }   // several beginnings are separated by |
    std::stable_sort(v.begin(), v.end(), [&](const Save& a, const Save& b) { const Save &x = up ? a : b, &y = up ? b : a; return kind ? get(x.sfo, "SUB_TITLE") < get(y.sfo, "SUB_TITLE") : x.written < y.written; });
    u32 n = std::min((u32)v.size(), room); if (n && !to) return E_PARAM; for (u32 i = 0; i < n; i++) { memset(g + to + 48 * i, 0, 48); put_text(to + 48 * i, v[i].name, 32); put_text(to + 48 * i + 32, get(v[i].sfo, "SAVEDATA_LIST_PARAM"), 8); }
    Paper in(76), out(24); memset(g + in.at, 0, 76); memset(g + out.at, 0, 24); if (q.away) st32(g + out.at, 1); st32(g + in.at, v.size()); st32(g + in.at + 4, n); st32(g + in.at + 8, to); guest_call(c, q.fixed, { result.at, in.at, out.at }); s32 r = (s32)ld32(g + result.at); if (r < INVALID || r > LAST) return E_PARAM; if (r < 0) return E_CBRESULT;
    if (q.away) return r == LAST ? CANCELLED | 1ull << 32 : pick_to_delete(q, v, out.at);
    if (r == LAST && q.automatic) return CANCELLED | 1ull << 32;      // a quiet list: the game wanted to know what is there and nothing more
    u32 name = (u32)ld32(g + out.at), option = (u32)ld32(g + out.at + 8); q.dir = name ? string_at(name, 32) : ""; if (!good_name(q.dir, 32) || option > 1) return E_PARAM; if (r == LAST) return CANCELLED | 1ull << 32;
    if (option == 0 && !q.automatic) { Dialog d; d.buttons = Buttons::YES_NO; d.can_cancel = true; d.text = q.save ? "Do you want to save the game?" : "Do you want to load the saved game?"; d.repeats_ok = true; if (dialog_ask(d) != Answer::YES) return CANCELLED; } return OK;
}
static u64 talk(Ppu& c, Request& q, const Paper& result, u32& dialog) {
    if (!q.buffer || ((!q.stat || !q.file) && !(q.automatic && q.list))) return E_PARAM; u32 room = (u32)ld32(g + q.buffer + 4), size = (u32)ld32(g + q.buffer + 32), to = (u32)ld32(g + q.buffer + 36), dirs = q.automatic && !q.list ? 0 : (u32)ld32(g + q.buffer); if ((u64)room * 56 > size || (u64)dirs * 48 > size || (size && !to)) return E_PARAM;
    auto call = [&](u32 f, std::initializer_list<u64> a) { memset(g + result.at, 0, 16); guest_call(c, f, a); return (s32)ld32(g + result.at); };
    if (!q.automatic) { memset(g + result.at, 0, 16); u64 r = choose(c, q, result); if (r >> 32 == 1) return OK; if (r) return r; Dialog d; d.text = q.save ? "Saving. Please do not switch off the system." : "Loading."; d.bars = { q.dir }; dialog = dialog_open(d); } else { if (q.list) { memset(g + result.at, 0, 16); u64 r = choose(c, q, result); if (r >> 32 == 1) return OK; if (r) return r; if (!q.stat || !q.file) return E_PARAM; } if (!good_name(q.dir, 32)) return E_PARAM; }
    Save s(q.dir); if (s.held) { log("saved game %s is in use by another program", q.dir.c_str()); Save::unread().insert(q.dir); return E_ACCESS; } if (s.damaged) { log("saved game %s is damaged", q.dir.c_str()); if (!q.save) return E_BROKEN; s.sfo.clear(); s.files.clear(); s.exists = false; }   // for the game it is a new one; the damaged one is kept beside it
    // how things stand
    Paper get_(1704), set(12); u32 a = get_.at, n = 0; st32(g + a, disk_kb()); st32(g + a + 4, !s.exists); put_text(a + 32, q.dir, 32); u32 total = 0;
    if (s.exists) {
        st64(g + a + 8, s.read); st64(g + a + 16, s.written); st64(g + a + 24, s.made); put_text(a + 64, get(s.sfo, "TITLE"), 128); put_text(a + 192, get(s.sfo, "SUB_TITLE"), 128); put_text(a + 320, get(s.sfo, "DETAIL"), 1024); st32(g + a + 1344, number(s.sfo, "ATTRIBUTE")); put_text(a + 1352, get(s.sfo, "SAVEDATA_LIST_PARAM"), 8);
        for (auto& [name, f] : s.files) { total += kb(f.data.size()); if (n == room) continue; u32 e = to + 56 * n++, kind = s.sfo.count("*" + name) ? 0 : 1; for (u32 k = 2; k < 6; k++) if (name == kKinds[k]) kind = k; memset(g + e, 0, 56); st32(g + e, kind); st64(g + e + 8, f.data.size()); st64(g + e + 16, f.read); st64(g + e + 24, f.written); st64(g + e + 32, f.made); put_text(e + 40, name, 13); }
        st32(g + a + 1620, total + SYSTEM_KB); }
    st32(g + a + 1624, SYSTEM_KB); st32(g + a + 1628, s.files.size()); st32(g + a + 1632, n); st32(g + a + 1636, to);
    s32 r = call(q.stat, { result.at, a, set.at }); if (r < INVALID || r > LAST) return E_PARAM; if (r < 0) return E_CBRESULT;
    u32 param = (u32)ld32(g + set.at), again = (u32)ld32(g + set.at + 4) & ~0x10000u, sign = (u32)ld32(g + set.at + 8); if (again > 3 || (!param && (again > 1 || (q.save && !s.exists)))) return E_PARAM;
    if (again > 1) { s.sfo.clear(); s.files.clear(); s.changed = true; }
    if (param) {
        std::string list = string_at(param + 1288, 8); if (list.size() > 7 || (!list.empty() && !good_name(list, 8)) || ld32(g + param + 1280) > 1) return E_PARAM; Sfo& x = s.sfo; x["ACCOUNT_ID"] = { RAW, Bytes(16, '0'), 16 }; put(x, "ATTRIBUTE", (u32)ld32(g + param + 1280)); put(x, "CATEGORY", "SD", 4); put(x, "TITLE", string_at(param, 128), 128); put(x, "SUB_TITLE", string_at(param + 128, 128), 128);
        put(x, "DETAIL", string_at(param + 256, 1024), 1024); put(x, "SAVEDATA_DIRECTORY", q.dir, 64); put(x, "SAVEDATA_LIST_PARAM", list, 8); put(x, "PARENTAL_LEVEL", 0u); if (!x.count("PARAMS")) x["PARAMS"] = { RAW, Bytes(1024), 1024 }; if (!x.count("PARAMS2")) x["PARAMS2"] = { RAW, Bytes(12), 12 }; s.changed = true; }
    if (sign && ld32(g + sign + 8)) notice(string_at((u32)ld32(g + sign + 8), 64));
    // file after file, until the game says that it was the last
    Paper done(68), job(48); u32 j = job.at, percent = 0;
    while (r == NEXT) {
        r = call(q.file, { result.at, done.at, j }); if (r < INVALID || r > LAST_QUIET) return E_PARAM; if (r < 0) return E_CBRESULT; if (dialog) dialog_progress(dialog, 0, percent += (u32)ld32(g + result.at + 4)); if (r) break;
        u32 op = (u32)ld32(g + j), kind = (u32)ld32(g + j + 8), name_at = (u32)ld32(g + j + 28), offset = (u32)ld32(g + j + 32), n = (u32)ld32(g + j + 36), space = (u32)ld32(g + j + 40), data = (u32)ld32(g + j + 44), moved = 0; if (op > 3 || kind > 5 || (kind < 2 && !name_at)) return E_PARAM;
        std::string name = kind < 2 ? string_at(name_at, 13) : kKinds[kind]; if (!good_file(name) || name == "PARAM.SFO" || name == "PARAM.PFD") return E_PARAM; if (op != 2 && (n > space || (n && !data))) return E_PARAM;
        auto f = s.files.find(name); if (op == 0 || op == 2) if (f == s.files.end()) { log("saved game %s has no %s", q.dir.c_str(), name.c_str()); return E_FAILURE; }
        if (op == 0) { Bytes& b = f->second.data; if (offset >= b.size() && n) return E_FAILURE; moved = (u32)std::min<size_t>(n, b.size() - std::min<size_t>(offset, b.size())); memcpy(g + data, b.data() + offset, moved); }
        else if (op == 2) { s.files.erase(f); s.sfo.erase("*" + name); s.changed = true; }
        else { if ((u64)offset + n > 1u << 30) return E_PARAM; Bytes& b = s.files[name].data; if (op == 1 || b.size() < offset + n) b.resize(offset + n); memcpy(b.data() + offset, g + data, n); moved = n; s.changed = true;
            if (kind == 0) { static std::set<std::string> told; if (told.insert(name).second) log("%s is marked secure: stored as it is, without the console's encryption", name.c_str()); s.sfo["*" + name] = { RAW, Bytes(g + j + 12, g + j + 28), 16 }; } else s.sfo.erase("*" + name); }   // the mark, so that the list tells the kind again
        log("saved game %s: %s %s, %X bytes at %X", q.dir.c_str(), op == 0 ? "read" : op == 2 ? "delete" : "write", name.c_str(), moved, offset); memset(g + done.at, 0, 68); st32(g + done.at, moved);
    }
    if (s.changed) { u64 need = SYSTEM_KB; for (auto& x : s.files) need += kb(x.second.data.size()); if (disk_kb() < need) { st32(g + result.at + 8, (u32)(s32)(disk_kb() - (s64)need)); return E_NOSPACE; } if (!s.write()) return E_ACCESS; log("saved game %s is written", q.dir.c_str()); }
    if (dialog) { dialog_close(dialog); dialog = 0; if (r == LAST) { Dialog d; d.buttons = Buttons::OK; d.text = q.save ? "The game is saved." : "The saved game is loaded."; dialog_ask(d); } } return OK;
}
static std::atomic<bool> working;                                     // one operation at a time
bool saves_running() { return working; }
static u64 start(Ppu& c, Request q) {
    if (working.exchange(true)) return E_BUSY; Paper result(20); st32(g + result.at + 16, q.user); u32 dialog = 0; u64 r = talk(c, q, result, dialog); if (dialog) dialog_close(dialog); if (r > CANCELLED) show_error(q, result.at, r); if (!q.save && r == OK) channel::save_loaded(); working = false; return r;
}
#define DIR(i) (A(i) ? string_at(A(i), 33) : "")
LIB(cellSaveDataAutoLoad2) { return start(c, { "load", false, true, DIR(1), 0, A(2), A(3), 0, A(4), A(5), A(7) }); }   // (version, folder*, errors, buffer*, stat, file, container, the game's own)
LIB(cellSaveDataAutoSave2) { return start(c, { "save", true, true, DIR(1), 0, A(2), A(3), 0, A(4), A(5), A(7) }); }
LIB(cellSaveDataAutoLoad) { return start(c, { "load", false, true, DIR(1), 0, A(2), A(3), 0, A(4), A(5), 0 }); }      // the older forms end with the container: nothing of the game's own is handed through
LIB(cellSaveDataAutoSave) { return start(c, { "save", true, true, DIR(1), 0, A(2), A(3), 0, A(4), A(5), 0 }); }
LIB(cellSaveDataFixedLoad2) { return start(c, { "load", false, false, "", A(1), 1, A(2), A(3), A(4), A(5), A(7) }); }   // (version, list*, buffer*, fixed, stat, file, container, the game's own): errors are always shown
LIB(cellSaveDataFixedSave2) { return start(c, { "save", true, false, "", A(1), 1, A(2), A(3), A(4), A(5), A(7) }); }
// The quiet forms with a list: the game picks the folder itself, and nobody is asked. (version, errors, list*, buffer*, fixed, stat, file, container; on the stack: the game's own), and with a user as the second value
static u32 on_stack(const Ppu& c, u32 k) { return (u32)ld64(g + (u32)c.r[1] + 0x70 + 8 * k); }      // the values behind the eighth
LIB(cellSaveDataListAutoLoad) { return start(c, { "load", false, true, "", A(2), A(1), A(3), A(4), A(5), A(6), on_stack(c, 0) }); }
LIB(cellSaveDataListAutoSave) { return start(c, { "save", true, true, "", A(2), A(1), A(3), A(4), A(5), A(6), on_stack(c, 0) }); }
LIB(cellSaveDataUserListAutoLoad) { return start(c, { "load", false, true, "", A(3), A(2), A(4), A(5), A(6), A(7), on_stack(c, 1) }); }      // (version, user, errors, list*, buffer*, fixed, stat, file; container, the game's own)
LIB(cellSaveDataUserListAutoSave) { return start(c, { "save", true, true, "", A(3), A(2), A(4), A(5), A(6), A(7), on_stack(c, 1) }); }
LIB(cellSaveDataDelete2) {  // the console lists what can be deleted; here one question per saved game, and nobody is asked twice
    if (working.exchange(true)) return E_BUSY; u64 r = CANCELLED;
    for (auto& n : names()) { Save s(n, false); Dialog d; d.buttons = Buttons::YES_NO; d.cursor_on_no = d.can_cancel = d.destroys = true; d.text = "Delete the saved game \"" + get(s.sfo, "TITLE") + "\" (" + n + ")?"; Answer a = dialog_ask(d); if (a == Answer::CANCEL) break; if (a == Answer::YES && delete_save(n)) r = OK; }
    working = false; return r;
}
LIB(cellSaveDataUserListDelete) {  // (user, list*, buffer*, list function, done function, container, the game's own): the player picks one, and it is deleted. The console shows its list again afterwards; here one deletion ends the call
    if (working.exchange(true)) return E_BUSY; const u32 done = A(4); Request q{ "delete", false, false, "", A(1), 1, A(2), A(3) }; q.user = A(6); q.away = true;      // read before the game's functions use the registers
    Paper result(20); memset(g + result.at, 0, 20); st32(g + result.at + 16, q.user); u64 r = q.buffer ? choose(c, q, result) : E_PARAM;
    if (r >> 32 == 1) r = OK;                                         // the game leaves it at the list
    else if (r == OK) {
        u32 size = SYSTEM_KB; { Save s(q.dir); for (auto& x : s.files) size += kb(x.second.data.size()); }      // as a game hears it when it loads
        if (!delete_save(q.dir)) r = E_ACCESS;
        else if (done) {                                              // ({ as above }*, { result, folder[32], KB, KB free, 64 }*)
            Paper get_(108); memset(g + get_.at, 0, 108); put_text(get_.at + 4, q.dir, 32); st32(g + get_.at + 36, size); st32(g + get_.at + 40, disk_kb()); memset(g + result.at, 0, 16); guest_call(c, done, { result.at, get_.at });
            const s32 x = (s32)ld32(g + result.at); if (x < INVALID || x > LAST_QUIET) r = E_PARAM; else if (x < 0) r = E_CBRESULT; }
    }
    if (r > CANCELLED && r != E_ACCESS) show_error(q, result.at, r);      // a deletion that failed was already told
    working = false; return r;
}

// ---- cellUserInfo: one user, number 1
static const u64 USER_BUSY = 0xFFFFFFFF8002C301ull, USER_PARAM = 0xFFFFFFFF8002C303ull; static const u32 NO_USER = 0x8002C304;
LIB(cellUserInfoGetList) { if (!A(0) && (A(1) || !A(2))) return USER_PARAM; if (A(0)) st32(m + A(0), 1); if (A(1)) { memset(m + A(1), 0, 64); st32(m + A(1), 1); } if (A(2)) st32(m + A(2), 1); return OK; }
LIB(cellUserInfoGetStat) { if (A(0) > 1) return (u64)(s64)(s32)NO_USER; if (A(1)) { st32(m + A(1), 1); put_text(A(1) + 4, "Player", 64); } return OK; }      // (number, 0 = who is signed in; { number, name[64] }*)
LIB(cellUserInfoSelectUser_SetList) {  // ({ title*, cursor, count, users*, 0 }, callback, container, the game's own): the callback gets result and { number, name[64] }
    static std::atomic<u32> open; static u32 chosen; u32 s = A(0), f = A(1), user = A(3); if (!s || !f) return USER_PARAM; u32 n = std::min((u32)ld32(m + s + 8), 16u), list = (u32)ld32(m + s + 12); bool known = false; for (u32 i = 0; list && i < n; i++) known |= ld32(m + list + 4 * i) == 1;
    if (open && dialog_is_open(open)) return USER_BUSY; if (!chosen) chosen = library_memory.take(68, 16); memset(m + chosen, 0, 68);
    if (!known) { at_check_callback([f, user](Ppu& c) { guest_call(c, f, { (u64)(s64)(s32)NO_USER, chosen, user }); }); return OK; }
    Dialog d; d.text = (ld32(m + s) ? string_at((u32)ld32(m + s), 256) : "Select a user.") + " Player"; d.buttons = Buttons::OK; d.can_cancel = true;
    open = dialog_open(d, [f, user](Ppu& c, Answer a, const std::u16string&) { bool yes = a != Answer::CANCEL; if (yes) { st32(g + chosen, 1); put_text(chosen + 4, "Player", 64); } guest_call(c, f, { yes ? 0ull : 1ull, chosen, user }); }); return OK;
}
}
