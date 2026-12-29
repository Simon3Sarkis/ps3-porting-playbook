// TEST on Linux: con CASE HOME   the download of the makers' files through the setup, and the connector for DLSS made by the setup's own compiler; without a card of NVIDIA
#include <windows.h>
#include "upscale_fetch.h"
#include "upscale_inner.h"
#include "connect/dlss_connect.h"
#include <cstdarg>
#include <cstdio>
#include <string>
namespace tmx::rt::gpu::upscale { const char* (*files_now)(Maker); }
namespace tmx::rt { void log(const char* f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); printf("\n"); } }
void* tmx_vulkan(void*, const char*) { return nullptr; } namespace tmx::host { void thread_begins() {} void thread_ends() {} }
using namespace tmx::rt::gpu::upscale;
int main(int, char** a) {
    const std::string what = a[1]; const Maker m = DLSS; home = a[2]; auto wait = [&](Fetch w) { for (int i = 0; i < 2400 && fetching().state == w; i++) Sleep(25); };
    if (what == "load") {
        std::wstring d = files_of(DLSS); printf("files %s\n", d.empty() ? "no" : "yes"); if (d.empty()) return 1; for (auto& c : d) if (c == L'\\') c = L'/'; HMODULE l = LoadLibraryExW((d + L"dlss_connect-2.so").c_str(), nullptr, 0); if (!l) { printf("not loaded, %lu\n", GetLastError()); return 1; }
        auto f = (DlssConnect)(void*)GetProcAddress(l, "dlss_connect"); static DlssLent lent{ sizeof(DlssLent), nullptr, 0, [](const char* t) { printf("NVIDIA says: %s", t); }, [](const char* t) { printf("stop %s\n", t); exit(5); } }; lent.size++; const bool other = f(&lent) == nullptr; lent.size--; const DlssPart* p = f(&lent); printf("connector %s, another version refused %s\n", p && p->version == DLSS_CONNECT ? "right" : "WRONG", other ? "yes" : "NO");
        const std::wstring logs = d + L"logs"; const char* names[16]; unsigned n = 0; const unsigned r = p->extensions(nullptr, nullptr, d.c_str(), logs.c_str(), 1, names, 16, &n); printf("asked without a card: %08X, %u extensions:", r, n); for (unsigned i = 0; i < n && i < 16; i++) printf(" %s", names[i]); printf("\n"); int there = 0, old = 0; p->stop(nullptr); printf("stopped cleanly\n"); return 0;
    }
    if (!ask(m)) { printf("not asked\n"); return 1; } printf("a second one meanwhile: %s\n", ask(m) ? "taken" : "refused"); wait(Fetch::ASKING); if (fetching().state == Fetch::LICENCE) { printf("licence: %zu bytes\n", licence().size()); if (what == "no") stop_fetching(); else { accept(); if (what == "stop") { while (fetching().state == Fetch::RUNNING && fetching().done < 3 << 20) Sleep(1); stop_fetching(); } wait(Fetch::RUNNING); } }
    static const char* const names[] = { "nothing", "asking", "licence", "running", "done", "stopped", "failed" }; Fetching f = fetching(); printf("end: %s %s, %s, %llu of %llu\n", names[(int)f.state], f.trouble ? f.trouble : "-", fetched(m) ? "for the next start" : "nothing new", (unsigned long long)f.done, (unsigned long long)f.all); Sleep(200); return 0;
}
