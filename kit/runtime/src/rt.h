// Inside the runtime: what its source files share. The console's kernel (lv2) and system libraries are rewritten here as plain functions.
//   SYS(number, name) { ... }   a system call        LIB(name) { ... }   a library function that the game imports
// Both get the calling thread's registers `c` and guest memory `m`; A(i) is argument i as 32 bits, A64(i) all of it; the result goes to r3.
// Anything the game asks for that is not here stops the program with its name: nothing is answered silently.
#pragma once
#include "timeline.h"
#include <tmx/ppu.h>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace tmx { struct SpuProgram; }
namespace tmx::rt {
// lv2 error numbers as they arrive in r3. The file system uses the same ones.
enum Error : u64 {
    OK = 0,
#define E_(name, n) name = 0xFFFFFFFF80010000ull + n
    E_(EAGAIN_, 0x01), E_(EINVAL_, 0x02), E_(ENOSYS_, 0x03), E_(ENOMEM_, 0x04), E_(ESRCH_, 0x05), E_(ENOENT_, 0x06), E_(EDEADLK_, 0x08), E_(EPERM_, 0x09), E_(EBUSY_, 0x0A),
    E_(ETIMEDOUT_, 0x0B), E_(EABORT_, 0x0C), E_(EFAULT_, 0x0D), E_(ESTAT_, 0x0F), E_(EALIGN_, 0x10), E_(EKRESOURCE_, 0x11), E_(EISDIR_, 0x12), E_(ECANCELED_, 0x13), E_(EEXIST_, 0x14),
    E_(EISCONN_, 0x15), E_(ENOTCONN_, 0x16), E_(ENOSPC_, 0x23), E_(EROFS_, 0x26), E_(EACCES_, 0x29), E_(EBADF_, 0x2A), E_(EIO_, 0x2B), E_(EMFILE_, 0x2C), E_(ENOTDIR_, 0x2E), E_(ENOTEMPTY_, 0x36),
#undef E_
};

// ---- memory
extern u8* g;                                                         // guest address 0
struct Region {                                                       // hands out pieces of a range of guest addresses, first fit, cleared to 0
    u32 begin, end, page; SRWLOCK lock = SRWLOCK_INIT; std::map<u32, u32> used;
    u32 take(u32 size, u32 align, bool commit = true);                // 0 = no room
    u32 give(u32 at);                                                 // the size it had, 0 = nothing starts there
    u32 holds(u32 at);                                                // start of the piece that contains the address, or 0
};
extern Region user_memory, mapped_memory, library_memory, stack_memory;
void memory_init();
bool commit(u32 at, u32 size);
bool readable(u32 at, u32 size);
inline char* text(u8* m, u32 at) { return (char*)m + at; }
std::string string_at(u32 at, u32 max = 1024);

// ---- time
u32 time_slow();                                                      // tests (rate.cpp): how many times slower the time of the whole program goes, 1 = real time
u64 micros();                                                         // since the start of the PC
void sleep_micros(u64 us);
double seconds();                                                     // since the start of the program, as in the log
inline u64 deadline(u64 timeout) { u64 now = micros(); return !timeout ? 0 : timeout > ~0ull - now ? ~0ull : now + timeout; }   // 0 = none
inline DWORD millis_until(u64 end) { if (!end) return INFINITE; u64 now = micros(), n = now >= end ? 0 : (end - now - 1) * time_slow() / 1000 + 1; return n > 0x7FFFFFFF ? 0x7FFFFFFF : (DWORD)n; }
void clock_init();

// ---- threads
struct Thread;
struct Waiter { Waiter* next; Thread* thread; bool done; u32 mode; u64 result, data[4]; CONDITION_VARIABLE cv; };
struct Thread {
    Ppu cpu{}; u32 id = 0; char name[32]{}; u32 entry = 0; u64 arg = 0; u32 stack = 0, stack_size = 0, tls = 0; s32 priority = 1000;
    bool joinable = true, finished = false; u64 exit_value = 0; HANDLE host = nullptr; Waiter wait{}; std::function<void(Thread&)> native; Waiter* joiner = nullptr;
    Doing doing{}; volatile u32 on = 0;                               // what it waits for, for the report (timeline.h: and for the live timeline)
    std::map<u32, void*> jumps;
};
inline Thread& self(Ppu& c) { return *(Thread*)c.thread; }
Thread* current();
void tls_layout(u32 image, u32 file_size, u32 memory_size);
u32 tls_create();
Thread* thread_create(const char* name, u32 entry, u64 arg, s32 priority, u32 stack_size, bool joinable, std::function<void(Thread&)> native = {});  // null = no memory
void thread_start(Thread* t);
[[noreturn]] void thread_exit(Thread& t, u64 value);
u64 guest_call(Ppu& c, u32 descriptor, std::initializer_list<u64> args);
std::string guest_stack(const Ppu& c);

// ---- kernel objects. An object's memory stays an object of its kind for ever, so a stale number can be looked up safely: the number is compared under the lock.
struct Object {
    SRWLOCK lock = SRWLOCK_INIT; u32 id = 0; bool by_priority = false; Waiter *first = nullptr; char name[9]{}; u8 generation = 0;
    void open() { AcquireSRWLockExclusive(&lock); }
    void close() { ReleaseSRWLockExclusive(&lock); }
    void push(Waiter& w);
    bool remove(Waiter& w);
    Waiter* pop();
    u64 sleep(Waiter& w, Thread& t, const char* what, u64 timeout) { return sleep_until(w, t, what, deadline(timeout)); }   // lock held; until done or `timeout` microseconds (0 = for ever)
    u64 sleep_until(Waiter& w, Thread& t, const char* what, u64 end);
    void wake(Waiter* w, u64 result = 0) { w->result = result; w->done = true; WakeConditionVariable(&w->cv); }
    u32 waiting() const { u32 n = 0; for (Waiter* w = first; w; w = w->next) n++; return n; }
};
struct Held { Object* o; explicit Held(Object* x) : o(x) {} ~Held() { if (o) o->close(); } Held(const Held&) = delete; };
template <class T, u32 BASE, u32 COUNT = 8192> struct Pool {
    SRWLOCK lock = SRWLOCK_INIT; T* item[COUNT]{}; std::deque<u32> free; u32 made = 0;
    T* create() {                                                     // comes back locked
        AcquireSRWLockExclusive(&lock); u32 k; if (free.size() > 64 || (made == COUNT && !free.empty())) { k = free.front(); free.pop_front(); } else if (made < COUNT) { k = made++; item[k] = new T; } else { ReleaseSRWLockExclusive(&lock); return nullptr; }
        T* o = item[k]; ReleaseSRWLockExclusive(&lock); o->open(); o->id = BASE | k << 8 | ++o->generation; return o;
    }
    T* find(u32 id) {                                                 // comes back locked, null = no such object
        u32 k = (id & 0xFFFFFF) >> 8; if ((id & 0xFF000000) != BASE || k >= COUNT) return nullptr; T* o = *(T* volatile*)&item[k]; if (!o) return nullptr;
        o->open(); if (o->id == id) return o; o->close(); return nullptr;
    }
    void destroy(T* o) { u32 k = (o->id & 0xFFFFFF) >> 8; o->id = 0; o->close(); AcquireSRWLockExclusive(&lock); free.push_back(k); ReleaseSRWLockExclusive(&lock); }
};
u64 event_send(u32 queue, u64 source, u64 d1, u64 d2, u64 d3);        // ESRCH: no such queue, EBUSY: full
u64 event_queue_create(u32* id, u32 size, u64 key, const char* name);
u32 event_queue_by_key(u64 key);

// ---- files
struct Paths { std::string disc = "game/disc", update = "game/update", user = "user"; };  // nothing is ever written to the first two
extern Paths paths; std::vector<std::string> shader_folders();        // where the player's copy lies, for the search for shaders: the disc, the update, and what the player has brought besides ([extra] in game.txt)
u64 host_path(const std::string& guest, bool to_write, std::wstring& out);

// ---- services
using Native = u64(Ppu& c, u8* m);
struct Service { const char* name; Native* f; u32 number; Service* next; Service(const char* n, Native* fn, u32 k); };
u32 native_descriptor(Native* f);                                     // makes a function of the runtime callable from the game's code
bool native_code(Ppu& c, u8* m, u32 at);
Native* find_library(const char* name); Native* find_syscall(u32 number); const char* syscall_name(u32 number);
#define SYS(number, name) static ::tmx::u64 sys_##name(::tmx::Ppu&, ::tmx::u8*); static ::tmx::rt::Service service_##number(#name, sys_##name, number); static ::tmx::u64 sys_##name([[maybe_unused]] ::tmx::Ppu& c, [[maybe_unused]] ::tmx::u8* m)
#define LIB(name) static ::tmx::u64 lib_##name(::tmx::Ppu&, ::tmx::u8*); static ::tmx::rt::Service service_lib_##name(#name, lib_##name, ~0u); static ::tmx::u64 lib_##name([[maybe_unused]] ::tmx::Ppu& c, [[maybe_unused]] ::tmx::u8* m)
#define A(i) ((::tmx::u32)c.r[3 + (i)])
#define A64(i) (c.r[3 + (i)])

// ---- the program and Sony's libraries (main.cpp, modules.cpp)
struct Layout { u32 tls_image, tls_file, tls_memory, sdk; };
void load_program(const char* path, Layout* layout);
struct Target { Native* native; Fn* code; u32 toc; const char* name; };   // where a call to an import leads: the runtime or translated code
Target find_target(const char* library, u32 nid, const char* name);
void modules_load(); void modules_start(Ppu& c);
const Target* module_target(u32 k);
Fn* module_code(u32 at);                                              // null = no code of a library there
extern u32 sdk_version;

// ---- SPU threads
extern u32 raw_spus;                                                  // how many raw SPUs the game asked for when it began (system call 169)
extern std::atomic<u32> line_sleepers; void line_changed(u32 ea, u32 size); void line_written(u32 ea); u32 shut_gate(u32 ea); void line_put16(u32 ea, const void* from);   // to be called behind a store that an SPU may wait for, when line_sleepers is not 0
struct Reader { u32 at, came_from, place, shown, put; }; Reader reader_now();      // gcm.cpp: where the reader of the graphics commands really is (addresses of the game's memory; came_from: behind the call it came in by, or 0); as offsets: its place, the one that the game sees, and the end that the game has released
void spu_moved_near(u32 from, u32 to);                                 // the log, before a stop: the last transfers of the SPUs that touched this memory (spu_threads.cpp)
void lines_looked_at();                                                // the same when nobody says where the stores went: every sleeping SPU's line is compared
const char* spu_name(); std::string spu_load(); std::string spu_handover(); void report_spus(FILE* f); bool spu_keep(const void* store, const void* registers, const char* path);   // spu_keep: local store and registers to a file
u32 spu_place(const struct tmx::SpuProgram& p);                                   // where it lies in the version of the game that runs (GameFunctions::spu_place)

// ---- reports
void log(const char* format, ...);                                    // a line with time and thread
[[noreturn]] void stop(const char* format, ...);                      // says why, where every thread is, and ends the program with 3
[[noreturn]] void finish(int code, const char* why); extern void (*last_words)(), (*effects_words)();   // last_words: lines for the end of the log; must not wait for a lock
extern std::atomic<bool> tell_player;                                  // stop() also shows a message box
extern bool trace;                                                    // TMX_TRACE=1: every call, not only the first of each kind
}
