// Files. The console's folders are these host folders:
//   /dev_bdvd                       game/disc       (read only)
//   /dev_hdd0/game/TITLE_ID         game/update     (read only; if the game has one)
//   /app_home                       the folder of the program that runs: on the disc, or in the update if that brings the program
//   everything the game writes      user/dev_hdd0/..., user/dev_hdd1/...
// A file in user/ hides the one with the same name in game/, so the originals are never changed.
#include "tape.h"
#include "rt.h"
#include "tricks.h"
#include "game.h"
#include <algorithm>
#include <set>
#include <span>

namespace tmx::rt {
Paths paths; static const std::string& game_folder() { static const std::string f = folder_of_game(); return f; }
std::vector<std::string> shader_folders() { std::vector<std::string> v{ paths.disc, paths.update }; if (game_file().extra.there()) { const char* u = getenv("TMX_USER"); v.push_back((u && *u ? std::string(u) : paths.user) + folder_of_game()); } return v; }      // the search runs before the paths are set, so the variable is asked
static std::wstring wide(const std::string& s) { int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0); std::wstring w(n, 0); MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n); return w; }
static std::string narrow(const wchar_t* w) { int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr); std::string s(n - 1, 0); WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), n, nullptr, nullptr); return s; }
static bool starts(const std::string& s, const std::string& p) { return s.size() >= p.size() && !_strnicmp(s.c_str(), p.c_str(), p.size()) && (s.size() == p.size() || s[p.size()] == '/'); }
static std::string app_home() { const std::string& s = program_now().start; return s.substr(0, s.rfind('/')); }        // `start` of game.txt without the name. That a console does the same for a disc is concluded, not looked up
// one spelling for a guest path: no empty or dot parts, never above the root
static bool clean(const std::string& in, std::string& out) {
    std::vector<std::string> v; size_t i = 0; if (in.empty() || in[0] != '/') return false;
    while (i < in.size()) { size_t e = in.find('/', i); if (e == std::string::npos) e = in.size(); std::string p = in.substr(i, e - i); i = e + 1; if (p.empty() || p == ".") continue; if (p == "..") { if (v.empty()) return false; v.pop_back(); continue; } if (p.find_first_of("\\:*?\"<>|") != std::string::npos || p.back() == '.' || p.back() == ' ') return false; v.push_back(p); }
    out.clear(); for (auto& p : v) out += "/" + p; if (starts(out, "/app_home")) out = app_home() + out.substr(9); return true;
}
static bool exists(const std::wstring& w) { return GetFileAttributesW(w.c_str()) != INVALID_FILE_ATTRIBUTES; }
// A file that was cut for a disk that takes none above 4 GB: NAME.66600, NAME.66601 and so on lie there, and NAME does not. For the game it is NAME. Only for reading. This way of naming the pieces is that of tools for copying discs (read on a copy)
static std::wstring piece(const std::wstring& w, u32 k) { return w + L"." + std::to_wstring(66600 + k); }
static bool attributes(const std::wstring& w, WIN32_FILE_ATTRIBUTE_DATA& a) {      // like Windows' own, also for a cut file: the size is that of all pieces
    if (GetFileAttributesExW(w.c_str(), GetFileExInfoStandard, &a)) return true; DWORD e = GetLastError(); if (e != ERROR_FILE_NOT_FOUND || !GetFileAttributesExW(piece(w, 0).c_str(), GetFileExInfoStandard, &a) || a.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { SetLastError(e); return false; }
    u64 n = 0; WIN32_FILE_ATTRIBUTE_DATA x = a; for (u32 k = 0;;) { n += (u64)x.nFileSizeHigh << 32 | x.nFileSizeLow; if (!GetFileAttributesExW(piece(w, ++k).c_str(), GetFileExInfoStandard, &x)) break; } a.nFileSizeHigh = (DWORD)(n >> 32); a.nFileSizeLow = (DWORD)n; return true;
}
struct Places { std::string own, original; };                         // where it may be: written by the game, and in the copy of the disc or update
// TMX_CACHE=FOLDER, for tests: the console's temporary drive (/dev_hdd1) lies there instead of in the player's folder, so that hundreds of runs do not write the same 700 MB again. Runs beside each other never share one: each takes the first of 1, 2, 3 .. that is free and holds it by an open file until it ends
static const std::string& temporary_drive() {
#ifdef _WIN32
    static const std::string place = [] { const char* e = getenv("TMX_CACHE"); if (e && *e) for (int i = 1; i <= 8; i++) { const std::string p = std::string(e) + "/" + std::to_string(i); CreateDirectoryA(e, nullptr); CreateDirectoryA(p.c_str(), nullptr); if (CreateFileA((p + "/in use").c_str(), GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS, FILE_FLAG_DELETE_ON_CLOSE, nullptr) != INVALID_HANDLE_VALUE) { log("the temporary drive of the console: %s", p.c_str()); return p; } } return paths.user; }(); return place;
#else
    return paths.user;                                                 // not on Linux yet
#endif
}
static bool places(const std::string& guest, Places& p) {
    std::string s; if (!clean(guest, s)) return false; p = {};
    if (starts(s, "/dev_bdvd")) p.original = paths.disc + s.substr(9); else if (starts(s, "/dev_hdd0") || starts(s, "/dev_hdd1")) { p.own = (tricks::moved(s) ? paths.user + "/extras" : starts(s, "/dev_hdd1") ? temporary_drive() : paths.user) + s; if (game_file().has_update && starts(s, game_folder())) p.original = paths.update + s.substr(game_folder().size()); }
    else if (starts(s, "/dev_flash") && s.size() > 11) { for (auto& d : game_file().data) if (d.place_of == "system" && s.substr(11) == d.from) { p.original = d.file; return true; } return false; }      // of the console's system software only what game.txt names as [data]
    else return false; return true;
}
static void make_parents(const std::wstring& w) { for (size_t i = w.find(L'/'); i != std::wstring::npos; i = w.find(L'/', i + 1)) if (i) CreateDirectoryW(w.substr(0, i).c_str(), nullptr); }
u64 host_path(const std::string& guest, bool to_write, std::wstring& out) {
    Places p; if (!places(guest, p)) return ENOENT_; if (to_write && p.own.empty()) return EROFS_; std::wstring own = wide(p.own), original = wide(p.original);
    if (!p.own.empty() && (to_write || exists(own) || p.original.empty())) out = own; else out = original; if (!to_write && game.file) game.file(guest, out); return OK;
}
static u64 from_windows(DWORD e) {
    switch (e) {
    case ERROR_FILE_NOT_FOUND: case ERROR_PATH_NOT_FOUND: case ERROR_INVALID_NAME: return ENOENT_; case ERROR_ALREADY_EXISTS: case ERROR_FILE_EXISTS: return EEXIST_; case ERROR_DIR_NOT_EMPTY: return ENOTEMPTY_;
    case ERROR_ACCESS_DENIED: case ERROR_SHARING_VIOLATION: return EACCES_; case ERROR_DISK_FULL: case ERROR_HANDLE_DISK_FULL: return ENOSPC_; case ERROR_DIRECTORY: return ENOTDIR_; case ERROR_NOACCESS: return EFAULT_; } return EIO_;
}

// ---- open files
struct Entry { std::string name; WIN32_FILE_ATTRIBUTE_DATA a; };
// Known damage of copies of the disc. A bad place on the disc costs 16 bytes, and one is enough for a level that never finishes loading: the game's zlib gives up, and the game waits for ever. `right` was found out and proven:
// what the bytes unpack to is also elsewhere in the same file, the checksum of the packed block is right again, and zlib packs it to exactly the bytes the block has everywhere else. Only what is damaged in exactly this way is mended.
// The game has the list (GameFunctions::damage)
struct File { SRWLOCK lock = SRWLOCK_INIT; HANDLE h = INVALID_HANDLE_VALUE; u64 at = 0; bool append = false, disc = false, folder = false, write = false; std::vector<Entry> list; size_t next = 0; std::string path; const Damage* damage = nullptr; std::shared_ptr<const FileView> view; struct More { HANDLE h; u64 from; }; std::vector<More> more; File() = default; File(const File&) = delete; ~File() { if (h != INVALID_HANDLE_VALUE) CloseHandle(h); for (auto& x : more) CloseHandle(x.h); } };   // closed when the last transfer has ended. more: the further pieces of a cut file, and where each begins
static SRWLOCK files_lock = SRWLOCK_INIT; static std::map<u32, std::shared_ptr<File>> files;
static std::shared_ptr<File> find(u32 fd) { AcquireSRWLockShared(&files_lock); auto i = files.find(fd); auto f = i == files.end() ? nullptr : i->second; ReleaseSRWLockShared(&files_lock); return f; }
static u32 add(std::shared_ptr<File> f) { AcquireSRWLockExclusive(&files_lock); u32 fd = 3; while (files.count(fd)) fd++; files[fd] = std::move(f); ReleaseSRWLockExclusive(&files_lock); return fd; }
static u64 file_size(HANDLE h) { LARGE_INTEGER n{}; GetFileSizeEx(h, &n); return (u64)n.QuadPart; }
static u64 own_size(const File& f) { return f.more.empty() ? file_size(f.h) : f.more.back().from + file_size(f.more.back().h); }
static u64 file_size(const File& f) { return f.view ? f.view->size() : own_size(f); }
static u64 transfer(File& f, bool write, u8* data, u64 size, u64 at, u64& done); static u64 transfer_own(File& f, bool write, u8* data, u64 size, u64 at, u64& done);
// The game's own part may show it a file of the disc with changes (GameFunctions::view). It is asked once for each, and nothing is written: the player's file stays as it is
static FileView::Read reader_of(File& f) { return [&f](u64 at, void* to, u64 bytes) { u64 n = 0; return transfer_own(f, false, (u8*)to, bytes, at, n) == OK ? n : 0; }; }
static std::shared_ptr<const FileView> view_of(const std::string& guest, File& f) {
    static SRWLOCK l = SRWLOCK_INIT; static std::map<std::string, std::shared_ptr<const FileView>> all; std::string s; if (!game.view || !f.disc || !clean(guest, s)) return nullptr;
    AcquireSRWLockExclusive(&l); auto i = all.find(s); if (i == all.end()) i = all.emplace(s, game.view(s, own_size(f), reader_of(f))).first; auto v = i->second; ReleaseSRWLockExclusive(&l); return v;
}
static u64 open_file(const std::string& name, u32 flags, u32& fd) {
    bool write = flags & 3, create = flags & 0100, only_new = flags & 0200, cut = flags & 01000; std::wstring w; Places p; if (!places(name, p)) { log("open %s: no such place", name.c_str()); return ENOENT_; }
    if (write || create) {
        if (p.own.empty()) return EROFS_; w = wide(p.own); std::wstring o = wide(p.original); bool have = exists(w), there = have || (!p.original.empty() && exists(o)); if (!there && !create) return ENOENT_; if (there && create && only_new) return EEXIST_;
        make_parents(w); if (!have && there && !cut && !CopyFileW(o.c_str(), w.c_str(), TRUE)) return from_windows(GetLastError());  // changing an original: work on a copy
    } else if (u64 r = host_path(name, false, w)) return r;
    DWORD a = GetFileAttributesW(w.c_str()); if (a != INVALID_FILE_ATTRIBUTES && a & FILE_ATTRIBUTE_DIRECTORY) return EISDIR_;
    HANDLE h = CreateFileW(w.c_str(), write ? (flags & 3) == 1 ? GENERIC_WRITE : GENERIC_READ | GENERIC_WRITE : GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, cut && write ? CREATE_ALWAYS : create ? OPEN_ALWAYS : OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    std::vector<File::More> more; if (h == INVALID_HANDLE_VALUE && !write && !create && GetLastError() == ERROR_FILE_NOT_FOUND) { auto part = [&](u32 k) { return CreateFileW(piece(w, k).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr); };
        h = part(0); if (h != INVALID_HANDLE_VALUE) { u64 from = file_size(h); for (HANDLE x; (x = part((u32)more.size() + 1)) != INVALID_HANDLE_VALUE; from += file_size(x)) more.push_back({ x, from }); log("%s lies there in %zu pieces", name.c_str(), more.size() + 1); } else SetLastError(ERROR_FILE_NOT_FOUND); }
    if (h == INVALID_HANDLE_VALUE) { DWORD e = GetLastError(); static std::set<std::string> told; static SRWLOCK l = SRWLOCK_INIT; AcquireSRWLockExclusive(&l); if (told.insert(name).second) log("open %s: not there (%lu)", name.c_str(), e); ReleaseSRWLockExclusive(&l); return from_windows(e); }
    auto f = std::make_shared<File>(); f->h = h; f->more = std::move(more); f->append = flags & 02000; f->write = write; f->disc = p.own.empty(); f->path = name;
    if (!write) for (auto& d : std::span(game.damage, game.damage_count)) if (name == d.file) { u8 b[16]; u64 n; if (transfer(*f, false, b, 16, d.at, n) == OK && n == 16 && !memcmp(b, d.wrong, 16)) { f->damage = &d; log("%s: 16 bytes at %llX are damaged in this copy of the disc, the right ones are known and used", name.c_str(), d.at); } }
    if (!write) f->view = view_of(name, *f);
    fd = add(f); if (!write) tape_file(name.c_str()); log("open %s as %u%s", name.c_str(), fd, write ? " for writing" : ""); return OK;
}
// TMX_READS_TELL=FILE (tests): each read of the game: milliseconds, file, place, bytes, where to. Says whether a game loads all the time, and whether it loads the same again
static void reads_tell(const File& f, u64 at, u64 bytes, const u8* to) {
    static FILE* const out = [] { const char* e = getenv("TMX_READS_TELL"); return e && *e ? fopen(e, "wb") : nullptr; }(); if (!out) return;
    static SRWLOCK l = SRWLOCK_INIT; AcquireSRWLockExclusive(&l); fprintf(out, "%.1f\t%s\t%llX\t%llX\t%X\n", (double)micros() / 1000, f.path.c_str(), (unsigned long long)at, (unsigned long long)bytes, (u32)(to - g)); static u32 n; if (!(++n & 63)) fflush(out); ReleaseSRWLockExclusive(&l);
}
static u64 transfer_own(File& f, bool write, u8* data, u64 size, u64 at, u64& done) {
    done = 0; while (done < size) {
        OVERLAPPED o{}; u64 x = at + done, y = x, most = 64 << 20; HANDLE h = f.h; for (auto& p : f.more) { if (x < p.from) { most = std::min(most, p.from - x); break; } h = p.h; y = x - p.from; } o.Offset = (DWORD)y; o.OffsetHigh = (DWORD)(y >> 32); DWORD n = 0, k = (DWORD)std::min<u64>(size - done, most);
        if (!(write ? WriteFile(h, data + done, k, &n, &o) : ReadFile(h, data + done, k, &n, &o))) { DWORD e = GetLastError(); if (e == ERROR_HANDLE_EOF) break; log("%s %s at %llX, %llX bytes to %X: Windows error %lu", write ? "write" : "read", f.path.c_str(), x, size, (u32)(data - g), e); return from_windows(e); }
        done += n; if (n < k) break; }
    if (f.damage && !write) for (u64 x = std::max(at, f.damage->at); x < std::min(at + done, f.damage->at + 16); x++) data[x - at] = f.damage->right[x - f.damage->at];
    return OK;
}
static u64 transfer(File& f, bool write, u8* data, u64 size, u64 at, u64& done) {
    if (f.view && !write) { const u64 all = f.view->size(), want = at < all ? std::min(size, all - at) : 0; done = want ? f.view->read(reader_of(f), at, data, want) : 0; if (done < want) { log("read %s at %llX, %llX bytes: only %llX came", f.path.c_str(), at, want, done); return EIO_; } }
    else if (const u64 r = transfer_own(f, write, data, size, at, done)) return r;
    if (!write) reads_tell(f, at, done, data); return OK;
}
static u64 file_move(u32 fd, bool write, u32 at, u64 size, u32 out) {
    auto f = find(fd); if (!f || f->folder) return EBADF_; if (write && !f->write) return EBADF_; AcquireSRWLockExclusive(&f->lock); if (write && f->append) f->at = file_size(f->h); u64 n, r = transfer(*f, write, g + at, size, f->at, n); f->at += n; ReleaseSRWLockExclusive(&f->lock); if (out) st64(g + out, n); return r;
}
static u64 file_close(u32 fd, bool folder) { std::shared_ptr<File> f; AcquireSRWLockExclusive(&files_lock); auto i = files.find(fd); bool ok = i != files.end() && i->second->folder == folder; if (ok) { f = i->second; files.erase(i); } ReleaseSRWLockExclusive(&files_lock); return ok ? OK : EBADF_; }
static u64 file_seek(u32 fd, s64 by, u32 from, u32 out) { auto f = find(fd); if (!f || f->folder) return EBADF_; if (from > 2) return EINVAL_; AcquireSRWLockExclusive(&f->lock); s64 x = by + (from == 1 ? (s64)f->at : from == 2 ? (s64)file_size(*f) : 0); if (x >= 0) { f->at = (u64)x; if (out) st64(g + out, f->at); } ReleaseSRWLockExclusive(&f->lock); return x < 0 ? EINVAL_ : OK; }

// ---- { mode, user, group, three times, size, block size }, 52 bytes without gaps
static void put_stat(u32 at, const WIN32_FILE_ATTRIBUTE_DATA& a, bool disc) {
    bool d = a.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY; auto time = [](FILETIME f) { return (((u64)f.dwHighDateTime << 32 | f.dwLowDateTime) - 116444736000000000ull) / 10000000; };
    st32(g + at, (d ? 0040000 : 0100000) | (disc ? 0555 : d ? 0777 : 0666)); st32(g + at + 4, 0); st32(g + at + 8, 0); st64(g + at + 12, time(a.ftLastAccessTime)); st64(g + at + 20, time(a.ftLastWriteTime)); st64(g + at + 28, time(a.ftLastWriteTime)); st64(g + at + 36, d ? 0 : (u64)a.nFileSizeHigh << 32 | a.nFileSizeLow); st64(g + at + 44, disc ? 2048 : 4096);
}
static u64 stat_path(const std::string& name, u32 at) { std::wstring w; if (u64 r = host_path(name, false, w)) return r; WIN32_FILE_ATTRIBUTE_DATA a; if (!attributes(w, a)) return from_windows(GetLastError()); std::string s; clean(name, s); const bool disc = starts(s, "/dev_bdvd"); if (u32 fd; disc && game.view && !(a.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && !open_file(name, 0, fd)) { const u64 n = file_size(*find(fd)); file_close(fd, false); a.nFileSizeHigh = (DWORD)(n >> 32); a.nFileSizeLow = (DWORD)n; } put_stat(at, a, disc); return OK; }
static u64 stat_file(u32 fd, u32 at) { auto f = find(fd); if (!f) return EBADF_; if (f->folder) return stat_path(f->path, at); BY_HANDLE_FILE_INFORMATION i; if (!GetFileInformationByHandle(f->h, &i)) return from_windows(GetLastError()); WIN32_FILE_ATTRIBUTE_DATA a{ i.dwFileAttributes, i.ftCreationTime, i.ftLastAccessTime, i.ftLastWriteTime, i.nFileSizeHigh, i.nFileSizeLow }; if (u64 n = f->more.empty() && !f->view ? 0 : file_size(*f)) { a.nFileSizeHigh = (DWORD)(n >> 32); a.nFileSizeLow = (DWORD)n; } put_stat(at, a, f->disc); return OK; }

// ---- folders: what the game wrote and the originals together
static u64 open_folder(const std::string& name, u32& fd) {
    Places p; if (!places(name, p)) return ENOENT_; auto f = std::make_shared<File>(); f->folder = true; f->path = name; f->disc = p.own.empty(); std::set<std::string> seen; bool any = false;
    for (auto& dir : { p.own, p.original }) if (!dir.empty()) {
        DWORD a = GetFileAttributesW(wide(dir).c_str()); if (a == INVALID_FILE_ATTRIBUTES) continue; if (!(a & FILE_ATTRIBUTE_DIRECTORY)) return ENOTDIR_; any = true;
        WIN32_FIND_DATAW d; HANDLE h = FindFirstFileW((wide(dir) + L"/*").c_str(), &d); if (h == INVALID_HANDLE_VALUE) continue;
        do { std::string n = narrow(d.cFileName), k = n; for (char& x : k) x = (char)tolower((u8)x); if (n.size() < 256 && seen.insert(k).second) f->list.push_back({ n, { d.dwFileAttributes, d.ftCreationTime, d.ftLastAccessTime, d.ftLastWriteTime, d.nFileSizeHigh, d.nFileSizeLow } }); } while (FindNextFileW(h, &d)); FindClose(h); }
    for (size_t i = 0; i < f->list.size(); i++) if (std::string n = f->list[i].name; n.ends_with(".66600") && !(f->list[i].a.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {      // the pieces of a cut file are shown as that file
        n.resize(n.size() - 6); std::string low = n; for (char& x : low) x = (char)tolower((u8)x); if (!seen.insert(low).second) continue; std::wstring w; WIN32_FILE_ATTRIBUTE_DATA a; if (host_path(name + "/" + n, false, w) || !attributes(w, a)) continue; f->list[i] = { n, a };
        for (u32 k = 1;; k++) { auto x = std::find_if(f->list.begin(), f->list.end(), [&](const Entry& e) { return !_stricmp(e.name.c_str(), (n + "." + std::to_string(66600 + k)).c_str()); }); if (x == f->list.end()) break; if ((size_t)(x - f->list.begin()) < i) i--; f->list.erase(x); } }
    if (!any) return ENOENT_; fd = add(f); return OK;
}
static void put_name(u32 at, const Entry& e) { g[at] = e.a.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY ? 1 : 2; g[at + 1] = (u8)e.name.size(); memset(g + at + 2, 0, 256); memcpy(g + at + 2, e.name.data(), e.name.size()); }
static u64 read_folder(u32 fd, u32 at, u32 out) { auto f = find(fd); if (!f || !f->folder) return EBADF_; AcquireSRWLockExclusive(&f->lock); bool more = f->next < f->list.size(); if (more) put_name(at, f->list[f->next++]); ReleaseSRWLockExclusive(&f->lock); st64(g + out, more ? 258 : 0); return OK; }

static u64 make_folder(const std::string& name) { std::wstring w, o; if (u64 r = host_path(name, true, w)) return r; host_path(name, false, o); if (exists(o)) return EEXIST_; size_t s = name.find_last_of('/', name.find_last_not_of('/')); std::wstring up; if (s && (host_path(name.substr(0, s), false, up) || !exists(up)) && std::count(name.begin(), name.end(), '/') > 2) return ENOENT_; make_parents(w); return CreateDirectoryW(w.c_str(), nullptr) ? OK : from_windows(GetLastError()); }
static u64 remove_path(const std::string& name, bool folder) { std::wstring w; if (u64 r = host_path(name, true, w)) return r; if (!exists(w)) { std::wstring o; host_path(name, false, o); if (!exists(o)) return ENOENT_; log("the game wants to delete %s, which is one of the originals: refused", name.c_str()); return EACCES_; } return (folder ? RemoveDirectoryW(w.c_str()) : DeleteFileW(w.c_str())) ? OK : from_windows(GetLastError()); }
static u64 set_size(HANDLE h, u64 n) { FILE_END_OF_FILE_INFO i; i.EndOfFile.QuadPart = (LONGLONG)n; return SetFileInformationByHandle(h, FileEndOfFileInfo, &i, sizeof i) ? OK : from_windows(GetLastError()); }
static u64 cut_file(u32 fd, u64 n) { auto f = find(fd); if (!f || !f->write) return EBADF_; return set_size(f->h, n); }

#define NAME string_at(A(0))
#define BOTH(number, name, library) static u64 do_##name(Ppu& c, u8* m); SYS(number, name) { return do_##name(c, m); } LIB(library) { return do_##name(c, m); } static u64 do_##name([[maybe_unused]] Ppu& c, [[maybe_unused]] u8* m)
BOTH(801, fs_open, cellFsOpen) { u32 fd; u64 r = open_file(NAME, A(1), fd); st32(m + A(2), r ? ~0u : fd); return r; }
BOTH(802, fs_read, cellFsRead) { return file_move(A(0), false, A(1), A64(2), A(3)); }
BOTH(803, fs_write, cellFsWrite) { return file_move(A(0), true, A(1), A64(2), A(3)); }
BOTH(804, fs_close, cellFsClose) { return file_close(A(0), false); }
BOTH(805, fs_opendir, cellFsOpendir) { u32 fd; u64 r = open_folder(NAME, fd); if (!r) st32(m + A(1), fd); return r; }
BOTH(806, fs_readdir, cellFsReaddir) { return read_folder(A(0), A(1), A(2)); }
BOTH(807, fs_closedir, cellFsClosedir) { return file_close(A(0), true); }
BOTH(808, fs_stat, cellFsStat) { return stat_path(NAME, A(1)); }
BOTH(809, fs_fstat, cellFsFstat) { return stat_file(A(0), A(1)); }
BOTH(811, fs_mkdir, cellFsMkdir) { return make_folder(NAME); }
BOTH(812, fs_rename, cellFsRename) { std::wstring a, b, o; if (u64 r = host_path(NAME, true, a)) return r; if (u64 r = host_path(string_at(A(1)), true, b)) return r; host_path(string_at(A(1)), false, o); if (exists(o)) return EEXIST_; make_parents(b); return MoveFileExW(a.c_str(), b.c_str(), 0) ? OK : from_windows(GetLastError()); }
BOTH(813, fs_rmdir, cellFsRmdir) { return remove_path(NAME, true); }
BOTH(814, fs_unlink, cellFsUnlink) { return remove_path(NAME, false); }
BOTH(818, fs_lseek, cellFsLseek) { return file_seek(A(0), (s64)A64(1), A(2), A(3)); }
BOTH(820, fs_fsync, cellFsFsync) { auto f = find(A(0)); if (!f) return EBADF_; if (f->write) FlushFileBuffers(f->h); return OK; }
BOTH(831, fs_truncate, cellFsTruncate) { u32 fd; if (u64 r = open_file(NAME, 2, fd)) return r; u64 r = cut_file(fd, A64(1)); file_close(fd, false); return r; }
BOTH(832, fs_ftruncate, cellFsFtruncate) { return cut_file(A(0), A64(1)); }
BOTH(834, fs_chmod, cellFsChmod) { std::wstring w; if (u64 r = host_path(NAME, false, w)) return r; return exists(w) ? OK : ENOENT_; }  // rights are not kept
// Encrypted game files: some are plain already in the player's copy, the others were decrypted beforehand (game.txt, [data]; made with RPCS3 from the player's own file)
static std::string plain_of(const std::string& n) {                    // where the decrypted one lies; one that game.txt does not know: where it would be
    std::string s; const bool disc = starts(n, "/dev_bdvd"); if (clean(n, s)) for (auto& d : game_file().data) if (starts(s, (d.place_of == "disc" ? "/dev_bdvd/" : game_folder() + "/") + d.from)) return d.file; return "exe/sdat/" + std::string(disc ? "disc" : "update") + n.substr(n.find_last_of('/')) + ".unedat";
}
LIB(cellFsSdataOpen) {
    std::string n = NAME; u32 fd = 0; u64 r = open_file(n, 0, fd); if (r) { st32(m + A(2), ~0u); return r; } char head[4]{}; u64 k; { auto f = find(fd); r = transfer(*f, false, (u8*)head, 4, 0, k); }
    if (!r && !memcmp(head, "NPD", 4)) { file_close(fd, false); std::string plain = plain_of(n); HANDLE h = CreateFileA(plain.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        if (h == INVALID_HANDLE_VALUE) stop("%s is encrypted and %s is missing", n.c_str(), plain.c_str()); auto f = std::make_shared<File>(); f->h = h; f->disc = true; f->path = n; fd = add(f); }
    st32(m + A(2), fd); return r;
}
SYS(815, fs_utime) {  // (path, { last access, last change } in seconds since 1970)
    std::wstring w; if (u64 r = host_path(NAME, true, w)) return r; if (!exists(w)) { host_path(NAME, false, w); return exists(w) ? EACCES_ : ENOENT_; } auto time = [&](u32 at) { u64 t = ld64(m + at) * 10000000 + 116444736000000000ull; return FILETIME{ (DWORD)t, (DWORD)(t >> 32) }; }; FILETIME a = time(A(1)), b = time(A(1) + 8);
    HANDLE h = CreateFileW(w.c_str(), FILE_WRITE_ATTRIBUTES, 7, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr); if (h == INVALID_HANDLE_VALUE) return from_windows(GetLastError()); bool ok = SetFileTime(h, nullptr, &a, &b); DWORD e = GetLastError(); CloseHandle(h); return ok ? OK : from_windows(e);
}
LIB(cellFsReadWithOffset) { auto f = find(A(0)); if (!f || f->folder) return EBADF_; u64 n, r = transfer(*f, false, g + A(2), A64(3), A64(1), n); if (A(4)) st64(m + A(4), n); return r; }
LIB(cellFsWriteWithOffset) { auto f = find(A(0)); if (!f || !f->write) return EBADF_; u64 n, r = transfer(*f, true, g + A(2), A64(3), A64(1), n); if (A(4)) st64(m + A(4), n); return r; }
LIB(cellFsFGetBlockSize) { auto f = find(A(0)); if (!f) return EBADF_; st64(m + A(1), f->disc ? 2048 : 512); st64(m + A(2), f->disc ? 2048 : 4096); return OK; }
LIB(cellFsGetBlockSize) { std::wstring w; if (u64 r = host_path(NAME, false, w)) return r; WIN32_FILE_ATTRIBUTE_DATA a; std::string s; clean(NAME, s); const bool disc = starts(s, "/dev_bdvd"); while (s.size() > 1 && s.back() == '/') s.pop_back(); if (s != "/dev_hdd0" && s != "/dev_hdd1" && !attributes(w, a)) return from_windows(GetLastError());      // the drives themselves are always there, on the first start too
     if (A(1)) st64(m + A(1), disc ? 2048 : 512); if (A(2)) st64(m + A(2), disc ? 2048 : 4096); return OK; }      // (path, bytes of a sector*, bytes of a block*); the block is the one of cellFsStat
LIB(cellFsGetFreeSize) { ULARGE_INTEGER n{}; CreateDirectoryW(wide(paths.user).c_str(), nullptr); GetDiskFreeSpaceExW(wide(paths.user).c_str(), &n, nullptr, nullptr); u64 k = std::min<u64>(n.QuadPart, 100ull << 30); st32(m + A(1), 4096); st64(m + A(2), k / 4096); return OK; }  // at most 100 GB, a size the console could have
LIB(cellFsGetDirectoryEntries) {
    auto f = find(A(0)); if (!f || !f->folder) return EBADF_; u32 n = 0; AcquireSRWLockExclusive(&f->lock); for (; (n + 1) * 312 <= A(2) && f->next < f->list.size(); n++) { const Entry& e = f->list[f->next++]; put_stat(A(1) + n * 312, e.a, f->disc); put_name(A(1) + n * 312 + 52, e); } ReleaseSRWLockExclusive(&f->lock); st32(m + A(3), n); return OK;
}

// ---- reading and writing in the background: one worker, which also calls the game back { file, offset, address, size, the game's own }
struct Job { u32 aio, id, callback; bool write; }; static SRWLOCK jobs_lock = SRWLOCK_INIT; static CONDITION_VARIABLE jobs_there = CONDITION_VARIABLE_INIT; static std::deque<Job> jobs; static u32 job_ids; static bool worker;
static void run_jobs(Thread& t) {
    for (;;) {
        AcquireSRWLockExclusive(&jobs_lock); t.doing = "file work"; while (jobs.empty()) SleepConditionVariableSRW(&jobs_there, &jobs_lock, INFINITE, 0); t.doing = nullptr; Job j = jobs.front(); jobs.pop_front(); ReleaseSRWLockExclusive(&jobs_lock);
        auto f = find((u32)ld32(g + j.aio)); u64 n = 0, r = EBADF_; if (f && !f->folder && (!j.write || f->write)) r = transfer(*f, j.write, g + (u32)ld32(g + j.aio + 16), ld64(g + j.aio + 24), ld64(g + j.aio + 8), n); guest_call(t.cpu, j.callback, { j.aio, r, j.id, n });
    }
}
LIB(cellFsAioInit) { AcquireSRWLockExclusive(&jobs_lock); bool start = !worker; worker = true; ReleaseSRWLockExclusive(&jobs_lock); if (start) { Thread* t = thread_create("file worker", 0, 0, 1000, 0x10000, false, run_jobs); if (!t) return ENOMEM_; thread_start(t); } return OK; }
LIB(cellFsAioFinish) { return OK; }
static u64 add_job(Ppu& c, u8* m, bool write) { if (!worker) return EINVAL_; AcquireSRWLockExclusive(&jobs_lock); u32 id = ++job_ids; st32(m + A(1), id); jobs.push_back({ A(0), id, A(2), write }); ReleaseSRWLockExclusive(&jobs_lock); WakeConditionVariable(&jobs_there); return OK; }
LIB(cellFsAioRead) { return add_job(c, m, false); }
LIB(cellFsAioWrite) { return add_job(c, m, true); }
LIB(cellFsAioCancel) { Job j{}; bool got = false; AcquireSRWLockExclusive(&jobs_lock); for (auto i = jobs.begin(); i != jobs.end(); ++i) if (i->id == A(0)) { j = *i; jobs.erase(i); got = true; break; } ReleaseSRWLockExclusive(&jobs_lock); if (!got) return EINVAL_; guest_call(c, j.callback, { j.aio, ECANCELED_, j.id, 0 }); return OK; }
}
