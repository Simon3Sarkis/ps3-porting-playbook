// See new_version.h
#include "new_version.h"
#include "game_file.h"
#ifdef _WIN32
#include <windows.h>
#include <winhttp.h>
#pragma comment(lib, "winhttp.lib")
#else
#include <cstdio>
#include <sys/wait.h>
#endif
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>
namespace tmx::newer {
using std::string; bool wanted;
// ---- the answer: JSON, only as much of it as is needed. Anything that is not right gives nothing, never half of it
struct Json { char kind = 0; string text; std::map<string, Json> of; std::vector<Json> list; const Json& at(const char* k) const { static const Json none; auto i = of.find(k); return i == of.end() ? none : i->second; } };
struct Reader {
    const string& s; size_t i = 0; int depth = 0; bool bad = false; void gap() { while (i < s.size() && strchr(" \t\r\n", s[i])) i++; } bool take(char c) { gap(); if (i < s.size() && s[i] == c) { i++; return true; } return false; }
    static void put(string& o, uint32_t c) { if (c < 0x80) o += (char)c; else if (c < 0x800) { o += (char)(0xC0 | c >> 6); o += (char)(0x80 | (c & 63)); } else if (c < 0x10000) { o += (char)(0xE0 | c >> 12); o += (char)(0x80 | (c >> 6 & 63)); o += (char)(0x80 | (c & 63)); } else { o += (char)(0xF0 | c >> 18); o += (char)(0x80 | (c >> 12 & 63)); o += (char)(0x80 | (c >> 6 & 63)); o += (char)(0x80 | (c & 63)); } }
    uint32_t four() { uint32_t v = 0; for (int k = 0; k < 4; k++, i++) { const char c = i < s.size() ? s[i] : 0; const int d = c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1; if (d < 0) { bad = true; return 0; } v = v << 4 | (uint32_t)d; } return v; }
    string word() {
        string o; if (!take('"')) { bad = true; return o; } for (;;) { if (i >= s.size()) { bad = true; return o; } const char c = s[i++]; if (c == '"') return o; if (c != '\\') { o += c; continue; } const char e = i < s.size() ? s[i++] : 0;
            switch (e) { case 'n': o += '\n'; break; case 't': o += '\t'; break; case 'r': case 'b': case 'f': break; case '"': case '\\': case '/': o += e; break; case 'u': { uint32_t v = four(); if (v >= 0xD800 && v < 0xDC00 && i + 1 < s.size() && s[i] == '\\' && s[i + 1] == 'u') { i += 2; const uint32_t w = four(); v = w >= 0xDC00 && w < 0xE000 ? 0x10000 + ((v - 0xD800) << 10) + (w - 0xDC00) : '?'; } put(o, v >= 0xD800 && v < 0xE000 ? '?' : v); break; } default: bad = true; return o; } }
    }
    Json value() {
        Json j; gap(); if (i >= s.size() || ++depth > 40) { bad = true; return j; } const char c = s[i];
        if (c == '"') j.kind = 's', j.text = word(); else if (c == '{') { i++; j.kind = 'o'; if (!take('}')) do { gap(); string k = word(); if (bad || !take(':')) { bad = true; break; } j.of[k] = value(); } while (!bad && take(',')); if (!bad && !j.of.empty() && !take('}')) bad = true; }
        else if (c == '[') { i++; j.kind = 'l'; if (!take(']')) { do j.list.push_back(value()); while (!bad && take(',')); if (!bad && !take(']')) bad = true; } }
        else { j.kind = 'w'; while (i < s.size() && !strchr(",]} \t\r\n", s[i])) j.text += s[i++]; if (j.text.empty()) bad = true; } depth--; return j;
    }
};
int compare(const string& a, const string& b) {
    for (size_t i = 0, k = 0; i < a.size() || k < b.size();) { auto next = [](const string& s, size_t& p) { unsigned v = 0; while (p < s.size() && s[p] >= '0' && s[p] <= '9') { if (v < 100000000) v = v * 10 + (unsigned)(s[p] - '0'); p++; } while (p < s.size() && s[p] != '.') p++; if (p < s.size()) p++; return v; }; const unsigned x = next(a, i), y = next(b, k); if (x != y) return x < y ? -1 : 1; } return 0;
}
static bool version_like(const string& v) { if (v.empty() || v.size() > 20 || v.front() == '.' || v.back() == '.') return false; for (char c : v) if (!(c >= '0' && c <= '9') && c != '.') return false; return v.find('.') != v.npos; }
Release read(const string& json, const string& repo, const string& ending, const string& mine) {
    Release r; r.trouble = "odd"; Reader q{ json }; const Json j = q.value(); if (q.bad || j.kind != 'o') return r; string v = j.at("tag_name").text; if (!v.empty() && (v[0] == 'v' || v[0] == 'V')) v.erase(0, 1); if (!version_like(v) || j.at("draft").text == "true" || j.at("prerelease").text == "true") return r;
    r.version = v; r.notes = j.at("body").text; r.newer = compare(v, mine) > 0; const string from = "https://github.com/" + repo + "/releases/download/"; r.page = "https://github.com/" + repo + "/releases/tag/" + j.at("tag_name").text;
    for (auto& a : j.at("assets").list) {
        const string name = a.at("name").text, url = a.at("browser_download_url").text, sum = a.at("digest").text; if (name.size() <= ending.size() || name.compare(name.size() - ending.size(), ending.size(), ending) || name.find_first_of("/\\:*?\"<>|") != name.npos) continue;
        if (url.compare(0, from.size(), from) || sum.compare(0, 7, "sha256:") || sum.size() != 71 || sum.find_first_not_of("0123456789abcdef", 7) != sum.npos) return r; r.file = name; r.url = url; r.sha256 = sum.substr(7); r.bytes = strtoull(a.at("size").text.c_str(), nullptr, 10); break; }
    if (r.file.empty() || r.bytes < 1000 || r.bytes > 4000000000ull) return r; r.there = true; r.trouble.clear(); return r;      // the page has a checksum for every file by itself ("digest"); a file without one is not taken
}
// ---- the question
static const string& repo() { return game_file().page; }
bool has_page() { return !repo().empty(); } string page() { return "https://github.com/" + repo() + "/releases"; }
bool brought_by_launcher() { const char* v = getenv("RECOMPLAUNCHER"); return v && *v && strcmp(v, "0"); }
#ifndef _WIN32
static const char kEnding[] = "-Linux-x64.tar.gz";
static string get(string& trouble) {                                    // the setup of the installation asks (linux_setup/engine/newer.py, raw): it has what a safe connection needs
    trouble = "net"; const char* s = getenv("PORT_SETUP"); if (!s || !*s || strchr(s, '"') || strchr(s, '$') || strchr(s, '`') || strchr(s, '\\')) return {}; FILE* p = popen(("\"" + string(s) + "\" --new-version raw 2>/dev/null").c_str(), "r"); if (!p) return {}; string o; char b[8192]; while (size_t n = fread(b, 1, sizeof b, p)) if (o.size() < 2000000) o.append(b, n);
    const int r = pclose(p), code = WIFEXITED(r) ? WEXITSTATUS(r) : -1; if (code) { trouble = code == 11 ? "none" : code == 12 ? "busy" : "net"; return {}; } trouble.clear(); return o;
}
#else
static const char kEnding[] = "-Windows-x64.zip";
static string get(string& trouble) {
    struct Close { HINTERNET h = nullptr; ~Close() { if (h) WinHttpCloseHandle(h); } } s, c, r; trouble = "net"; string path = "/repos/" + repo() + "/releases/latest"; std::wstring host = L"api.github.com"; INTERNET_PORT port = INTERNET_DEFAULT_HTTPS_PORT; DWORD safe = WINHTTP_FLAG_SECURE;
    if (const char* t = getenv("TMX_FETCH_FROM"); t && !strncmp(t, "http://127.0.0.1:", 17)) host = L"127.0.0.1", port = (INTERNET_PORT)atoi(t + 17), safe = 0, path = "/latest.json";      // tests: a page on this PC, and only on this PC
    s.h = WinHttpOpen(L"setup/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0); if (!s.h) return {}; WinHttpSetTimeouts(s.h, 8000, 8000, 10000, 10000); c.h = WinHttpConnect(s.h, host.c_str(), port, 0); if (!c.h) return {};
    r.h = WinHttpOpenRequest(c.h, L"GET", std::wstring(path.begin(), path.end()).c_str(), nullptr, nullptr, nullptr, safe); if (!r.h) return {}; DWORD no = WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_AUTHENTICATION; WinHttpSetOption(r.h, WINHTTP_OPTION_DISABLE_FEATURE, &no, sizeof no);
    if (!WinHttpSendRequest(r.h, L"Accept: application/vnd.github+json", (DWORD)-1, nullptr, 0, 0, 0) || !WinHttpReceiveResponse(r.h, nullptr)) return {}; DWORD code = 0, n = sizeof code; if (!WinHttpQueryHeaders(r.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &code, &n, nullptr)) return {};
    if (code != 200) { trouble = code == 404 ? "none" : code == 403 || code == 429 ? "busy" : "net"; return {}; } string o; char b[8192]; for (DWORD got = 0;;) { if (!WinHttpReadData(r.h, b, sizeof b, &got)) return {}; if (!got) break; o.append(b, got); if (o.size() > 2000000) { trouble = "odd"; return {}; } } trouble.clear(); return o;
}
#endif
Release look() { Release r; if (!has_page()) { r.trouble = "none"; return r; } string t; const string j = get(t); if (!t.empty()) { r.trouble = t; return r; } return read(j, repo(), kEnding, game_file().version); }
static std::mutex m; static State state_ = State::NOTHING; static Release found_;
void ask() { { std::lock_guard l(m); if (state_ == State::ASKING) return; state_ = State::ASKING; } std::thread([] { Release r = look(); std::lock_guard l(m); found_ = std::move(r); state_ = State::ASKED; }).detach(); }
State state() { std::lock_guard l(m); return state_; } Release found() { std::lock_guard l(m); return found_; }
}
