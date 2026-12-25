// Starts the game: loads the program into guest memory, connects its imports with the runtime, runs its entry function on the first thread.
//   tmx [EBOOT.elf]     TMX_TRACE=1 logs every call, TMX_SECONDS=n reports all threads after n seconds and ends, TMX_LOG=file, TMX_USER=folder for what the game writes
#include "places.h"
#include "skip.h"
#include "../../launcher/code/parts.h"
#include "rt.h"
#include "rate.h"
namespace tmx::rt { void wide_start(); void settings_load(); void sound_loops_start(); void player_start(bool window); void overlay_start(bool window); namespace menus { void start(bool window); } }
using namespace tmx; using namespace tmx::rt;
namespace tmx {
void code_table_changed();
#define kCode part(0).code
#define kCodeCount part(0).count
#define kText part(0).text
#define kTextEnd part(0).end
#define kEntry part(0).entry
#define kImports part(0).imports
#define kImportCount part(0).import_count
namespace rt { const char* library_name(u32 nid); }                    // build/runtime/names.cpp, from tools/nid/names.txt; empty = not known
static Target targets[1024]; static std::atomic<u32> used[2048], sys_used[1024];
static const char* name_of(u32 i) { const char* n = rt::library_name(kImports[i].nid); return *n ? n : "(no name)"; }
static void args(const char* what, const char* name, u32 lr, const Ppu& c) { log("%s %s from %X (%llX, %llX, %llX, %llX, %llX)", what, name, lr, c.r[3], c.r[4], c.r[5], c.r[6], c.r[7]); }
void import_call(Ppu& c, u8* m, u32 i) {                              // numbers from 1000 on are what Sony's libraries import
    const Target& t = i < 1000 ? targets[i] : *module_target(i); st64(m + (u32)c.r[1] + 40, c.r[2]); if (!used[i]++ || trace) args(i < 1000 ? kImports[i].library : "  in library:", t.name, (u32)c.lr, c);
    if (t.code) { u64 toc = c.r[2]; c.r[2] = t.toc; t.code(c, m); c.r[2] = toc; return; }
    if (!t.native) stop("%s is called, which is not written yet (import %u%s%08X)", t.name, i, i < 1000 ? ", number " : "", i < 1000 ? kImports[i].nid : 0); c.r[3] = t.native(c, m);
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
namespace tmx::rt { void failures_start(); }                         // failure.cpp: what is said when the port itself fails, with program_stopped() for the player
namespace tmx::rt { void load_program(const char* path, Layout* o) {
    std::vector<u8> d; FILE* f = fopen(path, "rb"); if (!f) stop("%s is missing", path); fseek(f, 0, SEEK_END); d.resize(ftell(f)); fseek(f, 0, SEEK_SET); if (fread(d.data(), 1, d.size(), f) != d.size()) stop("%s cannot be read", path); fclose(f);
    if (d.size() < 64 || memcmp(d.data(), "\x7F" "ELF", 4)) stop("%s is not a decrypted program", path);
    for (u32 i = 0; i < ld16(&d[56]); i++) {
        const u8* p = &d[ld64(&d[32]) + 56 * i]; u32 kind = (u32)ld32(p), va = (u32)ld64(p + 16), fs = (u32)ld64(p + 32), ms = (u32)ld64(p + 40);
        if (kind == 1 && ms) { if (!commit(va, ms)) stop("no memory for the program"); memcpy(g + va, &d[ld64(p + 8)], fs); } if (kind == 7 && o) { o->tls_image = va; o->tls_file = fs; o->tls_memory = ms; } if (kind == 0x60000001 && o) o->sdk = (u32)ld32(g + va + 12);
    }
    if (!o) return; if ((u32)ld32(g + kEntry) < kText || (u32)ld32(g + kEntry) >= kTextEnd) stop("%s is not the program that was translated", path);
} }
namespace tmx::rt { int prepare_shaders(int argc, char** argv); }          // prepare.cpp
#ifdef TMX_ONE_PROGRAM
#define main tmx_game_main                                            // launcher/src/app.cpp starts it
#endif
namespace tmx::rt { void distance_start(); }                              // distance.cpp
namespace tmx::rt { void camera_start(); void saves_take_over(); void trophies_take_over(); }                                // camera.cpp
#include "border.h"
int main(int argc, char** argv) {
    clock_init(); log("%s", "Twisted Metal, PC port "
#include "../../launcher/src/version.inc"
);                    // the same number as in launcher/src/app.cpp, so that a log says which program wrote it
    if (!places_for(kEntry)) stop("the translated program is not a version that is known"); if (const char* d = getenv("TMX_DISC"); d && *d) paths.disc = d; if (const char* d = getenv("TMX_UPDATE"); d && *d) paths.update = d; if (int r = prepare_shaders(argc, argv); r >= 0) { fflush(stdout); TerminateProcess(GetCurrentProcess(), (UINT)r); } if (const char* u = getenv("TMX_USER")) paths.user = u; CreateDirectoryA("build", nullptr); CreateDirectoryA("build/run", nullptr); settings_load(); sound_loops_start(); rate_start(); memory_init(); failures_start(); Layout l{}; program_file = argc > 1 ? std::string(argv[1]) : std::string("exe/") + game_version().folder + "/EBOOT.elf"; load_program(program_file.c_str(), &l); u32 image = l.tls_image, fs = l.tls_file, ms = l.tls_memory; sdk_version = l.sdk; tls_layout(image, fs, ms); modules_load();
    g_code_begin = kText; g_code_words = (kTextEnd - kText) / 4; g_code = new Fn*[g_code_words]; for (u32 i = 0; i < g_code_words; i++) g_code[i] = missing; for (u32 i = 0; i < kCodeCount; i++) if (kCode[i].f) g_code[(kCode[i].at - kText) / 4] = kCode[i].f; wide_start(); code_table_changed();
    distance_start();
    camera_start(); border_start(); saves_take_over(); trophies_take_over(); u32 have = 0; for (u32 i = 0; i < kImportCount; i++) { targets[i] = find_target(kImports[i].library, kImports[i].nid, library_name(kImports[i].nid)); have += targets[i].native || targets[i].code; } log("%u functions, %u of %u imports written", kCodeCount, have, kImportCount);
    if (const char* s = getenv("TMX_SECONDS")) { static u32 n; n = (u32)atoi(s); CloseHandle(CreateThread(nullptr, 0, [](void*) -> DWORD { Sleep(n * 1000); stop("%u seconds are over", n); }, nullptr, 0, nullptr)); }
    auto on = [](const char* name, bool otherwise) { const char* x = getenv(name); return x && *x ? atoi(x) != 0 : otherwise; }; player_start(on("TMX_WINDOW", true) && !on("TMX_NULL_GPU", false)); overlay_start(on("TMX_WINDOW", true) && !on("TMX_NULL_GPU", false)); menus::start(on("TMX_WINDOW", true) && !on("TMX_NULL_GPU", false)); skip::start();
    Thread* t = thread_create("main", kEntry, 1, 1001, 0x100000, true); Ppu& c = t->cpu; u32 sp = (u32)c.r[1] - 0x200; c.r[1] = sp; st64(g + sp + 0x100, sp + 0x140); strcpy(text(g, sp + 0x140), first_version ? "/dev_bdvd/PS3_GAME/USRDIR/EBOOT.BIN" : "/dev_hdd0/game/BCUS98106/USRDIR/EBOOT.BIN");
    c.r[4] = sp + 0x100; c.r[5] = sp + 0x110; c.r[6] = 0; c.r[7] = t->id; c.r[8] = image; c.r[9] = fs; c.r[10] = ms; c.r[12] = 0x100000; c.r[13] = 0; library_memory.give(t->tls); t->tls = 0;  // the program sets up the first thread's storage itself
    thread_start(t); WaitForSingleObject(t->host, INFINITE); stop("the first thread has ended");
}
