// See fetch.h. WinHTTP, nothing else: no program of ours goes to the internet before the player has pressed the button that says so.
#include "fetch.h"
#include "one_folder.h"
#include "prepare.h"
#include <windows.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <algorithm>
#include <atomic>
#include <format>
#include <fstream>
#include <thread>
#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "bcrypt.lib")
namespace fs = std::filesystem; using rex::ui::setup::StepContext;
namespace tmx::ui {
const std::vector<Parcel>& update_parcels() {                         // game.txt, [update] from_maker: one address for each package, in the same order; else none, and the player brings them
    static const std::vector<Parcel> all = [] { std::vector<Parcel> v; auto& g = game_file(); if (g.from_maker.size() != g.packages.size()) return v; auto keep = [](std::string s) { return (new std::string(std::move(s)))->c_str(); };
        for (size_t i = 0; i < g.packages.size(); i++) { const std::string& u = g.from_maker[i].url; const std::string& n = g.packages[i].version; v.push_back({ keep("Update " + n.substr(n[0] == '0')), u.c_str(), keep(u.substr(u.rfind('/') + 1)), g.packages[i].bytes, g.from_maker[i].sha256.c_str() }); } return v; }(); return all; }
// One build that this port was tested with, not "the newest": a program that nobody has looked at is not started
const Parcel kRpcs3Parcel = { "RPCS3", "https://github.com/RPCS3/rpcs3-binaries-win/releases/download/build-127867be7ace3eb40b2bdc0ac0b2e75bfedce18b/rpcs3-v0.0.44-20783-127867be_win64_msvc.7z", "rpcs3.7z", 36659823, "86704603ad1889da591bed5cfa05b57631681e931db2b3482f176e7be6fde79d" };
const Parcel kSystemParcel = { "PS3 system software 4.93", "http://dus01.ps3.update.playstation.net/update/ps3/image/us/2026_0318_a2b60b6ac1d2e49e230144345616927c/PS3UPDAT.PUP", "PS3UPDAT.PUP", 206197916, "158471fd834f8ea8036136b6aab43cd86c7ba73d79ca30e0af3c0fe0001cf365" };
unsigned fetch_patience = 30000;
uint64_t update_bytes() { uint64_t n = 0; for (auto& p : update_parcels()) n += p.bytes; return n; }
std::vector<Package> update_packages(const fs::path& folder) { std::vector<Package> v; for (auto& p : update_parcels()) if (Package k; read_package(folder / p.file, k)) v.push_back(k); return v; }
std::string sha256_of(const fs::path& p, const std::function<bool(uint64_t)>& step) {
    FILE* f = _wfopen(p.c_str(), L"rb"); if (!f) return {}; BCRYPT_HASH_HANDLE x = nullptr; if (BCryptCreateHash(BCRYPT_SHA256_ALG_HANDLE, &x, nullptr, 0, nullptr, 0, 0)) { fclose(f); return {}; }
    std::vector<uint8_t> b(1 << 20); uint64_t at = 0; bool ok = true; while (size_t n = fread(b.data(), 1, b.size(), f)) { BCryptHashData(x, b.data(), (ULONG)n, 0); at += n; if (step && !step(at)) { ok = false; break; } } ok &= !ferror(f); fclose(f); uint8_t d[32]; BCryptFinishHash(x, d, 32, 0); BCryptDestroyHash(x); if (!ok) return {}; std::string s; for (uint8_t v : d) s += std::format("{:02x}", v); return s;
}
static std::wstring address(const Parcel& p) {                        // tests: TMX_FETCH_FROM=http://127.0.0.1:PORT/ gives the same files from this PC. Only from this PC, and the sums stay the same
    std::string u = p.url; if (const char* t = getenv("TMX_FETCH_FROM"); t && !strncmp(t, "http://127.0.0.1:", 17)) u = std::string(t) + p.file; return { u.begin(), u.end() };
}
enum class Got { DONE, AGAIN, NEVER, STOPPED };                       // AGAIN: worth another try. NEVER: it will not become better
struct Closed { HINTERNET h = nullptr; std::mutex m; bool over = false; void set(HINTERNET x) { std::lock_guard l(m); h = x; if (over) close_(); } void close() { std::lock_guard l(m); over = true; close_(); } void close_() { if (h) WinHttpCloseHandle(h); h = nullptr; } };
static Got one_try(const Parcel& p, const fs::path& part, std::atomic<uint64_t>& have, Closed& request, const std::atomic<bool>& stop, std::string& why) {
    std::wstring url = address(p); wchar_t host[256], path[2048]; URL_COMPONENTS c{ sizeof c }; c.lpszHostName = host; c.dwHostNameLength = 256; c.lpszUrlPath = path; c.dwUrlPathLength = 2048; if (!WinHttpCrackUrl(url.c_str(), 0, 0, &c)) { why = "The address is not understood."; return Got::NEVER; } const std::string server(host, host + wcslen(host));
    struct Handle { HINTERNET h; ~Handle() { if (h) WinHttpCloseHandle(h); } } s{ WinHttpOpen(L"setup/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0) }; if (!s.h) { why = "Windows did not allow it."; return Got::NEVER; } WinHttpSetTimeouts(s.h, 15000, 15000, (int)fetch_patience, (int)fetch_patience);
    Handle k{ WinHttpConnect(s.h, host, c.nPort, 0) }; HINTERNET r = k.h ? WinHttpOpenRequest(k.h, L"GET", path, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, c.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0) : nullptr; if (!r) { why = "Windows did not allow it."; return Got::NEVER; } request.set(r);
    std::error_code e; uint64_t from = fs::exists(part, e) ? fs::file_size(part, e) : 0; if (from >= p.bytes) from = 0; const std::wstring range = from ? std::format(L"Range: bytes={}-", from) : L"";
    auto failed = [&] { const DWORD x = GetLastError(); if (stop) return Got::STOPPED; why = x == ERROR_WINHTTP_NAME_NOT_RESOLVED ? server + " was not found. Is this PC connected to the internet?" : x == ERROR_WINHTTP_TIMEOUT || x == ERROR_WINHTTP_CANNOT_CONNECT ? server + " does not answer." : x == ERROR_WINHTTP_SECURE_FAILURE ? "The connection to " + server + " is not safe: its certificate is not right. Is the clock of this PC right?" : std::format("The connection to {} broke off (Windows error {}).", server, x); return x == ERROR_WINHTTP_SECURE_FAILURE ? Got::NEVER : Got::AGAIN; };
    if (!WinHttpSendRequest(r, from ? range.c_str() : WINHTTP_NO_ADDITIONAL_HEADERS, from ? (DWORD)-1 : 0, nullptr, 0, 0, 0) || !WinHttpReceiveResponse(r, nullptr)) return failed();
    DWORD code = 0, n = sizeof code; WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &code, &n, nullptr); auto header = [&](DWORD what) { wchar_t b[128] = L""; DWORD z = sizeof b; return WinHttpQueryHeaders(r, what, nullptr, b, &z, nullptr) ? std::wstring(b) : std::wstring(); };
    if (code == 416) { fs::remove(part, e); why = server + " could not go on where it was."; return Got::AGAIN; } if (code == 404 || code == 410) { why = "The file is not on " + server + " any more."; return Got::NEVER; } if (code != 200 && code != 206) { why = std::format("{} answered with error {}.", server, code); return code >= 500 || code == 429 ? Got::AGAIN : Got::NEVER; }
    if (code == 206) { if (const std::wstring a = header(WINHTTP_QUERY_CONTENT_RANGE); a != std::format(L"bytes {}-{}/{}", from, p.bytes - 1, p.bytes)) { fs::remove(part, e); why = server + " has another file at this place."; return from ? Got::AGAIN : Got::NEVER; } }
    else { from = 0; if (const std::wstring a = header(WINHTTP_QUERY_CONTENT_LENGTH); !a.empty() && a != std::to_wstring(p.bytes)) { why = server + " has another file at this place: its size is not the known one."; return Got::NEVER; } }      // 200: it does not go on, it begins anew
    FILE* f = _wfopen(part.c_str(), from ? L"ab" : L"wb"); if (!f) { why = "Couldn't write below " + utf8(part.parent_path()) + "."; return Got::NEVER; } have = from; std::vector<char> b(1 << 16); Got g = Got::DONE; bool too_much = false;
    for (;;) { DWORD got = 0; if (!WinHttpReadData(r, b.data(), (DWORD)b.size(), &got)) { g = failed(); break; } if (!got) break; if (have + got > p.bytes) { g = Got::NEVER; too_much = true; why = server + " sent more than the file has."; break; } if (fwrite(b.data(), 1, got, f) != got) { g = Got::NEVER; why = "Couldn't write the file: is the drive full?"; break; } have += got; if (stop) { g = Got::STOPPED; break; } }
    if (fclose(f) && g == Got::DONE) g = Got::NEVER, why = "Couldn't write the file: is the drive full?"; if (too_much) fs::remove(part, e);      // nothing to go on with later
    if (g == Got::DONE && have != p.bytes) { g = Got::AGAIN; why = "The connection to " + server + " broke off."; } return g;
}
std::string fetch(const Parcel& p, const fs::path& folder, StepContext& c, double start, double share) {
    std::error_code e; fs::create_directories(folder, e); const fs::path to = folder / p.file; fs::path part = to; part += ".part"; auto right = [&](const fs::path& x) { return fs::is_regular_file(x, e) && fs::file_size(x, e) == p.bytes && sha256_of(x, [&](uint64_t) { return !c.Cancelled(); }) == p.sha256; };
    c.Detail(p.what); if (right(to)) { c.Progress(start + share); return {}; } if (c.Cancelled()) return "Stopped."; fs::remove(to, e); std::string why; const ULONGLONG begun = GetTickCount64(); uint64_t first = fs::exists(part, e) ? fs::file_size(part, e) : 0;
    for (int k = 0; k < 4; k++) {
        std::atomic<uint64_t> have = fs::exists(part, e) ? fs::file_size(part, e) : 0; std::atomic<bool> stop = false, over = false; Closed request; Got g = Got::NEVER; std::thread t([&] { g = one_try(p, part, have, request, stop, why); over = true; });
        while (!over) { if (!stop && c.Cancelled()) { stop = true; request.close(); } const double s = (GetTickCount64() - begun) / 1000.; const uint64_t h = have; c.Progress(start + share * (double)h / (double)p.bytes); c.Detail(std::format("{}: {} of {}{}", p.what, rex::ui::setup::FormatBytes(h), rex::ui::setup::FormatBytes(p.bytes), s > 2 && h > first ? std::format(", {:.1f} MB a second", (h - first) / s / 1e6) : "")); Sleep(50); }
        t.join(); request.close(); if (stop || g == Got::STOPPED) return "Stopped."; if (g == Got::NEVER) break;
        if (g == Got::DONE) { c.Detail(std::string(p.what) + ": checking"); if (right(part)) { fs::rename(part, to, e); if (e) return "Couldn't write " + utf8(to) + "."; if (std::ofstream f(folder / kBrought, std::ios::app | std::ios::binary); f) f << utf8(to.filename()) << "\n"; rex::ui::setup::Log(std::string(p.what) + ": downloaded, size and sum are right"); c.Progress(start + share); return {}; } if (c.Cancelled()) return "Stopped."; fs::remove(part, e); why = "What came is not the known file: its sum is wrong. It was thrown away."; first = 0; }
        if (k < 3) { rex::ui::setup::Log(std::string(p.what) + ": " + why + " Another try"); for (int i = 0; i < (fetch_patience < 30000 ? 1 : 20 << k) && !c.Cancelled(); i++) Sleep(50); if (c.Cancelled()) return "Stopped."; }
    }
    return std::string(p.what) + " could not be downloaded. " + why + " Try again later" + (fs::exists(part, e) ? ": it goes on where it stopped" : "") + ", or choose the file yourself. By hand: " + p.url + ", put into the folder with your game, as it is.";
}
// ---- the archive: Windows brings a tar.exe that opens .7z if it was made with liblzma. Older ones were not
static fs::path tar() { wchar_t d[MAX_PATH]; GetSystemDirectoryW(d, MAX_PATH); return fs::path(d) / "tar.exe"; }
std::string cannot_unpack() {
    static const std::string s = [] { const char* t = getenv("TMX_TEST_TAR"); std::string said; if (t) said = t; else run_unseen(L"\"" + tar().wstring() + L"\" --version", tar().parent_path(), {}, nullptr, &said); return said.find("bsdtar") == said.npos ? std::string("This Windows has no program that can unpack RPCS3 (tar.exe is missing).") : said.find("liblzma") == said.npos ? std::string("The tar.exe of this Windows is too old to unpack RPCS3 (.7z).") : std::string(); }(); return s;
}
// RPCS3 takes the system software only by its whole path, and makes "????" of letters that are not in the code page of this Windows ("F:/Игра" on a Latin one). Then: the drive's short name for it (GAME~1), or for the moment a second name of it where the path is plain
static bool plain(const std::wstring& s) {                             // asked of Windows, not of this program: ours works with UTF-8 by its manifest, RPCS3 does not
    DWORD page = 0; GetLocaleInfoEx(LOCALE_NAME_SYSTEM_DEFAULT, LOCALE_IDEFAULTANSICODEPAGE | LOCALE_RETURN_NUMBER, (wchar_t*)&page, sizeof page / sizeof(wchar_t)); if (page == CP_UTF8) return true;
    BOOL other = FALSE; const int n = WideCharToMultiByte(page ? page : 1252, WC_NO_BEST_FIT_CHARS, s.c_str(), -1, nullptr, 0, nullptr, &other); return n > 0 && !other; }
// Such a folder of an earlier setup that was ended in the middle: only if that program is gone and nothing else is in it
void left_behind(const fs::path& d) {
    std::vector<Entry> v; if (list_folder(d, v)) return; for (auto& x : v) { if (!x.folder() || x.link() || !x.name.starts_with(L"tmx_setup_") || x.name.size() < 11 || x.name.find_first_not_of(L"0123456789", 10) != x.name.npos) continue; if (HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, (DWORD)wcstoul(x.name.c_str() + 10, nullptr, 10))) { DWORD c = 0; const bool runs = GetExitCodeProcess(p, &c) && c == STILL_ACTIVE; CloseHandle(p); if (runs) continue; }
        std::vector<Entry> in; if (list_folder(d / x.name, in) || in.size() > 1 || (in.size() == 1 && (in[0].folder() || _wcsicmp(in[0].name.c_str(), L"PS3UPDAT.PUP")))) continue; std::error_code e; for (auto& f : in) fs::remove(d / x.name / f.name, e); fs::remove(d / x.name, e); }
}
struct PlainPath { fs::path at, made; explicit PlainPath(const fs::path& p) : at(p) {
    if (plain(p.wstring())) return; wchar_t b[1024]; const char* t = getenv("TMX_TEST_NO_SHORT"); if (DWORD n = t ? 0 : GetShortPathNameW(p.c_str(), b, 1024); n && n < 1024 && plain(b)) { at = b; return; }
    at.clear(); std::vector<fs::path> places; for (fs::path d = p.parent_path(); d.has_relative_path(); d = d.parent_path()) if (plain(d.parent_path().wstring())) places.push_back(d.parent_path()); for (const wchar_t* v : { L"PUBLIC", L"ProgramData" }) if (const wchar_t* d = _wgetenv(v); d && *d && plain(d)) places.push_back(d);
    for (auto& d : places) { std::error_code e; left_behind(d); made = d / std::format(L"tmx_setup_{}", GetCurrentProcessId()); fs::create_directory(made, e); if (e) { made.clear(); continue; } at = made / p.filename(); fs::create_hard_link(p, at, e); if (e) e.clear(), fs::copy_file(p, at, fs::copy_options::overwrite_existing, e); if (!e) return; fs::remove_all(made, e); made.clear(); at.clear(); } }      // first above it, on the same drive: there a second name is enough and nothing is written. The public folder on C: only if nothing above may be written
    ~PlainPath() { std::error_code e; if (!made.empty()) fs::remove_all(made, e); } PlainPath(const PlainPath&) = delete; };
// The program alone: not what the player has in it (games, saves, settings, its own system software)
static std::string copy_rpcs3(const fs::path& from, const fs::path& to, StepContext& c) {
    static const wchar_t* const programs[] = { L"qt6", L"plugins", L"platforms", L"styles", L"GuiConfigs" };
    std::vector<Entry> v; std::error_code e; if (list_folder(from, v)) return "Couldn't read " + utf8(from) + "."; std::vector<std::pair<fs::path, fs::path>> all;
    for (auto& x : v) { const wchar_t* n = x.name.c_str(); if (!x.folder()) { const std::wstring k = fs::path(x.name).extension().wstring(); if (!_wcsicmp(k.c_str(), L".dll") || !_wcsicmp(n, L"rpcs3.exe") || !_wcsicmp(k.c_str(), L".conf") || !_wcsicmp(k.c_str(), L".pem")) all.push_back({ from / x.name, to / x.name }); continue; }
        if (x.link() || std::none_of(std::begin(programs), std::end(programs), [&](auto t) { return !_wcsicmp(n, t); })) continue;
        for (auto i = fs::recursive_directory_iterator(far_name(from / x.name), fs::directory_options::skip_permission_denied, e); !e && i != fs::recursive_directory_iterator(); i.increment(e)) if (std::error_code w; i->is_regular_file(w)) all.push_back({ i->path(), to / x.name / i->path().lexically_relative(far_name(from / x.name)) }); }
    size_t n = 0; for (auto& [a, b] : all) { if (c.Cancelled()) return "Stopped."; c.Progress(0.4 * (double)n++ / (double)all.size()); c.Detail(utf8(b.filename())); fs::create_directories(far_name(b.parent_path()), e); fs::copy_file(far_name(a), far_name(b), fs::copy_options::overwrite_existing, e); if (e) return "Couldn't copy " + utf8(a) + "."; SetFileAttributesW(far_name(b).c_str(), FILE_ATTRIBUTE_NORMAL); } return {};
}
// A second name in our own folder, or where that cannot be (another drive) a copy
static bool stage(const fs::path& from, const fs::path& to) { std::error_code e; if (fs::equivalent(from, to, e)) return true; fs::remove(to, e); fs::create_hard_link(far_name(from), to, e); if (e) e.clear(), fs::copy_file(far_name(from), to, fs::copy_options::overwrite_existing, e); return !e; }
std::string make_rpcs3(const fs::path& rpcs3, const fs::path& system, const fs::path& work, const fs::path& to, StepContext& c) {
    std::error_code e; const fs::path exe = to / "rpcs3.exe", lib = to / "dev_flash/sys/external"; auto stop = [&] { return c.Cancelled(); }; const fs::path half = work / "rpcs3.new"; fs::remove_all(half, e); fs::create_directories(half, e); if (e) return "Couldn't write below " + utf8(work) + "."; struct Tidy { fs::path p; ~Tidy() { std::error_code e; fs::remove_all(p, e); } } tidy{ half };
    const bool alone = system.empty(); if (alone ? !fs::exists(exe, e) : !check_decryption(exe).ok || !fs::exists(lib / "libspurs_jq.sprx", e)) {      // first beside it, then its name: half of it is never taken for the whole
        if (!_wcsicmp(rpcs3.extension().c_str(), L".7z")) { const fs::path archive = work / "rpcs3.7z"; if (!stage(rpcs3, archive)) return "Couldn't copy " + utf8(rpcs3) + " (is the drive full?)."; c.Detail("Unpacking RPCS3"); std::string said; const int r = run_unseen(L"\"" + tar().wstring() + L"\" -xf rpcs3.7z -C rpcs3.new", work, stop, nullptr, &said); fs::remove(archive, e);      // short names in its own folder: tar makes "????" of letters that are not in this Windows' code page
            if (c.Cancelled()) return "Stopped."; if (r || !fs::exists(half / "rpcs3.exe", e)) { rex::ui::setup::Log("tar said: " + said); return r ? "RPCS3 could not be unpacked. The file may be damaged, or the drive full: " + utf8(rpcs3.filename()) : "There is no rpcs3.exe in " + utf8(rpcs3.filename()) + ". Is it the RPCS3 for Windows?"; } }
        else if (std::string m = copy_rpcs3(rpcs3.parent_path(), half, c); !m.empty()) return m;
        fs::create_directories(to.parent_path(), e); fs::remove_all(to, e); if (fs::exists(to, e)) return "There is a folder in the way: " + utf8(to) + "."; fs::rename(half, to, e); if (e) return "Couldn't write " + utf8(to) + ".";
        if (alone) { fs::create_directories(to / "log", e); c.Progress(1); return {}; }      // nothing of the system software is encrypted any more: it unlocks the game's program without it
        c.Progress(0.4); c.Detail("RPCS3 installs the PS3 system software"); std::string said; fs::create_directories(to / "log", e);      // it does not make it, and says nothing without it
        fs::path pup = system; const bool far_away = !plain(system.wstring()) || system.wstring().size() > 200; if (far_away && !stage(system, pup = work / "PS3UPDAT.PUP")) return "Couldn't copy " + utf8(system) + " (is the drive full?)."; struct Away { fs::path p; ~Away() { std::error_code e; if (!p.empty()) fs::remove(p, e); } } away{ far_away && pup != system ? pup : fs::path() };
        const PlainPath file(pup); if (file.at.empty()) return "RPCS3 cannot read the system software from this folder, because of the letters in its name: " + utf8(work) + ". Install into a folder with plain letters."; const ULONGLONG start = GetTickCount64(); bool slow = false; const int r = run_unseen(L"\"" + exe.wstring() + L"\" --headless --installfw \"" + file.at.wstring() + L"\"", to, [&] { const ULONGLONG s = (GetTickCount64() - start) / 1000; static ULONGLONG told; if (s != told && s > 10) told = s, c.Detail(std::format("RPCS3 installs the PS3 system software: {} s (at most 300)", s)); return c.Cancelled() || (slow = s >= 300); }, &to, &said); fs::remove_all(to / "temp", e); if (c.Cancelled()) return "Stopped.";
        if (Found f = check_decryption(exe); !f.ok || slow) { rex::ui::setup::Log(std::format("RPCS3 ended with {:X} and said: {}", (unsigned)r, said)); std::ifstream log(to / "log/RPCS3.log", std::ios::binary); std::string last = rpcs3_complaint(std::string(std::istreambuf_iterator<char>(log), {})); log.close(); if (!last.empty()) last = " Its last complaint: " + last; if (std::string m = rpcs3_cannot_start((unsigned long)r); !m.empty()) return m; return slow ? "RPCS3 didn't finish installing the PS3 system software within 5 minutes. Start RPCS3 once by itself, install PS3UPDAT.PUP there (File, Install Firmware), and choose that RPCS3 here." + last : "RPCS3 could not install the PS3 system software. Is PS3UPDAT.PUP whole, and RPCS3 a recent one? Get both again, or install it in RPCS3 yourself (File, Install Firmware)." + last; }      // its own exit code says nothing: it ends with an error although all is there
    }
    if (Found f = check_decryption(exe); !alone && !f.ok) return f.message; c.Progress(1); return {};
}
}
