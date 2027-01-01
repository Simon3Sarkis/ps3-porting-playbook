// Starts the game: loads the program into guest memory, connects its imports with the runtime, runs its entry function on the first thread.
//   tmx [PROGRAM.elf]     (else the first program of game.txt)     TMX_PROGRAM=name: another program of the game, TMX_TRACE=1 logs every call, TMX_SECONDS=n reports all threads after n seconds and ends, TMX_LOG=file, TMX_USER=folder for what the game writes
#include "../../launcher/code/parts.h"
#include "game.h"
#include "handover.h"
#include <algorithm>
#include <filesystem>
#include "rt.h"
#include "rate.h"
#include "tricks.h"
namespace tmx::rt { void settings_load(); void saves_take_over(); void trophies_take_over(); void player_start(bool window); void overlay_start(bool window); const char* library_name(u32 nid); }      // library_name: build/runtime/names.cpp, from tools/nid/names.txt; empty = not known
using namespace tmx; using namespace tmx::rt;
namespace tmx {
void code_table_changed();
#define kCode part(program_running).code                                      // the parts begin with the programs
#define kCodeCount part(program_running).count
#define kText part(program_running).text
#define kTextEnd part(program_running).end
#define kEntry part(program_running).entry
#define kImports part(program_running).imports
#define kImportCount part(program_running).import_count
static Target targets[1024]; static std::atomic<u32> used[kImportNumbers], sys_used[1024];
static void args(const char* what, const char* name, u32 lr, const Ppu& c) { log("%s %s from %X (%llX, %llX, %llX, %llX, %llX)", what, name, lr, c.r[3], c.r[4], c.r[5], c.r[6], c.r[7]); }
void import_call(Ppu& c, u8* m, u32 i) {                              // numbers from kFirstLibraryImport on are what Sony's libraries import
    const Target& t = i < kFirstLibraryImport ? targets[i] : *module_target(i); st64(m + (u32)c.r[1] + 40, c.r[2]); if (!used[i]++ || trace) args(i < kFirstLibraryImport ? kImports[i].library : "  in library:", t.name, (u32)c.lr, c);
    if (t.code) { u64 toc = c.r[2]; c.r[2] = t.toc; t.code(c, m); c.r[2] = toc; if (line_sleepers.load(std::memory_order_relaxed)) lines_looked_at(); return; }
    if (!t.native) stop("%s is called, which is not written yet (import %u%s%08X)", t.name, i, i < kFirstLibraryImport ? ", number " : "", i < kFirstLibraryImport ? kImports[i].nid : 0); c.r[3] = t.native(c, m);
}
void system_call(Ppu& c, u8* m) {
    u32 n = (u32)c.r[11]; Native* f = find_syscall(n); if (n < 1024 && (!sys_used[n]++ || trace)) args("syscall", syscall_name(n), (u32)c.lr, c);
    if (!f) stop("the game makes system call %u, which is not written yet", n); c.r[3] = f(c, m);
}
void bad_call(Ppu& c, u8* m, u32 from, u32 to) { if (Fn* f = module_code(to)) return f(c, m); if (!native_code(c, m, to)) stop("call from %X to %X, where there is no code", from, to); }
void bad_instruction(Ppu&, u32 at, u32 word) { stop("the instruction %08X at %X is not one the translator knows", word, at); }
void trap(Ppu&, u8*, u32 at) { stop("the game's own check failed at %X", at); }
}
static TM_FUNC(missing) { (void)m; stop("jump to an address without a function, ctr %llX", c.ctr); }
#ifdef TMX_PROFILE
extern "C" int __llvm_profile_write_file(void); static const bool profile_kept = [] { CreateThread(nullptr, 0, [](void*) -> DWORD { for (;;) { Sleep(15000); __llvm_profile_write_file(); } }, nullptr, 0, nullptr); return true; }();      // a build that learns (tools: TMX_FLAGS_MORE): what ran so far is written every 15 s
#endif
namespace tmx::rt { void place_process(); }                            // threads.cpp
namespace tmx::rt { void failures_start(); }                         // failure.cpp: what is said when the port itself fails, with program_stopped() for the player
namespace tmx::rt { int prepare_shaders(int argc, char** argv); }          // prepare.cpp
#ifdef TMX_ONE_PROGRAM
#define main tmx_game_main                                            // launcher/src/app.cpp starts it
#endif
static void choose_program() {                                        // which of the game's programs runs, and that game.txt and the translated code speak of the same ones
    const auto& all = game_file().programs; if (all.size() != program_count()) stop("the translated code has %u programs and game.txt %zu", program_count(), all.size()); for (u32 i = 0; i < program_count(); i++) if (all[i].name != part(i).name) stop("program %u is called %s in the translated code and %s in game.txt", i, part(i).name, all[i].name.c_str());
    if (const char* n = getenv("TMX_PROGRAM"); n && *n) { u32 i = 0; while (i < program_count() && all[i].name != n) i++; if (i == program_count()) stop("TMX_PROGRAM=%s: the game has no program of this name", n); program_running = i; log("program %s", n); }
    if (kImportCount > kFirstLibraryImport) stop("the program has %u imports, there is room for %u", kImportCount, kFirstLibraryImport); if (const u32* n = spu_counts()) { u32 from = 0, all_ = 0; for (u32 i = 0; i < program_count(); i++) { if (i < program_running) from += n[i]; all_ += n[i]; } spu_own = { from, from + n[program_running], all_ }; }
}
static std::vector<std::string> start_words() {  // TMX_ARGS="-word value ...", for tests: the words that the program's own first function gets behind its name. Many programs still know the options of their makers
    std::vector<std::string> v; const char* e = getenv("TMX_ARGS"); if (!e) return v; for (const char* p = e; *p;) { const char* q = strchr(p, ' '); if (!q) q = p + strlen(p); if (q != p) v.emplace_back(p, q); p = *q ? q + 1 : q; } if (v.size() > 100) v.resize(100); return v;
}
int main(int argc, char** argv) {
    clock_init(); if (const char* d = getenv("TMX_DISC"); d && *d) paths.disc = d; if (const char* d = getenv("TMX_UPDATE"); d && *d) paths.update = d; if (int r = prepare_shaders(argc, argv); r >= 0) { fflush(stdout); TerminateProcess(GetCurrentProcess(), (UINT)r); } if (const char* u = getenv("TMX_USER")) paths.user = u; if (int r = supervise(paths.user); r >= 0) { fflush(stdout); TerminateProcess(GetCurrentProcess(), (UINT)r); } tricks::decide(paths.user); CreateDirectoryA("build", nullptr); CreateDirectoryA("build/run", nullptr); settings_load(); tricks::start(); place_process(); rate_start(); memory_init(); failures_start(); choose_program(); Layout l{}; const char* file = argc > 1 ? argv[1] : program_now().file.c_str(); load_program(file, &l); { std::error_code e; const auto n = std::filesystem::file_size(std::filesystem::u8path(file), e); extra_runs = &program_now() == game_file().extra_program() && !e && n == game_file().extra.bytes; if (extra_runs) log("this is the version of the program for: %s", game_file().extra.title.c_str()); } if ((u32)ld32(g + kEntry) < kText || (u32)ld32(g + kEntry) >= kTextEnd) stop("%s is not the program that was translated", file); u32 image = l.tls_image, fs = l.tls_file, ms = l.tls_memory; sdk_version = l.sdk; tls_layout(image, fs, ms); modules_load();
    g_code_begin = kText; g_code_words = (kTextEnd - kText) / 4; g_code = new Fn*[g_code_words]; for (u32 i = 0; i < g_code_words; i++) g_code[i] = missing; for (u32 i = 0; i < kCodeCount; i++) if (kCode[i].f) g_code[(kCode[i].at - kText) / 4] = kCode[i].f; if (game.code_ready) game.code_ready(); code_table_changed();
    if (game.start) game.start(); { u32 n = 0; for (u32 i = 0; i < kCodeCount; i++) n += kCode[i].f && g_code[(kCode[i].at - kText) / 4] != kCode[i].f; log("%s", what_the_game_brings(n).c_str()); } saves_take_over(); trophies_take_over(); u32 have = 0; for (u32 i = 0; i < kImportCount; i++) { targets[i] = find_target(kImports[i].library, kImports[i].nid, library_name(kImports[i].nid)); have += targets[i].native || targets[i].code; } log("%u functions, %u of %u imports written", kCodeCount, have, kImportCount);
    if (const char* s = getenv("TMX_SECONDS")) { static u32 n; static DWORD left; n = (u32)atoi(s); left = (DWORD)std::max(0.0, n * 1000 - seconds() * 1000); CloseHandle(CreateThread(nullptr, 0, [](void*) -> DWORD { Sleep(left); stop("%u seconds are over", n); }, nullptr, 0, nullptr)); }
    auto on = [](const char* name, bool otherwise) { const char* x = getenv(name); return x && *x ? atoi(x) != 0 : otherwise; }; const bool window = on("TMX_WINDOW", true) && !on("TMX_NULL_GPU", false); player_start(window); overlay_start(window); if (game.window_start) game.window_start(window);
    Thread* t = thread_create("main", kEntry, 1, 1001, 0x100000, true); Ppu& c = t->cpu; const std::vector<u8> block = handed_over(); const u32 top = t->stack + t->stack_size, high = ((u32)block.size() + 0xFFF) & ~0xFFFu; if (high) memcpy(g + top - high, block.data(), block.size());      // whole pages at the top of the stack: that is where the second game looks for it (one page), larger blocks are concluded
    const std::vector<std::string> words = start_words(); u32 room = 0; for (auto& w : words) room += (u32)w.size() + 1 + 8; room = words.empty() ? 0 : (room + 16 + 15) & ~15u;      // TMX_ARGS
    u32 sp = (u32)c.r[1] - high - 0x200 - room; c.r[1] = sp; st64(g + sp + 0x100, sp + 0x140); const std::string& start = program_now().start; if (start.size() >= 0xC0) stop("the path of the program is too long: %s", start.c_str()); strcpy(text(g, sp + 0x140), start.c_str());
    c.r[4] = sp + 0x100; c.r[5] = sp + 0x110; if (!words.empty()) { u32 list = sp + 0x200, at = list + 8 * ((u32)words.size() + 2), n = 0; st64(g + list, sp + 0x140); for (auto& w : words) { st64(g + list + 8 * ++n, at); memcpy(g + at, w.c_str(), w.size() + 1); at += (u32)w.size() + 1; } st64(g + list + 8 * (n + 1), 0); c.r[3] = n + 1; c.r[4] = list; log("the program gets %u words: %s", n, getenv("TMX_ARGS")); } c.r[6] = 0; c.r[7] = t->id; c.r[8] = image; c.r[9] = fs; c.r[10] = ms; c.r[12] = 0x100000; c.r[13] = 0; library_memory.give(t->tls); t->tls = 0;  // the program sets up the first thread's storage itself
    thread_start(t); WaitForSingleObject(t->host, INFINITE); stop("the first thread has ended");
}
