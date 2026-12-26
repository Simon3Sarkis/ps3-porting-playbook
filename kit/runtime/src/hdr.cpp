// HDR, the part that asks Windows and the part that writes a picture file. See hdr.h.
#include "hdr.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <thread>
#include <vector>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dxgi1_6.h>
#endif
namespace tmx::rt { void log(const char* format, ...); }
namespace tmx::rt::hdr {
#ifdef _WIN32
static std::atomic<uint64_t> asked_at{ 0 }; static std::atomic<bool> watching{ false };
// What Windows says about the display under the window. DXGI is loaded only here: a system without it answers "not known", and the formats of the card decide then
static Display ask(HMONITOR m) {
    Display d; static const auto make = [] { HMODULE l = LoadLibraryW(L"dxgi.dll"); return l ? (HRESULT(WINAPI*)(REFIID, void**))(void*)GetProcAddress(l, "CreateDXGIFactory1") : nullptr; }(); static IDXGIFactory1* f; if (!make || !m) return d;
    if (f && !f->IsCurrent()) { f->Release(); f = nullptr; } if (!f && make(__uuidof(IDXGIFactory1), (void**)&f) != S_OK) { f = nullptr; return d; }
    IDXGIAdapter1* a; for (UINT i = 0; f->EnumAdapters1(i, &a) == S_OK; i++) { IDXGIOutput* o; for (UINT k = 0; a->EnumOutputs(k, &o) == S_OK; k++) { IDXGIOutput6* o6; DXGI_OUTPUT_DESC1 x; if (o->QueryInterface(__uuidof(IDXGIOutput6), (void**)&o6) == S_OK) { if (o6->GetDesc1(&x) == S_OK && x.Monitor == m) { d.known = true; d.on = x.ColorSpace == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020; d.peak = x.MaxLuminance; d.full = x.MaxFullFrameLuminance; d.least = x.MinLuminance; } o6->Release(); } o->Release(); } a->Release(); }
    MONITORINFOEXW i{}; i.cbSize = sizeof i; UINT32 paths = 0, modes = 0; if (!d.known || !GetMonitorInfoW(m, &i) || GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &paths, &modes)) return d; std::vector<DISPLAYCONFIG_PATH_INFO> p(paths); std::vector<DISPLAYCONFIG_MODE_INFO> q(modes); if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &paths, p.data(), &modes, q.data(), nullptr)) return d;
    for (UINT32 k = 0; k < paths; k++) {
        DISPLAYCONFIG_SOURCE_DEVICE_NAME n{}; n.header = { DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME, sizeof n, p[k].sourceInfo.adapterId, p[k].sourceInfo.id }; if (DisplayConfigGetDeviceInfo(&n.header) || wcscmp(n.viewGdiDeviceName, i.szDevice)) continue;
        DISPLAYCONFIG_GET_ADVANCED_COLOR_INFO c{}; c.header = { DISPLAYCONFIG_DEVICE_INFO_GET_ADVANCED_COLOR_INFO, sizeof c, p[k].targetInfo.adapterId, p[k].targetInfo.id }; if (!DisplayConfigGetDeviceInfo(&c.header)) d.able = c.advancedColorSupported;
        DISPLAYCONFIG_SDR_WHITE_LEVEL w{}; w.header = { DISPLAYCONFIG_DEVICE_INFO_GET_SDR_WHITE_LEVEL, sizeof w, p[k].targetInfo.adapterId, p[k].targetInfo.id }; if (!DisplayConfigGetDeviceInfo(&w.header)) d.sdr_white = (float)w.SDRWhiteLevel * 80 / 1000; break;
    } return d;
}
void watch(void* (*window)()) {
    if (watching.exchange(true)) return; std::thread([window] {
        for (bool first = true;; first = false, Sleep(500)) {
            if (!first && !wish.on && GetTickCount64() - asked_at > 3000) continue; HWND h = (HWND)window(); if (!h) continue; Display d = pretended() ? Display{ true, true, true, 1000, 250, 0, 200 } : ask(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST)); std::lock_guard l(seen.lock); d.number = seen.now.number;
            if (d.known == seen.now.known && d.on == seen.now.on && d.able == seen.now.able && d.peak == seen.now.peak && d.full == seen.now.full && d.least == seen.now.least) { seen.now.sdr_white = d.sdr_white; continue; }
            d.number++; seen.now = d; offered = true; display_changes++; log("the display under the window: HDR %s, %.0f nits at most, %.0f all over, %.4f at least; Windows shows white at %.0f", !d.known ? "not known" : d.on ? "on" : d.able ? "off in Windows" : "not possible", d.peak, d.full, d.least, d.sdr_white);
        } }).detach();
}
static void asked() { asked_at = GetTickCount64(); }
#else                                                                 // the Steam Deck: gamescope offers the card's HDR formats itself, when its display has HDR switched on
void watch(void* (*)()) {} static void asked() {}
#endif
std::string why_not() {
    asked(); const Display d = display(); const char* const driver = "The graphics card's driver offers no HDR for this window."; if (refused_by(d)) return driver; if (!d.known) return {}; if (!d.on) return d.able ? "HDR is switched off for this display. Windows: Settings, System, Display, HDR." : "This display has no HDR."; if (!offered) return driver; return {};
}
// ---- the file. The rows are not compressed: no library is needed
bool hdr_file(const char* path, const void* pixels, uint32_t w, uint32_t h, float paper, float peak_) {
    using u8 = uint8_t; using u16 = uint16_t; using u32 = uint32_t; auto big = [](std::vector<u8>& v, u32 x) { for (int s = 24; s >= 0; s -= 8) v.push_back((u8)(x >> s)); }; static const std::vector<u32> table = [] { std::vector<u32> t(256); for (u32 i = 0; i < 256; i++) { u32 c = i; for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ c >> 1 : c >> 1; t[i] = c; } return t; }();
    // half floats of the display's code (2.2, 1 = paper white) -> light, bent into the peak -> BT.2020 -> PQ
    static const std::vector<float> plain = [] { std::vector<float> t(65536); for (u32 i = 0; i < 65536; i++) { const int e = i >> 10 & 31; const float f = e == 31 ? 60.f : e ? std::ldexp(1 + (float)(i & 1023) / 1024, e - 15) : std::ldexp((float)(i & 1023) / 1024, -14); t[i] = i >> 15 ? 0 : f; } return t; }(); std::vector<float> light(65536); for (u32 i = 0; i < 65536; i++) light[i] = std::pow(plain[i], 2.2f) * paper;
    const float knee = std::max(peak_ * 0.5f, std::min(paper, peak_ * 0.8f)); auto pq = [](float n) { const float m = std::pow(std::clamp(n / 10000, 0.f, 1.f), 0.1593017578125f); return std::pow((0.8359375f + 18.8515625f * m) / (1 + 18.6875f * m), 78.84375f); };
    std::vector<u16> code(16385); for (u32 i = 0; i <= 16384; i++) { const float x = (float)i / 16384; code[i] = (u16)std::lround(pq(x * x * x * 10000) * 65535); }      // finer in the dark
#ifdef _WIN32
    FILE* f = _wfopen(std::filesystem::path((const char8_t*)path).c_str(), L"wb");      // the path is UTF-8: a player's name can have an accent
#else
    FILE* f = fopen(path, "wb");
#endif
    if (!f) return false; struct Shut { FILE*& f; ~Shut() { if (f) fclose(f); } } shut{ f };      // also when memory runs out on the way
    auto chunk = [&](const char* name, const std::vector<u8>& d) { std::vector<u8> v; big(v, (u32)d.size()); v.insert(v.end(), name, name + 4); u32 c = ~0u; for (int i = 4; i < 8; i++) c = table[(c ^ v[i]) & 255] ^ c >> 8; for (u8 x : d) c = table[(c ^ x) & 255] ^ c >> 8; fwrite(v.data(), 1, 8, f); fwrite(d.data(), 1, d.size(), f); v.clear(); big(v, ~c); fwrite(v.data(), 1, 4, f); };
    fwrite("\x89PNG\r\n\x1A\n", 1, 8, f); std::vector<u8> d; big(d, w); big(d, h); d.insert(d.end(), { 16, 2, 0, 0, 0 }); chunk("IHDR", d); chunk("cICP", { 9, 16, 0, 1 }); d.clear(); big(d, (u32)std::lround(peak_ * 10000)); big(d, (u32)std::lround(paper * 10000)); chunk("cLLi", d);
    const size_t row = 1 + (size_t)w * 6; std::vector<u8> raw(row); u32 a1 = 1, a2 = 0; const u16* p = (const u16*)pixels;
    for (u32 y = 0; y < h; y++) {                                     // every row is a part of its own (IDAT) of blocks that are only stored
        raw[0] = 0; for (u32 x = 0; x < w; x++, p += 4) {
            float r = light[p[0]], g = light[p[1]], b = light[p[2]]; if (const float m = std::max({ r, g, b }); m > knee) { const float k = (knee + (peak_ - knee) * (1 - std::exp(-(m - knee) / (peak_ - knee)))) / m; r *= k; g *= k; b *= k; }
            const float o[3] = { 0.627404f * r + 0.329283f * g + 0.043313f * b, 0.069097f * r + 0.919540f * g + 0.011362f * b, 0.016391f * r + 0.088013f * g + 0.895595f * b }; for (int k = 0; k < 3; k++) { const float t = std::cbrt(std::min(o[k] / 10000, 1.f)) * 16384; const u32 i = std::min((u32)t, 16383u); const u16 c = (u16)std::lround(code[i] + (t - (float)i) * (code[i + 1] - code[i])); raw[1 + (size_t)x * 6 + k * 2] = (u8)(c >> 8); raw[2 + (size_t)x * 6 + k * 2] = (u8)c; } }
        for (size_t i = 0; i < row;) { const size_t n = std::min<size_t>(row - i, 5552); for (size_t k = 0; k < n; k++) { a1 += raw[i + k]; a2 += a1; } a1 %= 65521; a2 %= 65521; i += n; }
        d.clear(); if (!y) d.insert(d.end(), { 0x78, 1 }); for (size_t i = 0; i < row; i += 65535) { const u32 n = (u32)std::min<size_t>(65535, row - i); d.insert(d.end(), { (u8)(y + 1 == h && i + n == row), (u8)n, (u8)(n >> 8), (u8)~n, (u8)(~n >> 8) }); d.insert(d.end(), raw.begin() + (ptrdiff_t)i, raw.begin() + (ptrdiff_t)(i + n)); } if (y + 1 == h) big(d, a2 << 16 | a1); chunk("IDAT", d);
    } chunk("IEND", {}); bool ok = !fflush(f) && !ferror(f); ok &= !fclose(f); f = nullptr; return ok;
}
}
