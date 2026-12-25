// The changed movie, from the player's own copy:  menu_movie_test ui.gfx [out.gfx]
#include "menu_movie.h"
#include "input.h"
#include "rt.h"
#include "button_pictures.h"
#include <algorithm>
#include <cstdarg>
#include <map>
namespace tmx::rt { Paths paths; u8* g; void log(const char*, ...) {} void stop(const char*, ...) { exit(9); } double seconds() { return 0; } u64 host_path(const std::string&, bool, std::wstring&) { return 1; } }
namespace tmx::input { int prompt_key(Input, Where, Scheme) { return 0; } int prompt_key(Target) { return 0; } std::string get(const std::string&) { return {}; } const char* target_name(Target) { return ""; } }     // button_pictures.cpp is only here for its unpacking
using namespace tmx::rt;
struct T { unsigned code, n; size_t at; std::vector<uint8_t> b; };             // a reader of its own, so that a mistake in the other one does not hide
static std::vector<T> tags(const std::vector<uint8_t>& d, size_t p) { std::vector<T> v; while (p + 2 <= d.size()) { unsigned h = d[p] | d[p + 1] << 8, n = h & 63; size_t b = p + 2; if (n == 63) { n = d[p + 2] | d[p + 3] << 8 | d[p + 4] << 16 | d[p + 5] << 24; b = p + 6; } if (b + n > d.size()) return {}; v.push_back({ h >> 6, n, p, { d.begin() + b, d.begin() + b + n } }); p = b + n; if (!(h >> 6)) return v; } return {}; }
static int times(const std::vector<uint8_t>& b, const std::string& x) { int k = 0; const char z = 0; std::string w = x + z; for (auto i = b.begin(); (i = std::search(i, b.end(), w.begin(), w.end())) != b.end(); ++i) k++; return k; }
static int wrong; static void check(bool x, const std::string& what) { if (!x) { wrong++; printf("wrong: %s\n", what.c_str()); } }
static const T* named(const std::vector<T>& v, const std::string& name) { for (auto& e : v) if (e.code == 56 && e.b.size() > 4) { size_t p = 2; for (unsigned k = e.b[0] | e.b[1] << 8; k--;) { unsigned id = e.b[p] | e.b[p + 1] << 8; std::string s((const char*)&e.b[p + 2]); p += 3 + s.size(); if (s == name) for (auto& t : v) if (t.code == 39 && (unsigned)(t.b[0] | t.b[1] << 8) == id) return &t; } } return nullptr; }
static void look(const std::vector<uint8_t>& file, const std::vector<uint8_t>& m) {      // what the new movie must have, and that nothing else of the old one is touched
    std::vector<uint8_t> d(file.begin(), file.begin() + 8); if (file[0] == 'C') { auto b = pictures::inflate(&file[8], file.size() - 8, (file[4] | file[5] << 8 | file[6] << 16 | file[7] << 24) - 8); d.insert(d.end(), b.begin(), b.end()); } else d = file; size_t start = 8 + (5 + 4 * (d[8] >> 3) + 7) / 8 + 4; auto o = tags(d, start), v = tags(m, start); check(!o.empty() && !v.empty(), "the tags do not end where the file ends"); if (o.empty() || v.empty()) return;
    check((m[4] | m[5] << 8 | m[6] << 16 | (unsigned)m[7] << 24) == m.size(), "the length in the head"); std::map<std::vector<uint8_t>, int> have; for (auto& t : v) have[t.b]++; int gone = 0; for (auto& t : o) gone += have[t.b]-- <= 0; check(gone == 2, "tags of the game that are changed: " + std::to_string(gone) + " instead of 2 (OPTIONS and the main menu)"); std::map<unsigned, int> ids; for (auto& t : v) if ((t.code == 39 || t.code == 37) && t.n > 2) check(++ids[t.b[0] | t.b[1] << 8] == 1, "two parts with one number");
    const T* page = named(v, "pcOptions"); check(page != nullptr, "no page"); if (page) { for (auto part : { "row", "act", "bar" }) for (int i = 0; i < 9; i++) check(times(page->b, part + std::to_string(i)) == 1, part + std::to_string(i)); for (auto part : { "arrowUp", "arrowDown", "Hint", "legend", "Title", "shade" }) check(times(page->b, part) >= 1, part); check(!times(page->b, "musicBtn"), "a line of the sound page is still there"); }
    // the dark strip behind the hint of a question: a black shape that lets the scene through, in a part of its own
    int strips = 0; for (auto& t : v) if (t.code == 32 && t.n > 14 && t.n < 60) { std::vector<uint8_t> id(t.b.begin(), t.b.begin() + 2); bool fill = false; for (size_t i = 6; i + 5 < t.b.size() && i < 20; i++) fill |= !t.b[i] && !t.b[i + 1] && !t.b[i + 2] && t.b[i + 3] == 178; for (auto& q : v) strips += fill && q.code == 39 && q.n > 4 && q.n < 40 && std::search(q.b.begin() + 4, q.b.end(), id.begin(), id.end()) != q.b.end(); } check(strips == 1, "no dark strip for the questions");
    bool own = false; if (page) for (auto& t : v) own |= t.code == 59 && t.n > 2 && t.b[0] == page->b[0] && t.b[1] == page->b[1] && times(t.b, "pcOptions") >= 1; check(own, "the page has no class of its own");
    const T *opt = named(v, "optionsMenu"), *was = named(o, "optionsMenu"), *first = named(v, "mainMenu"); check(opt && times(opt->b, "PcBtn") == 1 && times(opt->b, "MoviesBtn") == 1, "OPTIONS has no line for PC SETTINGS"); check(first && times(first->b, "btn4") == 1 && times(first->b, "btn3") == 1, "the main menu has no line for EXIT GAME"); if (opt && was) check(tags({ opt->b.begin() + 4, opt->b.end() }, 0).size() > tags({ was->b.begin() + 4, was->b.end() }, 0).size(), "OPTIONS cannot be read");
}
int main(int n, char** a) {
    if (n < 2) return 2; FILE* f = fopen(a[1], "rb"); if (!f) return 2; fseek(f, 0, SEEK_END); std::vector<uint8_t> d((size_t)ftell(f)); fseek(f, 0, SEEK_SET); fread(d.data(), 1, d.size(), f); fclose(f); std::string why; auto m = menus::movie(d, &why); printf("%zu -> %zu bytes %s\n", d.size(), m.size(), why.c_str()); if (m.empty()) return 1;
    if (!menus::movie(m, &why).empty()) return 1; if (n > 2) { f = fopen(a[2], "wb"); fwrite(m.data(), 1, m.size(), f); fclose(f); }
    look(d, m); int bad = 0; for (size_t cut : { size_t(10), d.size() / 3, d.size() / 2, d.size() - 3 }) { std::vector<uint8_t> x(d.begin(), d.begin() + cut); bad += !menus::movie(x, &why).empty(); } printf("%d of 4 damaged copies were taken\n", bad); return bad != 0 || wrong;
}
