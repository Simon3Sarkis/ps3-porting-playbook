// Files. Names come with either slash; capital letters do not matter, as on Windows: a name that is not there as written is looked for in the folder's list
#include "host.h"
#include <algorithm>
#include <climits>
#include <map>
#include <mutex>
#include <unordered_map>
#include <vector>
#include <dirent.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
using namespace tmx::host;
namespace {
struct File : Handle { int fd; bool folder = false; std::string path; File(int f, const char* p) : Handle('F'), fd(f), path(p) {} ~File() { if (fd >= 0) close(fd); } };
struct Mapping : Handle { int fd; size_t size; Mapping(int f, size_t n) : Handle('M'), fd(f), size(n) {} ~Mapping() { close(fd); } };
struct Search : Handle { std::string folder, pattern; std::vector<std::string> names; size_t next = 0; Search() : Handle('S') {} };
struct Folder { timespec changed; std::unordered_map<std::string, std::string> names; };
std::mutex folders_lock; std::map<std::string, Folder> folders;
std::string low(const std::string& s) { std::string r = s; for (char& c : r) if (c >= 'A' && c <= 'Z') c += 32; return r; }
bool in_folder(const std::string& folder, const std::string& name, std::string& real) {
    std::string d = folder.empty() ? "." : folder; struct stat s; if (stat(d.c_str(), &s) || !S_ISDIR(s.st_mode)) return false; std::lock_guard l(folders_lock); auto& f = folders[d];
    if (f.changed.tv_sec != s.st_mtim.tv_sec || f.changed.tv_nsec != s.st_mtim.tv_nsec || f.names.empty()) { f.names.clear(); f.changed = s.st_mtim; if (DIR* x = opendir(d.c_str())) { while (dirent* e = readdir(x)) f.names.emplace(low(e->d_name), e->d_name); closedir(x); } }
    auto i = f.names.find(low(name)); if (i == f.names.end()) return false; real = i->second; return true;
}
FILETIME time_of(const timespec& t) { long long n = t.tv_sec * 10000000ll + t.tv_nsec / 100 + 116444736000000000ll; return { (DWORD)n, (DWORD)(n >> 32) }; }
timespec time_from(const FILETIME& f) { long long n = (long long)((unsigned long long)f.dwHighDateTime << 32 | f.dwLowDateTime) - 116444736000000000ll; return { (time_t)(n / 10000000), (long)(n % 10000000 * 100) }; }
DWORD kind_of(const struct stat& s) { DWORD a = S_ISDIR(s.st_mode) ? FILE_ATTRIBUTE_DIRECTORY : 0; if (!(s.st_mode & 0222)) a |= FILE_ATTRIBUTE_READONLY; return a ? a : FILE_ATTRIBUTE_NORMAL; }
template <class T> void fill(T& d, const struct stat& s) { d.dwFileAttributes = kind_of(s); d.ftCreationTime = time_of(s.st_ctim.tv_sec < s.st_mtim.tv_sec ? s.st_ctim : s.st_mtim); d.ftLastAccessTime = time_of(s.st_atim); d.ftLastWriteTime = time_of(s.st_mtim); unsigned long long n = S_ISDIR(s.st_mode) ? 0 : (unsigned long long)s.st_size; d.nFileSizeHigh = (DWORD)(n >> 32); d.nFileSizeLow = (DWORD)n; }
bool match(const char* p, const char* s) { if (!*p) return !*s; if (*p == '*') { for (;; s++) { if (match(p + 1, s)) return true; if (!*s) return false; } } return *s && (*p == '?' || (*p | 32) == (*s | 32)) && match(p + 1, s + 1); }
bool matches(const std::string& p, const std::string& s) { return p == "*" || p == "*.*" || match(p.c_str(), s.c_str()); }
struct Path { std::string p; Path(LPCWSTR w) : p(real_path(utf8(w))) {} Path(LPCSTR a) : p(real_path(a)) {} operator const char*() const { return p.c_str(); } };
}
DWORD tmx::host::error_of(int e) { switch (e) { case 0: return 0; case ENOENT: return ERROR_FILE_NOT_FOUND; case ENOTDIR: return ERROR_PATH_NOT_FOUND; case EACCES: case EPERM: case EISDIR: return ERROR_ACCESS_DENIED; case EROFS: return ERROR_WRITE_PROTECT; case EEXIST: return ERROR_ALREADY_EXISTS; case ENOTEMPTY: return ERROR_DIR_NOT_EMPTY; case ENOSPC: case EDQUOT: return ERROR_DISK_FULL; case EMFILE: case ENFILE: return ERROR_TOO_MANY_OPEN_FILES; case ENOMEM: return ERROR_NOT_ENOUGH_MEMORY; case EBADF: return ERROR_INVALID_HANDLE; case ENAMETOOLONG: return ERROR_FILENAME_EXCED_RANGE; case EINVAL: return ERROR_INVALID_PARAMETER; case ETIMEDOUT: return ERROR_TIMEOUT; } return 0x20000000u | (DWORD)e; }
std::string tmx::host::real_path(const std::string& windows) {
    std::string p = windows; std::replace(p.begin(), p.end(), '\\', '/'); if (p.rfind("//?/", 0) == 0) p.erase(0, 4); while (p.size() > 1 && p.back() == '/') p.pop_back(); if (p.empty() || !access(p.c_str(), F_OK)) return p;
    std::string done; size_t i = 0; if (p[0] == '/') { done = "/"; i = 1; }
    while (i <= p.size()) { size_t j = p.find('/', i); if (j == std::string::npos) j = p.size(); std::string part = p.substr(i, j - i), real; if (part.empty() || part == ".") { i = j + 1; continue; } std::string next = done + (done.empty() || done.back() == '/' ? "" : "/") + part;
        if (access(next.c_str(), F_OK)) { if (part != ".." && in_folder(done, part, real)) next = done + (done.empty() || done.back() == '/' ? "" : "/") + real; else return next + (j < p.size() ? p.substr(j) : ""); } done = next; i = j + 1; }
    return done;
}
static HANDLE open_file(const Path& p, DWORD access, DWORD share, DWORD how, DWORD flags) {
    bool read = access & (GENERIC_READ | 1), write = access & (GENERIC_WRITE | 2), append = access & FILE_APPEND_DATA && !write; int f = (write || append) ? (read ? O_RDWR : O_WRONLY) : O_RDONLY; if (append) f |= O_APPEND; f |= O_CLOEXEC; struct stat s; bool there = !stat(p, &s), was = there;
    switch (how) { case CREATE_NEW: f |= O_CREAT | O_EXCL; break; case CREATE_ALWAYS: f |= O_CREAT | O_TRUNC; break; case OPEN_ALWAYS: f |= O_CREAT; break; case TRUNCATE_EXISTING: f |= O_TRUNC; break; }
    if (there && S_ISDIR(s.st_mode)) { if (!(flags & FILE_FLAG_BACKUP_SEMANTICS)) { fail(ERROR_ACCESS_DENIED); return INVALID_HANDLE_VALUE; } f = O_RDONLY | O_DIRECTORY | O_CLOEXEC; }
    int fd = open(p, f, 0644); if (fd < 0) { int e = errno; DWORD n = error_of(e); if (e == ENOENT) { size_t k = p.p.rfind('/'); if (k != std::string::npos && k && ::access(p.p.substr(0, k).c_str(), F_OK)) n = ERROR_PATH_NOT_FOUND; } if (e == EEXIST) n = ERROR_FILE_EXISTS; fail(n); return INVALID_HANDLE_VALUE; }
    if (flags & FILE_FLAG_SEQUENTIAL_SCAN) posix_fadvise(fd, 0, 0, POSIX_FADV_SEQUENTIAL); auto* h = new File(fd, p); h->folder = there && S_ISDIR(s.st_mode); (void)share; SetLastError(was && (how == CREATE_ALWAYS || how == OPEN_ALWAYS) ? ERROR_ALREADY_EXISTS : 0); return h;
}
HANDLE CreateFileW(LPCWSTR p, DWORD access, DWORD share, SECURITY_ATTRIBUTES*, DWORD how, DWORD flags, HANDLE) { return open_file(p, access, share, how, flags); }
HANDLE CreateFileA(LPCSTR p, DWORD access, DWORD share, SECURITY_ATTRIBUTES*, DWORD how, DWORD flags, HANDLE) { return open_file(p, access, share, how, flags); }
static File* file(HANDLE h) { Handle* o = of(h); return o && o->kind == 'F' ? (File*)o : nullptr; }
BOOL ReadFile(HANDLE h, LPVOID to, DWORD n, DWORD* done, OVERLAPPED* o) {
    File* f = file(h); if (done) *done = 0; if (!f) return fail(ERROR_INVALID_HANDLE); DWORD k = 0; off_t at = o ? (off_t)((unsigned long long)o->OffsetHigh << 32 | o->Offset) : 0;
    while (k < n) { ssize_t r = o ? pread(f->fd, (char*)to + k, n - k, at + k) : read(f->fd, (char*)to + k, n - k); if (r < 0) { if (errno == EINTR) continue; if (done) *done = k; return fail(error_of(errno)); } if (!r) break; k += (DWORD)r; }
    if (done) *done = k; if (o && n && !k) return fail(ERROR_HANDLE_EOF); return TRUE;
}
BOOL WriteFile(HANDLE h, LPCVOID from, DWORD n, DWORD* done, OVERLAPPED* o) {
    File* f = file(h); if (done) *done = 0; if (!f) return fail(ERROR_INVALID_HANDLE); DWORD k = 0; off_t at = o ? (off_t)((unsigned long long)o->OffsetHigh << 32 | o->Offset) : 0;
    while (k < n) { ssize_t r = o ? pwrite(f->fd, (const char*)from + k, n - k, at + k) : write(f->fd, (const char*)from + k, n - k); if (r < 0) { if (errno == EINTR) continue; if (done) *done = k; return fail(error_of(errno)); } k += (DWORD)r; }
    if (done) *done = k; return TRUE;
}
BOOL FlushFileBuffers(HANDLE h) { File* f = file(h); return f && !fdatasync(f->fd) ? TRUE : fail(f ? error_of(errno) : ERROR_INVALID_HANDLE); }
BOOL GetFileSizeEx(HANDLE h, LARGE_INTEGER* n) { File* f = file(h); struct stat s; if (!f || fstat(f->fd, &s)) return fail(ERROR_INVALID_HANDLE); n->QuadPart = s.st_size; return TRUE; }
BOOL SetFilePointerEx(HANDLE h, LARGE_INTEGER to, LARGE_INTEGER* now, DWORD from) { File* f = file(h); if (!f) return fail(ERROR_INVALID_HANDLE); off_t r = lseek(f->fd, to.QuadPart, from == FILE_BEGIN ? SEEK_SET : from == FILE_CURRENT ? SEEK_CUR : SEEK_END); if (r < 0) return fail(error_of(errno)); if (now) now->QuadPart = r; return TRUE; }
BOOL SetEndOfFile(HANDLE h) { File* f = file(h); if (!f) return fail(ERROR_INVALID_HANDLE); return ftruncate(f->fd, lseek(f->fd, 0, SEEK_CUR)) ? fail(error_of(errno)) : TRUE; }
BOOL SetFileTime(HANDLE h, const FILETIME*, const FILETIME* read, const FILETIME* written) { File* f = file(h); if (!f) return fail(ERROR_INVALID_HANDLE); timespec t[2] = { { 0, UTIME_OMIT }, { 0, UTIME_OMIT } }; if (read) t[0] = time_from(*read); if (written) t[1] = time_from(*written); return futimens(f->fd, t) ? fail(error_of(errno)) : TRUE; }
BOOL GetFileTime(HANDLE h, FILETIME* made, FILETIME* read, FILETIME* written) { File* f = file(h); struct stat s; if (!f || fstat(f->fd, &s)) return fail(ERROR_INVALID_HANDLE); if (made) *made = time_of(s.st_mtim); if (read) *read = time_of(s.st_atim); if (written) *written = time_of(s.st_mtim); return TRUE; }
BOOL GetFileInformationByHandle(HANDLE h, BY_HANDLE_FILE_INFORMATION* i) { File* f = file(h); struct stat s; if (!f || fstat(f->fd, &s)) return fail(ERROR_INVALID_HANDLE); fill(*i, s); i->dwVolumeSerialNumber = (DWORD)s.st_dev; i->nNumberOfLinks = (DWORD)s.st_nlink; i->nFileIndexHigh = (DWORD)(s.st_ino >> 32); i->nFileIndexLow = (DWORD)s.st_ino; return TRUE; }
BOOL SetFileInformationByHandle(HANDLE h, FILE_INFO_BY_HANDLE_CLASS c, LPVOID p, DWORD) { File* f = file(h); if (!f || c != FileEndOfFileInfo) return fail(ERROR_INVALID_PARAMETER); return ftruncate(f->fd, ((FILE_END_OF_FILE_INFO*)p)->EndOfFile.QuadPart) ? fail(error_of(errno)) : TRUE; }
static DWORD attributes(const Path& p) { struct stat s; if (stat(p, &s)) { fail(error_of(errno)); return INVALID_FILE_ATTRIBUTES; } return kind_of(s); }
DWORD GetFileAttributesW(LPCWSTR w) { DWORD a = attributes(w); struct stat s; if (a != INVALID_FILE_ATTRIBUTES && !lstat(Path(w), &s) && S_ISLNK(s.st_mode)) a |= FILE_ATTRIBUTE_REPARSE_POINT; return a; }
DWORD GetFileAttributesA(LPCSTR p) { return attributes(p); }
BOOL SetFileAttributesW(LPCWSTR w, DWORD a) { Path p(w); struct stat s; if (stat(p, &s)) return fail(error_of(errno)); mode_t m = a & FILE_ATTRIBUTE_READONLY && !S_ISDIR(s.st_mode) ? s.st_mode & ~0222u : s.st_mode | 0200u; return chmod(p, m & 07777) ? fail(error_of(errno)) : TRUE; }
BOOL GetFileAttributesExW(LPCWSTR w, GET_FILEEX_INFO_LEVELS, LPVOID to) { Path p(w); struct stat s; if (stat(p, &s)) return fail(error_of(errno)); fill(*(WIN32_FILE_ATTRIBUTE_DATA*)to, s); return TRUE; }
BOOL FindNextFileW(HANDLE h, WIN32_FIND_DATAW* d) {
    auto* s = (Search*)of(h); if (!s || s->kind != 'S') return fail(ERROR_INVALID_HANDLE); while (s->next < s->names.size()) { std::string& n = s->names[s->next++]; struct stat x; if (stat((s->folder + "/" + n).c_str(), &x)) continue; *d = {}; fill(*d, x); if (struct stat l; !lstat((s->folder + "/" + n).c_str(), &l) && S_ISLNK(l.st_mode)) d->dwFileAttributes |= FILE_ATTRIBUTE_REPARSE_POINT, d->dwReserved0 = 0xA000000Cu;      /* a link: who deletes must not empty what lies behind it */ wcsncpy_s(d->cFileName, wide(n).c_str(), _TRUNCATE); return TRUE; } return fail(ERROR_NO_MORE_FILES);
}
HANDLE FindFirstFileW(LPCWSTR w, WIN32_FIND_DATAW* d) {
    std::string p = utf8(w); std::replace(p.begin(), p.end(), '\\', '/'); size_t k = p.rfind('/'); std::string folder = k == std::string::npos ? "." : k ? p.substr(0, k) : "/", pattern = k == std::string::npos ? p : p.substr(k + 1); folder = real_path(folder); DIR* x = opendir(folder.c_str()); if (!x) { fail(ERROR_PATH_NOT_FOUND); return INVALID_HANDLE_VALUE; }
    auto* s = new Search; s->folder = folder; while (dirent* e = readdir(x)) if (matches(pattern, e->d_name)) s->names.push_back(e->d_name); closedir(x); std::sort(s->names.begin(), s->names.end(), [](auto& a, auto& b) { std::string x = low(a), y = low(b); return x != y ? x < y : a < b; });   // in order without regard to capitals, as NTFS gives them
    if (!FindNextFileW(s, d)) { delete s; fail(ERROR_FILE_NOT_FOUND); return INVALID_HANDLE_VALUE; } return s;
}
BOOL FindClose(HANDLE h) { return CloseHandle(h); }
static BOOL result(int r) { return r ? fail(error_of(errno)) : TRUE; }
static BOOL make_folder(const Path& p) { if (!mkdir(p, 0755)) return TRUE; if (errno == ENOENT) return fail(ERROR_PATH_NOT_FOUND); return fail(error_of(errno)); }
BOOL CreateDirectoryW(LPCWSTR p, SECURITY_ATTRIBUTES*) { return make_folder(p); }
BOOL CreateDirectoryA(LPCSTR p, SECURITY_ATTRIBUTES*) { return make_folder(p); }
BOOL RemoveDirectoryW(LPCWSTR w) { Path p(w); struct stat s; return result(!lstat(p, &s) && S_ISLNK(s.st_mode) ? unlink(p) : rmdir(p)); }
BOOL DeleteFileW(LPCWSTR p) { return result(unlink(Path(p))); }
BOOL DeleteFileA(LPCSTR p) { return result(unlink(Path(p))); }
static BOOL move(const Path& a, const Path& b, DWORD flags) { if (!(flags & MOVEFILE_REPLACE_EXISTING) && !access(b, F_OK) && strcmp(a, b)) return fail(ERROR_ALREADY_EXISTS); auto settle = [](const char* p) { int d = open(p, O_RDONLY | O_DIRECTORY | O_CLOEXEC); if (d >= 0) { fsync(d); close(d); } };
    if (flags & MOVEFILE_WRITE_THROUGH) settle(a);                    // a folder (a saved game): the names in it are on the disk before it takes the place of the old one
    if (!rename(a, b)) { if (flags & MOVEFILE_WRITE_THROUGH) { size_t k = b.p.rfind('/'); int d = open(k == std::string::npos ? "." : k ? b.p.substr(0, k).c_str() : "/", O_RDONLY | O_DIRECTORY | O_CLOEXEC); if (d >= 0) { fsync(d); close(d); } } return TRUE; } return fail(error_of(errno)); }
BOOL MoveFileExW(LPCWSTR a, LPCWSTR b, DWORD f) { return move(a, b, f); }
BOOL MoveFileExA(LPCSTR a, LPCSTR b, DWORD f) { return move(a, b, f); }
BOOL MoveFileA(LPCSTR a, LPCSTR b) { return move(a, b, 0); }
BOOL CopyFileW(LPCWSTR a, LPCWSTR b, BOOL not_over) {
    int x = open(Path(a), O_RDONLY | O_CLOEXEC); if (x < 0) return fail(error_of(errno)); struct stat s; fstat(x, &s); int y = open(Path(b), O_WRONLY | O_CREAT | O_CLOEXEC | (not_over ? O_EXCL : O_TRUNC), 0644); if (y < 0) { int e = errno; close(x); return fail(e == EEXIST ? ERROR_FILE_EXISTS : error_of(e)); }
    std::vector<char> v(1 << 20); bool ok = true; int e = 0; for (;;) { ssize_t n = read(x, v.data(), v.size()); if (n < 0) { ok = false; e = errno; } if (n <= 0) break; for (ssize_t k = 0; k < n;) { ssize_t w = write(y, v.data() + k, (size_t)(n - k)); if (w < 0) { ok = false; e = errno; break; } k += w; } if (!ok) break; }
    timespec t[2] = { s.st_atim, s.st_mtim }; futimens(y, t); close(x); if (close(y) && ok) { ok = false; e = errno; } return ok ? TRUE : fail(error_of(e));
}
static BOOL space(std::string p, ULARGE_INTEGER* mine, ULARGE_INTEGER* all, ULARGE_INTEGER* left) { p = real_path(p); struct statvfs s; while (statvfs(p.empty() ? "." : p.c_str(), &s)) { size_t k = p.rfind('/'); if (p.empty() || p == "/") return fail(ERROR_PATH_NOT_FOUND); p = k == std::string::npos ? "" : k ? p.substr(0, k) : "/"; } if (mine) mine->QuadPart = (ULONGLONG)s.f_bavail * s.f_frsize; if (all) all->QuadPart = (ULONGLONG)s.f_blocks * s.f_frsize; if (left) left->QuadPart = (ULONGLONG)s.f_bfree * s.f_frsize; return TRUE; }
BOOL GetDiskFreeSpaceExW(LPCWSTR p, ULARGE_INTEGER* a, ULARGE_INTEGER* b, ULARGE_INTEGER* c) { return space(p ? utf8(p) : "", a, b, c); }
BOOL GetDiskFreeSpaceExA(LPCSTR p, ULARGE_INTEGER* a, ULARGE_INTEGER* b, ULARGE_INTEGER* c) { return space(p ? p : "", a, b, c); }
static std::mutex views_lock; static std::map<const void*, size_t> views;
HANDLE CreateFileMappingW(HANDLE h, SECURITY_ATTRIBUTES*, DWORD, DWORD, DWORD, LPCWSTR) { File* f = file(h); struct stat s; if (!f || fstat(f->fd, &s) || !s.st_size) { fail(ERROR_INVALID_PARAMETER); return nullptr; } return new Mapping(fcntl(f->fd, F_DUPFD_CLOEXEC, 0), (size_t)s.st_size); }
LPVOID MapViewOfFile(HANDLE h, DWORD, DWORD high, DWORD low, SIZE_T n) { auto* m = (Mapping*)of(h); if (!m || m->kind != 'M') { fail(ERROR_INVALID_HANDLE); return nullptr; } off_t at = (off_t)((unsigned long long)high << 32 | low); if (!n) n = m->size - (size_t)at; void* p = mmap(nullptr, n, PROT_READ, MAP_PRIVATE, m->fd, at); if (p == MAP_FAILED) { fail(error_of(errno)); return nullptr; } std::lock_guard l(views_lock); views[p] = n; return p; }
BOOL UnmapViewOfFile(LPCVOID p) { std::lock_guard l(views_lock); auto i = views.find(p); if (i == views.end()) return fail(ERROR_INVALID_PARAMETER); munmap((void*)p, i->second); views.erase(i); return TRUE; }
// Paths that go back into the port have backslashes: it looks for the last one to find the program's folder
static DWORD give(std::wstring s, LPWSTR to, DWORD n) { std::replace(s.begin(), s.end(), L'/', L'\\'); if (s.size() + 1 > n) { if (n) { wmemcpy(to, s.c_str(), n - 1); to[n - 1] = 0; } return (DWORD)s.size() + 1; } wmemcpy(to, s.c_str(), s.size() + 1); return (DWORD)s.size(); }
static std::string own_file() { char b[PATH_MAX]; ssize_t n = readlink("/proc/self/exe", b, sizeof b); return n > 0 ? std::string(b, (size_t)n) : ""; }
DWORD GetModuleFileNameW(HMODULE, LPWSTR to, DWORD n) { DWORD r = give(wide(own_file()), to, n); return r > n ? n : r; }
DWORD GetModuleFileNameA(HMODULE, LPSTR to, DWORD n) { std::string s = own_file(); std::replace(s.begin(), s.end(), '/', '\\'); size_t k = std::min<size_t>(s.size(), n - 1); memcpy(to, s.data(), k); to[k] = 0; return (DWORD)k; }
DWORD GetCurrentDirectoryW(DWORD n, LPWSTR to) { char b[PATH_MAX]; return getcwd(b, sizeof b) ? give(wide(b), to, n) : 0; }
BOOL SetCurrentDirectoryW(LPCWSTR p) { return result(chdir(Path(p))); }
DWORD GetFullPathNameW(LPCWSTR w, DWORD n, LPWSTR to, LPWSTR* last) {
    std::string p = real_path(utf8(w)); if (p.empty() || p[0] != '/') { char b[PATH_MAX]; if (!getcwd(b, sizeof b)) return 0; p = std::string(b) + "/" + p; } std::vector<std::string> v; size_t i = 0; while (i < p.size()) { size_t j = p.find('/', i); if (j == std::string::npos) j = p.size(); std::string s = p.substr(i, j - i); if (s == "..") { if (!v.empty()) v.pop_back(); } else if (!s.empty() && s != ".") v.push_back(s); i = j + 1; }
    std::string r; for (auto& s : v) r += "/" + s; if (r.empty()) r = "/"; DWORD k = give(wide(r), to, n); if (last) { *last = nullptr; if (k < n) { wchar_t* s = wcsrchr(to, L'\\'); *last = s && s[1] ? s + 1 : nullptr; } } return k;
}
FILE* _wfopen(const wchar_t* p, const wchar_t* mode) { std::string m = utf8(mode); m.erase(std::remove_if(m.begin(), m.end(), [](char c) { return c == 't' || c == 'S' || c == 'N'; }), m.end()); FILE* f = fopen(Path(p), (m + "e").c_str()); if (!f) fail(error_of(errno)); return f; }
int _wremove(const wchar_t* p) { return remove(Path(p)); }
