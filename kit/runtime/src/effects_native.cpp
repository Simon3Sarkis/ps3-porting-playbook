// Which SPU programs have a native version: the game's sources put themselves into the list (SPU_NATIVE in effects_simd.h). TMX_NATIVE=0 turns all of them off, TMX_NATIVE=33,34 all but the programs with these numbers.
#include "effects_simd.h"
#include "rt.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
namespace tmx {
namespace fx { std::atomic<u64> again; }
static SpuNativeEntry* entries;
SpuNativeEntry::SpuNativeEntry(const char* n, u64 s, SpuNative* f) : name(n), sum(s), f(f), next(entries) { entries = this; }
u64 content_sum(const u8* p, u32 bytes) { u64 h = 0xCBF29CE484222325; for (u32 k = 0; k < bytes; k++) h = (h ^ p[k]) * 0x100000001B3; return h; }
bool native_wanted(const char* name) {
    static const char* s = getenv("TMX_NATIVE"); if (!s || !strcmp(s, "1")) return true; if (!strcmp(s, "0")) return false;
    for (const char* p = s; *p; p += *p == ',') { char* e; long k = strtol(p, &e, 10); if (e == p || (*e && *e != ',')) { fprintf(stderr, "TMX_NATIVE=%s: 0, 1 or numbers of programs that stay translated, like 33,34\n", s); abort(); } if (k == atoi(name)) return false; p = e; } return true;
}
SpuNative* spu_native(const SpuProgram& p) {
    static struct { std::atomic<const SpuProgram*> p; std::atomic<SpuNative*> f; } known[64];    // asked at the start of every job, so the answer is kept
    for (auto& k : known) {
        const SpuProgram* q = k.p.load(std::memory_order_acquire); if (q == &p) return k.f.load(std::memory_order_relaxed); if (q) continue;
        SpuNative* f = nullptr; for (SpuNativeEntry* e = entries; e; e = e->next) if (!strcmp(e->name, p.name) && native_wanted(p.name)) { // the bytes are compared once, so another version of the game does not get a native program that does something else
            if (u64 s = content_sum(rt::g + rt::spu_place(p), p.bytes); s == e->sum) f = e->f; else fprintf(stderr, "SPU program %s has other contents (sum %016llX) than its native version was written for: it runs translated\n", p.name, s); }
        const SpuProgram* none = nullptr; static std::atomic_flag busy; while (busy.test_and_set()) _mm_pause(); if (!k.p.load()) { k.f.store(f); k.p.store(&p, std::memory_order_release); none = &p; } busy.clear();
        if (none && f && getenv("TMX_STATS")) fprintf(stderr, "SPU program %s runs natively\n", p.name);
        if (none || k.p.load() == &p) return f;
    }
    return nullptr;
}
static const bool on = [] { spu_natives = spu_native; return true; }();
}
