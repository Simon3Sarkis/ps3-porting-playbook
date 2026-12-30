// Text, environment, programs loaded at run time. A wchar_t has 4 bytes here: one is always one character
#include "host.h"
#include <clocale>
#include <cwctype>
#include <dlfcn.h>
#include <vector>
using namespace tmx::host;
static void put(std::string& s, unsigned c) { if (c < 0x80) s += (char)c; else if (c < 0x800) { s += (char)(0xC0 | c >> 6); s += (char)(0x80 | (c & 63)); } else if (c < 0x10000) { s += (char)(0xE0 | c >> 12); s += (char)(0x80 | (c >> 6 & 63)); s += (char)(0x80 | (c & 63)); } else { s += (char)(0xF0 | c >> 18); s += (char)(0x80 | (c >> 12 & 63)); s += (char)(0x80 | (c >> 6 & 63)); s += (char)(0x80 | (c & 63)); } }
static std::string narrow(const wchar_t* w, size_t n) { std::string s; s.reserve(n + 8); for (size_t i = 0; i < n; i++) { unsigned c = (unsigned)w[i]; if (c >= 0xD800 && c < 0xDC00 && i + 1 < n && (unsigned)w[i + 1] - 0xDC00u < 0x400) c = 0x10000 + ((c - 0xD800) << 10) + ((unsigned)w[++i] - 0xDC00); else if (c > 0x10FFFF || (c >= 0xD800 && c < 0xE000)) c = 0xFFFD; put(s, c); } return s; }
static std::wstring widen(const char* a, size_t n, bool* bad) {
    std::wstring r; r.reserve(n); auto* s = (const unsigned char*)a; for (size_t i = 0; i < n;) { unsigned c = s[i]; int k = c < 0x80 ? 0 : c >= 0xC2 && c < 0xE0 ? 1 : c >= 0xE0 && c < 0xF0 ? 2 : c >= 0xF0 && c < 0xF5 ? 3 : -1; bool ok = k >= 0 && i + (size_t)k < n + 0; unsigned v = k == 0 ? c : k == 1 ? c & 31 : k == 2 ? c & 15 : c & 7;
        for (int j = 1; ok && j <= k; j++) { if ((s[i + (size_t)j] & 0xC0) != 0x80) ok = false; else v = v << 6 | (s[i + (size_t)j] & 63); } if (ok && ((k == 2 && (v < 0x800 || (v >= 0xD800 && v < 0xE000))) || (k == 3 && (v < 0x10000 || v > 0x10FFFF)))) ok = false; if (!ok) { if (bad) *bad = true; r += (wchar_t)0xFFFD; i++; } else { r += (wchar_t)v; i += (size_t)k + 1; } } return r;
}
std::string tmx::host::utf8(const wchar_t* w) { return narrow(w, wcslen(w)); }
std::wstring tmx::host::wide(const char* s) { return widen(s, strlen(s), nullptr); }
std::wstring tmx::host::wide(const std::string& s) { return widen(s.data(), s.size(), nullptr); }
int MultiByteToWideChar(UINT, DWORD flags, LPCSTR s, int n, LPWSTR to, int room) { size_t k = n < 0 ? strlen(s) + 1 : (size_t)n; bool bad = false; std::wstring w = widen(s, k, &bad); if (bad && flags & MB_ERR_INVALID_CHARS) return fail(1113); if (!room) return (int)w.size(); if ((int)w.size() > room) return fail(122); wmemcpy(to, w.data(), w.size()); return (int)w.size(); }
int WideCharToMultiByte(UINT, DWORD, LPCWSTR w, int n, LPSTR to, int room, LPCSTR, BOOL*) { std::string s = narrow(w, n < 0 ? wcslen(w) + 1 : (size_t)n); if (!room) return (int)s.size(); if ((int)s.size() > room) return fail(122); memcpy(to, s.data(), s.size()); return (int)s.size(); }
static wchar_t up(wchar_t c) {                                        // the languages the game speaks, whatever the system's language is set to
    if (c < 0x80) return c >= 'a' && c <= 'z' ? c - 32 : c; if ((c >= 0xE0 && c <= 0xFE && c != 0xF7) || (c >= 0x430 && c <= 0x44F) || (c >= 0x3B1 && c <= 0x3C9 && c != 0x3C2)) return c - 32; if (c == 0xFF) return 0x178; if (c >= 0x450 && c <= 0x45F) return c - 80;
    if ((c >= 0x100 && c <= 0x137) || (c >= 0x14A && c <= 0x177) || (c >= 0x460 && c <= 0x4FF)) return c == 0x131 || c == 0x138 ? c : c & ~1; if ((c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E)) return c & 1 ? c : c - 1; return c;
}
static wchar_t down(wchar_t c) { if (c < 0x80) return c >= 'A' && c <= 'Z' ? c + 32 : c; for (wchar_t d : { c + 32, c + 1, c + 80 }) if (up(d) == c) return d; return c; }
DWORD CharUpperBuffW(LPWSTR s, DWORD n) { for (DWORD i = 0; i < n; i++) s[i] = up(s[i]); return n; }
DWORD CharLowerBuffW(LPWSTR s, DWORD n) { for (DWORD i = 0; i < n; i++) s[i] = down(s[i]); return n; }
LPWSTR CharUpperW(LPWSTR s) { if ((size_t)s < 0x110000) return (LPWSTR)(size_t)up((wchar_t)(size_t)s); CharUpperBuffW(s, (DWORD)wcslen(s)); return s; }
LPWSTR CharLowerW(LPWSTR s) { if ((size_t)s < 0x110000) return (LPWSTR)(size_t)down((wchar_t)(size_t)s); CharLowerBuffW(s, (DWORD)wcslen(s)); return s; }
int tmx_format(wchar_t* to, size_t n, const wchar_t* format, ...) { std::wstring f = format; for (size_t i = 0; i + 1 < f.size(); i++) if (f[i] == '%' && f[i + 1] == '%') i++; else if (f[i] == '%') { size_t j = i + 1; while (j < f.size() && !iswalpha((wint_t)f[j])) j++; if (j + 1 < f.size() && f[j] == 'h' && f[j + 1] == 's') f.erase(j, 1); else if (j < f.size() && f[j] == 's') f.insert(j, 1, L'l'); else if (j < f.size() && f[j] == 'S') f[j] = 's'; } va_list a; va_start(a, format); int r = vswprintf(to, n, f.c_str(), a); va_end(a); if (r < 0 && n) to[n - 1] = 0; return r; }   // %s means wide text on Windows, %hs narrow
DWORD GetEnvironmentVariableA(LPCSTR name, LPSTR to, DWORD room) { const char* e = getenv(name); if (!e) return (DWORD)fail(203); size_t n = strlen(e); if (n + 1 > room) return (DWORD)n + 1; memcpy(to, e, n + 1); SetLastError(0); return (DWORD)n; }
DWORD GetEnvironmentVariableW(LPCWSTR name, LPWSTR to, DWORD room) { const char* e = getenv(utf8(name).c_str()); if (!e) return (DWORD)fail(203); std::wstring w = wide(e); if (w.size() + 1 > room) return (DWORD)w.size() + 1; wmemcpy(to, w.c_str(), w.size() + 1); SetLastError(0); return (DWORD)w.size(); }
BOOL SetEnvironmentVariableA(LPCSTR n, LPCSTR v) { return (v ? setenv(n, v, 1) : unsetenv(n)) == 0; }
BOOL SetEnvironmentVariableW(LPCWSTR n, LPCWSTR v) { return (v ? setenv(utf8(n).c_str(), utf8(v).c_str(), 1) : unsetenv(utf8(n).c_str())) == 0; }
const wchar_t* _wgetenv(const wchar_t* name) { static thread_local std::wstring s[4]; static thread_local int k; const char* e = getenv(utf8(name).c_str()); if (!e) return nullptr; auto& w = s[k++ & 3]; w = wide(e); return w.c_str(); }
int _wputenv_s(const wchar_t* n, const wchar_t* v) { return _putenv_s(utf8(n).c_str(), utf8(v).c_str()); }
LANGID GetUserDefaultUILanguage() { const char* e = nullptr; for (const char* n : { "LC_ALL", "LC_MESSAGES", "LANG" }) if ((e = getenv(n)) && *e) break; if (e && !strncmp(e, "fr", 2)) return 0x40C; if (e && !strncmp(e, "es", 2)) return strncmp(e, "es_ES", 5) ? 0x80A : 0xC0A; if (e && !strncmp(e, "de", 2)) return 0x407; if (e && !strncmp(e, "it", 2)) return 0x410; if (e && !strncmp(e, "nl", 2)) return 0x413; if (e && !strncmp(e, "pt", 2)) return 0x816; return 0x409; }
int MulDiv(int a, int b, int c) { if (!c) return -1; long long x = (long long)a * b, h = (c < 0 ? -(long long)c : c) / 2; return (int)((x + ((x < 0) != (c < 0) ? -h : h)) / c); }
// ---- programs loaded at run time. The port asks for Windows' names; here the same thing has another one. What does not exist stays "not there", which the port knows how to say
HMODULE LoadLibraryExW(LPCWSTR w, HANDLE, DWORD) {
    std::string n = real_path(utf8(w)), last = n.substr(n.rfind('/') + 1); std::vector<std::string> names; if (last == "vulkan-1.dll") names = { "libvulkan.so.1", "libvulkan.so" }; else if (last == "libshaderc_shared.dll") { std::string own = n.substr(0, n.size() - last.size()); names = { own + "libshaderc_shared.so.1", own + "libshaderc_shared.so", "libshaderc_shared.so.1", "libshaderc_shared.so" }; } else if (last.size() > 3 && last.find(".so") != std::string::npos) names = { n };
    for (auto& s : names) if (void* m = dlopen(s.c_str(), RTLD_NOW | RTLD_LOCAL)) return (HMODULE)m; fail(126); return nullptr;
}
HMODULE LoadLibraryW(LPCWSTR w) { return LoadLibraryExW(w, nullptr, 0); }
FARPROC tmx_vulkan(void* m, const char* n);                           // vulkan.cpp: the one library whose first function is not handed out as it is
FARPROC GetProcAddress(HMODULE m, LPCSTR n) { if (!m) return nullptr; if (FARPROC f = tmx_vulkan(m, n)) return f; return (FARPROC)dlsym(m, n); }
BOOL FreeLibrary(HMODULE m) { return m && !dlclose(m); }
HMODULE GetModuleHandleW(LPCWSTR n) { static int own; return n ? nullptr : (HMODULE)&own; }
// ---- formats: one l before d i u x X o goes away, %ls %lf %lld stay
static std::string four_bytes(const char* f) {
    std::string r; while (*f) { if (*f != '%') { r += *f++; continue; } r += *f++; if (*f == '%') { r += *f++; continue; } while (*f && !strchr("hlLqjztdiouxXeEfFgGaAcspnCS[", *f)) r += *f++; if (*f == 'l' && f[1] && strchr("diouxX", f[1])) f++; else if (*f == 'l') { r += *f++; if (*f == 'l') r += *f++; } else if (!strncmp(f, "I64", 3)) { r += "ll"; f += 3; } if (*f) { if (*f == '[') { r += *f++; if (*f == '^') r += *f++; if (*f == ']') r += *f++; while (*f && *f != ']') r += *f++; } if (*f) r += *f++; } } return r;
}
int tmx_vsnprintf(char* to, size_t n, const char* f, va_list a) { return vsnprintf(to, n, four_bytes(f).c_str(), a); }
int tmx_snprintf(char* to, size_t n, const char* f, ...) { va_list a; va_start(a, f); int r = tmx_vsnprintf(to, n, f, a); va_end(a); return r; }
int tmx_vfprintf(FILE* o, const char* f, va_list a) { return vfprintf(o, four_bytes(f).c_str(), a); }
int tmx_fprintf(FILE* o, const char* f, ...) { va_list a; va_start(a, f); int r = tmx_vfprintf(o, f, a); va_end(a); return r; }
int tmx_printf(const char* f, ...) { va_list a; va_start(a, f); int r = tmx_vfprintf(stdout, f, a); va_end(a); return r; }
int tmx_sscanf(const char* s, const char* f, ...) { va_list a; va_start(a, f); int r = vsscanf(s, four_bytes(f).c_str(), a); va_end(a); return r; }
std::wstring tmx_wide(const char* s) { return wide(s); }
