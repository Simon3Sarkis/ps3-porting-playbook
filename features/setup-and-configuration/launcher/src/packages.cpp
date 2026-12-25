// The update as Sony gives it out: five packages, each to be put on top of the one before. Their headers are open and say whose they are, which version they bring and which one they want to find.
// What is inside is encrypted, and this port has no keys: the player's own RPCS3 unpacks it (unpack_update in prepare.cpp).
#include "sources.h"
#include <algorithm>
#include <cstring>
#include <windows.h>
namespace tmx::ui {
// Sony's list for BCUS98106 (a public file for every console): version, length, SHA-1
static const struct { const char* version; uint64_t bytes; const char* sum; } kSteps[kPackages] = { { "01.01", 87218192, "3b234dfe45e774b3e2d4efcdb979d0b63845b7fd" }, { "01.02", 16464752, "acd459b4269e97776ffd49bc0a3141f56929c1b0" }, { "01.04", 24379904, "95164902847b04f47e75bd49042196e01eac7519" }, { "01.05", 17679360, "bdc9d10e862c2aa1ea957ef745e2face8e9fac50" }, { "01.06", 19434944, "b6e1c09d8d707bb8aaeca9dd160aad3739621d93" } };
// ---- folders
bool Entry::folder() const { return attributes & FILE_ATTRIBUTE_DIRECTORY; }
bool Entry::link() const { return (attributes & FILE_ATTRIBUTE_REPARSE_POINT) && IsReparseTagNameSurrogate(tag); }
bool Entry::away() const { return attributes & (FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS | FILE_ATTRIBUTE_RECALL_ON_OPEN | FILE_ATTRIBUTE_OFFLINE); }
std::wstring far_name(const fs::path& p) {
    std::error_code e; std::wstring s = fs::absolute(p, e).make_preferred().wstring(); if (s.size() < 240 || s.starts_with(L"\\\\?\\")) return s; return s.starts_with(L"\\\\") ? L"\\\\?\\UNC" + s.substr(1) : L"\\\\?\\" + s;
}
unsigned long list_folder(const fs::path& p, std::vector<Entry>& v) {
    v.clear(); std::wstring s = far_name(p); if (!s.ends_with(L'\\')) s += L'\\'; WIN32_FIND_DATAW d; HANDLE h = FindFirstFileExW((s + L"*").c_str(), FindExInfoBasic, &d, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH); if (h == INVALID_HANDLE_VALUE) { DWORD e = GetLastError(); return e == ERROR_FILE_NOT_FOUND ? 0 : e; }      // the root of an empty drive has not even "."
    do { if (wcscmp(d.cFileName, L".") && wcscmp(d.cFileName, L"..")) v.push_back({ d.cFileName, d.dwFileAttributes, d.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT ? d.dwReserved0 : 0, (uint64_t)d.nFileSizeHigh << 32 | d.nFileSizeLow }); } while (FindNextFileW(h, &d)); DWORD e = GetLastError(); FindClose(h); std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return _wcsicmp(a.name.c_str(), b.name.c_str()) < 0; }); return e == ERROR_NO_MORE_FILES ? 0 : e;
}
bool too_long(const fs::path& p, size_t below) {                      // Windows ends at 259 letters, unless both the program and the PC say otherwise
    static const bool any = [] { auto f = (BOOLEAN(NTAPI*)())(void*)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlAreLongPathsEnabled"); return f && f(); }(); std::error_code e; return !any && fs::absolute(p, e).wstring().size() + 1 + below > 259;
}
// ---- packages
std::string short_version(const std::string& v) { return v.starts_with("0") && v.size() == 5 ? v.substr(1) : v; }
static uint64_t be(const uint8_t* p, int n) { uint64_t v = 0; for (int i = 0; i < n; i++) v = v << 8 | p[i]; return v; }
bool read_package(const fs::path& p, Package& k) {
    HANDLE h = CreateFileW(far_name(p).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr); if (h == INVALID_HANDLE_VALUE) return false; std::vector<uint8_t> b(0x4000); DWORD n = 0; LARGE_INTEGER size{}; bool ok = GetFileSizeEx(h, &size) && ReadFile(h, b.data(), (DWORD)b.size(), &n, nullptr); b.resize(n);
    uint8_t end[32]; DWORD got = 0; OVERLAPPED o{}; uint64_t at = (uint64_t)std::max<int64_t>(0, size.QuadPart - 32); o.Offset = (DWORD)at; o.OffsetHigh = (DWORD)(at >> 32); ok = ok && ReadFile(h, end, 32, &got, &o) && got == 32; CloseHandle(h);
    if (!ok || b.size() < 0x80 || memcmp(b.data(), "\x7FPKG", 4) || be(&b[6], 2) != 1) return false;      // 1: for the PlayStation 3, 2 would be the PSP and the Vita
    k = {}; k.at = p; k.bytes = (uint64_t)size.QuadPart; k.should = be(&b[0x18], 8); std::string id((const char*)&b[0x30], strnlen((const char*)&b[0x30], 0x30)); if (id.size() < 16 || id[6] != '-') return false; k.title = id.substr(7, 9); k.label = id.size() > 20 ? id.substr(20) : "";      // UP9000-BCUS98106_00-...
    char t[8]; for (int i = 0; i < 20; i++) { snprintf(t, sizeof t, "%02x", end[i]); k.sum += t; }
    auto version = [&](const uint8_t* q) { snprintf(t, sizeof t, "%02x.%02x", q[0], q[1]); return std::string(t); }; uint64_t x = be(&b[8], 4), many = be(&b[12], 4);
    for (uint64_t i = 0; i < many && i < 64 && x + 8 <= b.size(); i++) { uint64_t what = be(&b[x], 4), len = be(&b[x + 4], 4); if (len > b.size() || x + 8 + len > b.size()) break; const uint8_t* q = &b[x + 8]; if (what == 8 && len >= 8) k.version = version(q + 6); else if (what == 11 && len >= 2 && be(q, 2)) k.needs = version(q); x += 8 + len; } return true;
}
std::vector<Package> packages_in(const fs::path& p, int depth, std::vector<fs::path>* broken) {      // broken: called like ours, but not even their head can be read
    std::vector<Package> v; std::vector<std::pair<fs::path, int>> todo{ { p, 0 } }; std::vector<Entry> all; Package k; for (size_t i = 0; i < todo.size() && i < 400; i++) { auto [d, deep] = todo[i]; if (list_folder(d, all)) continue; for (auto& x : all) { if (x.folder()) { if (deep < depth && !x.link() && _wcsicmp(x.name.c_str(), L"USRDIR") && _wcsicmp(x.name.c_str(), L"PS3_GAME") && _wcsicmp(x.name.c_str(), L"PS3_UPDATE")) todo.push_back({ d / x.name, deep + 1 }); } else if (x.name.size() > 4 && !_wcsicmp(x.name.c_str() + x.name.size() - 4, L".pkg") && !x.away()) { if (read_package(d / x.name, k)) v.push_back(k); else if (std::wstring n = x.name; broken && wcsstr(_wcsupr(n.data()), L"BCUS98106")) broken->push_back(d / x.name); } } } return v;
}
Steps steps_of(const std::vector<Package>& all) {
    Steps s; for (auto& step : kSteps) {
        const Package* best = nullptr; int rank = -1; for (auto& k : all) if (k.title == kTitleId && k.version == step.version) { int r = k.bytes == k.should ? 1 + (k.sum == step.sum) : 0; if (r > rank) rank = r, best = &k; }      // of two the whole one, and before that the one that Sony's list knows
        if (!best) { s.missing.push_back(step.version); continue; } s.use.push_back(*best); auto mb = [](uint64_t n) { return std::to_string((n + (1 << 19)) >> 20) + " MB"; }; if (rank || !s.cut.empty()) continue;
        s.cut = "Package " + short_version(step.version) + (best->bytes < best->should ? " is not complete: " + mb(best->bytes) + " of " + mb(best->should) + " are there." : " is damaged: it is longer than it should be.") + " Download it again."; }
    return s;
}
}
