// lv2's event flags: 64 bits that threads wait for. Also set by SPU threads (spu_threads.cpp).
#include "rt.h"
namespace tmx::rt {
enum : u32 { ALL = 1, ANY = 2, CLEAR = 0x10, CLEAR_ALL = 0x20 };
struct Flag : Object { u64 bits = 0; bool single = false; };
static Pool<Flag, 0x98000000> flags;
static bool wrong(u32 mode) { return ((mode & 15) != ALL && (mode & 15) != ANY) || (mode & 0xF0 && (mode & 0xF0) != CLEAR && (mode & 0xF0) != CLEAR_ALL) || mode & ~0xFFu; }
static bool take(Flag* f, u64 want, u32 mode, u64* got) {
    if ((mode & 15) == ALL ? (f->bits & want) != want : !(f->bits & want)) return false;
    *got = f->bits; if (mode & CLEAR) f->bits &= ~want; else if (mode & CLEAR_ALL) f->bits = 0; return true;
}
SYS(82, event_flag_create) {  // (id*, { protocol, shared, key(8), flags, type, name[8] }, first value)
    u32 a = A(1), p = (u32)ld32(m + a), kind = (u32)ld32(m + a + 20); if ((p != 1 && p != 2) || (kind != 0x10000 && kind != 0x20000)) return EINVAL_;
    Flag* f = flags.create(); if (!f) return EAGAIN_; Held h(f); f->bits = A64(2); f->single = kind == 0x10000; f->by_priority = p == 2; memcpy(f->name, m + a + 24, 8); f->name[8] = 0; st32(m + A(0), f->id); return OK;
}
SYS(83, event_flag_destroy) { Flag* f = flags.find(A(0)); if (!f) return ESRCH_; if (f->first) { f->close(); return EBUSY_; } flags.destroy(f); return OK; }
SYS(85, event_flag_wait) {  // (id, bits, mode, result*, timeout)
    if (A(3)) st64(m + A(3), 0); if (wrong(A(2))) return EINVAL_; Flag* f = flags.find(A(0)); if (!f) return ESRCH_; Held h(f); u64 got = 0, r = OK; if (f->single && f->first) return EPERM_;
    if (!take(f, A64(1), A(2), &got)) { Thread& t = self(c); t.wait.mode = A(2); t.wait.data[0] = A64(1); r = f->sleep(t.wait, t, "event flag", A64(4)); got = r == ETIMEDOUT_ ? f->bits : t.wait.data[1]; }
    if (A(3)) st64(m + A(3), got); return r;
}
SYS(86, event_flag_trywait) { if (A(3)) st64(m + A(3), 0); if (wrong(A(2))) return EINVAL_; Flag* f = flags.find(A(0)); if (!f) return ESRCH_; Held h(f); u64 got; if (!take(f, A64(1), A(2), &got)) return EBUSY_; if (A(3)) st64(m + A(3), got); return OK; }
SYS(87, event_flag_set) {
    Flag* f = flags.find(A(0)); if (!f) return ESRCH_; Held h(f); f->bits |= A64(1);
    for (Waiter* w = f->first; w;) { Waiter* next = w->next; u64 got; if (take(f, w->data[0], w->mode, &got)) { f->remove(*w); w->data[1] = got; f->wake(w); } w = next; } return OK;
}
SYS(118, event_flag_clear) { Flag* f = flags.find(A(0)); if (!f) return ESRCH_; Held h(f); f->bits &= A64(1); return OK; }
SYS(132, event_flag_cancel) { Flag* f = flags.find(A(0)); if (!f) return ESRCH_; Held h(f); u32 n = 0; while (Waiter* w = f->pop()) { w->data[1] = f->bits; f->wake(w, ECANCELED_); n++; } if (A(1)) st32(m + A(1), n); return OK; }
SYS(139, event_flag_get) { Flag* f = flags.find(A(0)); if (!f) { st64(m + A(1), 0); return ESRCH_; } Held h(f); st64(m + A(1), f->bits); return OK; }
}
