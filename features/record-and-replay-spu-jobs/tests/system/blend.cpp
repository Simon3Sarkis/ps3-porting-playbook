// The forgotten job queue (rate.cpp: blend_done): the main thread may use the memory of the picture before last again only when that picture's jobs are done. And the ring of a queue gets room for threads that wait.
#include "test.h"
#include "places.h"
namespace tmx::rt { void rate_set(u32 fps); }
static void blend(Ppu& c, bool to_the_end) {                         // to_the_end: also the queue that stops with an error. The runtime remembers that for good, so only the last one may do it
    Ppu d{}; const u32 queue = 0x1000, port = 0x3000; u8* m = (u8*)VirtualAlloc(nullptr, 0x1800000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE); if (!m) stop("no memory");       // the game's memory in small
     auto counts = [&](u32 done, u32 pushed) { st32(m + port + 16, pushed); st32(m + port, done); }; auto visit = [&] { u64 t = micros(); code_hook(d, m, 0x4EE04C); return (micros() - t) / 1000.; };
    st32(m + AT(0x17DFD44), 0); st32(m + AT(0x17DFD48), 0); st32(m + 16, 9); CHECK(visit() < 20); st32(m + 16, 12); CHECK(visit() < 20); st32(m + 16, 0);                                                                      // before the queue is made
    st32(m + AT(0x17DFD44), queue); st32(m + AT(0x17DFD48), port); counts(0, 0); CHECK(visit() < 20);
    auto late = [&](u32 done, u32 pushed, std::vector<u32> then, int ms) { counts(done, pushed); std::atomic<bool> set{ false }; Thread* t = thread_create("spu", 0, 0, 1000, 0x4000, true, [&](Thread&) { for (u32 x : then) { Sleep(ms); set = x == pushed; st32(m + port, x); } }); u32 id = t->id; thread_start(t); double x = visit(); bool was = set; CHECK(!S(44, id, 0)); CHECK(was); return x; };
    CHECK(late(4, 5, { 5 }, 60) >= 40);
    CHECK(late(5, 8, { 6, 7, 8 }, 40) >= 90);                                                                                                 // nothing may be open: a counter does not tell which jobs are done
    counts(8, 8); CHECK(visit() < 20); CHECK(visit() < 20);
    late(0xFFFFFFFE, 2, { 0xFFFFFFFF, 0, 2 }, 30);                                                                                            // the numbers run over
    counts(2, 3); { double x = visit(); CHECK(x > 700 && x < 5000); } { double x = visit(); CHECK(x < 300); } counts(2, 4); { double x = visit(); CHECK(x < 300); }       // never done: goes on after a second, once, not for every picture
    counts(4, 4); CHECK(visit() < 300); counts(4, 6); { double x = visit(); CHECK(x > 700 && x < 5000); } counts(6, 6); visit();              // a full second again after it has recovered
    if (to_the_end) { counts(6, 9); st32(m + queue + 0xF00, 0x80410A1E); CHECK(visit() < 500); counts(6, 20); CHECK(visit() < 20); st32(m + queue + 0xF00, 0); counts(6, 30); CHECK(visit() < 20); CHECK(visit() < 20); }        // stopped with an error: no waiting any more
    d.r[4] = 0x400; code_hook(d, m, 0x4EE4A4); CHECK(d.r[4] == 0xC00);
    VirtualFree(m, 0, MEM_RELEASE); CHECK(code_state().on[ALWAYS]); rate_set(30); CHECK(code_state().on[ALWAYS] && !code_state().on[FPS]); rate_set(144); CHECK(code_state().on[ALWAYS] && code_state().on[FPS]);
}
// The same for the game without its update (1.00): queue and port lie at 17B0C44 and 17B0C48 there
static void first(Ppu& c) { const PlaceNow was = place_now; for (u32 i = 0; i < kPlaceCount; i++) place_now.at[i] = kPlaces[i].at[0]; CHECK(AT(0x17DFD44) == 0x17B0C44 && AT(0x17DFD48) == 0x17B0C48); blend(c, false); place_now = was; }
static void both(Ppu& c) { static bool once; if (!once) first(c); once = true; blend(c, true); }
static Test t1("blend", both);
