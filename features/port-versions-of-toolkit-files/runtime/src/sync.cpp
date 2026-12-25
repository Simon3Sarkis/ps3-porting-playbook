// lv2's synchronisation: mutexes, condition variables, semaphores, reader/writer locks, event queues and ports, timers, and the light-weight
// mutex and condition variable of the system library. Waiting threads stand in a queue of the object and are served in its order (first come or by priority);
// what a thread waits for is handed to it, so nobody can snatch it on the way.
#include "places.h"
#include "rt.h"
#pragma comment(lib, "synchronization.lib")

namespace tmx::rt {
void Object::push(Waiter& w) {
    Waiter** p = &first; while (*p && !(by_priority && (*p)->thread->priority > w.thread->priority)) p = &(*p)->next;
    w.next = *p; *p = &w;
}
bool Object::remove(Waiter& w) { for (Waiter** p = &first; *p; p = &(*p)->next) if (*p == &w) { *p = w.next; return true; } return false; }
Waiter* Object::pop() { Waiter* w = first; if (w) first = w->next; return w; }
// Locks are often handed over within a few microseconds, less than it takes to put a thread to sleep: look for a moment first. The lock is held again afterwards.
static void settle(Waiter& w, SRWLOCK& lock) { ReleaseSRWLockExclusive(&lock); for (int i = 0; i < 60 && !*(volatile bool*)&w.done; i++) for (int k = 0; k < 4; k++) _mm_pause(); AcquireSRWLockExclusive(&lock); }
u64 Object::sleep_until(Waiter& w, Thread& t, const char* what, u64 end) {
    w.thread = &t; w.done = false; w.result = 0; push(w); t.on = id; t.doing = what;
    settle(w, lock); while (!w.done) { if (end && micros() >= end) { remove(w); w.result = ETIMEDOUT_; break; } SleepConditionVariableSRW(&w.cv, &lock, millis_until(end), 0); }
    t.doing = nullptr; return w.result;
}
static bool fifo_or_priority(u32 p) { return p == 1 || p == 2; }
static void take_name(Object& o, u8* m, u32 at) { memcpy(o.name, m + at, 8); o.name[8] = 0; }

// ---- mutex
struct Mutex : Object { Thread* owner = nullptr; u32 count = 0, conds = 0; bool recursive = false; };
static Pool<Mutex, 0x85000000> mutexes;
static u64 mutex_take(Mutex* x, Thread& t, u64 timeout, u32 count) {  // locked on entry, open afterwards
    Held h(x); if (!x->owner) { x->owner = &t; x->count = count; return OK; }
    if (x->owner == &t) { if (!x->recursive) return EDEADLK_; if (x->count == ~0u) return EKRESOURCE_; x->count++; return OK; }
    t.wait.data[0] = count; return x->sleep(t.wait, t, "mutex", timeout);
}
static void mutex_pass_on(Mutex* x) { Waiter* w = x->pop(); x->owner = w ? w->thread : nullptr; x->count = w ? (u32)w->data[0] : 0; if (w) x->wake(w); }
SYS(100, mutex_create) {
    u32 a = A(1), protocol = (u32)ld32(m + a), recursive = (u32)ld32(m + a + 4); if (!fifo_or_priority(protocol) && protocol != 3) return EINVAL_; if (recursive != 0x10 && recursive != 0x20) return EINVAL_;
    Mutex* x = mutexes.create(); if (!x) return EAGAIN_; Held h(x); x->owner = nullptr; x->count = x->conds = 0; x->recursive = recursive == 0x10; x->by_priority = protocol != 1; take_name(*x, m, a + 0x20); st32(m + A(0), x->id); return OK;
}
SYS(101, mutex_destroy) { Mutex* x = mutexes.find(A(0)); if (!x) return ESRCH_; if (x->owner || x->first) { x->close(); return EBUSY_; } if (x->conds) { x->close(); return EPERM_; } mutexes.destroy(x); return OK; }
SYS(102, mutex_lock) { Mutex* x = mutexes.find(A(0)); return x ? mutex_take(x, self(c), A64(1), 1) : ESRCH_; }
SYS(103, mutex_trylock) {
    Mutex* x = mutexes.find(A(0)); if (!x) return ESRCH_; Held h(x); Thread& t = self(c); if (!x->owner) { x->owner = &t; x->count = 1; return OK; }
    if (x->owner != &t) return EBUSY_; if (!x->recursive) return EDEADLK_; x->count++; return OK;
}
SYS(104, mutex_unlock) { Mutex* x = mutexes.find(A(0)); if (!x) return ESRCH_; Held h(x); if (x->owner != &self(c)) return EPERM_; if (!--x->count) mutex_pass_on(x); return OK; }

// ---- condition variable. Its queue belongs to the mutex's lock. Whoever is signalled gets the mutex with it, or stands in the mutex's queue from then on:
// nobody comes back from a wait without the mutex, and the mutex cannot disappear on the way. A mutex stays while it has condition variables.
struct Cond : Object { Mutex* mutex = nullptr; };
static Pool<Cond, 0x86000000> conds;
static Mutex* cond_open(u32 id, Cond*& o) { o = conds.find(id); if (!o) return nullptr; Mutex* x = o->mutex; x->open(); o->close(); return x; }   // the mutex is locked now, and with it the queue
static void cond_pass_on(Mutex* x, Waiter* w) { w->mode = 0; if (x->owner) x->push(*w); else { x->owner = w->thread; x->count = (u32)w->data[0]; x->wake(w); } }
SYS(105, cond_create) {
    Mutex* x = mutexes.find(A(1)); if (!x) return ESRCH_; bool order = x->by_priority; x->conds++; x->close();
    Cond* o = conds.create(); if (!o) { Held h((x->open(), x)); x->conds--; return EAGAIN_; } Held h(o); o->mutex = x; o->by_priority = order; take_name(*o, m, A(2) + 0x10); st32(m + A(0), o->id); return OK;
}
SYS(106, cond_destroy) { Cond* o = conds.find(A(0)); if (!o) return ESRCH_; Mutex* x = o->mutex; { x->open(); Held h(x); if (o->first) { o->close(); return EBUSY_; } x->conds--; } conds.destroy(o); return OK; }
SYS(107, cond_wait) {
    Thread& t = self(c); Cond* o; Mutex* x = cond_open(A(0), o); if (!x) return ESRCH_; Held h(x); if (x->owner != &t) return EPERM_; Waiter& w = t.wait; u64 end = deadline(A64(1)); bool late = false;
    w.thread = &t; w.done = false; w.result = 0; w.data[0] = x->count; w.mode = 1; o->push(w); mutex_pass_on(x); t.on = A(0); t.doing = "condition variable";   // mode 1: in the condition's queue, 0: in the mutex's
    while (!w.done) {
        if (end && micros() >= end) { end = 0; if (w.mode) { late = true; o->remove(w); cond_pass_on(x, &w); if (w.done) break; } }
        SleepConditionVariableSRW(&w.cv, &x->lock, millis_until(end), 0);
    }
    t.doing = nullptr; return late ? ETIMEDOUT_ : OK;
}
SYS(108, cond_signal) { Cond* o; Mutex* x = cond_open(A(0), o); if (!x) return ESRCH_; Held h(x); if (Waiter* w = o->pop()) cond_pass_on(x, w); return OK; }
SYS(109, cond_signal_all) { Cond* o; Mutex* x = cond_open(A(0), o); if (!x) return ESRCH_; Held h(x); while (Waiter* w = o->pop()) cond_pass_on(x, w); return OK; }
SYS(110, cond_signal_to) { Cond* o; Mutex* x = cond_open(A(0), o); if (!x) return ESRCH_; Held h(x); for (Waiter* w = o->first; w; w = w->next) if (w->thread->id == A(1)) { o->remove(*w); cond_pass_on(x, w); return OK; } return EPERM_; }

// ---- semaphore
struct Semaphore : Object { s32 value = 0, most = 0; };
static Pool<Semaphore, 0x96000000> semaphores;
SYS(90, semaphore_create) {
    u32 a = A(1); s32 v = (s32)A(2), most = (s32)A(3); u32 p = (u32)ld32(m + a); if (!fifo_or_priority(p) || most <= 0 || v < 0 || v > most) return EINVAL_;
    Semaphore* s = semaphores.create(); if (!s) return EAGAIN_; Held h(s); s->value = v; s->most = most; s->by_priority = p == 2; take_name(*s, m, a + 0x18); st32(m + A(0), s->id); return OK;
}
SYS(91, semaphore_destroy) { Semaphore* s = semaphores.find(A(0)); if (!s) return ESRCH_; if (s->first) { s->close(); return EBUSY_; } semaphores.destroy(s); return OK; }
SYS(92, semaphore_wait) { Semaphore* s = semaphores.find(A(0)); if (!s) return ESRCH_; Held h(s); if (s->value > 0) { s->value--; return OK; } Thread& t = self(c); return s->sleep(t.wait, t, "semaphore", A64(1)); }
SYS(93, semaphore_trywait) { Semaphore* s = semaphores.find(A(0)); if (!s) return ESRCH_; Held h(s); if (s->value <= 0) return EBUSY_; s->value--; return OK; }
SYS(94, semaphore_post) {
    Semaphore* s = semaphores.find(A(0)); if (!s) return ESRCH_; Held h(s); s32 n = (s32)A(1); if (n <= 0) return EINVAL_; if ((s64)s->value + n - s->waiting() > s->most) return EBUSY_;
    while (n--) { if (Waiter* w = s->pop()) s->wake(w); else s->value++; } return OK;
}
SYS(114, semaphore_get_value) { Semaphore* s = semaphores.find(A(0)); if (!s) return ESRCH_; Held h(s); st32(m + A(1), (u32)s->value); return OK; }

// ---- reader/writer lock: a waiting writer goes before readers that come later
struct RwLock : Object { Thread* writer = nullptr; u32 readers = 0; };
static Pool<RwLock, 0x88000000> rwlocks;
static void rwlock_next(RwLock* x) { while (x->first && !x->writer) { bool w = x->first->mode; if (w && x->readers) break; Waiter* q = x->pop(); if (w) x->writer = q->thread; else x->readers++; x->wake(q); } }
SYS(120, rwlock_create) { u32 p = (u32)ld32(m + A(1)); if (!fifo_or_priority(p) && p != 3) return EINVAL_; RwLock* x = rwlocks.create(); if (!x) return EAGAIN_; Held h(x); x->writer = nullptr; x->readers = 0; x->by_priority = p != 1; take_name(*x, m, A(1) + 0x18); st32(m + A(0), x->id); return OK; }
SYS(121, rwlock_destroy) { RwLock* x = rwlocks.find(A(0)); if (!x) return ESRCH_; if (x->writer || x->readers || x->first) { x->close(); return EBUSY_; } rwlocks.destroy(x); return OK; }
SYS(122, rwlock_rlock) { RwLock* x = rwlocks.find(A(0)); if (!x) return ESRCH_; Held h(x); Thread& t = self(c); if (x->writer == &t) return EDEADLK_; if (!x->writer && !x->first) { x->readers++; return OK; } t.wait.mode = 0; u64 r = x->sleep(t.wait, t, "read lock", A64(1)); return r; }
SYS(123, rwlock_tryrlock) { RwLock* x = rwlocks.find(A(0)); if (!x) return ESRCH_; Held h(x); if (x->writer || x->first) return EBUSY_; x->readers++; return OK; }
SYS(124, rwlock_runlock) { RwLock* x = rwlocks.find(A(0)); if (!x) return ESRCH_; Held h(x); if (!x->readers) return EPERM_; x->readers--; rwlock_next(x); return OK; }
SYS(125, rwlock_wlock) {
    RwLock* x = rwlocks.find(A(0)); if (!x) return ESRCH_; Held h(x); Thread& t = self(c); if (x->writer == &t) return EDEADLK_; if (!x->writer && !x->readers) { x->writer = &t; return OK; }
    t.wait.mode = 1; u64 r = x->sleep(t.wait, t, "write lock", A64(1)); if (r) rwlock_next(x); return r;  // readers may have waited only because of this writer
}
SYS(126, rwlock_trywlock) { RwLock* x = rwlocks.find(A(0)); if (!x) return ESRCH_; Held h(x); Thread& t = self(c); if (x->writer == &t) return EDEADLK_; if (x->writer || x->readers) return EBUSY_; x->writer = &t; return OK; }
SYS(127, rwlock_wunlock) { RwLock* x = rwlocks.find(A(0)); if (!x) return ESRCH_; Held h(x); if (x->writer != &self(c)) return EPERM_; x->writer = nullptr; rwlock_next(x); return OK; }

// ---- events
struct Queue : Object { struct Event { u64 v[4]; }; std::deque<Event> events; u32 size = 0; u64 key = 0; };
struct Port : Object { u32 queue = 0; u64 source = 0; };
static Pool<Queue, 0x8D000000> queues; static Pool<Port, 0x0E000000> ports; static SRWLOCK key_lock = SRWLOCK_INIT; static std::map<u64, u32> keys;
u64 event_queue_create(u32* id, u32 size, u64 key, const char* name) {
    if (size < 1 || size > 127) return EINVAL_; AcquireSRWLockExclusive(&key_lock); u64 r = OK;
    if (key && keys.count(key)) r = EEXIST_; else if (Queue* q = queues.create()) { q->events.clear(); q->size = size; q->key = key; q->by_priority = false; memcpy(q->name, name, 8); q->name[8] = 0; *id = q->id; if (key) keys[key] = q->id; q->close(); } else r = EAGAIN_;
    ReleaseSRWLockExclusive(&key_lock); return r;
}
u32 event_queue_by_key(u64 key) { AcquireSRWLockShared(&key_lock); auto i = keys.find(key); u32 id = i == keys.end() ? 0 : i->second; ReleaseSRWLockShared(&key_lock); return id; }
u64 event_send(u32 queue, u64 source, u64 d1, u64 d2, u64 d3) {
    Queue* q = queues.find(queue); if (!q) return ESRCH_; Held h(q);
    if (Waiter* w = q->pop()) { w->data[0] = source; w->data[1] = d1; w->data[2] = d2; w->data[3] = d3; q->wake(w); return OK; }
    if (q->events.size() >= q->size) return EBUSY_; q->events.push_back({ { source, d1, d2, d3 } }); return OK;
}
SYS(128, event_queue_create) {
    u32 a = A(1), id, p = (u32)ld32(m + a), kind = (u32)ld32(m + a + 4); if (!fifo_or_priority(p) || (kind != 1 && kind != 2)) return EINVAL_;
    u64 r = event_queue_create(&id, A(3), A64(2), text(m, a + 8)); if (r) return r; if (p == 2) if (Queue* q = queues.find(id)) { q->by_priority = true; q->close(); } st32(m + A(0), id); return OK;
}
SYS(129, event_queue_destroy) {
    AcquireSRWLockExclusive(&key_lock); Queue* q = queues.find(A(0)); u64 r = OK; if (!q) r = ESRCH_; else if (q->first && A(1) != 1) { q->close(); r = EBUSY_; }
    else { while (Waiter* w = q->pop()) q->wake(w, ECANCELED_); if (q->key) keys.erase(q->key); queues.destroy(q); } ReleaseSRWLockExclusive(&key_lock); return r;
}
// A job that nobody looks at: a gap in the game's physics library (Havok), about a microsecond wide on the console.
// PPU threads and SPU tasks take jobs from one queue in guest memory. A task that has found nothing six times opens the queue's lock and leaves; that it left is written down later, under the lock
// taken again. A thread that adds a job in between still counts that task, starts none, relies on it and sleeps for ever: the picture stands. With too much to do for the PC a thread can lose
// its processor in that gap (seen once in about 1,500 first steps of the physics).
// So a thread that has waited 2 ms for a job looks. If no task is left and a job for one lies there, it takes itself off the list of waiting threads and releases its own semaphore, as any other thread
// may do at any time. The library then goes round once more and starts a task itself.
//   queue: +0 its lock (served << 16 | next number), +48 what is shared, +100 kinds of jobs that SPU tasks do (the first ones), +120 1 = tasks are started when needed, +148 a semaphore for each kind, +240 all kinds
//   shared: +52 tasks counted, +976 waiting threads of each kind (16 bits), +1024 a ring of jobs for each kind (20 bytes; +16 how many lie in it)        semaphore: +4 where its word is: port << 24 | waiting << 16 | free
static bool asks_for_job(const Ppu& c) { for (u32 x : { AT(0xA3AC50), AT(0xA3BD44), AT(0xA3D4C0), AT(0xA400C8) }) if ((u32)c.lr == x) return true; return false; }   // the wait for a semaphore (A40F80), called where the library hands out jobs
static bool job_left_behind(Ppu& c, u8* m) {
    static std::atomic<u32> times; u32 queue = (u32)c.r[22], semaphore = (u32)c.r[31], shared = (u32)ld32(m + queue + 48), tasks = (u32)ld32(m + queue + 100), kinds = (u32)ld32(m + queue + 240), kind = 0;
    if (tasks > 40 || kinds > 40 || ld32(m + queue + 120) != 1) return false; while (kind < kinds && (u32)ld32(m + queue + 148 + 4 * kind) != semaphore) kind++; if (kind == kinds) return false;
    u32 word = (u32)ld32(m + semaphore + 4), wait = shared + 976 + 2 * kind, v;
    auto left = [&] { if (ld32(m + shared + 52) || !ld16(m + wait) || !(ld32(m + word) >> 16 & 0x7F)) return false; for (u32 i = 0; i < tasks; i++) if (ld32(m + shared + 1024 + 20 * i + 16)) return true; return false; };
    if (!left()) return false;
    v = reserve32(c, m, queue); if (v >> 16 != (v & 0xFFFF) || !store_conditional(c, m, queue, (v & 0xFFFF0000) | (v + 1 & 0xFFFF), 4)) return false;       // somebody has the lock: look again in 2 ms
    bool yes = left(); if (yes) { st16(m + wait, ld16(m + wait) - 1); do v = reserve32(c, m, word); while (!store_conditional(c, m, word, v - 0x10000 + 1, 4)); }
    do v = reserve32(c, m, queue); while (!store_conditional(c, m, queue, v + 0x10000, 4));
    if (yes) if (u32 n = ++times; n <= 20 || !(n & (n - 1))) log("job queue: a job lay there and no SPU task was left; the waiting thread goes round once more (%u)", n);
    return yes;
}
SYS(130, event_queue_receive) {  // the event comes back in r4 to r7
    Queue* q = queues.find(A(0)); if (!q) return ESRCH_; Held h(q); u64 v[4]; Thread& t = self(c);
    if (!q->events.empty()) { memcpy(v, q->events.front().v, 32); q->events.pop_front(); }
    else {
        bool job = !A64(2) && asks_for_job(c); u64 r;
        while ((r = q->sleep(t.wait, t, "event queue", job ? 2000 : A64(2))) == ETIMEDOUT_ && job) if (job_left_behind(c, m)) { memset(t.wait.data, 0, 32); r = OK; break; }   // the lock of `q` is held all the time but in the sleep: no event gets lost
        if (r) return r; memcpy(v, t.wait.data, 32);
    }
    for (int i = 0; i < 4; i++) c.r[4 + i] = v[i]; return OK;
}
SYS(131, event_queue_tryreceive) {
    Queue* q = queues.find(A(0)); if (!q) return ESRCH_; Held h(q); u32 n = 0; for (; n < A(2) && !q->events.empty(); n++, q->events.pop_front()) for (u32 i = 0; i < 4; i++) st64(m + A(1) + n * 32 + i * 8, q->events.front().v[i]);
    st32(m + A(3), n); return OK;
}
SYS(133, event_queue_drain) { Queue* q = queues.find(A(0)); if (!q) return ESRCH_; Held h(q); q->events.clear(); return OK; }
SYS(134, event_port_create) { if (A(1) != 1) return EINVAL_; Port* p = ports.create(); if (!p) return EAGAIN_; Held h(p); p->queue = 0; p->source = A64(2) ? A64(2) : 0x0100050000000000ull | p->id; st32(m + A(0), p->id); return OK; }
SYS(135, event_port_destroy) { Port* p = ports.find(A(0)); if (!p) return ESRCH_; if (p->queue) { p->close(); return EISCONN_; } ports.destroy(p); return OK; }
SYS(136, event_port_connect_local) { Queue* q = queues.find(A(1)); if (!q) return ESRCH_; q->close(); Port* p = ports.find(A(0)); if (!p) return ESRCH_; Held h(p); if (p->queue) return EISCONN_; p->queue = A(1); return OK; }
SYS(137, event_port_disconnect) { Port* p = ports.find(A(0)); if (!p) return ESRCH_; Held h(p); if (!p->queue) return ENOTCONN_; p->queue = 0; return OK; }
SYS(138, event_port_send) { u32 q; u64 source; { Port* p = ports.find(A(0)); if (!p) return ESRCH_; Held h(p); q = p->queue; source = p->source; } if (!q) return ENOTCONN_; u64 r = event_send(q, source, A64(1), A64(2), A64(3)); return r == ESRCH_ ? ENOTCONN_ : r; }

// ---- timers: one host thread serves them all
struct Timer { u32 queue = 0; u64 source = 0, d1 = 0, d2 = 0, due = 0, period = 0; };
static SRWLOCK timer_lock = SRWLOCK_INIT; static CONDITION_VARIABLE timer_changed = CONDITION_VARIABLE_INIT; static std::map<u32, Timer> timers; static u32 timer_ids = 0x11000001; static bool timer_thread;
static void run_timers() {
    AcquireSRWLockExclusive(&timer_lock);
    for (;;) {
        u64 now = micros(), next = ~0ull;
        for (auto& [id, t] : timers) if (t.due) { if (t.due <= now) { event_send(t.queue, t.source, t.d1, t.d2, t.due); if (t.period) { t.due += t.period; if (t.due <= now) t.due = now + t.period; } else t.due = 0; } if (t.due && t.due < next) next = t.due; }
        now = micros(); if (next <= now) continue;
        if (next == ~0ull) SleepConditionVariableSRW(&timer_changed, &timer_lock, INFINITE, 0); else if (next - now >= 2000) SleepConditionVariableSRW(&timer_changed, &timer_lock, (DWORD)((next - now) / 1000 - 1), 0);
        else { ReleaseSRWLockExclusive(&timer_lock); sleep_micros(next - now); AcquireSRWLockExclusive(&timer_lock); }
    }
}
#define WITH_TIMER AcquireSRWLockExclusive(&timer_lock); struct Open { ~Open() { ReleaseSRWLockExclusive(&timer_lock); } } open_; auto i = timers.find(A(0)); if (i == timers.end()) return ESRCH_; Timer& t = i->second
SYS(70, timer_create) {
    AcquireSRWLockExclusive(&timer_lock); u32 id = timer_ids; timer_ids += 0x100; timers[id] = {}; bool start = !timer_thread; timer_thread = true; ReleaseSRWLockExclusive(&timer_lock);
    if (start) CloseHandle(CreateThread(nullptr, 0, [](void*) -> DWORD { run_timers(); return 0; }, nullptr, 0, nullptr)); st32(m + A(0), id); return OK;
}
SYS(71, timer_destroy) { WITH_TIMER; if (t.queue) return EISCONN_; timers.erase(i); return OK; }
SYS(73, timer_start) { WITH_TIMER; u64 at = A64(1), period = A64(2); u64 now = micros(); if (period && period < 100) return EINVAL_; if (!t.queue) return ENOTCONN_; if (t.due) return EBUSY_; if (!period && now >= at) return ETIMEDOUT_;
    t.due = !period ? at : !at ? now + period : at + period; if (t.due < now) t.due += (now - t.due + period - 1) / period * period; t.period = period; WakeConditionVariable(&timer_changed); return OK; }
SYS(74, timer_stop) { WITH_TIMER; t.due = 0; return OK; }
SYS(75, timer_connect_event_queue) { { Queue* q = queues.find(A(1)); if (!q) return ESRCH_; q->close(); } WITH_TIMER; if (t.queue) return EISCONN_; t.queue = A(1); t.source = A64(2) ? A64(2) : 0x0100050000000000ull | A(0); t.d1 = A64(3); t.d2 = A64(4); return OK; }
SYS(76, timer_disconnect_event_queue) { WITH_TIMER; if (!t.queue) return ENOTCONN_; t.queue = 0; t.due = 0; return OK; }

// ---- light-weight mutex: lives in guest memory { owner, number of waiting threads, attribute, depth, queue, padding }. While nobody waits, memory is
// all it takes; waiting threads stand in the queue of a kernel object, and the lock is handed to them. Only protocol 4 lets everybody try again.
enum : u32 { FREE = 0xFFFFFFFF, DEAD = 0xFFFFFFFE }; static const u64 RETRY = 1;
struct Lw { u32 owner, waiting, attribute, depth, queue, pad; };
struct LwQueue : Object {};
static Pool<LwQueue, 0x95000000> lwqueues;
static u32 be(u32 x) { return _byteswap_ulong(x); }
static void add_waiting(Lw* l, s32 n) { for (;;) { u32 x = *(volatile u32*)&l->waiting; if (InterlockedCompareExchange((volatile LONG*)&l->waiting, (LONG)be(be(x) + n), (LONG)x) == (LONG)x) return; } }
static LONG lw_try(Lw* l, Thread& t) { return InterlockedCompareExchange((volatile LONG*)&l->owner, (LONG)be(t.id), (LONG)FREE); }   // FREE = it is t's now
static u64 lw_queue_up(Lw* l, LwQueue* q, Thread& t, u64 end) {       // queue locked. Whoever takes a thread out of the queue also lowers the number of waiting threads
    for (;;) {
        add_waiting(l, 1); LONG seen = lw_try(l, t); if (seen == (LONG)FREE || seen == (LONG)be(DEAD)) { add_waiting(l, -1); return seen == (LONG)FREE ? OK : ESRCH_; }
        u64 r = q->sleep_until(t.wait, t, "light mutex", end); if (r == ETIMEDOUT_) add_waiting(l, -1); if (r != RETRY) return r;
    }
}
static u64 lw_take(Lw* l, Thread& t, u64 timeout) {                   // not recursive; the depth is the caller's business
    for (int i = 0; i < 100; i++) { if (*(volatile u32*)&l->owner == FREE && lw_try(l, t) == (LONG)FREE) return OK; _mm_pause(); }
    LwQueue* q = lwqueues.find(be(l->queue)); if (!q) return ESRCH_; Held h(q); return lw_queue_up(l, q, t, deadline(timeout));
}
static bool lw_leave_free(Lw* l, u32 id) { u64 mine = be(id); return (u64)InterlockedCompareExchange64((volatile LONG64*)l, (LONG64)(u64)FREE, (LONG64)mine) == mine; }   // owner and number of waiting threads at once
static void lw_pass_on(Lw* l, LwQueue* q) {                           // queue locked
    Waiter* w = q->pop(); if (w) add_waiting(l, -1); bool again = w && be(l->attribute) >> 2 & 1; InterlockedExchange((volatile LONG*)&l->owner, (LONG)(w && !again ? be(w->thread->id) : (u32)FREE)); if (w) q->wake(w, again ? RETRY : 0);
}
static void lw_leave(Lw* l, u32 id) { if (lw_leave_free(l, id)) return; if (LwQueue* q = lwqueues.find(be(l->queue))) { Held h(q); lw_pass_on(l, q); } else InterlockedExchange((volatile LONG*)&l->owner, (LONG)FREE); }
LIB(sys_lwmutex_create) {
    u32 a = A(1), p = (u32)ld32(m + a), r = (u32)ld32(m + a + 4); if ((r != 0x10 && r != 0x20) || p < 1 || p > 4 || p == 3) return EINVAL_; Lw* l = (Lw*)(m + A(0)); LwQueue* q = lwqueues.create(); if (!q) return EAGAIN_; Held h(q); q->by_priority = p != 1;
    l->waiting = 0; l->attribute = be(p | r); l->depth = 0; l->queue = be(q->id); l->pad = 0; InterlockedExchange((volatile LONG*)&l->owner, (LONG)FREE); return OK;
}
LIB(sys_lwmutex_destroy) {
    Lw* l = (Lw*)(m + A(0)); if (l->owner == be(self(c).id) && l->depth) return EBUSY_; LwQueue* q = lwqueues.find(be(l->queue)); if (!q) return EINVAL_;
    if (q->first || InterlockedCompareExchange((volatile LONG*)&l->owner, (LONG)be(DEAD), (LONG)FREE) != (LONG)FREE) { q->close(); return EBUSY_; } l->queue = 0; lwqueues.destroy(q); return OK;
}
static u64 lw_lock(Ppu& c, u8* m, u64 timeout, bool wait) {
    Lw* l = (Lw*)(m + A(0)); Thread& t = self(c); u32 owner = *(volatile u32*)&l->owner;
    if (owner == be(t.id)) { if (!(be(l->attribute) & 0x10)) return EDEADLK_; l->depth = be(be(l->depth) + 1); return OK; }
    if (owner == be(DEAD) || !l->queue) return EINVAL_; if (!wait) { if (lw_try(l, t) != (LONG)FREE) return EBUSY_; } else if (u64 r = lw_take(l, t, timeout)) return r;
    l->depth = be(1); return OK;
}
LIB(sys_lwmutex_lock) { return lw_lock(c, m, A64(1), true); }
LIB(sys_lwmutex_trylock) { return lw_lock(c, m, 0, false); }
LIB(sys_lwmutex_unlock) { Lw* l = (Lw*)(m + A(0)); u32 id = self(c).id; if (l->owner != be(id)) return EPERM_; u32 d = be(l->depth) - 1; l->depth = be(d); if (!d) lw_leave(l, id); return OK; }

// ---- light-weight condition variable { mutex, queue }: as above, its queue belongs to the lock of the mutex's queue
struct LwCond : Object { LwQueue* queue = nullptr; };
static Pool<LwCond, 0x97000000> lwconds;
static LwQueue* lwcond_open(u8* m, u32 at, LwCond*& o, Lw*& l) { o = lwconds.find((u32)ld32(m + at + 4)); if (!o) return nullptr; LwQueue* q = o->queue; q->open(); o->close(); l = (Lw*)(m + (u32)ld32(m + at)); return q; }
static void lwcond_pass_on(Lw* l, LwQueue* q, Waiter* w) { w->mode = 0; add_waiting(l, 1); if (lw_try(l, *w->thread) == (LONG)FREE) { add_waiting(l, -1); q->wake(w); } else q->push(*w); }
LIB(sys_lwcond_create) {
    Lw* l = (Lw*)(m + A(1)); LwQueue* q = lwqueues.find(be(l->queue)); if (!q) return ESRCH_; q->close(); LwCond* o = lwconds.create(); if (!o) return EAGAIN_; Held h(o); o->queue = q; o->by_priority = (be(l->attribute) & 15) != 1; take_name(*o, m, A(2)); st32(m + A(0), A(1)); st32(m + A(0) + 4, o->id); return OK;
}
LIB(sys_lwcond_destroy) { LwCond* o = lwconds.find((u32)ld32(m + A(0) + 4)); if (!o) return ESRCH_; { LwQueue* q = o->queue; q->open(); Held h(q); if (o->first) { o->close(); return EBUSY_; } } lwconds.destroy(o); st32(m + A(0) + 4, 0); return OK; }
LIB(sys_lwcond_signal) { LwCond* o; Lw* l; LwQueue* q = lwcond_open(m, A(0), o, l); if (!q) return ESRCH_; Held h(q); if (Waiter* w = o->pop()) lwcond_pass_on(l, q, w); return OK; }
LIB(sys_lwcond_signal_all) { LwCond* o; Lw* l; LwQueue* q = lwcond_open(m, A(0), o, l); if (!q) return ESRCH_; Held h(q); while (Waiter* w = o->pop()) lwcond_pass_on(l, q, w); return OK; }
LIB(sys_lwcond_wait) {
    Thread& t = self(c); LwCond* o; Lw* l; LwQueue* q = lwcond_open(m, A(0), o, l); if (!q) return ESRCH_; Held h(q); if (l->owner != be(t.id)) return EPERM_; u32 depth = l->depth, id = o->id; u64 end = deadline(A64(1)), r = OK; bool late = false; Waiter& w = t.wait;
    w.thread = &t; w.done = false; w.result = 0; w.mode = 1; o->push(w); l->depth = 0; if (!lw_leave_free(l, t.id)) lw_pass_on(l, q); t.on = id; t.doing = "light condition variable";
    while (!w.done) {
        if (end && micros() >= end) { end = 0; if (w.mode) { late = true; o->remove(w); lwcond_pass_on(l, q, &w); if (w.done) break; } }
        SleepConditionVariableSRW(&w.cv, &q->lock, millis_until(end), 0);
    }
    t.doing = nullptr; if (w.result == RETRY) r = lw_queue_up(l, q, t, 0); if (r) return r; l->depth = depth; return late ? ETIMEDOUT_ : OK;
}
}
