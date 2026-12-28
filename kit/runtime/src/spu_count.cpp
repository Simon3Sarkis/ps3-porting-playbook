// Only in a build that counts (pgo.sh count): how large the numbers in the SPUs' registers are, every 10 seconds into the file TMX_SPU_COUNT_FILE. tools/spu/sizes.py of the kit makes lists/sizes.json out of it; hits: which quick functions gave up, and how often
#ifdef TMX_SPU_COUNT
#include "game.h"
#include "rt.h"
#include <tmx/spu.h>
#include <cstdlib>
#include <thread>
#include <windows.h>
namespace tmx { void spu_count(const SpuProgram&, u32) {} }
namespace tmx::rt {
namespace {
void write() {
    const char* n = getenv("TMX_SPU_COUNT_FILE"); if (!n) return; FILE* f = fopen(n, "w"); if (!f) return;
    for (SpuSize* q = __atomic_load_n(&spu_sizes, __ATOMIC_ACQUIRE); q; q = q->next) { fprintf(f, "size;%s;%X;%u;", q->program, q->pc, q->r); for (u32 i = 0; i < 64; i++) if (q->n[i]) fprintf(f, "%d:%u ", (int)i * 4 - 123, q->n[i]); fputs("\n", f); }
    for (SpuHit* q = __atomic_load_n(&spu_hits, __ATOMIC_ACQUIRE); q; q = q->next) if (q->plain) fprintf(f, "hit;%s;%X;%u;%llu\n", q->program, q->pc, q->count, (unsigned long long)q->n);
    fclose(f);
}
void (*ready_was)(); void ready() { if (ready_was) ready_was(); std::thread([] { for (;;) { Sleep(10000); write(); } }).detach(); }
[[maybe_unused]] const bool on = [] { ready_was = game.code_ready; game.code_ready = ready; return true; }();
}
}
#endif
