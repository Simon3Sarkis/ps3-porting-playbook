// The program's start on Linux: main() of the port runs on a thread with the stack that the Windows build gives its first thread
#include "host.h"
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <link.h>
#include <sys/mman.h>
int tmx_main(int, char**);
static struct { int n; char** v; } arguments;
// The program's code in pages of 2 MB: more than 100 MB of translated code, of which every thread uses many small pieces, does not fit into the processor's list of 4 KB pages, and every miss there costs time.
// The kernel gives such pages to plain memory only, so the code is copied there and the copy takes its place, at the same addresses. TMX_PAGES=0: not
// library: the game's code when it is a file of its own (tmx_code.so, TMX_SPLIT); null: the program itself, which is the first in the list. Says for the log what came of it
void code_in_large_pages(const char* library, char* said, size_t room) {
    if (said) snprintf(said, room, "small pages, as asked for"); if (const char* e = getenv("TMX_PAGES"); e && !strcmp(e, "0")) return; constexpr size_t BIG = 2 << 20; struct Range { size_t from, to; const char* library; } code{ 0, 0, library }; if (said) snprintf(said, room, "small pages, it was not possible otherwise");
    dl_iterate_phdr([](dl_phdr_info* i, size_t, void* to) { if (const char* l = ((Range*)to)->library; l && (!i->dlpi_name || strcmp(i->dlpi_name, l))) return 0; for (int k = 0; k < i->dlpi_phnum; k++) if (auto& p = i->dlpi_phdr[k]; p.p_type == PT_LOAD && p.p_flags & PF_X) ((Range*)to)->from = i->dlpi_addr + p.p_vaddr, ((Range*)to)->to = i->dlpi_addr + p.p_vaddr + p.p_filesz; return 1; }, &code);   // the first one is the program
    size_t from = (code.from + BIG - 1) & ~(BIG - 1), to = code.to & ~(BIG - 1); if (from >= to) return; size_t n = to - from;
    char* all = (char*)mmap(nullptr, n + BIG, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0); if (all == MAP_FAILED) return; char* x = (char*)(((size_t)all + BIG - 1) & ~(BIG - 1));
    if (x > all) munmap(all, (size_t)(x - all)); if (size_t rest = BIG - (size_t)(x - all)) munmap(x + n, rest);
    if (madvise(x, n, MADV_HUGEPAGE) || (memcpy(x, (void*)from, n), mprotect(x, n, PROT_READ | PROT_EXEC)) || mremap(x, n, n, MREMAP_MAYMOVE | MREMAP_FIXED, (void*)from) == MAP_FAILED) { fprintf(stderr, "code stays in small pages: %s\n", strerror(errno)); munmap(x, n); return; }
    if (!said) return; size_t large = 0, in = 0; if (FILE* f = fopen("/proc/self/smaps", "r")) { char l[512]; size_t a, b, kb; while (fgets(l, sizeof l, f)) if (sscanf(l, "%zx-%zx ", &a, &b) == 2) in = a >= from && b <= to; else if (in && sscanf(l, "AnonHugePages: %zu kB", &kb) == 1) large += kb; fclose(f); }
    snprintf(said, room, "%zu of %zu MB in pages of 2 MB", large >> 10, (code.to - code.from) >> 20);      // what the kernel really gave
}
void sound_core_start(); namespace tmx::host { void shaders_anew(int, char**); }      // shaders_anew.cpp: only if the player asked for it, and then it starts the program anew
int main(int n, char** v) { tmx::host::shaders_anew(n, v); sound_core_start(); code_in_large_pages(nullptr, nullptr, 0); arguments = { n, v }; HANDLE t = CreateThread(nullptr, 64 << 20, [](void*) -> DWORD { return (DWORD)tmx_main(arguments.n, arguments.v); }, nullptr, 0, nullptr); if (!t) { fprintf(stderr, "no thread: %s\n", strerror(errno)); return 5; } WaitForSingleObject(t, INFINITE); DWORD c = 0; GetExitCodeThread(t, &c); fflush(nullptr); _exit((int)c); }
