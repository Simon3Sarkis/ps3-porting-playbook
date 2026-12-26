// The player's half: linked with all translated code to tmx_code.dll (see parts.h). Every function the runtime provides is one jump through a pointer.
#include "parts_all.h"
namespace tmx {
static RuntimeSide r; Fn** g_code; u32 g_code_begin, g_code_words; u32* g_line;
void bad_call(Ppu& c, u8* m, u32 a, u32 b) { r.bad_call(c, m, a, b); } void trap(Ppu& c, u8* m, u32 a) { r.trap(c, m, a); } void import_call(Ppu& c, u8* m, u32 i) { r.import_call(c, m, i); } void system_call(Ppu& c, u8* m) { r.system_call(c, m); }
[[noreturn]] void bad_instruction(Ppu& c, u32 a, u32 w) { r.bad_instruction(c, a, w); __builtin_unreachable(); } [[noreturn]] void long_jump(Ppu& c, u32 b) { r.long_jump(c, b); __builtin_unreachable(); }
u64 timebase() { return r.timebase(); } bool store_conditional(Ppu& c, u8* m, u32 a, u64 v, u32 n) { return r.store_conditional(c, m, a, v, n); } void* jump_buffer(Ppu& c, u32 b) { return r.jump_buffer(c, b); }
void spu_bad(Spu& c, u32 pc, const char* t) { r.spu_bad(c, pc, t); } u32 spu_channel_count(Spu& c, u8* ls, u32 n) { return r.spu_channel_count(c, ls, n); } bool spu_event_due(Spu& c, bool w) { return r.spu_event_due(c, w); }
u32 spu_read_channel(Spu& c, u8* ls, u32 n) { return r.spu_read_channel(c, ls, n); } u32 spu_stop(Spu& c, u8* ls, u32 a, u32 b) { return r.spu_stop(c, ls, a, b); } void spu_write_channel(Spu& c, u8* ls, u32 n, u32 v) { r.spu_write_channel(c, ls, n, v); }
u32 spu_call_outside(Spu& c, u8* ls, u32 pc, u32 back) { return r.spu_call_outside(c, ls, pc, back); } u32 spu_odd(Spu& c, u8* ls, u32 pc) { return r.spu_odd(c, ls, pc); } u32 spu_interrupt(Spu& c, u32 next, bool w) { return r.spu_interrupt(c, next, w); }
bool spu::holds_all(const V* v, const Need* need, u32 n) { return r.holds_all(v, need, n); }
#ifdef TMX_SPU_MFC
void spu_command(Spu& c, u8* ls, u32 op) { r.spu_command(c, ls, op); }
#endif
static bool take_shared() {                                            // the DLL's own copies of the header's variables; false: the runtime has other native loops than this code calls
    [[maybe_unused]] u32 k = 0;
#define LOOP(name, ...) if (k >= r.loop_count) return false; name = (decltype(name))r.loops[k++];
#include "spu_natives.inc"
#undef LOOP
    return k == r.loop_count;
}
CodeState* code_states; void code_hook(Ppu& c, u8* m, u32 at) { r.code_hook(c, m, at); }
u64 device_load(Ppu& c, u8* m, u32 a, u32 n) { return r.device_load(c, m, a, n); } void device_store(Ppu& c, u8* m, u32 a, u64 v, u32 n) { r.device_store(c, m, a, v, n); }
}
using namespace tmx;
// The few functions of the C library that compiled code wants. setjmp has to see its caller's registers and return address: a jump, no call.
extern "C" { void* tmx_setjmp; void* tmx_memset; void* tmx_memcpy; void* tmx_memmove; void* tmx_memcmp; int _fltused = 1; float exp2f(float x) { return r.exp2f(x); } float log2f(float x) { return r.log2f(x); } char* getenv(const char* n) { return r.getenv(n); } }
#define JUMP(result, name, args) __attribute__((naked)) result name args { __asm__("jmpq *tmx_" #name "(%rip)"); }
extern "C" { JUMP(void*, memset, (void*, int, size_t)) JUMP(void*, memcpy, (void*, const void*, size_t)) JUMP(void*, memmove, (void*, const void*, size_t)) JUMP(int, memcmp, (const void*, const void*, size_t))
__attribute__((naked)) int _setjmp(jmp_buf) { __asm__("jmpq *tmx_setjmp(%rip)"); }
// A function with more than a page of locals touches every page on the way down; the size is in rax, no register may change.
__attribute__((naked)) void __chkstk() { __asm__("pushq %rcx\n pushq %rax\n leaq 24(%rsp), %rcx\n1: cmpq $4096, %rax\n jb 2f\n subq $4096, %rcx\n orb $0, (%rcx)\n subq $4096, %rax\n jmp 1b\n2: subq %rax, %rcx\n orb $0, (%rcx)\n popq %rax\n popq %rcx\n retq"); } }
// Translated code may have variables that are filled when a program starts (the list of SPU programs asks the processor which of its two builds it can run). The C library would
// do that; here it is done by the first call, when the runtime's functions are known. The linker sorts these pointers between A and Z.
typedef void Init();
#ifdef _WIN32
#pragma section(".CRT$XCA", long, read)
#pragma section(".CRT$XCZ", long, read)
extern "C" { __declspec(allocate(".CRT$XCA")) Init* const tmx_init_first[] = { nullptr }; __declspec(allocate(".CRT$XCZ")) Init* const tmx_init_last[] = { nullptr }; }
static void fill_variables() { static bool done; if (done) return; done = true; Init* const* a = tmx_init_first; Init* const* b = tmx_init_last; __asm__("" : "+r"(a), "+r"(b)); for (; a < b; a++) if (*a) (*a)(); }      // the compiler must not know that these are two variables
#else
static void fill_variables() {}                                        // Linux: only one build of the SPU programs is in the library, so it has no such variables; the setup refuses one with .init_array
#endif
static void set_code(Fn** c, u32 begin, u32 words) { g_code = c; g_code_begin = begin; g_code_words = words; }
#ifdef _WIN32
#define OUT __declspec(dllexport)
#else
#define OUT __attribute__((visibility("default")))
#endif
extern "C" OUT const CodeSide* tmx_game_code(const RuntimeSide* from, u32 version) {
    if (version != kSplitVersion) return nullptr; tmx_memcpy = from->memcpy; __asm__ volatile("" ::: "memory"); r = *from;      // the copy itself may be a call of memcpy (it is, from 257 bytes on)
    tmx_setjmp = r.setjmp; tmx_memset = r.memset; tmx_memcpy = r.memcpy; tmx_memmove = r.memmove; tmx_memcmp = r.memcmp; g_line = r.lines; code_states = r.states; set_code(r.code, r.code_begin, r.code_words); if (!take_shared()) return nullptr; fill_variables();
    static const AllParts all = all_parts(); static const CodeSide side{ kSplitVersion, sizeof(Ppu), sizeof(Spu), sizeof(SpuProgram), all.part, all.count, all.programs, kSpuList, spu_of_all(), kSpuProgramCount, set_code, spu_step }; return &side;
}
#ifdef _WIN32
extern "C" int tmx_dll_start(void*, unsigned, void*) { return 1; }
#endif
