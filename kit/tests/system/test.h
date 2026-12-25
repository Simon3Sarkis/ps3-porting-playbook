// What the parts of the system test share.
#pragma once
#include "rt.h"
#include <algorithm>
#include <array>
// A path in the tests' own folder (TMX_TEST_OUT). shell: with backslashes, for cmd
inline std::string place(const std::string& name, bool shell = false) { const char* o = getenv("TMX_TEST_OUT"); std::string r = std::string(o && *o ? o : "build/tests/system") + "/" + name; if (shell) { for (char& c : r) if (c == '/') c = '\\'; if (r.find(' ') != r.npos) { printf("TMX_TEST_OUT must not contain spaces\n"); exit(2); } } return r; }
using namespace tmx; using namespace tmx::rt;
extern std::atomic<int> bad; extern const char* running;
#define CHECK(x) do { if (!(x)) { if (bad++ < 20) printf("  WRONG in %s, %s line %d: %s\n", running, __FILE__, __LINE__, #x); } } while (0)
static u64 run(Ppu& c, Native* f, std::initializer_list<u64> a) { if (!f) stop("a function under test is missing"); int i = 3; for (u64 x : a) c.r[i++] = x; return f(c, g); }
#define S(n, ...) ([&] { static Native* f_ = find_syscall(n); return run(c, f_, { __VA_ARGS__ }); }())
#define L(n, ...) ([&] { static Native* f_ = find_library(#n); return run(c, f_, { __VA_ARGS__ }); }())
static u32 mem(u32 n) { return library_memory.take(n, 128); }
static u32 rd(u32 a) { return (u32)ld32(g + a); }
static u32 str(const char* s) { u32 a = mem((u32)strlen(s) + 1); strcpy(text(g, a), s); return a; }
static void go(Ppu& c, int n, std::function<void(Ppu&, int)> f, s32 priority = 1000) { std::vector<u32> id; std::vector<Thread*> t; for (int i = 0; i < n; i++) { t.push_back(thread_create("t", 0, 0, priority, 0x4000, true, [f, i](Thread& x) { f(x.cpu, i); })); if (!t.back()) stop("no thread"); id.push_back(t.back()->id); } for (auto* x : t) thread_start(x); for (u32 x : id) CHECK(!S(44, x, 0)); }
static u32 attr(u32 protocol, u32 recursive) { u32 a = mem(64); st32(g + a, protocol); st32(g + a + 4, recursive); return a; }

// A test file is any tests/system/*.cpp: static void my_test(Ppu& c) { ... CHECK(...) ... }  static Test t1("myname", my_test);
struct Test { const char* name; void (*f)(Ppu&); Test* next = nullptr; Test(const char* n, void (*fn)(Ppu&)); };
