// Pieces of the runtime that depend on what game.txt says, with stand-ins for the rest of it: files.cpp, services.cpp, modules.cpp, brings.cpp, programs.cpp.   small paths|sfo|brings|imports|programs ... (small_test.py starts it, for one made-up game after the other)
// Answers in words on stdout; small_test.py knows what they have to be.
#include "../../launcher/code/parts.h"
#include "game.h"
#include "handover.h"
#include "programs.h"
#include "rt.h"
#include "tricks.h"
#include <cstdarg>
#include <cstring>
#include <iterator>
namespace tmx { Fn** g_code; u32 g_code_begin, g_code_words; }
static tmx::Part made_part; static tmx::u32 made_parts = 0; static tmx::u8 memory[1 << 20];
namespace tmx { const Part& part(u32) { return made_part; } u32 part_count() { return program_count() + made_parts; } u32 program_count() { return (u32)game_file().programs.size(); } }
namespace tmx::rt {
u8* g = memory; std::atomic<bool> tell_player; bool trace; u32 sdk_version;
static void say(const char* f, va_list a) { vprintf(f, a); puts(""); fflush(stdout); }
double seconds() { static double t; return t += .001; }                     // tape.cpp asks for it
void log(const char* f, ...) { va_list a; va_start(a, f); printf("log: "); say(f, a); va_end(a); }
void stop(const char* f, ...) { va_list a; va_start(a, f); printf("STOPPED: "); say(f, a); va_end(a); TerminateProcess(GetCurrentProcess(), 3); for (;;) {} }
void finish(int code, const char* why) { printf("END: %s\n", why); fflush(stdout); TerminateProcess(GetCurrentProcess(), (UINT)code); for (;;) {} } u64 micros() { return GetTickCount64() * 1000; }
std::string string_at(u32 at, u32 max) { return std::string(text(g, at), strnlen(text(g, at), max)); }
static Service* services; Service::Service(const char* n, Native* fn, u32 k) : name(n), f(fn), number(k), next(services) { services = this; }
Native* find_library(const char* n) { for (Service* s = services; s; s = s->next) if (s->number == ~0u && !strcmp(s->name, n)) return s->f; return nullptr; }
Thread* thread_create(const char*, u32, u64, s32, u32, bool, std::function<void(Thread&)>) { return nullptr; } void thread_start(Thread*) {} u64 guest_call(Ppu&, u32, std::initializer_list<u64>) { return 0; }
void net_callbacks(Ppu&) {} void run_system_calls(Ppu&) {} void load_program(const char*, Layout*) {} const char* library_name(u32) { return ""; }
Region library_memory{ 0x1000, 0x8000, 0x10, SRWLOCK_INIT, {} }; u32 Region::take(u32, u32, bool) { return 0; } u32 Region::give(u32) { return 0; }
u32 listed; namespace gpu { u32 pipes_listed() { return listed; } HWND window() { return nullptr; } bool window_asked() { return false; } std::string window_where() { return {}; } }
}
using namespace tmx; using namespace tmx::rt;
static Ppu cpu; static u64 call(const char* name, std::initializer_list<u64> args) { Native* f = find_library(name); if (!f) stop("%s is not there", name); int i = 3; for (u64 x : args) cpu.r[i++] = x; return f(cpu, g); }
static std::string narrow(const std::wstring& w) { std::string s; for (wchar_t c : w) s += (char)c; return s; }
int main(int n, char** a) {
    if (const char* p = getenv("TMX_PROGRAM")) { program_running = (u32)atoi(p); for (u32 i = 0; i < program_count(); i++) if (game_file().programs[i].name == p) program_running = i; } const std::string what = n > 1 ? a[1] : "";
    if (what == "paths") for (int i = 2; i < n; i++) { std::wstring w; u64 r = host_path(a[i], false, w); printf("%s -> %s\n", a[i], r ? "no such place" : narrow(w).c_str()); }
    if (what == "sfo") {                                               // what a game asks about itself
        u64 r = call("cellGameBootCheck", { 0x100, 0x104, 0, 0 }); printf("boot %llX kind %u attribute %u\n", r, (u32)ld32(g + 0x100), (u32)ld32(g + 0x104)); r = call("cellGamePatchCheck", { 0 }); printf("patch %llX\n", r); r = call("cellGameGetParamString", { 100, 0x200, 32 }); printf("id %llX %s\n", r, text(g, 0x200)); r = call("cellGameGetParamInt", { 102, 0x300 }); printf("number %llX %u\n", r, (u32)ld32(g + 0x300));
    }
    if (what == "brings") {                                            // brings [ENTRY that stays empty]
        if (n > 2) { memset((void*)&game, 1, sizeof game); listed = 7; if (!strcmp(a[2], "flip")) game.flip = nullptr; if (!strcmp(a[2], "in_match")) game.in_match = nullptr; } puts(what_the_game_brings(5).c_str());
    }
    if (what == "imports") { static const ImportEntry none[4096]{}; static CodeEntry nobody{}; made_parts = 1; made_part = { &nobody, 0, 0x2000000, 0x2000010, 0, none, (u32)atoi(a[2]), (u32)atoi(a[3]), "libboat" }; module_code(0); puts("room for all"); }      // imports COUNT FIRST
    if (what == "handover") {                                          // handover TIMES [PATH]: the programs start each other in turns, and what is handed over grows by one letter; "wait" in place of a path: the child says who it is and stays
        if (!getenv("TMX_ROUND")) { puts("begins"); fflush(stdout); } if (int r = supervise("box/deeper"); r >= 0) { printf("ended with %d\n", r); return r; } const auto b = handed_over(); const u32 k = (u32)b.size(), times = (u32)atoi(a[2]); bool right = true; for (u32 i = 0; i < k; i++) right &= b[i] == (u8)(i * 7);
        printf("program %u, round %s, %u bytes%s\n", program_running, getenv("TMX_ROUND") ? getenv("TMX_ROUND") : "-", k, right ? "" : ", WRONG"); if (n > 3 && !strcmp(a[3], "wait")) { printf("process %lu\n", GetCurrentProcessId()); fflush(stdout); Sleep(60000); } if (k >= times) { if (n > 3 && !strcmp(a[3], "extras")) { const char* e = getenv("TMX_EXTRAS_NOW"); printf("extras %s\n", e ? e : "-"); } fflush(stdout); return 5; }
        const bool extras = n > 3 && !strcmp(a[3], "extras"); if (extras) { const char* e = getenv("TMX_EXTRAS_NOW"); printf("extras %s\n", e ? e : "-"); fflush(stdout); if (!k) SetEnvironmentVariableA("TMX_EXTRAS_NOW", "6"), _putenv("TMX_EXTRAS_NOW=6"); }      // as tricks::decide in the first program
        std::vector<u8> next(k + 1); for (u32 i = 0; i <= k; i++) next[i] = (u8)(i * 7); hand_over(n > 3 && !extras ? a[3] : game_file().programs[1 - program_running].start, next.data(), k + 1);
    }
    if (what == "extras") {                                            // extras FILE,FILE [PATH ..]: one start of a game that has them
        tricks::here = true; for (char* f = strtok(a[2], ","); f; f = strtok(nullptr, ",")) tricks::files().push_back(f); tricks::decide(paths.user); tricks::start(); printf("extras %d, invincible %d\n", tricks::on(), tricks::on(tricks::INVINCIBLE)); tricks::set("invincible", "1"); printf("then %d\n", tricks::on(tricks::INVINCIBLE));
        for (int i = 3; i < n; i++) { std::wstring w; u64 r = host_path(a[i], false, w); printf("%s -> %s\n", a[i], r ? "no such place" : narrow(w).c_str()); }
    }
    if (what == "programs") { auto f = gpu::find_programs(game_file().program_files(), {}, 1); for (auto& p : f.programs) printf("program of %zu bytes, begins with %02X\n", p.text.size(), p.text[0]); for (auto& t : f.trouble) printf("trouble %s\n", t.c_str()); }
}
