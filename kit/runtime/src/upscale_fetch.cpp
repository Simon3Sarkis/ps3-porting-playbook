// See upscale_fetch.h
#include "upscale_fetch.h"
#include "upscale_inner.h"
#ifdef _WIN32
#include <winhttp.h>
#pragma comment(lib, "winhttp.lib")
#else
#include <sys/wait.h>
#endif
#include <algorithm>
#include <cstring>
#include <mutex>
#include <thread>
namespace tmx::rt::gpu::upscale {
static std::mutex m; static Fetching now_; static std::string text; static std::atomic<bool> halt; static bool new_ones[MAKERS];
#if defined(TMX_FETCH_TEST) && defined(_WIN32)
wchar_t test_host[] = L"127.0.0.1"; int test_port = getenv("TMX_FETCH_PORT") ? atoi(getenv("TMX_FETCH_PORT")) : 0;      // only in test programs: a server on this PC, without encryption
#endif
static void set_state(Fetch s, const char* trouble = nullptr) { std::lock_guard l(m); now_.state = s; now_.trouble = trouble; }
static std::wstring wide(const char* s) { std::wstring w; while (*s) w += (wchar_t)(unsigned char)*s++; return w; }      // our own names, all plain letters
// One file from GitHub's place for the files of projects, over HTTPS, without following it anywhere else. Written beside its place, checked, then put there
#ifdef _WIN32
static const char* bring(const Far& f, const std::wstring& to) {
    struct Close { HINTERNET h = nullptr; ~Close() { if (h) WinHttpCloseHandle(h); } } s, c, r; s.h = WinHttpOpen(L"upscaler-files", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0); if (!s.h) return "net"; WinHttpSetTimeouts(s.h, 10000, 10000, 15000, 20000);
#ifdef TMX_FETCH_TEST
    c.h = WinHttpConnect(s.h, test_host, (INTERNET_PORT)test_port, 0); const DWORD safe = 0;
#else
    c.h = WinHttpConnect(s.h, L"raw.githubusercontent.com", INTERNET_DEFAULT_HTTPS_PORT, 0); const DWORD safe = WINHTTP_FLAG_SECURE;
#endif
    if (!c.h) return "net"; r.h = WinHttpOpenRequest(c.h, L"GET", (L"/" + wide(f.address)).c_str(), nullptr, nullptr, nullptr, safe); if (!r.h) return "net"; DWORD no = WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_AUTHENTICATION; WinHttpSetOption(r.h, WINHTTP_OPTION_DISABLE_FEATURE, &no, sizeof no);
    if (!WinHttpSendRequest(r.h, nullptr, 0, nullptr, 0, 0, 0) || !WinHttpReceiveResponse(r.h, nullptr)) return "net"; DWORD code = 0, n = sizeof code; if (!WinHttpQueryHeaders(r.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &code, &n, nullptr) || code != 200) { log("upscaling: the maker's place answers %lu for %s", code, f.name); return "net"; }
    const std::wstring part = to + L".part"; HANDLE h = CreateFileW(part.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr); if (h == INVALID_HANDLE_VALUE) return "disk"; const char* bad = nullptr; std::vector<char> b(1 << 18); uint64_t all = 0;
    while (!bad) { DWORD got = 0, put = 0; if (halt) { bad = "stop"; break; } if (!WinHttpReadData(r.h, b.data(), (DWORD)b.size(), &got)) { bad = "net"; break; } if (!got) break; all += got; if (all > f.bytes) { bad = "wrong"; break; } if (!WriteFile(h, b.data(), got, &put, nullptr) || put != got) { bad = "disk"; break; } std::lock_guard l(m); now_.done += got; }
    CloseHandle(h); if (!bad && all != f.bytes) bad = "net"; if (!bad && !right(part, f)) bad = "wrong"; if (!bad && !MoveFileExW(part.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING)) bad = "disk"; if (bad) DeleteFileW(part.c_str()); return bad;
}
#else
static const char* bring(const Far& f, const std::wstring& to) {      // Linux has no such library that is always there: the setup of the installation brings it (linux_setup/engine/newer.py, maker), as it does for "Check for updates". It says every quarter second how much has come
    const char* s = getenv("PORT_SETUP"); const std::wstring part = to + L".part"; std::string w; for (wchar_t c : part) w += c == L'\\' ? '/' : c < 128 ? (char)c : '?'; { char b[8192]; const int n = WideCharToMultiByte(CP_UTF8, 0, part.c_str(), -1, b, sizeof b, nullptr, nullptr); if (n <= 0) return "disk"; w = b; std::replace(w.begin(), w.end(), '\\', '/'); }
    if (!s || !*s) { log("upscaling: the setup of the installation is not there: nothing can be downloaded"); return "net"; } const auto quoted = [](const std::string& x) { std::string r = "'"; for (char c : x) if (c == '\'') r += "'\\''"; else r += c; return r + "'"; };
    FILE* p = popen((quoted(s) + " --new-version maker " + quoted(f.address) + " " + std::to_string(f.bytes) + " " + quoted(w) + " 2>/dev/null").c_str(), "r"); if (!p) return "net"; const char* bad = nullptr; uint64_t all = 0; char line[64];
    while (fgets(line, sizeof line, p)) { const uint64_t n = strtoull(line, nullptr, 10); if (halt) { bad = "stop"; break; } if (n > all && n <= f.bytes) { std::lock_guard l(m); now_.done += n - all; all = n; } }      // stopped: it ends by itself with the next number it cannot say
    const int r = pclose(p), code = WIFEXITED(r) ? WEXITSTATUS(r) : 10; if (!bad && code) bad = code == 13 ? "disk" : code == 14 ? "wrong" : "net"; if (!bad && !right(part, f)) bad = "wrong"; if (!bad && !MoveFileExW(part.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING)) bad = "disk"; if (bad) DeleteFileW(part.c_str()); return bad;
}
#endif
static std::wstring place(const Pack& p) { const std::wstring all = upscaler_folder(); for (size_t i = all.find(L'\\', 3); i != all.npos; i = all.find(L'\\', i + 1)) CreateDirectoryW(all.substr(0, i).c_str(), nullptr); const std::wstring d = all + wide(p.folder) + L"\\"; CreateDirectoryW(d.c_str(), nullptr); return d; }
static void ended(const Pack& p, const std::wstring& d, const char* bad) { if (bad) { remove_pack(p, d); const bool stopped = !strcmp(bad, "stop"); log("upscaling: %s: %s", p.title, stopped ? "stopped" : bad); set_state(stopped ? Fetch::STOPPED : Fetch::FAILED, stopped ? nullptr : bad); } }
bool ask(Maker k) {
    const Pack* p = pack(k); if (!p) return false; { std::lock_guard l(m); if (now_.state == Fetch::ASKING || now_.state == Fetch::RUNNING) return false; now_ = { k, Fetch::ASKING, 0, p->bytes, nullptr }; text.clear(); halt = false; }
    std::thread([p] { const std::wstring d = place(*p); if (FILE* o = _wfopen((d + kComing).c_str(), L"wb")) { fputs("The files in this folder are on their way. Should the game end before all are there, it takes them away when it starts the next time.\r\n", o); fclose(o); } for (auto& f : p->files) if (!strcmp(f.name, p->licence)) { const char* bad = bring(f, d + wide(f.name)); std::string t; if (!bad) { if (FILE* o = _wfopen((d + wide(f.name)).c_str(), L"rb")) { char b[4096]; for (size_t n; (n = fread(b, 1, sizeof b, o)) > 0;) t.append(b, n); fclose(o); } else bad = "disk"; } if (bad) return ended(*p, d, bad); std::lock_guard l(m); if (halt) now_.state = Fetch::STOPPED; else { text = t; now_.state = Fetch::LICENCE; } } if (halt) remove_pack(*p, d); }).detach(); return true;
}
bool accept() {
    const Pack* p; { std::lock_guard l(m); if (now_.state != Fetch::LICENCE) return false; now_.state = Fetch::RUNNING; p = pack(now_.maker); halt = false; }
    std::thread([p] { const std::wstring d = place(*p); for (auto& f : p->files) if (strcmp(f.name, p->licence)) if (const char* bad = bring(f, d + wide(f.name))) return ended(*p, d, bad); if (p->made && finish && !make_up(*p, d)) return ended(*p, d, "build"); DeleteFileW((d + kComing).c_str()); log("upscaling: %s %s is there, for the next start", p->title, p->version); std::lock_guard l(m); new_ones[p->maker] = true; now_.done = now_.all; now_.state = Fetch::DONE; }).detach(); return true;
}
void stop_fetching() { const Pack* p = nullptr; { std::lock_guard l(m); halt = true; if (now_.state == Fetch::LICENCE) { now_.state = Fetch::STOPPED; p = pack(now_.maker); } } if (p) remove_pack(*p, upscaler_folder() + wide(p->folder) + L"\\"); }
Fetching fetching() { std::lock_guard l(m); return now_; } std::string licence() { std::lock_guard l(m); return text; } bool fetched(Maker k) { std::lock_guard l(m); return k < MAKERS && new_ones[k]; }
// ---- what is there, and taking it away
static bool going[MAKERS], gone[MAKERS];                               // m guards them. going: Windows holds the files, the next start takes them. gone: taken away since the start
Here here(Maker k) { { std::lock_guard l(m); if (k >= MAKERS) return Here::NOT; if (going[k]) return Here::GOING; if (new_ones[k]) return Here::NEW; if (gone[k]) return Here::NOT; } return files_of(k).empty() ? Here::NOT : Here::READY; }
bool take_away(Maker k) {
    const Pack* p = pack(k); const Here h = here(k); if (!p || (h != Here::READY && h != Here::NEW)) return false; const std::wstring d = folder_of(*p); auto stays = [&](const std::wstring& n) { return !DeleteFileW(n.c_str()) && GetLastError() != ERROR_FILE_NOT_FOUND; }; bool held = p->made && stays(d + wide(p->made)); for (auto& f : p->files) if (const std::wstring n = d + wide(f.name); !held && n.ends_with(L".dll")) held = stays(n);      // the libraries first, and of them the one that is loaded at the start: while one is in use Windows does not let it go, and then nothing may be missing yet, in case the player keeps it after all
    if (held) { if (FILE* o = _wfopen((d + kGoing).c_str(), L"wb")) { fputs("The game takes the files in this folder away when it starts the next time.\r\n", o); fclose(o); } else return false; } else remove_pack(*p, d);
    log("upscaling: %s %s", p->title, held ? "is taken away at the next start" : "was taken away"); std::lock_guard l(m); new_ones[k] = false; (held ? going : gone)[k] = true; if (now_.maker == k && now_.state == Fetch::DONE) now_ = {}; return true;
}
bool keep_it(Maker k) { const Pack* p = pack(k); if (!p || here(k) != Here::GOING || !DeleteFileW((folder_of(*p) + kGoing).c_str())) return false; std::lock_guard l(m); going[k] = false; return true; }
static const char* since_start(Maker k) { std::lock_guard l(m); return k >= MAKERS ? nullptr : going[k] ? "going" : new_ones[k] ? "restart" : gone[k] ? "files" : nullptr; }
static const bool told = (files_now = since_start, true);
}
