// The system library's string and printing functions. Arguments behind the format are 8 bytes each: r-registers first, then the caller's stack.
#include "game_file.h"
#include "rt.h"
namespace tmx::rt {
struct Args { Ppu* c; u32 next, list; u64 take() { if (list) { u64 x = ld64(g + list); list += 8; return x; } u32 i = next++; return i < 8 ? c->r[3 + i] : ld64(g + (u32)c->r[1] + 48 + 8 * i); } };
static std::string format(u32 at, Args a) {
    std::string o; const char* p = text(g, at); char b[600];
    while (*p) {
        if (*p != '%') { o += *p++; continue; } std::string f = "%"; p++; int longs = 0;
        while (*p && strchr("-+ #0123456789.*", *p)) { if (*p == '*') f += std::to_string((s32)a.take()); else f += *p; p++; } while (*p && strchr("hlLjzt", *p)) longs += *p == 'l' || *p == 'j', p += 1; char k = *p ? *p++ : 0;
        switch (k) {
        case 'd': case 'i': { u64 x = a.take(); snprintf(b, sizeof b, (f + "lld").c_str(), longs ? (s64)x : (s64)(s32)x); o += b; break; }
        case 'u': case 'x': case 'X': case 'o': { u64 x = a.take(); snprintf(b, sizeof b, (f + "ll" + k).c_str(), longs ? x : (u64)(u32)x); o += b; break; }
        case 'p': snprintf(b, sizeof b, "0x%08x", (u32)a.take()); o += b; break;
        case 'c': o += (char)a.take(); break;
        case 's': { u32 s = (u32)a.take(); std::string t = s ? string_at(s, 0x10000) : "(null)"; if (f == "%") o += t; else { snprintf(b, sizeof b, (f + "s").c_str(), t.c_str()); o += b; } break; }
        case 'f': case 'F': case 'e': case 'E': case 'g': case 'G': case 'a': case 'A': { f64 x = u2d(a.take()); snprintf(b, sizeof b, (f + k).c_str(), x); o += b; break; }
        case '%': o += '%'; break;
        default: stop("the format \"%s\" has something unknown in it", text(g, at));
        }
    }
    return o;
}
static u64 put(u32 to, u32 room, const std::string& s) { if (room) { u32 n = s.size() < room ? (u32)s.size() : room - 1; memcpy(g + to, s.data(), n); g[to + n] = 0; } return s.size(); }
static u64 say(const std::string& s) { static SRWLOCK lock = SRWLOCK_INIT; static std::string line; AcquireSRWLockExclusive(&lock); for (char k : s) if (k == '\n') { log("GAME: %s", line.c_str()); line.clear(); } else line += k; ReleaseSRWLockExclusive(&lock); return s.size(); }
LIB(_sys_printf) { return say(format(A(0), { &c, 1, 0 })); }
LIB(_sys_vprintf) { return say(format(A(0), { &c, 0, A(1) })); }
LIB(_sys_snprintf) { return put(A(0), A(1), format(A(2), { &c, 3, 0 })); }
LIB(_sys_vsnprintf) { return put(A(0), A(1), format(A(2), { &c, 0, A(3) })); }
LIB(_sys_sprintf) { return put(A(0), ~0u, format(A(1), { &c, 2, 0 })); }
LIB(_sys_strlen) { return A(0) ? strlen(text(m, A(0))) : 0; }
LIB(_sys_strcmp) { return (u64)(s64)strcmp(text(m, A(0)), text(m, A(1))); }
LIB(_sys_strncmp) { return (u64)(s64)strncmp(text(m, A(0)), text(m, A(1)), A(2)); }
LIB(_sys_strcpy) { memmove(m + A(0), m + A(1), strlen(text(m, A(1))) + 1); return A(0); }
LIB(_sys_strncpy) { u32 i = 0; for (; i < A(2) && m[A(1) + i]; i++) m[A(0) + i] = m[A(1) + i]; for (; i < A(2); i++) m[A(0) + i] = 0; return A(0); }
LIB(_sys_strcat) { memmove(m + A(0) + strlen(text(m, A(0))), m + A(1), strlen(text(m, A(1))) + 1); return A(0); }
LIB(_sys_strncat) { u32 e = A(0) + (u32)strlen(text(m, A(0))), i = 0; for (; i < A(2) && m[A(1) + i]; i++) m[e + i] = m[A(1) + i]; m[e + i] = 0; return A(0); }
LIB(_sys_memset) { memset(m + A(0), (int)A(1), A(2)); return A(0); }
LIB(_sys_memcpy) { memcpy(m + A(0), m + A(1), A(2)); return A(0); }
LIB(_sys_memmove) { memmove(m + A(0), m + A(1), A(2)); return A(0); }
LIB(_sys_memcmp) { return (u64)(s64)memcmp(m + A(0), m + A(1), A(2)); }

// SPU threads print through a server thread of the game, which gives the functions that connect groups and threads with it
static u32 printf_calls[4];
LIB(_sys_spu_printf_initialize) { for (int i = 0; i < 4; i++) printf_calls[i] = A(i); return OK; }
LIB(_sys_spu_printf_finalize) { memset(printf_calls, 0, sizeof printf_calls); return OK; }
LIB(_sys_spu_printf_attach_group) { return printf_calls[0] ? guest_call(c, printf_calls[0], { A64(0) }) : ESTAT_; }
LIB(_sys_spu_printf_detach_group) { return printf_calls[1] ? guest_call(c, printf_calls[1], { A64(0) }) : ESTAT_; }
LIB(_sys_spu_printf_attach_thread) { return printf_calls[2] ? guest_call(c, printf_calls[2], { A64(0) }) : ESTAT_; }
LIB(_sys_spu_printf_detach_thread) { return printf_calls[3] ? guest_call(c, printf_calls[3], { A64(0) }) : ESTAT_; }
LIB(sys_process_get_paramsfo) { memset(m + A(0), 0, 0x40); memcpy(m + A(0) + 1, game_file().title_id.data(), 9); return OK; }
LIB(sys_prx_get_module_id_by_name) { log("module %s: not loaded", text(m, A(0))); return 0xFFFFFFFF8001112Eull; }
}
