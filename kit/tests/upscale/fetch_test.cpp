// The download of the makers' files (upscale_fetch.cpp) against a server on this PC (fetch.py), which sometimes sends something else. fetch_test PORT CASE MAKER FOLDER: prints how it ended and what lies in the folder then
#include "../../runtime/src/upscale_fetch.h"
#include <cstdarg>
#include <cstdio>
#include <string>
namespace tmx::rt::gpu::upscale { const char* (*files_now)(Maker); }       // upscale.cpp is not in this test
namespace tmx::rt { void log(const char* f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); printf("\n"); } }
namespace tmx::rt::gpu::upscale { extern int test_port; }
using namespace tmx::rt::gpu::upscale;
int main(int, char** a) {
    test_port = atoi(a[1]); const std::string what = a[2]; const Maker m = (Maker)atoi(a[3]); home = a[4]; auto wait = [&](Fetch while_) { for (int i = 0; i < 1200 && fetching().state == while_; i++) Sleep(25); };
    if (what == "look") { printf("end: %s\n", here(m) == Here::NOT ? "nothing here" : "here"); return 0; }
    if (!ask(m)) { printf("not asked\n"); return 1; } printf("a second one meanwhile: %s\n", ask(m) ? "taken" : "refused"); wait(Fetch::ASKING); if (fetching().state == Fetch::LICENCE) { printf("licence: %zu bytes\n", licence().size()); if (what == "no") stop_fetching(); else { accept(); if (what == "die") { while (fetching().state == Fetch::RUNNING && fetching().done < 3 << 20) Sleep(1); printf("end: the program ends\n"); fflush(stdout); ExitProcess(0); } if (what == "stop") { while (fetching().state == Fetch::RUNNING && fetching().done < 3 << 20) Sleep(1); stop_fetching(); } wait(Fetch::RUNNING); } }
    static const char* const names[] = { "nothing", "asking", "licence", "running", "done", "stopped", "failed" }; Fetching f = fetching(); printf("end: %s %s, %s, %llu of %llu\n", names[(int)f.state], f.trouble ? f.trouble : "-", fetched(m) ? "for the next start" : "nothing new", f.done, f.all); Sleep(200); return 0;
}
