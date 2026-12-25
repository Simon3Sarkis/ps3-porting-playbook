// The two halves of the program meet as in the game, with a pretended runtime.   split_test tmx_code.dll [WIDE]     (WIDE 0 or 1: what the DLL holds; default 1)
// The list of SPU programs is filled when the DLL is asked for its tables, once per process: this program starts itself again for the other build.
#include "../code/parts.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <windows.h>
#include <shellapi.h>
#pragma comment(lib, "shell32")
using namespace tmx; static int failed; static void right(bool ok, const char* what) { printf("%s: %s\n", ok ? "right" : "WRONG", what); failed += !ok; }
static bool slow; static char* env(const char* n) { return slow && !strcmp(n, "TMX_SPU_NARROW") ? (char*)"1" : nullptr; } static Fn* table[1];
static void* const loops[] = {                                        // as many as the game has native loops; none of them is called here
#define LOOP(name, ...) table,
#include "spu_natives.inc"
#undef LOOP
    nullptr };
extern "C" int _setjmp(jmp_buf);
int main(int n, char** a) {
    if (n < 2) return 2; bool wide = n < 3 || atoi(a[2]); slow = n > 3; int m; wchar_t** w = CommandLineToArgvW(GetCommandLineW(), &m); HMODULE d = LoadLibraryW(w[1]); if (!d) { printf("no DLL: %lu\n", GetLastError()); return 2; } auto f = (const CodeSide* (*)(const RuntimeSide*, u32))(void*)GetProcAddress(d, "tmx_game_code"); if (!f) return 2;
    RuntimeSide r{}; r.getenv = env; r.setjmp = (void*)_setjmp; r.memset = (void*)memset; r.memcpy = (void*)memcpy; r.memmove = (void*)memmove; r.memcmp = (void*)memcmp; r.exp2f = exp2f; r.log2f = log2f; r.loops = loops; r.loop_count = std::size(loops) - 1; r.code = table;
    right(!f(&r, kSplitVersion - 1), "another version is refused"); const CodeSide* s = f(&r, kSplitVersion); right(s && s->ppu_size == sizeof(Ppu) && s->spu_size == sizeof(Spu) && s->program_size == sizeof(SpuProgram), "the sizes of the shared types agree");
    if (!s) return 1; right(s->spu_count > 0, "SPU programs are listed"); right(s->program_count > 0 && s->part_count >= s->program_count, "the parts are listed"); for (u32 i = 0; i < s->part_count; i++) { const Part& p = s->parts[i]; printf("part %u: %s, %u functions, %u imports from %u\n", i, p.name, p.count, p.import_count, p.first); right(p.count > 0 && p.text < p.end && (i < s->program_count) == !p.first, "its table"); } u32 there = 0, with_code = 0; for (u32 i = 0; i < s->spu_count; i++) { const SpuProgram* p = s->spu_list[i]; if (!p) continue; there++; for (u32 k = 0; p->table && k < (p->hi - p->lo) / 4; k++) if (p->table[k]) { with_code++; break; } }
    printf("%u programs, %u in the list, %u with functions\n", s->spu_count, there, with_code); right(there == s->spu_count, "every one is filled in (variables of the DLL are initialised without the C library)"); right(with_code == there, "and has functions");
    // the two builds have different tables; the second process prints the addresses relative to the DLL
    u64 first = s->spu_count ? (u64)s->spu_list[0] - (u64)d : 0; if (slow) { printf("first %llx\n", first); return failed; }
    wchar_t t[4096]; swprintf_s(t, L"\"\"%s\" \"%s\" %d slow\"", w[0], w[1], wide); char c[4096]; FILE* p = _wpopen(t, L"r"); u64 other = 0; while (p && fgets(c, sizeof c, p)) sscanf_s(c, "first %llx", &other); if (p) _pclose(p);
    right(other != 0, "the other process answered"); right((first != other) == wide, wide ? "TMX_SPU_NARROW chooses the other build" : "there is one build only"); printf("%d wrong\n", failed); return failed != 0;
}
