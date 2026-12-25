// TMX_SPU_RECORD=file;thread;from;seconds;megabytes     linked into a program of its own (../out/tmx_rec) with --wrap: writes down everything the SPU program of one thread receives and gives, from an interrupt on
// On Windows the linker cannot wrap: there the files that have these functions are compiled with other names for them (-Dspu_step=real_spu_step and so on; work/deck-native/pc/make.py)
#include "log.h"
#include <chrono>
#include <string>
namespace tmx::rt { const char* spu_name(); }
#ifdef _WIN32
namespace tmx { u32 real_spu_read_channel(Spu&, u8*, u32); u32 real_spu_channel_count(Spu&, u8*, u32); void real_spu_write_channel(Spu&, u8*, u32, u32); bool real_spu_event_due(Spu&, bool); u32 real_spu_stop(Spu&, u8*, u32, u32); void real_spu_load(Spu&, const SpuProgram*, u32); void real_spu_overwritten(Spu&, u32, u32, u32); u32 real_spu_step(Spu&, u8*, u32); }
#define real_read real_spu_read_channel
#define real_count real_spu_channel_count
#define real_write real_spu_write_channel
#define real_command(c, ls, op) real_spu_write_channel(c, ls, 21, op)
#define real_due real_spu_event_due
#define real_stop real_spu_stop
#define real_load real_spu_load
#define real_gone real_spu_overwritten
#define real_step real_spu_step
static void wrap_command(Spu& c, u8* ls_, u32 op);
#else
#define W(name, sym) asm("__wrap_" sym)
#define SYM_READ "_ZN3tmx16spu_read_channelERNS_3SpuEPhj"
#define SYM_COUNT "_ZN3tmx17spu_channel_countERNS_3SpuEPhj"
#define SYM_WRITE "_ZN3tmx17spu_write_channelERNS_3SpuEPhjj"
#define SYM_COMMAND "_ZN3tmx11spu_commandERNS_3SpuEPhj"
#define SYM_DUE "_ZN3tmx13spu_event_dueERNS_3SpuEb"
#define SYM_STOP "_ZN3tmx8spu_stopERNS_3SpuEPhjj"
#define SYM_LOAD "_ZN3tmx8spu_loadERNS_3SpuEPKNS_10SpuProgramEj"
#define SYM_GONE "_ZN3tmx15spu_overwrittenERNS_3SpuEjjj"
#define SYM_STEP "_ZN3tmx8spu_stepERNS_3SpuEPhj"
#define PAIR(ret, name, sym, ...) ret real_##name(__VA_ARGS__) asm("__real_" sym); ret wrap_##name(__VA_ARGS__) asm("__wrap_" sym);
PAIR(u32, read, SYM_READ, Spu&, u8*, u32) PAIR(u32, count, SYM_COUNT, Spu&, u8*, u32) PAIR(void, write, SYM_WRITE, Spu&, u8*, u32, u32) PAIR(void, command, SYM_COMMAND, Spu&, u8*, u32) PAIR(bool, due, SYM_DUE, Spu&, bool)
PAIR(u32, stop, SYM_STOP, Spu&, u8*, u32, u32) PAIR(void, load, SYM_LOAD, Spu&, const SpuProgram*, u32) PAIR(void, gone, SYM_GONE, Spu&, u32, u32, u32) PAIR(u32, step, SYM_STEP, Spu&, u8*, u32)
#endif
static double now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
static const double begin = now(); static std::string file, name; static double from, seconds; static size_t room; static bool wanted = [] { const char* e = getenv("TMX_SPU_RECORD"); if (!e) return false; std::string p[5]; int i = 0; for (const char* c = e; *c; c++) if (*c == ';' && i < 4) i++; else p[i] += *c; file = p[0]; name = p[1]; from = atof(p[2].c_str()); seconds = atof(p[3].c_str()); room = (size_t)atof(p[4].c_str()) << 20; return true; }();
static Spu* volatile on; static u8 *buffer, *at, *last; static u32 quiet, shadow_n; static Loaded shadow[16]; static thread_local Dma dma;
template <class T> static void put(T x) { memcpy(at, &x, sizeof x); at += sizeof x; }
static void kind(Kind k) { if (quiet) { put<u8>(QUIET); put(quiet); quiet = 0; } put<u8>(k); }
static u32 table(Spu& c, Loaded* t) { for (u32 i = 0; i < c.loaded_count; i++) t[i] = { number_of(c.loaded[i].program), c.loaded[i].bias, c.loaded[i].lo, c.loaded[i].hi }; return c.loaded_count; }
static void tell_table(Spu& c) { Loaded t[16]; u32 n = table(c, t); if (n == shadow_n && !memcmp(t, shadow, n * sizeof(Loaded))) return; memcpy(shadow, t, n * sizeof(Loaded)); shadow_n = n; kind(TABLE); put(n); memcpy(at, t, n * sizeof(Loaded)); at += n * sizeof(Loaded); }
static void finish() { kind(END); FILE* f = fopen(file.c_str(), "wb"); if (f) { fwrite(buffer, 1, at - buffer, f); fclose(f); } fprintf(stderr, "recorded %zu MB\n", (size_t)(at - buffer) >> 20); on = nullptr; wanted = false; free(buffer); }
static void check() { static u32 n; if (at > last || (!(++n & 1023) && now() - begin > from + seconds)) finish(); }
static SpuNative* (*others)(const SpuProgram& p); static thread_local SpuNative* job;
static void changes(Spu& c, const u8* was) { for (u32 a = 0; a < LS; a += 1024) if (memcmp(was + a, c.ls + a, 1024)) { kind(DATA); put(a); put(1024u); memcpy(at, c.ls + a, 1024); at += 1024; } kind(DONE); }
static bool native(Spu& c, u8* ls) { if (on != &c) return job(c, ls); static u8 was[LS]; memcpy(was, ls, LS); bool did = job(c, ls); if (on != &c) return did; kind(NATIVE); put((u8)did); if (did) { memcpy(at, c.r, sizeof c.r); at += sizeof c.r; changes(c, was); } check(); return did; }
static SpuNative* natives(const SpuProgram& p) { job = others(p); return job ? native : nullptr; }
static u32 wrap_step(Spu& c, u8* ls, u32 pc) {
    if (wanted && !on && !pc && now() - begin > from) { static thread_local int mine = [] { const char* n = rt::spu_name(); return n && !strncmp(n, name.c_str(), name.size()); }();
        if (mine) { buffer = (u8*)malloc(room + (2 << 20)); at = buffer; last = buffer + room; memset(buffer, 0, room); Head h{ kMagic, pc, c.bias, c.fpscr, c.srr0, c.int_enabled, c.opened }; h.loaded_count = shadow_n = table(c, h.loaded); memcpy(shadow, h.loaded, sizeof shadow); put(h); memcpy(at, c.r, sizeof c.r); at += sizeof c.r; memcpy(at, ls, LS); at += LS; others = spu_natives; if (others) spu_natives = natives; on = &c; } }
    return real_step(c, ls, pc);
}
static u32 wrap_read(Spu& c, u8* ls, u32 k) { u32 x = real_read(c, ls, k); if (on == &c) { kind(READ); put((u8)k); put(x); check(); } return x; }
static u32 wrap_count(Spu& c, u8* ls, u32 k) { u32 x = real_count(c, ls, k); if (on == &c) { kind(COUNT); put((u8)k); put(x); check(); } return x; }
static bool wrap_due(Spu& c, bool window) { bool x = real_due(c, window); if (on == &c) { if (x) kind(DUE); else quiet++; } return x; }
static u32 wrap_stop(Spu& c, u8* ls, u32 s, u32 next) { u32 x = real_stop(c, ls, s, next); if (on == &c) { kind(STOP); put(s); put(x); } return x; }
static void wrap_load(Spu& c, const SpuProgram* p, u32 a) { if (on == &c) { kind(LOAD); put(number_of(p)); put(a); } real_load(c, p, a); }
static void wrap_gone(Spu& c, u32 k, u32 a, u32 b) { if (on == &c) { kind(GONE); put(k); put(a); put(b); } real_gone(c, k, a, b); }
static void wrap_command(Spu& c, u8* ls_, u32 op) {
    if (on != &c) return real_command(c, ls_, op); u8* ls = c.ls; u64 h = 0; pieces_of(ls, dma, op, [&](u32 a, u32 n, bool send) { if (send) h = h * 31 + hash_of(ls + a, n); }); kind(COMMAND); put((u8)op); put(h); struct Piece { u32 a, n; }; static Piece p[2100]; u32 count = 0; pieces_of(ls, dma, op, [&](u32 a, u32 n, bool send) { if (!send) p[count++] = { a, n }; });
    real_command(c, ls_, op); tell_table(c); for (u32 i = 0; i < count; i++) { kind(DATA); put(p[i].a); put(p[i].n); memcpy(at, ls + p[i].a, p[i].n); at += p[i].n; } kind(DONE); check();
}
static void wrap_write(Spu& c, u8* ls, u32 k, u32 x) {
    dma.write(k, x); if (on != &c) return real_write(c, ls, k, x); if (k == 21) return wrap_command(c, ls, x); kind(WRITE); put((u8)k); put(x);
    if (k != 26) return real_write(c, ls, k, x);
    static u8 was[LS]; memcpy(was, c.ls, LS); real_write(c, ls, k, x); tell_table(c); changes(c, was);
}
#ifdef _WIN32
namespace tmx {
u32 spu_read_channel(Spu& c, u8* ls, u32 k) { return wrap_read(c, ls, k); } u32 spu_channel_count(Spu& c, u8* ls, u32 k) { return wrap_count(c, ls, k); } void spu_write_channel(Spu& c, u8* ls, u32 k, u32 x) { wrap_write(c, ls, k, x); } bool spu_event_due(Spu& c, bool window) { return wrap_due(c, window); }
u32 spu_stop(Spu& c, u8* ls, u32 s, u32 next) { return wrap_stop(c, ls, s, next); } void spu_load(Spu& c, const SpuProgram* p, u32 a) { wrap_load(c, p, a); } void spu_overwritten(Spu& c, u32 k, u32 a, u32 b) { wrap_gone(c, k, a, b); } u32 spu_step(Spu& c, u8* ls, u32 pc) { return wrap_step(c, ls, pc); }
}
#endif
