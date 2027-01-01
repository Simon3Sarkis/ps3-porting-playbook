#include "report.h"
#include "options.h"
#include "sources.h"
#include "../../runtime/src/game_file.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <ctime>
#include <format>
#include <functional>
#include <map>
#include <mutex>
#include <thread>
#include <intrin.h>
#include <windows.h>
#ifdef _WIN32
#include <dxgi.h>
#include <lm.h>
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "netapi32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "user32.lib")
#endif
namespace tmx::ui {
using std::string;
// ---- what is personal
static bool letter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || (c & 0x80); }
static bool in_word(const string& s, size_t i) { return i < s.size() && letter(s[i]) && s.compare(i, 2, "\xE2\x80"); }      // dashes, dots and quotation marks of Unicode begin with E2 80
static char small_(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }
static bool same_at(const string& s, size_t at, const string& w, bool path) { if (w.empty() || at + w.size() > s.size()) return false; for (size_t i = 0; i < w.size(); i++) { char a = small_(s[at + i]), b = small_(w[i]); if (path && a == '\\') a = '/'; if (path && b == '\\') b = '/'; if (a != b) return false; } return true; }
void Cleaner::word(const string& name) {
    static const char* const common[] = { "user", "users", "admin", "administrator", "owner", "guest", "player", "gamer", "gaming", "default", "public", "desktop", "laptop", "windows", "microsoft", "home", "work", "workgroup", "local", "the", "and", "none", "unknown", "com", "net", "org", "game", "games" };      // say nothing about anybody, and would tear holes into every line
    auto one = [&](const string& w, size_t least) { string l; for (char c : w) l += small_(c); if (w.size() < least || std::any_of(std::begin(common), std::end(common), [&](auto c) { return l == c; }) || l.find_first_not_of("0123456789") == l.npos || std::find(words.begin(), words.end(), w) != words.end()) return; words.push_back(w); };
#ifdef _WIN32
    for (DWORD how : { LCMAP_UPPERCASE, LCMAP_LOWERCASE }) if (std::wstring w = widen(name), x(w.size(), 0); !w.empty() && std::any_of(name.begin(), name.end(), [](char k) { return k & 0x80; }) && LCMapStringEx(LOCALE_NAME_INVARIANT, how, w.data(), (int)w.size(), x.data(), (int)x.size(), nullptr, nullptr, 0)) if (string y = narrow(x); y != name && std::find(words.begin(), words.end(), y) == words.end()) { words.push_back(y); string q; for (char k : y + " ") if (letter(k)) q += k; else { if (q.size() < y.size() && q.size() >= 3) words.push_back(q); q.clear(); } }      // comparing knows large and small letters of A to Z only
#endif
    one(name, 2); string part; for (char c : name + " ") if (letter(c)) part += c; else { if (part.size() < name.size()) one(part, 3); part.clear(); } std::stable_sort(words.begin(), words.end(), [](auto& a, auto& b) { return a.size() > b.size(); });
}
void Cleaner::place(const fs::path& p, const string& instead) { if (p.empty()) return; string s = narrow(p.wstring()); while (s.size() > 3 && (s.back() == '/' || s.back() == '\\')) s.pop_back(); if (s.size() < 4) return; places.push_back({ s, instead }); std::stable_sort(places.begin(), places.end(), [](auto& a, auto& b) { return a.first.size() > b.first.size(); }); }
// Where a path that begins at `at` ends. Names of folders may have anything in them, also spaces, commas and dots: so everything up to the line's last / or \ goes, and then the name of the file up to an ending that programs use.
// Without such an ending the rest of the line goes too. Rather too much than a name too many
static size_t path_end(const string& s, size_t at) {
    static const char* const endings[] = { ".txt", ".log", ".ini", ".exe", ".dll", ".elf", ".iso", ".pkg", ".sys", ".zip", ".png", ".cpp", ".h", ".self", ".sprx", ".prx", ".bin", ".dat", ".json", ".yml", ".mp4", ".lib", ".obj", ".pdb", ".sfo", ".py", ".trp", ".lnk" };
    size_t stop = s.find_first_of("\"<>|*?\t\r\n", at); if (stop == s.npos) stop = s.size(); size_t name = s.find_last_of("/\\", stop - 1); if (name == s.npos || name < at) name = at; size_t best = stop;
    for (auto e : endings) for (size_t i = name; i < stop; i++) if (size_t n = strlen(e); same_at(s, i, e, false) && i + n <= stop && (i + n == stop || !letter(s[i + n])) && i + n < best) best = i + n; return best;
}
static size_t skip(const string& s, size_t at, bool (*f)(char)) { while (at < s.size() && f(s[at])) at++; return at; }
static bool hex(char c) { return (c >= '0' && c <= '9') || (small_(c) >= 'a' && small_(c) <= 'f'); } static bool digit(char c) { return c >= '0' && c <= '9'; }
static size_t number_of_a_thing(const string& s, size_t at) {          // a GUID, the address of a network card, an account of Windows, an address in the network, or 20 and more hexadecimal digits: the end, 0 = none of them
    if (at && (letter(s[at - 1]) || s[at - 1] == '-' || s[at - 1] == '.')) return 0; auto run = [&](size_t i, size_t n) { size_t e = skip(s, i, hex); return e == i + n; };
    if (run(at, 8) && at + 36 <= s.size() && s[at + 8] == '-' && run(at + 9, 4) && s[at + 13] == '-' && run(at + 14, 4) && s[at + 18] == '-' && run(at + 19, 4) && s[at + 23] == '-' && run(at + 24, 12)) return at + 36;
    if (at + 17 <= s.size() && (s[at + 2] == ':' || s[at + 2] == '-')) { bool ok = true; for (int i = 0; i < 6; i++) ok &= run(at + (size_t)i * 3, 2) && (i == 5 || s[at + (size_t)i * 3 + 2] == s[at + 2]); if (ok) return at + 17; }
    if (!s.compare(at, 6, "S-1-5-")) { size_t e = skip(s, at + 4, [](char c) { return digit(c) || c == '-'; }); if (e - at > 12) return e; }
    if (digit(s[at])) { int parts = 0; size_t i = at; for (; parts < 4; parts++) { size_t e = skip(s, i, digit); if (e == i || e - i > 3 || atoi(s.substr(i, e - i).c_str()) > 255) break; i = e; if (parts < 3) { if (i >= s.size() || s[i] != '.') break; i++; } } if (parts == 4 && (i == s.size() || (s[i] != '.' && !letter(s[i])))) return i; }
    size_t e = skip(s, at, hex); return e - at >= 20 && (e == s.size() || !letter(s[e])) ? e : 0;
}
string Cleaner::clean(const string& t) const {
    string o; for (size_t a = 0; a < t.size();) {
        size_t b = std::min(t.find('\n', a), t.size()); string s = t.substr(a, b - a), r; a = b + 1;
        for (size_t i = 0; i < s.size();) {
            const bool fresh = !i || !letter(s[i - 1]) || (i > 2 && !s.compare(i - 3, 2, "\xE2\x80")); bool done = false;
            if (fresh) for (auto& [p, instead] : places) if (same_at(s, i, p, true) && (i + p.size() == s.size() || !letter(s[i + p.size()]))) { r += instead; i += p.size(); done = true; break; }       // what lies below is kept, and looked at like the rest
            if (done) continue;
            const bool drive = fresh && i + 2 < s.size() && ((s[i] >= 'A' && s[i] <= 'Z') || (s[i] >= 'a' && s[i] <= 'z')) && s[i + 1] == ':' && (s[i + 2] == '/' || s[i + 2] == '\\'), far_ = s[i] == '\\' && i + 2 < s.size() && s[i + 1] == '\\' && (letter(s[i + 2]) || s[i + 2] == '?' || s[i + 2] == '.');
            bool unix_ = false; if (fresh && s[i] == '/') for (auto x : { "/home/", "/run/", "/media/", "/mnt/", "/users/", "/var/" }) unix_ |= same_at(s, i, x, false);
            if (drive || far_ || unix_) { size_t from = i + (far_ && (s[i + 2] == '?' || s[i + 2] == '.') ? 3 : 0), e = path_end(s, from), dot = s.find_last_of("./\\", e ? e - 1 : 0); r += "<elsewhere>"; if (dot != s.npos && dot > i && s[dot] == '.' && e - dot <= 5 && s.find(' ', dot) >= e) r += s.substr(dot, e - dot); i = e; continue; }
            if (size_t e = number_of_a_thing(s, i)) { r += "<number>"; i = e; continue; }
            if (fresh && letter(s[i])) {                              // an address for mail; "Anna's Headphones"
                auto part = [](char c) { return letter(c) || c == '.' || c == '_' || c == '-' || c == '+'; }; size_t e = skip(s, i, part); if (e < s.size() && s[e] == '@') { size_t f = skip(s, e + 1, part); if (f > e + 1 && s.find('.', e) < f) { r += "<mail>"; i = f; continue; } }
                for (auto& w : words) if (same_at(s, i, w, false) && !in_word(s, i + w.size())) { r += "<name>"; i += w.size(); done = true; break; } if (done) continue;
                e = i; while (in_word(s, e)) e++; size_t q = !s.compare(e, 2, "'s") ? 2 : !s.compare(e, 4, "\xE2\x80\x99s") ? 4 : 0; const string who = s.substr(i, e - i); if (q && ((s[i] >= 'A' && s[i] <= 'Z') || s[i] & 0x80) && !in_word(s, e + q) && who != "Sony" && who != "It" && who != "That" && who != "Nobody" && who != "PC") { r += "<name>" + s.substr(e, q); i = e + q; continue; } }
            r += s[i++];
        }
        o += r; if (b < t.size()) o += '\n';
    } return o;
}
#ifndef _WIN32
#include "../../runtime/linux/report_here.inl"
#else
void know_this_pc(Cleaner& c) {
    auto env = [](const wchar_t* n) { wchar_t b[1024]; DWORD k = GetEnvironmentVariableW(n, b, 1024); return k && k < 1024 ? narrow(b) : string(); }; for (auto n : { L"USERNAME", L"COMPUTERNAME", L"USERDOMAIN", L"USERDNSDOMAIN", L"USERDOMAIN_ROAMINGPROFILE" }) c.word(env(n)); wchar_t b[1024]; DWORD n = 1024;
    if (GetUserNameW(b, &n)) { c.word(narrow(b)); USER_INFO_2* u = nullptr; if (!NetUserGetInfo(nullptr, b, 2, (BYTE**)&u) && u) { if (u->usri2_full_name) c.word(narrow(u->usri2_full_name)); NetApiBufferFree(u); } } for (auto f : { ComputerNameNetBIOS, ComputerNameDnsHostname, ComputerNameDnsDomain }) { n = 1024; if (GetComputerNameExW(f, b, &n)) c.word(narrow(b)); }
    for (auto p : { L"USERPROFILE", L"HOMEPATH", L"OneDrive" }) if (string s = env(p); !s.empty()) c.word(s.substr(s.find_last_of("/\\") + 1)); for (auto v : { L"RegisteredOwner", L"RegisteredOrganization" }) { DWORD k = sizeof b; if (!RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", v, RRF_RT_REG_SZ, nullptr, b, &k)) c.word(narrow(b)); }
}
// ---- the PC, as far as it matters: what it is, not whose
static string about(const std::vector<std::pair<string, string>>& more) {
    string t = game_file().title + ", PC version: a report\nMade on the player's own PC and looked at before it is passed on. Names, folders and numbers of devices were taken out.\n\n"; auto line = [&](const string& a, const string& b) { if (!b.empty()) t += a + ": " + b + "\n"; }; for (auto& [a, b] : more) line(a, b);
    int r[4]; char brand[49]{}; __cpuid(r, (int)0x80000000); if ((unsigned)r[0] >= 0x80000004) for (int i = 0; i < 3; i++) { __cpuid(r, (int)0x80000002 + i); memcpy(brand + i * 16, r, 16); } string b = brand; b.erase(0, std::min(b.find_first_not_of(' '), b.size())); while (!b.empty() && b.back() == ' ') b.pop_back(); line("processor", b + ", " + std::to_string(std::thread::hardware_concurrency()) + " threads");
    MEMORYSTATUSEX m{ sizeof m }; if (GlobalMemoryStatusEx(&m)) line("memory", std::format("{:.0f} GB, {:.0f} GB of it free", (double)m.ullTotalPhys / (1 << 30), (double)m.ullAvailPhys / (1 << 30)));
    OSVERSIONINFOW v{ sizeof v }; using Ask = LONG(WINAPI*)(OSVERSIONINFOW*); if (auto f = (Ask)(void*)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion")) f(&v); wchar_t w[64] = {}; DWORD k = sizeof w; RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", L"DisplayVersion", RRF_RT_REG_SZ, nullptr, w, &k); line("Windows", std::format("{}.{}.{} {}", v.dwBuildNumber >= 22000 ? 11 : v.dwMajorVersion, v.dwMinorVersion, v.dwBuildNumber, narrow(w)));
    IDXGIFactory1* f = nullptr; if (SUCCEEDED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), (void**)&f))) { IDXGIAdapter1* a = nullptr; for (UINT i = 0; f->EnumAdapters1(i, &a) == S_OK; i++) { DXGI_ADAPTER_DESC1 d; LARGE_INTEGER u{}; if (SUCCEEDED(a->GetDesc1(&d)) && !(d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) { a->CheckInterfaceSupport(__uuidof(IDXGIDevice), &u); if (string g = std::format("{}, {} MB, driver {}.{}.{}.{}", narrow(d.Description), d.DedicatedVideoMemory >> 20, HIWORD(u.HighPart), LOWORD(u.HighPart), HIWORD(u.LowPart), LOWORD(u.LowPart)); t.find(g) == string::npos) line("graphics card", g); } a->Release(); } f->Release(); }
    struct Screens { string t; } s; EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR h, HDC, LPRECT, LPARAM p) -> BOOL { MONITORINFOEXW i{}; i.cbSize = sizeof i; DEVMODEW d{}; d.dmSize = sizeof d; if (GetMonitorInfoW(h, &i) && EnumDisplaySettingsW(i.szDevice, ENUM_CURRENT_SETTINGS, &d)) ((Screens*)p)->t += std::format("{}{} x {}, {} Hz{}", ((Screens*)p)->t.empty() ? "" : "; ", d.dmPelsWidth, d.dmPelsHeight, d.dmDisplayFrequency, i.dwFlags & MONITORINFOF_PRIMARY ? " (main)" : ""); return TRUE; }, (LPARAM)&s); line("displays", s.t); return t;
}
#endif
// ---- the speed of the last two minutes
static std::mutex speed_lock; struct Second { int64_t at = -1; int pictures = 0; double longest = 0; }; static std::array<Second, 120> speed; static double speed_last = -1;
void speed_note(double t) { std::lock_guard l(speed_lock); const int64_t s = (int64_t)t; Second& x = speed[(size_t)s % speed.size()]; if (x.at != s) x = { s, 0, 0 }; x.pictures++; if (speed_last >= 0 && t > speed_last) x.longest = std::max(x.longest, t - speed_last); speed_last = t; }
string speed_words() {
    std::vector<Second> v; { std::lock_guard l(speed_lock); for (auto& x : speed) if (x.at >= 0) v.push_back(x); } if (v.empty()) return "no picture was shown yet\n"; std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.at < b.at; }); int64_t last = v.back().at; std::erase_if(v, [&](auto& x) { return x.at <= last - (int64_t)speed.size(); });
    double sum = 0, worst = 0; for (auto& x : v) sum += x.pictures, worst = std::max(worst, x.longest); string t = std::format("the last {} seconds with pictures: {:.1f} a second on average, the longest picture {:.0f} ms\nsecond  pictures  longest (ms)\n", v.size(), sum / (double)v.size(), worst * 1000); for (auto& x : v) t += std::format("{:6}  {:8}  {:12.1f}\n", x.at, x.pictures, x.longest * 1000); return t;
}
// ---- the parts
static string cut(const string& t) { constexpr size_t head = 300000, tail = 2000000; if (t.size() <= head + tail) return t; size_t a = t.rfind('\n', head), b = t.find('\n', t.size() - tail); if (a == t.npos || b == t.npos) a = head, b = t.size() - tail; return t.substr(0, a) + "\n... (" + size_of(b - a) + " left out here) ...\n" + t.substr(b + 1); }
static Cleaner cleaner_for(const fs::path& data, const fs::path& program, const Cleaner* own, Ini& i) {
    Cleaner c; if (own) c = *own; else know_this_pc(c); string setup; read_file((data / "user/setup.ini").wstring(), setup); i.parse(setup); c.place(data, "<game>"); if (!program.empty() && program != data) c.place(program, "<program>");
    static const struct { const char *name, *instead; } kPlaces[] = { { "disc", "<disc>" }, { "update", "<update>" }, { "decrypt", "<RPCS3>" }, { "rpcs3_from", "<your RPCS3>" }, { "disc_from", "<your copy of the disc>" }, { "update_from", "<your copy of the update>" } }; for (auto& p : kPlaces) if (string v; i.find("setup", p.name, v) && !v.empty()) if (fs::path x = fs::u8path(v); x.is_absolute()) c.place(x, p.instead);
    return c;
}
string clean_line(const string& line, const fs::path& data, const fs::path& program, const Cleaner* own) { Ini i; return cleaner_for(data, program, own, i).clean(line); }
string text_for_launcher(const string& how, const fs::path& data, const fs::path& program, const Cleaner* own) {
    Ini i; string t = cleaner_for(data, program, own, i).clean(how) + "\r\n"; for (auto& p : report_parts(data, program, {}, own)) if (p.file == "about.txt" || p.file == "log.txt" || p.file == "setup.txt") { string x = p.text; if (x.size() > 200000) x = x.substr(0, 20000) + "\n[...]\n" + x.substr(x.size() - 180000); t += "\r\n===== " + p.file + "\r\n" + x; } return t;
}
std::vector<ReportPart> report_parts(const fs::path& data, const fs::path& program, const std::vector<std::pair<string, string>>& more, const Cleaner* own) {
    Ini i; const Cleaner c = cleaner_for(data, program, own, i);
    static const struct { const char *from, *file, *what; } kFiles[] = { { "build/run/log.txt", "log.txt", "Log of the game" }, { "build/run/log_before.txt", "log_before.txt", "Log of the time before" }, { "build/run/log_card_lost.txt", "log_card_lost.txt", "Log of a lost graphics card" }, { "logs/installed.txt", "installed.txt", "Log of the installation" }, { "logs/setup.txt", "setup.txt", "Log of the last start" }, { "logs/setup_before.txt", "setup_before.txt", "Log of the start before" }, { "user/slow_places.txt", "slow_places.txt", "The slowest places, noted by the game while it is played" }, { "user/settings.ini", "settings.ini", "Your settings" }, { "user/setup.ini", "setup.ini", "What the setup remembers" } };
    std::vector<ReportPart> v; string port, t; const size_t kPort = game_file().title.size() + 10; for (auto& f : kFiles) { if (!read_file((data / f.from).wstring(), t) || t.empty()) continue; if (port.empty()) if (size_t a = t.find(game_file().title + ", PC port "); a != t.npos) port = t.substr(a + kPort, t.find_first_of("\r\n", a) - a - kPort);
        if (string(f.file) == "settings.ini") { Ini s; s.parse(t); if (string d; s.find("sound", "device", d) && d != "auto") s.set("sound", "device", "another one than Windows' choice"); t = s.text(); } if (string(f.file) == "setup.ini") { string o; for (size_t a = 0; a < t.size();) { const size_t b = std::min(t.find('\n', a), t.size()); if (t.compare(a, 6, "driver")) o += t.substr(a, b - a) + "\n"; a = b + 1; } t = o; }      // driver: a list of everything on this PC that shows pictures, other programs too
        v.push_back({ f.file, f.what, c.clean(cut(t)) }); }
    // the logs of the starts before (app.cpp, keep_log), and what a freeze has written: which thread waited for what. The memory of the game, where a test version writes it, never: it holds parts of the game
    const auto newest = [](const fs::path& d, size_t most, bool folders) { std::vector<fs::path> r; std::error_code e; for (auto i = fs::directory_iterator(d, e); !e && i != fs::directory_iterator(); i.increment(e)) if (std::error_code w; i->is_directory(w) == folders) r.push_back(i->path()); std::sort(r.begin(), r.end(), std::greater<>()); if (r.size() > most) r.resize(most); return r; };
    for (auto& f : newest(data / "logs/games", 4, false)) if (read_file(f.wstring(), t) && !t.empty()) v.push_back({ "log " + utf8(f.filename()), "Log of an earlier start", c.clean(cut(t)) });
    for (auto& d : newest(data / "reports", 3, true)) if (read_file((d / "threads.txt").wstring(), t) && !t.empty()) v.push_back({ utf8(d.filename()) + ".txt", "What the game was doing when it froze", c.clean(cut(t)) });
    // the tape (runtime/src/tape.cpp): what the game got from the controllers, to do the same again. It holds numbers and names of the game's own files, nothing that somebody has typed
    static const struct { const char *file, *what; } kTapes[] = { { "tape.txt", "The buttons and the mouse, as the game got them" }, { "tape_part.txt", "The same, the piece before" }, { "tape_before.txt", "The same, of the start before" } };
    for (auto& x : kTapes) if (read_file((data / "build/run" / x.file).wstring(), t) && t.starts_with("tape 1 ")) v.push_back({ x.file, x.what, t });
    auto all = more; if (!port.empty()) all.insert(all.begin(), { "version of the port", port }); if (string x; read_file((data / "user/settings.ini").wstring(), x)) { Ini s; s.parse(x); string o; if (s.find("extras", "on", o) && o == "1") { string l = "on"; for (const char* k : { "levels", "unlocked", "weapons", "invincible", "ammo" }) if (s.find("extras", k, o) && o == "1") l += string(", ") + k; all.push_back({ "extras (PC SETTINGS)", l }); } } if (string g; i.find("setup", "version", g)) all.push_back({ "version of the game", g }); v.insert(v.begin(), { { "about.txt", "This PC and the versions", c.clean(about(all)) }, { "speed.txt", "Pictures a second", speed_words() } }); string list = "What is in this report:\n"; for (auto& p : v) list += "  " + p.file + ": " + p.what + ", " + size_of(p.text.size()) + "\n"; v[0].text += "\n" + list + "Not in it: the game, saved games, pictures, names.\n"; return v;
}
string size_of(uint64_t n) { return n < 1024 ? "1 KB" : n < 10 << 20 ? std::to_string((n + 512) >> 10) + " KB" : std::to_string((n + (1 << 19)) >> 20) + " MB"; }
// ---- .zip: each part packed with the plain form of "deflate" (RFC 1951, fixed codes)
static uint32_t crc(const string& s) { static const auto t = [] { std::array<uint32_t, 256> t{}; for (uint32_t i = 0; i < 256; i++) { uint32_t c = i; for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ c >> 1 : c >> 1; t[i] = c; } return t; }(); uint32_t c = ~0u; for (unsigned char x : s) c = t[(c ^ x) & 255] ^ c >> 8; return ~c; }
static string deflated(const string& s) {
    string o; uint32_t hold = 0; int have = 0; auto put = [&](uint32_t x, int n) { hold |= x << have; have += n; while (have >= 8) { o += (char)hold; hold >>= 8; have -= 8; } }; auto code = [&](uint32_t x, int n) { uint32_t r = 0; for (int i = 0; i < n; i++) r |= (x >> i & 1) << (n - 1 - i); put(r, n); };       // the codes come with their first bit first
    auto symbol = [&](int x) { if (x < 144) code(0x30 + (uint32_t)x, 8); else if (x < 256) code(0x190 + (uint32_t)x - 144, 9); else if (x < 280) code((uint32_t)x - 256, 7); else code(0xC0 + (uint32_t)x - 280, 8); };
    static const uint16_t kLen[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 }, kFar[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
    std::vector<int> last(1 << 15, -1), before(s.size(), -1); auto key = [&](size_t i) { return ((uint32_t)(unsigned char)s[i] << 16 | (uint32_t)(unsigned char)s[i + 1] << 8 | (unsigned char)s[i + 2]) * 2654435761u >> 17; }; auto note = [&](size_t i) { if (i + 3 <= s.size()) { before[i] = last[key(i)]; last[key(i)] = (int)i; } }; put(1, 1); put(1, 2);
    for (size_t i = 0; i < s.size();) {
        int best = 0, away = 0; if (i + 3 <= s.size()) for (int j = last[key(i)], tries = 0; j >= 0 && i - (size_t)j <= 32768 && tries < 32; j = before[(size_t)j], tries++) { int n = 0; while (n < 258 && i + (size_t)n < s.size() && s[(size_t)j + (size_t)n] == s[i + (size_t)n]) n++; if (n > best) best = n, away = (int)(i - (size_t)j); }
        if (best < 3) { symbol((unsigned char)s[i]); note(i++); continue; } int l = 28; while (kLen[l] > best) l--; symbol(257 + l); put((uint32_t)(best - kLen[l]), l < 8 || l == 28 ? 0 : l / 4 - 1); int d = 29; while (kFar[d] > away) d--; code((uint32_t)d, 5); put((uint32_t)(away - kFar[d]), d < 4 ? 0 : d / 2 - 1); while (best--) note(i++); }
    symbol(256); put(0, 7); return o;
}
string zip_of(const std::vector<ReportPart>& v, int64_t when) {
    string o, end; auto n = [](string& s, uint32_t x, int bytes) { while (bytes--) { s += (char)x; x >>= 8; } }; std::tm m{}; __time64_t t = when; _localtime64_s(&m, &t); const uint32_t time = (uint32_t)(m.tm_hour << 11 | m.tm_min << 5 | m.tm_sec / 2), day = (uint32_t)((m.tm_year - 80) << 9 | (m.tm_mon + 1) << 5 | m.tm_mday);
    for (auto& p : v) { const string d = deflated(p.text); string h; n(h, 20, 2); n(h, 0x800, 2); n(h, 8, 2); n(h, time, 2); n(h, day, 2); n(h, crc(p.text), 4); n(h, (uint32_t)d.size(), 4); n(h, (uint32_t)p.text.size(), 4); n(h, (uint32_t)p.file.size(), 2); n(h, 0, 2);
        n(end, 0x02014B50, 4); n(end, 20, 2); end += h; n(end, 0, 2); n(end, 0, 2); n(end, 0, 2); n(end, 0, 4); n(end, (uint32_t)o.size(), 4); end += p.file; n(o, 0x04034B50, 4); o += h + p.file + d; }
    const uint32_t at = (uint32_t)o.size(); o += end; n(o, 0x06054B50, 4); n(o, 0, 4); n(o, (uint32_t)v.size(), 2); n(o, (uint32_t)v.size(), 2); n(o, (uint32_t)end.size(), 4); n(o, at, 4); n(o, 0, 2); return o;
}
string report_save(const std::vector<ReportPart>& v, const fs::path& folder, fs::path& out) {
    std::error_code e; fs::create_directories(folder, e); __time64_t t = _time64(nullptr); std::tm m{}; _localtime64_s(&m, &t); char b[64]; strftime(b, sizeof b, (utf8(program_name()) + " report %Y-%m-%d %H-%M-%S.zip").c_str(), &m); out = folder / b; if (!write_file(out.wstring(), zip_of(v, t))) return "The report cannot be written: there is no room, or the folder is write-protected."; return "";
}
}
