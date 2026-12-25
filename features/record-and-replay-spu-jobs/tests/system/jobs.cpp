// The net under the physics library's job queue (sync.cpp: job_left_behind). A thread that waits for a job goes round once more when no SPU task is left and a job lies there, and only then.
// First every state by hand, then a small model of the library with the gap that made the game stand still: without the net its main thread waits for ever as soon as all tasks are in the gap.
#include "test.h"
#include "places.h"
struct Library {                                                      // the parts of the library's data that matter, in guest memory
    static constexpr u32 TASKS = 19, KINDS = 21, PPU = 19, AT_MOST = 5, FREE = 0x16000000;
    u32 queue = mem(1700), shared = mem(0x750), event = 0, port = 0, semaphore = mem(16), word = mem(16);
    explicit Library(Ppu& c) {
        u32 a = attr(1, 1), id = mem(16); CHECK(!S(128, id, a, 0, 32)); event = rd(id); CHECK(!S(134, id, 1, 0)); port = rd(id); CHECK(!S(136, port, event));
        st32(g + queue + 48, shared); st32(g + queue + 100, TASKS); st32(g + queue + 104, KINDS); st32(g + queue + 120, 1); st32(g + queue + 240, KINDS); st32(g + queue + 148 + 4 * PPU, semaphore);
        st32(g + semaphore + 4, word); st32(g + semaphore + 8, port); st32(g + semaphore + 12, event); st32(g + word, FREE);
    }
    u32 jobs(u32 kind) const { return shared + 1024 + 20 * kind + 16; }
    u32 waiting(u32 kind) const { return shared + 976 + 2 * kind; }
    u32 counter(u32 kind) const { return shared + 64 + 48 * kind + 32; }
    bool try_lock(Ppu& c) { u32 v = reserve32(c, g, queue); return v >> 16 == (v & 0xFFFF) && store_conditional(c, g, queue, (v & 0xFFFF0000) | (v + 1 & 0xFFFF), 4); }
    void lock(Ppu& c) { while (!try_lock(c)) SwitchToThread(); }
    void unlock(Ppu& c) { u32 v; do v = reserve32(c, g, queue); while (!store_conditional(c, g, queue, v + 0x10000, 4)); }
    void release(Ppu& c) { u32 v, wake; do { v = reserve32(c, g, word); wake = v >> 16 & 0x7F ? 1 : 0; } while (!store_conditional(c, g, word, v + 1 - (wake << 16), 4)); if (wake) CHECK(!S(138, port, 7, 8, 9)); }                    // A40EC0
    void acquire(Ppu& c, u32 from) {                                  // A40F80
        for (;;) {
            u32 v = reserve32(c, g, word); if (v & 0xFFFF) { if (store_conditional(c, g, word, v - 1, 4)) return; continue; }
            if (!store_conditional(c, g, word, v + 0x10000, 4)) continue; c.r[31] = semaphore; c.r[22] = queue; c.lr = from; CHECK(!S(130, event, 0, 0));
        }
    }
};
#define SITE AT(0xA3D4C0)
static void states(Ppu& c) {
    Library x(c); std::atomic<int> back{ 0 }; u64 got[4]{}, result = 0; u32 tid = 0; Thread* who = nullptr; const u32 waiting = x.waiting(x.PPU);
    auto within = [&](u32 ms) { u64 t = micros(); while (!back && micros() - t < ms * 1000ull) Sleep(1); return back != 0; };
    auto state = [&](u32 tasks, u32 wait, u32 word, u32 for_tasks, u32 for_ppu, u32 lock = 0x00330033) { st32(g + x.shared + 52, tasks); st16(g + waiting, wait); st32(g + x.word, word); st32(g + x.jobs(3), for_tasks); st32(g + x.jobs(x.PPU), for_ppu); st32(g + x.queue, lock); };
    auto begin = [&](u32 lr = SITE, u64 timeout = 0, u32 semaphore = 0) {
        back = 0; memset(got, 0xEE, sizeof got); Thread* t = thread_create("waits", 0, 0, 1000, 0x4000, true, [&, lr, timeout, semaphore](Thread& y) { Ppu& c = y.cpu; c.r[22] = x.queue; c.r[31] = semaphore ? semaphore : x.semaphore; c.lr = lr; result = S(130, x.event, 0, timeout); for (int i = 0; i < 4; i++) got[i] = c.r[4 + i]; back = 1; });
        tid = t->id; who = t; thread_start(t); while (!t->wait.thread && !back) Sleep(1);                                                       // now it has gone to sleep once
    };
    auto end = [&] { CHECK(!S(44, tid, 0)); };
    auto waits_on = [&](u32 word) { CHECK(!within(30)); CHECK(rd(x.word) == word); };                                      // nothing happens
    auto woken = [&] { u32 was = ld16(g + waiting); if (was) st16(g + waiting, was - 1); x.release(c); CHECK(within(2000)); CHECK(!result && got[1] == 7 && got[2] == 8 && got[3] == 9); end(); };      // the ordinary way
    auto saved = [&] { CHECK(within(2000)); CHECK(!result); for (u64 v : got) CHECK(!v); end(); };                         // by the net
    // left behind: from each of the four places, and when the lock's numbers run over
    for (u32 lr : { AT(0xA3AC50), AT(0xA3BD44), AT(0xA3D4C0), AT(0xA400C8) }) for (u32 lock : { 0x00330033u, 0xFFFFFFFFu }) {
        state(0, 1, 0x16010000, 1, 0, lock); begin(lr); saved(); CHECK(rd(x.word) == 0x16000001); CHECK(!ld16(g + waiting)); CHECK(rd(x.jobs(3)) == 1); CHECK(rd(x.queue) == ((lock & 0xFFFF0000) + 0x10000 | (lock + 1 & 0xFFFF)));       // the lock taken once, given back once
    }
    for (u32 kind : { 0u, x.TASKS - 1 }) { state(0, 1, 0x16010000, 0, 0); st32(g + x.jobs(kind), 1); begin(); saved(); CHECK(rd(x.word) == 0x16000001); st32(g + x.jobs(kind), 0); }
    state(0, 3, 0x16030002, 1, 0); begin(); saved(); CHECK(rd(x.word) == 0x16020003); CHECK(ld16(g + waiting) == 2);               // one of several
    // it becomes so while the thread waits: the last task leaves
    state(1, 1, 0x16010000, 1, 0); begin(); waits_on(0x16010000); CHECK(ld16(g + waiting) == 1); CHECK(rd(x.queue) == 0x00330033); st32(g + x.shared + 52, 0); saved(); CHECK(rd(x.word) == 0x16000001);
    // everything else is an ordinary wait: a task is left; no job; a job only for PPU threads; tasks are not started when needed; another caller; a semaphore the queue does not know
    state(5, 1, 0x16010000, 1, 0); begin(); waits_on(0x16010000); woken();
    state(0, 1, 0x16010000, 0, 0); begin(); waits_on(0x16010000); woken();
    state(0, 1, 0x16010000, 0, 1); begin(); waits_on(0x16010000); woken();
    st32(g + x.queue + 120, 0); state(0, 1, 0x16010000, 1, 0); begin(); waits_on(0x16010000); woken(); st32(g + x.queue + 120, 1);
    state(0, 1, 0x16010000, 1, 0); begin(SITE + 4); waits_on(0x16010000); woken();
    u32 other = mem(16), word2 = mem(16); memcpy(g + other, g + x.semaphore, 16); state(0, 1, 0x16010000, 1, 0); st16(g + x.waiting(x.KINDS), 1); begin(SITE, 0, other); waits_on(0x16010000); CHECK(ld16(g + x.waiting(x.KINDS)) == 1); woken(); st16(g + x.waiting(x.KINDS), 0);
    // the second kind of PPU threads: only its own semaphore and its own number change
    st32(g + other + 4, word2); st32(g + x.queue + 148 + 4 * 20, other); st32(g + word2, 0x16010000); st16(g + x.waiting(20), 1); state(0, 1, 0x16010000, 1, 0); begin(SITE, 0, other); saved(); CHECK(rd(word2) == 0x16000001 && !ld16(g + x.waiting(20))); CHECK(rd(x.word) == 0x16010000 && ld16(g + waiting) == 1); st32(g + x.queue + 148 + 4 * 20, 0);
    // somebody else is releasing it already: off the list, or the semaphore counted, the event still on its way
    state(0, 0, 0x16010000, 1, 0); begin(); waits_on(0x16010000); woken();
    state(0, 1, 0x16000001, 1, 0); begin(); waits_on(0x16000001); CHECK(ld16(g + waiting) == 1); CHECK(!S(138, x.port, 7, 8, 9)); CHECK(within(2000)); CHECK(got[1] == 7); end(); CHECK(rd(x.word) == 0x16000001);
    // somebody has the lock: nothing is touched until it is free. And whoever has it may send the event before he opens it: the thread must not wait for the lock with the event queue in its hands
    state(0, 1, 0x16010000, 1, 0, 0x00330034); begin(); waits_on(0x16010000); CHECK(ld16(g + waiting) == 1); CHECK(rd(x.queue) == 0x00330034); st32(g + x.queue, 0x00340034); saved(); CHECK(rd(x.queue) == 0x00350035);
    state(0, 1, 0x16010000, 1, 0, 0x00330034); begin(); waits_on(0x16010000); woken(); CHECK(rd(x.queue) == 0x00330034);
    // What changes between its look and its lock. An odd version number of a line holds the thread at the next access with a reservation: first just before it takes the lock
    auto *at_lock = (volatile LONG*)&line_version(x.queue), *at_word = (volatile LONG*)&line_version(x.word); auto looks = [&] { while (who->doing) Sleep(1); Sleep(10); };
    state(0, 1, 0x16010000, 1, 0); InterlockedIncrement(at_lock); begin(); looks(); st32(g + x.shared + 52, 1); InterlockedIncrement(at_lock); waits_on(0x16010000); CHECK(rd(x.queue) == 0x00340034); CHECK(ld16(g + waiting) == 1); woken();      // a task was started: the look under the lock counts, and the lock is given back
    state(0, 1, 0x16010000, 1, 0); InterlockedIncrement(at_lock); begin(); looks(); st16(g + waiting, 0); Thread* s = thread_create("sends", 0, 0, 1000, 0x4000, true, [&](Thread& y) { x.release(y.cpu); }); u32 sid = s->id; thread_start(s); while (rd(x.word) != 0x16000001) Sleep(1); Sleep(20); InterlockedIncrement(at_lock);     // the semaphore is counted, now it stands at the event queue's lock
    CHECK(within(2000)); CHECK(!result && got[1] == 7 && got[2] == 8 && got[3] == 9); end(); CHECK(!S(44, sid, 0)); CHECK(rd(x.word) == 0x16000001);                                                                                                      // an event sent while it looks arrives
    state(0, 1, 0x16010000, 1, 0); InterlockedIncrement(at_word); begin(); for (int i = 0; i < 2000 && rd(x.queue) == 0x00330033; i++) Sleep(1); CHECK(rd(x.queue) == 0x00330034); u32 v; do v = reserve32(c, g, x.queue); while (!store_conditional(c, g, x.queue, v + 1, 4));
    InterlockedIncrement(at_word); saved(); CHECK(rd(x.queue) == 0x00340035); CHECK(rd(x.word) == 0x16000001 && !ld16(g + waiting));                                                                                                             // all is changed under the lock, and a number taken meanwhile is the next to be served
    // a wait with a limit ends as it always did
    state(0, 1, 0x16010000, 1, 0); begin(SITE, 9000); CHECK(within(2000)); end(); CHECK(result == ETIMEDOUT_); CHECK(rd(x.word) == 0x16010000 && ld16(g + waiting) == 1);
}
// The library in small. Tasks take jobs, look six times 25 us apart, open the lock and sign off later (the gap); main adds a job when they are about to give up, starts a task if it sees too few, and waits.
// Every tenth round all tasks stay in the gap until main has added its job, so that it surely happens (the task that took the job before says so, it has to pass the gap itself); in the others it happens or not.
static void gap(Ppu& c) {
    static constexpr int ROUNDS = 600; Library x(c); std::atomic<int> starts{ 0 }, done{ 0 }, leaving{ 0 }; std::atomic<bool> over{ false }, stay{ false }; std::vector<u32> id; u64 seed = 1; int sure = 0, saved = 0;
    const u32 at_work = x.shared + 52, counter = x.counter(0), idle = counter - 16, jobs = x.jobs(0), waiting = x.waiting(x.PPU); auto add = [](u32 a, int n) { st32(g + a, rd(a) + n); };
    auto rest = [](u64 us) { u64 t = micros(); while (micros() - t < us) _mm_pause(); }; auto next = [](u64& s) { return (s = s * 6364136223846793005ull + 1442695040888963407ull) >> 57; };       // 0 to 127
    auto task = [&](Ppu& c, u64& seed) {
        for (int tries = 0;;) {
            x.lock(c); if (rd(jobs)) { add(jobs, -1); if (++done % 10 == 9) stay = true; if (tries) add(idle, -1); tries = 0; if (u32 w = ld16(g + waiting)) { st16(g + waiting, w - 1); x.release(c); } x.unlock(c); continue; }
            if (++tries == 1) add(idle, 1); bool gives_up = tries > 5; if (gives_up) { add(idle, -1); leaving++; } x.unlock(c); if (gives_up) break; rest(25);
        }
        u64 n = next(seed); rest(n < 8 ? 200 : n >> 5); while (stay) SwitchToThread(); x.lock(c); add(at_work, -1); leaving--; x.unlock(c);                                  // the gap: a few microseconds, sometimes the thread loses its processor
    };
    for (int i = 0; i < 5; i++) { Thread* t = thread_create("task", 0, 0, 1000, 0x4000, true, [&, i](Thread& y) { u64 seed = i + 11; while (!over || starts > 0) { int n = starts; if (n > 0 && starts.compare_exchange_strong(n, n - 1)) task(y.cpu, seed); else SwitchToThread(); } }); id.push_back(t->id); thread_start(t); }
    for (int r = 0; r < ROUNDS; r++) {
        for (;;) { x.lock(c); if (!stay || leaving == (int)rd(at_work)) break; x.unlock(c); SwitchToThread(); }
        if (stay && leaving) { sure++; st32(g + counter, 0); } add(jobs, 1);
        for (;;) {                                                    // A3CD88
            u32 n = rd(at_work); if (n < x.AT_MOST) { add(counter, 1); if (rd(jobs) && !rd(idle) && rd(counter) > n) { add(at_work, 1); st32(g + counter, 0); starts++; } }
            if (done > r) break; st16(g + waiting, ld16(g + waiting) + 1); stay = false; x.unlock(c); x.acquire(c, SITE); saved += done <= r; x.lock(c);
        }
        x.unlock(c); rest(100 + next(seed));
    }
    stay = false; over = true; for (u32 t : id) CHECK(!S(44, t, 0)); c.lr = 0; printf("  %d times a job lay there and no task was left, %d of them made sure\n", saved, sure); CHECK(sure == ROUNDS / 10 && saved >= sure);
    CHECK(done == ROUNDS); CHECK(!rd(jobs) && !rd(at_work) && !rd(idle) && !ld16(g + waiting)); CHECK(rd(x.word) == x.FREE); u32 v = rd(x.queue); CHECK(v >> 16 == (v & 0xFFFF));
}
// The same for the game without its update (1.00): the places are those of the other column of places.h, written out here once more, and a wait at the places of 1.06 is an ordinary one
static void first(Ppu& c) {
    const PlaceNow was = place_now; CHECK(AT(0xA3AC50) == 0xA3AC50 && AT(0xA400C8) == 0xA400C8); for (u32 i = 0; i < kPlaceCount; i++) place_now.at[i] = kPlaces[i].at[0];
    CHECK(AT(0xA3AC50) == 0xA274E0 && AT(0xA3BD44) == 0xA285D4 && AT(0xA3D4C0) == 0xA29D50 && AT(0xA400C8) == 0xA2C958); states(c); gap(c);
    for (u32 lr : { 0xA3AC50u, 0xA3BD44u, 0xA3D4C0u, 0xA400C8u }) {
        Library x(c); u64 result = 0; std::atomic<int> back{ 0 }; st32(g + x.shared + 52, 0); st16(g + x.waiting(x.PPU), 1); st32(g + x.word, 0x16010000); st32(g + x.jobs(3), 1); st32(g + x.queue, 0x00330033);
        Thread* t = thread_create("waits", 0, 0, 1000, 0x4000, true, [&](Thread& y) { Ppu& c = y.cpu; c.r[22] = x.queue; c.r[31] = x.semaphore; c.lr = lr; result = S(130, x.event, 0, 0); back = 1; }); u32 tid = t->id; thread_start(t);
        for (int i = 0; i < 30; i++) Sleep(1); CHECK(!back); CHECK(rd(x.word) == 0x16010000 && ld16(g + x.waiting(x.PPU)) == 1 && rd(x.queue) == 0x00330033); st16(g + x.waiting(x.PPU), 0); x.release(c); CHECK(!S(44, tid, 0)); CHECK(!result);
    }
    place_now = was;
}
static Test t1("jobstates", states); static Test t2("jobgap", gap); static Test t3("jobfirst", first);
