// Shared declarations of the PPU translator. See main.cpp.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>
using u8 = uint8_t; using u16 = uint16_t; using u32 = uint32_t; using u64 = uint64_t; using s32 = int32_t; using s64 = int64_t;

[[noreturn]] void die(const char* f, ...);
std::string fmt(const char* f, ...);
void parallel(size_t n, const std::function<void(size_t)>& f);
extern unsigned g_jobs;

struct Import { std::string library; u32 nid, stub, slot; };
struct Image {
    std::vector<u8> d;
    struct Seg { u32 type, flags; u64 off, va, fsz; };
    std::vector<Seg> segs;
    u32 text = 0, text_end = 0, entry = 0, toc = 0;   // entry: descriptor of the entry point
    std::vector<Import> imports;
    void load(const char* path);
    s64 off(u32 va) const;                            // file offset or -1
    u32 w(u32 va) const { s64 o = off(va); if (o < 0) die("no data at %08X", va); return be(o); }
    u32 be(size_t o) const { return (u32)d[o] << 24 | (u32)d[o + 1] << 16 | (u32)d[o + 2] << 8 | d[o + 3]; }
    bool code(u32 a) const { return a >= text && a < text_end && !(a & 3); }
};

struct Table { u32 base = 0; std::vector<u32> targets; };
struct Function {
    u32 start = 0, end = 0;                           // end: where the next function starts
    std::vector<u32> code;                            // reachable instructions, ascending
    std::set<u32> labels;                             // targets of jumps inside
};
struct Patch { u32 old, word; std::string group; int kind; char rule, file; u32 reg, name; };          // kind 0: `word` instead of `old`; 1: call the runtime first; 2: call the runtime instead; 3: change register `reg` after the instruction by the rule `rule`; 4: run it only when a new 1/30 s has begun; 5: a call of the smoothing helper, its share and least step are changed first; 6: a load or store of a word that the runtime does, because a register of the console lies there. name: how the runtime knows the place, its address in 1.06
struct Program {
    Image im;
    std::map<u32, Patch> patches; std::map<u32, u32> marks;   // changes of the game that an option turns on (patches.txt); places that count how often they run (tests)
    std::map<u32, Table> tables;                      // by address of the bctr
    std::vector<u32> loose;                           // bctr without a table: tail call through a pointer
    std::set<u32> starts;
    std::map<u32, u32> stubs;                         // import stub -> index
    std::set<u32> hooks;                              // functions that ask the code table first whether somebody else is to be called (the game's hooks.txt)
    size_t descriptors = 0;
    u32 set_jump = 0, long_jump = 0;                  // the C library's setjmp and longjmp, 0 if there are none
    std::vector<Function> functions;                  // stubs excluded, ascending
    bool careful_waits = false; std::set<u32> only_read, waited_in;               // find_waits: functions that do nothing but read memory; those of them that a waiting loop calls
};
size_t find_waits(Program& p);                        // after find_code and the lists; how many loops wait through a function
void find_code(Program& p, const std::set<u32>& extra);

// Fields of an instruction word
inline u32 f_op(u32 w) { return w >> 26; }
inline u32 f_d(u32 w) { return w >> 21 & 31; }
inline u32 f_a(u32 w) { return w >> 16 & 31; }
inline u32 f_b(u32 w) { return w >> 11 & 31; }
inline u32 f_c(u32 w) { return w >> 6 & 31; }
inline u32 f_xo(u32 w) { return w >> 1 & 1023; }
inline s32 f_imm(u32 w) { return (int16_t)w; }
inline bool is_jump(u32 w) { u32 o = f_op(w); return o == 16 || o == 18 || (o == 19 && (f_xo(w) == 16 || f_xo(w) == 528)); }
inline bool jump_always(u32 w) { return f_op(w) == 18 || (f_d(w) & 20) == 20; }
inline u32 jump_target(u32 at, u32 w) {               // op 16 and 18
    s32 d = f_op(w) == 18 ? (s32)(w << 6) >> 6 & ~3 : (int16_t)(w & 0xFFFC);
    return (w & 2 ? 0 : at) + d;
}

struct Scratch {                                       // scratch.cpp
    struct Info { u32 li = 0, ret = 0; bool local = false; std::vector<u32> live; };      // live: what is read from each instruction on
    std::vector<Info> f; std::map<u32, size_t> index; u32 any_li = 0, any_ret = 0; size_t rounds = 0, locals = 0, with_li = 0, with_ret = 0, never = 0;
    void find(const Program& p); u32 li_of(u32 start) const; std::string out(u32 x) const, in(u32 x) const; std::string rewrite(std::string s, const Program& p, const Info& y, u32 a, u32 w, u32 next) const; void tails(std::string& s, const Info& y) const; void names(std::string& s) const;
};
struct Emitter {
    const Scratch* scratch = nullptr;                 // the option scratch: registers that nobody reads any more stay out of memory
    const Program& p;
    const Function* fn = nullptr;
    u32 at = 0;
    bool keeps_frame = false;                         // the function calls setjmp: its host frame must stay, so no tail calls
    std::map<u32, u32> unsupported;                   // address -> word
    explicit Emitter(const Program& p) : p(p) {}
    void function(std::string& out, const Function& f, const char* linkage = "");
    std::string one(u32 w);                           // "" when the instruction is not supported
private:
    std::string jump(u32 w), go(u32 target), op31(u32 w), op63(u32 w), op59(u32 w), op30(u32 w), op4(u32 w);
};
