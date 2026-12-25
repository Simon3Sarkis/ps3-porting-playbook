// Boot probe: loads the real program, runs it from its entry point on one thread and logs what it asks the system for.
// Only the simplest services answer properly, everything else returns 0. Not the runtime: it shows what the runtime must do first.
//   probe EBOOT.elf [EVENTS] [SECONDS]
#include <tmx/ppu.h>
#include "game_file.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>
using namespace tmx;
namespace tmx {
struct CodeEntry { u32 at; Fn* f; }; struct ImportEntry { const char* library; u32 nid, slot; };
extern const CodeEntry kCode[]; extern const u32 kCodeCount, kText, kTextEnd, kEntry; extern const ImportEntry kImports[]; extern const u32 kImportCount;
Fn** g_code; u32 g_code_begin, g_code_words;
}
static u8* g; static Ppu cpu; static u32 events, limit = 400, heap = 0x20000000, tls_image, tls_file, tls_mem; static std::map<std::string, u32> seen;
static const std::map<u32, const char*> kNames = { // checked: the number is the hash of the name
    {0x1573DC3F, "sys_lwmutex_lock"}, {0x1BC200F4, "sys_lwmutex_unlock"}, {0x1C9A942C, "sys_lwcond_destroy"}, {0x24A1EA07, "sys_ppu_thread_create"}, {0x26090058, "sys_prx_load_module"}, {0x2A6D9D51, "sys_lwcond_wait"},
    {0x2C847572, "_sys_process_atexitspawn"}, {0x2F85C0EF, "sys_lwmutex_create"}, {0x350D454E, "sys_ppu_thread_get_id"}, {0x35168520, "_sys_heap_malloc"}, {0x409AD939, "sys_mmapper_free_memory"}, {0x42B23552, "sys_prx_register_library"},
    {0x44265C08, "_sys_heap_memalign"}, {0x45FE2FCE, "_sys_spu_printf_initialize"}, {0x4643BA6E, "sys_mmapper_unmap_memory"}, {0x4F7172C9, "sys_process_is_stack"}, {0x67F9FEDB, "sys_game_process_exitspawn2"}, {0x744680A2, "sys_initialize_tls"},
    {0x8461E528, "sys_time_get_system_time"}, {0x8A561D92, "_sys_heap_free"}, {0x96328741, "_sys_process_at_Exitspawn"}, {0x9F18429D, "sys_prx_start_module"}, {0xA3E3BE68, "sys_ppu_thread_once"}, {0xAEB78725, "sys_lwmutex_trylock"},
    {0xAFF080A4, "sys_ppu_thread_exit"}, {0xB257540B, "sys_mmapper_allocate_memory"}, {0xB2FCF2C8, "_sys_heap_create_heap"}, {0xC3476D0C, "sys_lwmutex_destroy"}, {0xDA0EB71A, "sys_lwcond_create"}, {0xDC578057, "sys_mmapper_map_memory"},
    {0xE6F2C1E7, "sys_process_exit"}, {0xE9A1BD84, "sys_lwcond_signal_all"}, {0xEF87A695, "sys_lwcond_signal"}, {0xF0AECE0D, "sys_prx_unload_module"} };

[[noreturn]] static void finish(const char* why) {
    printf("== stopped: %s after %u events; lr %llX, r1 %llX, r2 %llX, ctr %llX\n== everything asked for:\n", why, events, cpu.lr, cpu.r[1], cpu.r[2], cpu.ctr);
    for (auto& [n, k] : seen) printf("%6u  %s\n", k, n.c_str());
    fflush(stdout); TerminateProcess(GetCurrentProcess(), 0); abort();
}
static void event(const std::string& n) {
    u32 k = seen[n]++; if (k < 4) { printf("%5u  %-44s lr %06llX  r3 %llX r4 %llX r5 %llX r6 %llX\n", events, n.c_str(), cpu.lr, cpu.r[3], cpu.r[4], cpu.r[5], cpu.r[6]); fflush(stdout); }
    if (++events >= limit) finish("event limit");
}
static u64 micros() { LARGE_INTEGER f, t; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t); return t.QuadPart / f.QuadPart * 1000000 + t.QuadPart % f.QuadPart * 1000000 / f.QuadPart; }
static u32 take(u32 size, u32 align) { align = align < 16 ? 16 : align; heap = (heap + align - 1) & ~(align - 1); u32 at = heap; heap += size; if (heap > 0x30000000) finish("probe heap is full"); return at; }
namespace tmx {
void bad_call(Ppu&, u8*, u32 from, u32 to) { char b[80]; snprintf(b, sizeof b, "call from %X to %X, where there is no code", from, to); finish(b); }
void bad_instruction(Ppu&, u32 at, u32) { char b[80]; snprintf(b, sizeof b, "bad instruction at %X", at); finish(b); }
void trap(Ppu&, u8*, u32 at) { char b[80]; snprintf(b, sizeof b, "the program's own trap at %X", at); finish(b); }
u64 timebase() { LARGE_INTEGER f, t; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t); return (u64)((double)t.QuadPart * 79800000.0 / f.QuadPart); }
bool store_conditional(Ppu& c, u8* m, u32 ea, u64 x, u32 size) {
    bool ok = c.res_size == size && c.res_addr == ea && (size == 4 ? ld32(m + ea) : ld64(m + ea)) == c.res_value;
    c.res_size = 0; if (ok) { if (size == 4) st32(m + ea, x); else st64(m + ea, x); } return ok;
}
void* jump_buffer(Ppu&, u32 b) { static std::map<u32, _JBTYPE*> j; auto& p = j[(b + 15) & ~15u]; if (!p) p = (_JBTYPE*)_aligned_malloc(sizeof(jmp_buf), 16); return p; }
void long_jump(Ppu& c, u32 b) { longjmp((_JBTYPE*)jump_buffer(c, b), 1); }
void import_call(Ppu& c, u8* m, u32 index) {
    const ImportEntry& i = kImports[index]; auto n = kNames.find(i.nid); char b[96]; snprintf(b, sizeof b, "%s.%s", i.library, n == kNames.end() ? "" : n->second); std::string s = b; if (n == kNames.end()) { snprintf(b, sizeof b, "%08X", i.nid); s += b; }
    event(s); u64 r = 0;
    switch (i.nid) {
    case 0x744680A2: { u32 t = take(tls_mem + 0x30 + 0x100, 128); memcpy(m + t + 0x30, m + c.r[4], (size_t)c.r[5]); c.r[13] = t + 0x30 + 0x7000; break; }
    case 0x8461E528: r = micros(); break;
    case 0xB2FCF2C8: r = 0x1234; break;
    case 0x35168520: r = take((u32)c.r[4], 16); break;
    case 0x44265C08: r = take((u32)c.r[5], (u32)c.r[4]); break;
    case 0x350D454E: st64(m + (u32)c.r[3], 0x1000001); break;
    case 0xA3E3BE68: { u32 once = (u32)c.r[3], f = (u32)c.r[4]; if (!ld32(m + once)) { st32(m + once, 1); u64 toc = c.r[2]; c.r[2] = ld32(m + f + 4); call(c, m, 0, ld32(m + f)); c.r[2] = toc; } break; }
    case 0xB257540B: { static u32 id = 1; st32(m + (u32)c.r[5], id++); break; }  // every block is there already, mapping has nothing to do
    case 0xE6F2C1E7: finish("the program ended itself");
    }
    c.r[3] = r;
}
void system_call(Ppu& c, u8* m) {
    char b[40]; snprintf(b, sizeof b, "syscall %llu", c.r[11]); event(b); u64 r = 0;
    switch (c.r[11]) {
    case 22: finish("the program ended itself");
    case 145: { u64 t = micros(); st64(m + (u32)c.r[3], t / 1000000); st64(m + (u32)c.r[4], t % 1000000 * 1000); break; }
    case 147: r = 79800000; break;
    case 330: st32(m + (u32)c.r[6], 0x40000000); break;
    case 348: st32(m + (u32)c.r[5], take((u32)c.r[3], 0x100000)); break;
    case 352: st32(m + (u32)c.r[3], 0x0D500000); st32(m + (u32)c.r[3] + 4, 0x0D500000); break;
    case 403: printf("TTY: %.*s\n", (int)c.r[5], (char*)m + (u32)c.r[4]); st32(m + (u32)c.r[6], c.r[5]); break;
    }
    c.r[3] = r;
}
}
static TM_FUNC(missing) { (void)m; char b[80]; snprintf(b, sizeof b, "address without a function, ctr %llX", c.ctr); finish(b); }
static LONG CALLBACK crash(EXCEPTION_POINTERS* e) {
    if (e->ExceptionRecord->ExceptionCode == EXCEPTION_STACK_OVERFLOW) { printf("host stack overflow\n"); TerminateProcess(GetCurrentProcess(), 4); }
    if (e->ExceptionRecord->ExceptionCode != EXCEPTION_ACCESS_VIOLATION) return EXCEPTION_CONTINUE_SEARCH;
    u64 a = e->ExceptionRecord->ExceptionInformation[1] - (u64)g; char b[90]; snprintf(b, sizeof b, "%s guest address %llX", e->ExceptionRecord->ExceptionInformation[0] ? "write to" : "read from", a); finish(b);
}
int main(int argc, char** argv) {
    std::vector<u8> d; FILE* f = argc > 1 ? fopen(argv[1], "rb") : nullptr; if (!f) return 2; fseek(f, 0, SEEK_END); d.resize(ftell(f)); fseek(f, 0, SEEK_SET); if (fread(d.data(), 1, d.size(), f) != d.size()) return 2; fclose(f);
    if (argc > 2) limit = atoi(argv[2]); static int seconds = argc > 3 ? atoi(argv[3]) : 20;
    g = (u8*)VirtualAlloc(nullptr, 0x100010000ull, MEM_RESERVE, PAGE_NOACCESS); auto commit = [](u32 at, u32 n) { if (!VirtualAlloc(g + at, n, MEM_COMMIT, PAGE_READWRITE)) exit(2); };
    commit(0x20000000, 0x10000000); commit(0xD0000000, 0x100000); commit(0x40000000, 0x10000000);
    for (u32 i = 0; i < ld16(&d[56]); i++) { const u8* p = &d[ld64(&d[32]) + 56 * i]; u32 t = (u32)ld32(p), va = (u32)ld64(p + 16), fs = (u32)ld64(p + 32), ms = (u32)ld64(p + 40);
        if (t == 1 && ms) { commit(va, ms); memcpy(g + va, &d[ld64(p + 8)], fs); } if (t == 7) { tls_image = va; tls_file = fs; tls_mem = ms; } }
    // every import slot points at a descriptor for its own stub, as the system loader would leave it
    g_code_begin = kText; g_code_words = (kTextEnd - kText) / 4; g_code = new Fn*[g_code_words]; for (u32 i = 0; i < g_code_words; i++) g_code[i] = missing; u32 holes = 0;
    for (u32 i = 0; i < kCodeCount; i++) { if (!kCode[i].f) holes++; g_code[(kCode[i].at - kText) / 4] = kCode[i].f; }
    printf("%u functions linked, %u empty; entry %X -> %X, TLS %X %X %X\n", kCodeCount, holes, kEntry, (u32)ld32(g + kEntry), tls_image, tls_file, tls_mem);
    AddVectoredExceptionHandler(1, crash); CloseHandle(CreateThread(nullptr, 0, [](void*) -> DWORD { Sleep(seconds * 1000); finish("time is up"); }, nullptr, 0, nullptr));
    Ppu& c = cpu; u32 sp = 0xD0100000 - 0x200; c.r[1] = sp; st64(g + sp + 0x100, sp + 0x140); st64(g + sp + 0x108, 0); st64(g + sp + 0x110, 0); strcpy((char*)g + sp + 0x140, game_file().programs[0].start.c_str());
    c.r[2] = ld32(g + kEntry + 4); c.r[3] = 1; c.r[4] = sp + 0x100; c.r[5] = sp + 0x110; c.r[6] = 0; c.r[7] = 0x1000001; c.r[8] = tls_image; c.r[9] = tls_file; c.r[10] = tls_mem; c.r[12] = 0x100000;
    enter_guest_float_mode(); call(c, g, 0, (u32)ld32(g + kEntry)); finish("the entry function returned");
}
