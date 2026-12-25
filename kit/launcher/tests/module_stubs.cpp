// Stands in for all translated code in module_test.py: linked with launcher/code/module.cpp it makes a small tmx_code.dll without anything of the game. It has the parts that build/made/parts.inc names, whichever they are:
// the first program at 10000, the others one behind the other from 2000000 on, each with two functions and one import
#include "parts.h"
#include <cstring>
namespace tmx {
static void f(Ppu&, u8*) {}
#define TABLES_AT(k) extern const CodeEntry kCode[]; const CodeEntry kCode[] = { { k, f }, { k + 4, f } }; extern const u32 kCodeCount, kText, kTextEnd, kEntry; const u32 kCodeCount = 2, kText = k, kTextEnd = k + 8, kEntry = k; \
    extern const ImportEntry kImports[]; const ImportEntry kImports[] = { { "cellStub", k, 0 } }; extern const u32 kImportCount; const u32 kImportCount = 1;
TABLES_AT(0x10000)
#define NEXT(n) TABLES_AT(0x2000000 + 0x40000 * n)
#define TABLES(space) namespace space { NEXT(__COUNTER__) }
#include "parts.inc"
#undef TABLES
#if TMX_PROGRAMS > 1
extern const u32 kSpuOf[]; const u32 kSpuOf[TMX_PROGRAMS] = { 1 };
#endif
// as in generated/spu: the list is filled when the program starts, by code that asks the runtime for a variable
static const SpuProgram programs[2]{ { "one" }, { "two" } }; static int asked() { const char* x = getenv("TMX_MODULE_TEST"); return x && *x == 'y'; }
extern const SpuProgram* const kSpuList[]; const SpuProgram* const kSpuList[] = { programs + asked() }; extern const u32 kSpuProgramCount; const u32 kSpuProgramCount = 1;
u32 spu_step(Spu&, u8*, u32 pc) { return pc + 4; }
}
using namespace tmx;
struct Big { u8 b[3000]; }; static Big one, two;
static char marks[64]; static void* loops[] = {                         // what the runtime hands over for the native loops
#define LOOP(name, ...) marks + __COUNTER__ % 64,
#include "spu_natives.inc"
#undef LOOP
    nullptr };
#define OUT extern "C" __declspec(dllexport)
OUT u32 side_size() { return sizeof(RuntimeSide); }
static bool getenv_says_more(const RuntimeSide& r) { return r.getenv("TMX_MODULE_LOOPS") != nullptr; }      // a runtime with one native loop more than this code knows
// The runtime's half as parts.cpp fills it, written word by word, because this file has no working memcpy either before the call. named: getenv, memset, memcpy, memmove, memcmp, exp2f, log2f; other: for everything else
OUT void side_fill(void* at, void* const* named, void* other, void** code, void* states) {
    for (u32 i = 0; i < sizeof(RuntimeSide) / 8; i++) ((void* volatile*)at)[i] = other;
    RuntimeSide& r = *(RuntimeSide*)at; r.getenv = (char* (*)(const char*))named[0]; r.memset = named[1]; r.memcpy = named[2]; r.memmove = named[3]; r.memcmp = named[4]; r.exp2f = (f32 (*)(f32))named[5]; r.log2f = (f32 (*)(f32))named[6]; r.code = (Fn**)code; r.code_begin = 0x10000; r.code_words = 2; r.states = (CodeState*)states; r.loops = loops; r.loop_count = sizeof loops / 8 - 1 + (getenv_says_more(r) ? 1 : 0);
}
__declspec(noinline) static u32 deep(u32 x) { volatile u8 a[20000]; for (u32 i = 0; i < sizeof a; i += 4000) a[i] = (u8)x; return a[16000]; }      // more than a page of locals: __chkstk
// after the call: what compiled code asks the C library for, and that the runtime's values have arrived. 0: all right, else the number of the first that is wrong
OUT u32 inside(void* const* code, void* states) {
    volatile u32 n = sizeof one.b; memset(&one, 7, n); two = one; if (two.b[2999] != 7) return 1; if (memcmp(&one, &two, n)) return 2; two.b[5] = 9; if (!memcmp(&one, &two, n)) return 3; memmove(two.b + 1, two.b, n - 1); if (two.b[6] != 9 || two.b[2999] != 7) return 4;
    if (deep(n) != (u8)n) return 5; volatile float x = 3; if (exp2f(x) != 8 || log2f(8) != 3) return 6; if ((void* const*)g_code != code || g_code_begin != 0x10000 || g_code_words != 2) return 7; if ((void*)code_states != states) return 8; u32 k = 0;
#define LOOP(name, ...) if ((void*)name != loops[k++]) return 9;
#include "spu_natives.inc"
#undef LOOP
    return k == sizeof loops / 8 - 1 ? 0 : 9;
}
