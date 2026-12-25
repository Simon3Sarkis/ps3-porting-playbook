// Sony's own libraries, translated like the game (tools/ppu/link_prx.py put them at fixed addresses). What the game imports from them leads into
// their code; what they import themselves leads to the runtime or to each other.
#include "../../launcher/code/parts.h"
#include "game_file.h"
#include "rt.h"

namespace tmx::rt {
struct Export { u32 nid, descriptor; Fn* f; };
struct Module { const char* name; std::string file; const CodeEntry* code; u32 count, text, end; const ImportEntry* imports; u32 import_count, base, first; std::vector<Fn*> table; std::vector<Export> exports; u32 start = 0; };
static Module module(const Part& p) {                                 // file: where game.txt has the decrypted library, without its ending; .elf and .exports lie beside it
    for (auto& x : game_file().libraries) if (x.name == p.name) return { p.name, x.file.substr(0, x.file.rfind('.')), p.code, p.count, p.text, p.end, p.imports, p.import_count, p.first, 0, {}, {}, 0 }; stop("the translated code has a library %s that game.txt does not know", p.name);
}
static std::vector<Module>& modules() {                               // the parts behind the programs, whichever the game needs
    static std::vector<Module> m = [] { std::vector<Module> v; for (u32 i = program_count(); i < part_count(); i++) { v.push_back(module(part(i))); if (v.back().base < kFirstLibraryImport || (u64)v.back().base + v.back().import_count > kImportNumbers) stop("%s has %u imports, numbered from %u on: there is room for the numbers %u to %u. Another imports_from in game.txt", v.back().name, v.back().import_count, v.back().base, kFirstLibraryImport, kImportNumbers - 1); for (auto& x : v) if (&x != &v.back() && v.back().base < x.base + x.import_count && x.base < v.back().base + v.back().import_count) stop("the imports of %s and %s have the same numbers: imports_from in game.txt", x.name, v.back().name); } return v; }(); return m;
}
Fn* module_code(u32 at) { for (auto& x : modules()) if (at >= x.text && at < x.end && !(at & 3)) return x.table[(at - x.text) / 4]; return nullptr; }
Target module_export(const char* library, u32 nid) { for (auto& x : modules()) for (auto& e : x.exports) if (e.nid == nid) return { nullptr, e.f, (u32)ld32(g + e.descriptor + 4), nullptr }; (void)library; return {}; }
const char* library_name(u32 nid);                                    // names.cpp
Target find_target(const char* library, u32 nid, const char* name) {  // Sony's code first: it is the real thing
    Target t = module_export(library, nid); char number[16]; snprintf(number, sizeof number, "nid_%08X", nid); if (!name || !*name) name = number;   // LIB(nid_XXXXXXXX) writes a function whose name nobody knows
    if (!t.code) t.native = find_library(name); t.name = _strdup(name); return t;
}
static std::vector<Target> targets;
void modules_load() {
    for (auto& x : modules()) {
        x.table.resize((x.end - x.text) / 4); for (u32 i = 0; i < x.count; i++) x.table[(x.code[i].at - x.text) / 4] = x.code[i].f; const std::string& p = x.file; load_program((p + ".elf").c_str(), nullptr);
        FILE* f = fopen((p + ".exports").c_str(), "r"); if (!f) stop("%s.exports is missing", p.c_str()); char lib[64]; u32 nid, d; while (fscanf(f, "%63s %X %X", lib, &nid, &d) == 3) if (nid == 0xBC9A0086) x.start = d; else if (strcmp(lib, "module")) x.exports.push_back({ nid, d, x.table[((u32)ld32(g + d) - x.text) / 4] }); fclose(f);
    }
    for (auto& x : modules()) { u32 have = 0; x.first = (u32)targets.size(); for (u32 i = 0; i < x.import_count; i++) { Target t = find_target(x.imports[i].library, x.imports[i].nid, library_name(x.imports[i].nid)); have += t.code || t.native; st32(g + x.imports[i].slot, 0); targets.push_back(t); } log("%s: %u functions, %u of %u imports written", x.name, x.count, have, x.import_count); }
}
void modules_start(Ppu& c) { for (auto& x : modules()) if (u32 d = x.start) { x.start = 0; log("%s: module_start", x.name); u64 r = guest_call(c, d, { 0, 0 }); if (r) stop("%s does not start: %llX", x.name, r); } }   // when the game loads its first system module
const Target* module_target(u32 k) { for (auto& x : modules()) if (k >= x.base && k < x.base + x.import_count) return &targets[x.first + k - x.base]; stop("import %u does not exist", k); }
}
