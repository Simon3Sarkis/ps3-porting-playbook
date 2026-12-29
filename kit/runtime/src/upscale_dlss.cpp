// NVIDIA DLSS Super Resolution through NGX, without Streamline. Nothing of NVIDIA's is in this program: the player fetches nvngx_dlss.dll, NVIDIA's small library that starts it and its headers from NVIDIA (upscale_files.cpp), and the player's PC makes
// the connector out of them (upscale_build.cpp, connect/dlss_connect.cpp). This file only speaks to the connector
#include "upscale_inner.h"
#include "upscale_files.h"
#include "connect/dlss_connect.h"
#include <cstdlib>
#include <cstring>
// the C runtime's functions by their linker names, whatever C++ calls them
#ifdef _WIN32
#define LENT(n) " .quad " #n "\n"
__asm__(".section .rdata,\"dr\"\n .p2align 3\n .globl dlss_lent_table\ndlss_lent_table:\n" DLSS_LENT(LENT) " .text\n"); extern "C" void* const dlss_lent_table[];
extern "C" uintptr_t __security_cookie;
#else
static void* const* const dlss_lent_table = nullptr; static const uintptr_t __security_cookie = 0;      // there the connector takes these from the system by itself
#endif
namespace tmx::rt::gpu::upscale {
static HMODULE library; static const DlssPart* part; static bool wished; static std::vector<std::string> names;
static const char* suits() { return card.properties.vendorID == 0x10DE && strstr(card.properties.deviceName, "RTX") ? nullptr : "card"; }
static bool there() { return !files_of(DLSS).empty(); }
static const char* quality; static std::atomic<u32> said_;            // quality: what NVIDIA calls the step that is made now
static void heard(const char* t) {
    std::string s = t ? t : ""; while (!s.empty() && s.back() <= 32) s.pop_back(); const u32 told = preset_told(s, quality); if (told) truth = told;
    static const bool much = getenv("TMX_DLSS_LOG") != nullptr; if (much) log("DLSS: %.300s", s.c_str()); else if (told && said_.exchange(told) != told) log("DLSS: preset %c %s", (char)(told & 255), told > 255 ? "is set by NVIDIA's app or driver, whatever is chosen here" : "makes the picture");
}
static const char* load(const std::wstring& d) {
    if (part) return nullptr; const std::string made = pack(DLSS)->made; library = LoadLibraryExW((d + std::wstring(made.begin(), made.end())).c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32); if (!library) { log("upscaling: the connector for DLSS cannot be loaded (Windows error %lu)", GetLastError()); return "broken"; }
    static const DlssLent lent{ sizeof(DlssLent), dlss_lent_table, (DlssU64)__security_cookie, heard, [](const char* t) { log("DLSS cannot go on: %s", t ? t : "?"); std::abort(); } };
    auto f = (DlssConnect)(void*)GetProcAddress(library, "dlss_connect"); part = f ? f(&lent) : nullptr; if (!part || part->size != sizeof(DlssPart) || part->version != DLSS_CONNECT) { part = nullptr; log("upscaling: the connector for DLSS does not fit this program"); return "broken"; } return nullptr;
}
static const char* wish(std::vector<const char*>& e, VkPhysicalDeviceFeatures2&) {
    wished = false; std::wstring d = files_of(DLSS); if (d.empty()) return "files"; if (const char* w = load(d)) return w; std::wstring writes = d + L"logs"; CreateDirectoryW(writes.c_str(), nullptr);      // its own folder, nothing else
#ifndef _WIN32
    for (auto* t : { &d, &writes }) for (auto& c : *t) if (c == L'\\') c = L'/';
#endif
    const char* n[64]; unsigned count = 0; if (const unsigned r = part->extensions(card.instance, card.physical, d.c_str(), writes.c_str(), getenv("TMX_DLSS_LOG") != nullptr, n, 64, &count)) { log("upscaling: DLSS does not say what it needs (%X)", r); return "driver"; }
    names.assign(n, n + count); for (auto& s : names) { if (!has_extension(s.c_str())) return "driver"; if (s != "VK_EXT_buffer_device_address") want(e, s.c_str()); } wished = true; return nullptr;      // that one is part of Vulkan 1.2 by now, and both at once are not allowed
}
static const char* begin() {
    if (!wished) return there() ? "restart" : "files"; int can = 0, old = 0; if (const unsigned r = part->start(card.instance, card.physical, card.device, (void*)vkGetInstanceProcAddr, (void*)vkGetInstanceProcAddr(card.instance, "vkGetDeviceProcAddr"), &can, &old)) { log("upscaling: DLSS does not start (%X)", r); return "driver"; } return old ? "driver" : can ? nullptr : "card";
}
static void* make(const Work& w, Choice c) {
    unsigned a = 0, b = 0, wrong = 0; truth = 0; static const char* const kNames[] = { "(DLAA)", "(Quality)", "(Balanced)", "(Perf)", "(UltraPerf)" }; quality = kNames[std::min<u32>(c.step, 4)]; const Model* l; const int n = models(DLSS, l); void* x = part->make(card.device, w.cb, c.step, c.model < (u32)n ? l[c.model].number : 0, w.colour.w, w.colour.h, w.out.w, w.out.h, &a, &b, &wrong); if (a && !w.view) log("upscaling: DLSS itself would take %ux%u for this step", a, b); if (!x) log("upscaling: DLSS refuses this size (%X)", wrong); return x;
}
static bool work_(void* it, const Work& w, bool forget) {
    auto of = [](const Picture& p) { return DlssPicture{ (void*)p.view, (void*)p.image, (int)p.format, p.w, p.h }; }; const DlssWork k{ w.cb, of(w.colour), of(w.depth), of(w.moves), of(w.out), w.shake.x, w.shake.y, w.ms, forget }; if (const unsigned r = part->work(it, &k)) { log("upscaling: DLSS refuses a picture (%X)", r); return false; } return true;
}
static void end_(void* it) { part->end(it); }
static void stop_() { if (part) part->stop(card.device); wished = false; }      // the library stays loaded: NVIDIA's own files still have threads of theirs
static const Door mine{ suits, there, wish, begin, make, work_, end_, stop_ }; static const Enter in(DLSS, mine);
}
