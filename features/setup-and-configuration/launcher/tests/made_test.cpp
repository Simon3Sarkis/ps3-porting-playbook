// What was decrypted, translated and compiled here, damaged in every way: is it noticed, by which look, and made again as it was?   made_test ROOT DATA DISC UPDATE DECRYPTED [first]     (first: DATA was made without the update. DATA: a private copy of what a setup made with the release in ROOT; as before at the end)
#include "../src/options.h"
#include "../src/prepare.h"
#include <cstdio>
#include <windows.h>
using namespace tmx; using namespace tmx::ui;
static int checks, failed; static bool check(bool ok, const char* what, int line, const std::string& more = {}) { checks++; if (!ok) { failed++; printf("FAILED line %d: %s   %s\n", line, what, more.c_str()); } return ok; }
#define CHECK(x) check(bool(x), #x, __LINE__)
#define OF(x, more) check(bool(x), #x, __LINE__, more)
struct Quiet : setup::StepContext { void Progress(double) override {} void Detail(std::string) override {} bool Cancelled() const override { return false; } };
static std::string get(const fs::path& p) { std::string s; read_file(p.wstring(), s); return s; }
static void put(const fs::path& p, const std::string& s, bool same_time = false) { std::error_code e; auto t = fs::last_write_time(p, e); write_file(p.wstring(), s); if (same_time) fs::last_write_time(p, t, e); }
static std::string turned(std::string s) { s[s.size() / 2] ^= 1; return s; }
int wmain(int n, wchar_t** a) {
    if (n < 6) return 2; Tools t = tools_in(a[1], a[2]); if (n > 6) t.version = "1.00"; const std::string v = t.folder() + "/", eboot = v + "EBOOT.elf", index = v + "spu/index.json"; fs::path disc = a[3], update = a[4]; Decrypted d; if (!check_decryption(a[5], &d).ok) return 2; std::string said; setup::log_to = [&](const std::string& s) { said += s + "\n"; }; Quiet q; std::error_code e;
    auto make = [&](int line) { std::string r = decrypt(t, d, disc, update, q); if (r.empty()) r = translate(t, q); if (r.empty()) r = compile(t, q); return check(r.empty() && code_ready(t) && code_check(t).empty(), "it is made again and right", line, r); };      // the way of app.cpp's code_work
    if (!make(__LINE__)) return 1; std::vector<fs::path> own; for (auto& f : fs::recursive_directory_iterator(t.data / "exe")) if (f.is_regular_file() && !utf8(f.path().lexically_relative(t.data).generic_wstring()).starts_with(t.first() ? "exe/v106/" : "exe/v100/")) own.push_back(f.path()); own.push_back(t.data / "tmx_code.dll"); CHECK(own.size() > 50);
    const char* opened[] = { eboot.c_str(), "exe/fw492/libsre.elf", "exe/fw492/libsre.exports", "exe/fw492/libspurs_jq.elf", "exe/fw492/libspurs_jq.exports", "exe/sdat/disc/tmxconfig.sdat.unedat", "tmx_code.dll" }; for (auto x : opened) check(fs::exists(t.data / x), "what the runtime opens is there", __LINE__, x);
    // ---- the quick look, at every start: gone, shorter, written since, one too many; and as it was it is right again. The whole look: one bit, with size and time as before
    for (auto& f : own) {
        std::string name = utf8(f.lexically_relative(t.data).generic_wstring()), old = get(f), ready = get(t.data / "build/code/ready.txt"); auto when = fs::last_write_time(f); fs::path aside = t.data / "aside"; auto back = [&] { put(f, old); fs::last_write_time(f, when); put(t.data / "build/code/ready.txt", ready); };
        fs::rename(f, aside); OF(!code_ready(t), name); OF(!code_check(t).empty(), name); fs::rename(aside, f); put(t.data / "build/code/ready.txt", ready); OF(code_ready(t), name);
        put(f, old.substr(0, old.size() / 2)); fs::last_write_time(f, when); OF(!code_ready(t), name); back(); fs::last_write_time(f, when + std::chrono::seconds(3)); OF(!code_ready(t), name); back(); OF(code_ready(t), name);
        put(f, turned(old), true); OF(code_ready(t), name); said.clear(); auto bad = code_check(t); OF(!bad.empty() && !code_ready(t) && said.find("missing or damaged and will be made again") != said.npos, name); back(); OF(code_ready(t) && code_check(t).empty(), name);
    }
    put(t.data / (v + "one_more"), "x"); CHECK(!code_ready(t)); fs::remove(t.data / (v + "one_more")); CHECK(code_ready(t));
    { fs::path left = t.data / (t.first() ? "exe/v106/left" : "exe/v100/left"); bool made = fs::create_directories(left.parent_path()); put(left, "of an earlier setup"); CHECK(fs::exists(left)); CHECK(code_ready(t) && code_check(t).empty()); fs::remove(left); if (made) fs::remove(left.parent_path()); CHECK(code_ready(t)); }      // what an earlier setup left of the other version does not count
    // ---- made again as it was, from the player's files
    auto again = [&](const char* name, bool gone) { fs::path f = t.data / name; std::string old = get(f); if (gone) fs::remove(f); else put(f, turned(old), true); if (!OF(!code_check(t).empty(), name)) return; if (make(__LINE__)) OF(f.extension() == ".dll" ? get(f).size() == old.size() : get(f) == old, name); else put(f, old); };      // the linker writes the time into the DLL
    for (auto x : opened) if (strcmp(x, "tmx_code.dll")) again(x, true); again(eboot.c_str(), false); again("exe/fw492/libsre.exports", false); again("exe/fw492/libspurs_jq.elf", false); again("exe/fw492/libsre.prx", false); again(index.c_str(), true); again("exe/fw492/spu/index.json", false); again("exe/sdat/disc/tmxconfig.sdat.unedat", false); again("tmx_code.dll", false);
    // ---- what only the translating and the compiler read is looked at when it is used: a damaged one never gets into the code
    { fs::path g; for (auto& f : fs::directory_iterator(t.data / "generated/ppu")) if (f.path().extension() == ".cpp") { g = f.path(); break; } fs::path o = t.data / "build/code/obj" / ("ppu_" + utf8(g.stem()) + ".obj"); std::string old = get(g); CHECK(!old.empty() && fs::exists(o)); put(g, turned(old), true); said.clear(); make(__LINE__); CHECK(get(g) == old && said.find("translating: generated/ppu") != said.npos);
      std::string b = get(o); fs::remove(o, e); put(o, turned(b)); fs::remove(t.data / "tmx_code.dll"); said.clear(); make(__LINE__); CHECK(said.find("compiling 1 of ") != said.npos); }      // removed first: in the copy it is a second name of somebody's file
    // ---- the step before is wrong, and nothing says so: the program is right before anything is translated from it
    { fs::path f = t.data / eboot; std::string old = get(f); put(f, turned(old), true); CHECK(not_decrypted(t) == std::vector<std::string>{ eboot }); said.clear(); CHECK(decrypt(t, d, disc, update, q).empty() && get(f) == old && not_decrypted(t).empty()); CHECK(said.find(eboot + " is damaged and is decrypted again") != said.npos); make(__LINE__); }
    // ---- the libraries of another system software: 4.93 comes out as 4.92; one that is really different is kept as it is, remembered, and a damaged byte in it is noticed too
    { const fs::path lib = t.data / "exe/fw492/libsre.prx", k = t.data / "build/other"; const std::string as_tested = get(lib); fs::create_directories(k); std::string x = as_tested; for (size_t i = 0; i + 4 <= x.size(); i += 4) if (((uint8_t)x[i] & 0xFC) == 0x60 && x[i + 2] == 0x20 && !x[i + 3] && ((uint8_t)x[i + 1] >> 5 | ((uint8_t)x[i] & 3) << 3) == ((uint8_t)x[i + 1] & 31)) x[i + 2] = 0x30;
      Decrypted o = d; o.libsre = k / "libsre.prx"; put(o.libsre, x); put(lib, "gone"); said.clear(); CHECK(decrypt(t, o, disc, update, q).empty() && get(lib) == as_tested && !untested_system(t)); CHECK(said.find("the same as in 4.92") != said.npos);
      x = as_tested; x[0x2000] ^= 1; put(o.libsre, x); put(lib, "gone"); said.clear(); CHECK(decrypt(t, o, disc, update, q).empty() && get(lib) == x && untested_system(t) && not_decrypted(t).empty()); CHECK(said.find("WARNING") != said.npos && said.find("It may not work") != said.npos);
      put(lib, turned(x), true); CHECK(not_decrypted(t) == std::vector<std::string>{ "exe/fw492/libsre.prx" }); CHECK(decrypt(t, o, disc, update, q).empty() && get(lib) == x); put(o.libsre, "no library"); put(lib, "gone"); CHECK(!decrypt(t, o, disc, update, q).empty() && !fs::exists(lib)); CHECK(decrypt(t, d, disc, update, q).empty() && get(lib) == as_tested && !untested_system(t) && !fs::exists(t.data / "exe/fw492/other.txt") && not_decrypted(t).empty()); }
    printf("%d checks, %d failed\n", checks, failed); return failed != 0;
}
