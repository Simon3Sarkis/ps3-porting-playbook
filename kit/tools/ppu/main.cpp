// PPU translator: a decrypted PS3 executable -> C++ that runs on runtime/include/tmx/ppu.h.
//   ppu EBOOT.elf OUTDIR              everything
//   ppu --words WORDS.txt OUT.cpp     test mode: one function per instruction word (hex, one per line)
//   ppu --elf TEST.elf STARTS.txt OUTDIR   test mode: any PPC64 ELF, functions start at the given addresses
//   ppu --census EBOOT.elf OUT.txt    every distinct reachable instruction word and how often it occurs
//   --module NAME BASE                the tables get names of their own (namespace tmx::NAME), its imports numbers from BASE on
//   --program NAME                    one more program of the same game: its functions and tables get the name space tmx::NAME, so that both can be linked into one port; its imports count from 0 like those of the first
//   --hooks FILE                      functions that the runtime may take over (the game's hooks.txt); without it there are none
//   --patches FILE                    changes that an option turns on while the game runs (the game's patches.txt)
//   --careful-waits                   loops that wait through a function which only reads, or does nothing, are protected too (game.txt: careful_waits)
//   --marks FILE                      test: counts how often the given addresses run
//   --jobs N                          threads (default: all); the output does not depend on it
#include "ppu.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdarg>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <thread>
namespace fs = std::filesystem;

void die(const char* f, ...) { va_list v; va_start(v, f); fputs("ppu: ", stderr); vfprintf(stderr, f, v); fputc('\n', stderr); va_end(v); exit(1); }
unsigned g_jobs = std::max(1u, std::thread::hardware_concurrency());
void parallel(size_t n, const std::function<void(size_t)>& f) {
    std::atomic<size_t> next{ 0 }; std::vector<std::thread> t; size_t grain = std::max<size_t>(1, n / (g_jobs * 16));
    auto run = [&] { for (size_t a; (a = next.fetch_add(grain)) < n;) for (size_t i = a; i < std::min(n, a + grain); i++) f(i); };
    for (unsigned k = 1; k < g_jobs; k++) t.emplace_back(run);
    run(); for (auto& x : t) x.join();
}
static void write(const fs::path& p, const std::string& s) { // unchanged files keep their time, so nothing is compiled twice
    if (std::ifstream i(p, std::ios::binary); i && std::string(std::istreambuf_iterator<char>(i), {}) == s) return;
    std::ofstream o(p, std::ios::binary); o << s; if (!o.flush()) die("cannot write %s", p.string().c_str());
}
static std::vector<u32> read_hex(const char* path) {
    std::ifstream i(path); if (!i) die("cannot open %s", path);
    std::vector<u32> v; for (std::string l; std::getline(i, l);) if (!l.empty()) v.push_back((u32)strtoul(l.c_str(), nullptr, 16));
    return v;
}

// ADDRESS OLD NEW GROUP ; why      hexadecimal; NEW may be `first` (the runtime's code_hook runs before the instruction) or `instead`, or a rule for a register after the instruction, k = time
// of this picture / (1/30 s), at most 1:   *f1  a step per picture: times k     ^f1  a factor per picture: to the power of k     ~f1  a share per picture: 1 - (1 - x)^k   (v1: all four numbers of a vector)
//   tick  a count or a call (bl, bctrl) per picture: runs only in pictures in which a new 1/30 s begins
//   turn  a comparison (cmpwi, cmpw, cmplwi, cmplw) that asks the picture counter 'is it this one's turn?', together with #r at the load of the counter: equal only in pictures in which a new 1/30 s begins
//   hit   a call that gives damage or a push to who is in r3, as long as something touches: at once when a touch begins, then once per 1/30 s; all calls of one picture for the same place and r3 count as one. For events that can be shorter than 1/30 s, which `tick` would miss
//   step  a call of a smoothing helper of the game that takes value, target, f3 = share per picture, f4 = least step per picture
//   /r6  a number of pictures to wait, more than 1: divided by k     #r3  the picture counter: replaced by the number of 1/30 s
//   device  this load or store of a word (lwz, stw) reaches a register of a raw SPU, not memory: the runtime does it (device_load, device_store)
//   =NAME after the group, and lines `ADDRESS hook =NAME`: the file for another version (patches_100.txt). NAME is the place in 1.06, which is what the runtime calls it
static void read_patches(Program& p, const char* path) {
    bool named = false; std::ifstream i(path); if (!i) die("cannot open %s", path);
    for (std::string l; std::getline(i, l);) { l = l.substr(0, l.find(';')); u32 a, old; char n[32], g[32]; if (int e = -1; sscanf(l.c_str(), "%x hook =%x%n", &a, &old, &e) == 2 && e > 0) { if (!named) p.hooks.clear(); named = true; p.hooks.insert(a); continue; } u32 name = 0; int k = sscanf(l.c_str(), "%x %x %31s %31s =%x", &a, &old, n, g, &name); if (k <= 0) continue; if (k == 4 && !named) name = a, k++; if (k != 5) die("%s: %s", path, l.c_str());
        if (p.im.w(a) != old) die("%s: at %08X stands %08X, not %08X", path, a, p.im.w(a), old); int kind = !strcmp(n, "first") ? 1 : !strcmp(n, "instead") ? 2 : !strcmp(n, "tick") ? 4 : !strcmp(n, "step") ? 5 : !strcmp(n, "device") ? 6 : !strcmp(n, "turn") ? 7 : !strcmp(n, "hit") ? 8 : strchr("*^~/#", n[0]) ? 3 : 0; u32 reg = kind == 3 ? (u32)atoi(n + 2) : 0; if (kind == 3 && (reg > 31 || !n[2] || !strchr(strchr("/#", n[0]) ? "r" : "fv", n[1]))) die("%s: %08X: %s", path, a, n); u32 w = kind ? old : (u32)strtoul(n, nullptr, 16);
        if (kind == 7 && (old >> 26) != 10 && (old >> 26) != 11 && (old & 0xFC0007BF) != 0x7C000000) die("%s: %08X: %08X is no comparison of whole numbers (cmpwi, cmpw, cmplwi, cmplw), and `turn` knows only these", path, a, old);
        if (kind == 6 && (old >> 26) != 32 && (old >> 26) != 36) die("%s: %08X: %08X is no plain load or store of a word (lwz, stw), and `device` knows only these", path, a, old);
        if (kind != 1 && !(kind >= 4 && (old >> 26) == 18 && (old & 3) == 1) && !((kind == 4 || kind == 8) && (old & 0xFFE007FF) == 0x4E800421) && (is_jump(old) || is_jump(w))) die("%s: %08X: jumps cannot be replaced", path, a); if (!p.patches.emplace(a, Patch{ old, w, g, kind, n[0], n[1], reg, name }).second) die("%s: %08X twice", path, a); }
}
// ADDRESS ; why      one function of the game per line, hexadecimal. Each asks the code table first whether somebody else is to be called: a load and a comparison per call, nothing else changes.
// The list may be empty. An address at which no function starts would do nothing, so it ends the translation, with its line.
static void read_hooks(Program& p, const char* path) {
    std::ifstream i(path); if (!i) die("cannot open %s", path); u32 line = 0;
    for (std::string l; std::getline(i, l);) {
        line++; std::string all = l; while (!all.empty() && (u8)all.back() <= ' ') all.pop_back();
        l = l.substr(0, l.find(';')); size_t b = l.find_first_not_of(" \t\r"); if (b == std::string::npos) continue; l = l.substr(b, l.find_last_not_of(" \t\r") + 1 - b);
        if (l.size() > 8 || l.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos) die("%s, line %u: not an address: %s", path, line, all.c_str());
        u32 a = (u32)strtoul(l.c_str(), nullptr, 16);
        if (p.stubs.count(a)) die("%s, line %u: %08X is a function of a system library, not of the game: %s", path, line, a, all.c_str());
        if (!p.starts.count(a)) die("%s, line %u: no function starts at %08X: %s", path, line, a, all.c_str());
        if (!p.hooks.insert(a).second) die("%s, line %u: %08X stands there twice: %s", path, line, a, all.c_str());
    }
}
static int words(const char* in, const char* out) {
    Program p; std::vector<u32> w = read_hex(in); p.im.text = 0x10000; p.im.text_end = 0x20000;
    Emitter e(p); Function f; f.start = f.end = 0; e.fn = &f; e.at = 0x10000;
    std::string s = "// Generated by ppu --words\n#include <tmx/ppu.h>\nusing namespace tmx;\n", t; int bad = 0;
    for (size_t i = 0; i < w.size(); i++) {
        std::string c = is_jump(w[i]) ? "" : e.one(w[i]);
        if (c.empty()) { fprintf(stderr, "unsupported %08X\n", w[i]); bad++; c = ";"; }
        s += fmt("static TM_FUNC(w%zu) { ", i) + c + " }\n"; t += fmt("{0x%08X, w%zu},\n", w[i], i);
    }
    write(out, s + "struct Word { u32 word; Fn* f; };\nextern const Word kWords[] = {\n" + t + "};\n" + fmt("extern const u32 kWordCount = %zu;\n", w.size()));
    return bad ? 1 : 0;
}

int main(int argc, char** argv) {
    std::vector<const char*> a; std::string module; u32 base = 0; bool second = false, careful = false, keep_scratch = getenv("TMX_SCRATCH") && *getenv("TMX_SCRATCH") == '1'; const char *patches = nullptr, *marks = nullptr, *hooks = nullptr;
    for (int i = 1; i < argc; i++) if (!strcmp(argv[i], "--jobs") && i + 1 < argc) g_jobs = std::max(1, atoi(argv[++i])); else if (!strcmp(argv[i], "--module") && i + 2 < argc) { module = argv[++i]; base = (u32)atoi(argv[++i]); second = false; } else if (!strcmp(argv[i], "--program") && i + 1 < argc) { module = argv[++i]; base = 0; second = true; } else if (!strcmp(argv[i], "--patches") && i + 1 < argc) patches = argv[++i]; else if (!strcmp(argv[i], "--hooks") && i + 1 < argc) hooks = argv[++i]; else if (!strcmp(argv[i], "--marks") && i + 1 < argc) marks = argv[++i]; else if (!strcmp(argv[i], "--careful-waits")) careful = true; else a.push_back(argv[i]);
    if (a.size() == 3 && !strcmp(a[0], "--words")) return words(a[1], a[2]);
    if (a.size() == 3 && !strcmp(a[0], "--census")) {
        Program p; p.im.load(a[1]); find_code(p, {}); std::map<u32, u32> n; std::string s;
        for (auto& f : p.functions) for (u32 x : f.code) n[p.im.w(x)]++;
        for (auto& [w, k] : n) s += fmt("%08X %u\n", w, k);
        write(a[2], s); printf("%zu distinct words\n", n.size()); return 0;
    }
    bool test = a.size() == 4 && !strcmp(a[0], "--elf");
    if (!test && a.size() != 2) { fputs("usage: ppu EBOOT.elf OUTDIR [--program NAME] [--hooks FILE] [--patches FILE] [--jobs N] | --words WORDS.txt OUT.cpp | --elf TEST.elf STARTS.txt OUTDIR\n", stderr); return 2; }
    if (hooks && !module.empty() && !second) die("--hooks is for the program, not for a library: the code table that they ask is the program's");
    auto t0 = std::chrono::steady_clock::now();
    Program p; p.im.load(test ? a[1] : a[0]); fs::path out = test ? a[3] : a[1]; std::set<u32> extra;
    if (test) for (u32 x : read_hex(a[2])) extra.insert(x);
    find_code(p, extra); if (hooks) read_hooks(p, hooks); if (patches) read_patches(p, patches); if (marks) for (u32 x : read_hex(marks)) p.marks.emplace(x, (u32)p.marks.size());
    for (auto& [at, k] : p.patches) { bool there = false; for (auto& f : p.functions) if (at >= f.start && at < f.end) there |= std::binary_search(f.code.begin(), f.code.end(), at); if (!there) die("patch at %08X: no code is there", at); }
    p.careful_waits = careful; const size_t through = find_waits(p); Scratch scratch; if (keep_scratch) { scratch.find(p); printf("scratch registers: %zu of %zu functions keep them; %zu read some at their beginning, %zu give some back; through a pointer %X, %X; %zu rounds; %zu never come back\n", scratch.locals, p.functions.size(), scratch.with_li, scratch.with_ret, scratch.any_li, scratch.any_ret, scratch.rounds, scratch.never); }

    const std::string open = second ? "namespace tmx::" + module + " {\n" : "", close = second ? "}\n" : "";      // around the functions
    std::vector<std::pair<size_t, size_t>> files; size_t total = 0, biggest = 0;
    for (size_t i = 0, b = 0, n = 0; i < p.functions.size(); i++) {
        size_t k = p.functions[i].code.size(); n += k; total += k; biggest = std::max(biggest, k);
        if (n > 8000 || i + 1 == p.functions.size()) { files.push_back({ b, i + 1 }); b = i + 1; n = 0; }
    }
    fs::create_directories(out);
    std::set<std::string> old; for (auto& f : fs::directory_iterator(out)) if (auto n = f.path().filename().string(); n.rfind("ppu_", 0) == 0) old.insert(n);
    std::map<u32, u32> unsupported; std::mutex lock;
    parallel(files.size(), [&](size_t k) {
        Emitter e(p); if (keep_scratch) e.scratch = &scratch; std::string s = "#include \"ppu_all.h\"\n\n" + open;
        for (size_t i = files[k].first; i < files[k].second; i++) e.function(s, p.functions[i]);
        write(out / fmt("ppu_%04zu.cpp", k), s + close);
        std::lock_guard g(lock); unsupported.insert(e.unsupported.begin(), e.unsupported.end());
    });
    std::string h = "// Generated by the PPU translator\n#pragma once\n#include <tmx/ppu.h>\nusing namespace tmx;\n" + open, t = "#include \"ppu_all.h\"\n\n" + open, tab;
    for (u32 s : p.starts) h += fmt("TM_FUNC(f_%08X);\n", s), tab += fmt("{0x%X, f_%08X},\n", s, s);
    for (auto& [stub, i] : p.stubs) t += fmt("TM_FUNC(f_%08X) { tmx::import_call(c, m, %u); } // %s %08X\n", stub, i + base, p.im.imports[i].library.c_str(), p.im.imports[i].nid);
    h += close; t += close;
    t += "\nnamespace tmx {\nstruct CodeEntry { u32 at; Fn* f; }; struct ImportEntry { const char* library; u32 nid, slot; };\n";
    if (!module.empty()) t += "namespace " + module + " {\n";
    t += "extern const CodeEntry kCode[]; extern const u32 kCodeCount, kText, kTextEnd, kEntry; extern const ImportEntry kImports[]; extern const u32 kImportCount;\n";
    t += fmt("const u32 kCodeCount = %zu, kText = 0x%X, kTextEnd = 0x%X, kEntry = 0x%X, kImportCount = %zu;\n", p.starts.size(), p.im.text, p.im.text_end, p.im.entry, p.im.imports.size());
    t += "const CodeEntry kCode[] = {\n" + tab + "};\nconst ImportEntry kImports[] = {\n";
    for (auto& i : p.im.imports) t += fmt("{\"%s\", 0x%08X, 0x%X},\n", i.library.c_str(), i.nid, i.slot);
    t += module.empty() ? "{nullptr, 0, 0} };\n}\n" : "{nullptr, 0, 0} };\n} }\n";
    write(out / "ppu_all.h", h); write(out / "ppu_table.cpp", t);
    for (size_t k = 0; k < files.size(); k++) old.erase(fmt("ppu_%04zu.cpp", k));
    old.erase("ppu_all.h"); old.erase("ppu_table.cpp"); for (auto& n : old) fs::remove(out / n);

    printf("setjmp %08X, longjmp %08X\n", p.set_jump, p.long_jump); size_t targets = 0; for (auto& [at, x] : p.tables) targets += x.targets.size();
    printf("functions %zu (%zu from descriptors, %zu imports), instructions %zu, largest %zu, files %zu\n", p.functions.size(), p.descriptors, p.stubs.size(), total, biggest, files.size());
    printf("jump tables %zu, %zu targets; %zu jumps through a pointer\n", p.tables.size(), targets, p.loose.size());
    for (u32 x : p.loose) printf("  jump through a pointer at %08X\n", x);
    printf("loops that may wait through a function which only reads: %zu%s\n", through, p.careful_waits ? ", protected" : through ? ", NOT protected (careful_waits)" : "");
    printf("unsupported instructions %zu\n", unsupported.size()); int k = 0;
    for (auto& [at, w] : unsupported) if (k++ < 40) printf("  %08X: %08X (op %u, xo %u)\n", at, w, f_op(w), f_xo(w));
    printf("%.1f s\n", std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
}
