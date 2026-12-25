// The page TROPHIES with a made-up list, and the reader for pictures with made-up ones and the player's own copy:  page_test FOLDER GAME
#include "trophies.h"
#include "trophies_page.h"
#include "menu_texts.h"
#include "programs.h"
#include "places.h"
#include "rt.h"
#include "../../launcher/src/pc_settings.h"
#include "options.h"
#include <cstdio>
using std::string; using namespace tmx; using namespace tmx::rt; using namespace tmx::rt::menus; static int bad, all_;
#define CHECK(x) (all_++, (x) ? (void)0 : (void)(bad++, printf("line %d: %s\n", __LINE__, #x)))
// ---- what the runtime has instead
static uint32_t cars; namespace tmx::input { uint32_t game_vehicle(uint32_t p) { return p < cars; } }
namespace tmx::rt { u8* g; static trophies::All list; static unsigned grown = 1; static bool there; namespace trophies { bool all(All& o) { if (!there) return false; o = list; return true; } unsigned news() { return grown; } Png picture(uint32_t n) { Png p; p.width = p.height = 2; p.px = { 0xFFFF0000 + n, 0xFF00FF00, 0xFF0000FF, 0x00000000 }; return p; } uint32_t colour_of(char g) { return (uint32_t)g; } const char* cup(char g) { return g == 'P' ? "Platinum trophy" : "Gold trophy"; } } }
static int find(const Book& b, const string& label) { auto& l = b.view().lines; for (size_t i = 0; i < l.size(); i++) if (l[i].label == label) return (int)i; return -1; }
static uint32_t crc(const string& s) { uint32_t c = ~0u; for (unsigned char x : s) { c ^= x; for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320 ^ c >> 1 : c >> 1; } return ~c; }
static string big(uint32_t v) { return { (char)(v >> 24), (char)(v >> 16), (char)(v >> 8), (char)v }; } static string chunk(const char* n, const string& d) { return big((uint32_t)d.size()) + n + d + big(crc(n + d)); }
static string packed(const string& d) { string o = "\x78\x01\x01"; o += (char)(d.size() & 255); o += (char)(d.size() >> 8); o += (char)~(d.size() & 255); o += (char)~(d.size() >> 8); uint32_t a = 1, b = 0; for (unsigned char c : d) { a = (a + c) % 65521; b = (b + a) % 65521; } return o + d + big(b << 16 | a); }
static string png(int w, int h, int kind, const string& rows, const string& more = "") { return "\x89PNG\r\n\x1A\n" + chunk("IHDR", big((uint32_t)w) + big((uint32_t)h) + "\x08" + (char)kind + string(3, 0)) + more + chunk("IDAT", packed(rows)) + chunk("IEND", ""); }
static bool read(const string& s, Png& p) { return png_read((const uint8_t*)s.data(), s.size(), p); }
int main(int n, char** a) {
    if (n < 3) return 2; speak(ENGLISH); const string ini = string(a[1]) + "/settings.ini"; DeleteFileA(ini.c_str()); wchar_t w[512]; MultiByteToWideChar(CP_UTF8, 0, ini.c_str(), -1, w, 512); pc::start(w);
    Outside o; o.more = [](const string& id, bool) { More m; m.title = "other " + id; m.lines.push_back({ "x", "X" }); return m; }; o.more_ok = [](const string& id) { return id == "x" ? string("other") : string(); }; o.more_news = [] { return 5u; }; trophies_into(o); CHECK(o.more("saves", false).title == "other saves" && o.more_ok("x") == "other"); Book b(o);
    b.open(false); CHECK(find(b, "TROPHIES") < 0);                   // the game has not opened them yet
    there = true; list.title = "T"; list.earned = 1; list.list = { { 0, 'P', false, "All", "All of them" }, { 1, 'G', false, "Quick", "Do it.", 1766620800 }, { 13, 'B', false, "Mind", "Use it 25 times." }, { 24, 'B', true }, { 27, 'S', false, "A name that is much longer than its place", "Ram them" }, { 30, 'B', false, "Old", "x", 1 } };
    b.open(false); int t = find(b, "TROPHIES"); CHECK(t > 0 && b.view().lines[(size_t)t].value.empty()); if (t < 0) return 1; b.point(t); CHECK(b.view().hint.find("1 / 6.  The trophies") == 0); CHECK(b.press(Press::OK) == Did::OPENED); auto& v = b.view(); CHECK(v.title == "TROPHIES   1 / 6" && v.lines.size() == 6 && !v.defaults && !v.apply);
    auto at = [&](int i) { b.point(i); return b.view().lines[(size_t)i]; }; auto l = at(0); CHECK(l.label == "ALL" && l.value == "Platinum" && l.quiet && !l.fixed && v.hint.find("All of them.") == 0 && v.hint.find("network") != string::npos); l = at(1); CHECK(l.label == "QUICK" && !l.quiet && l.value.find("Gold  2025-12-2") == 0 && v.hint == "Do it.");
    l = at(3); CHECK(l.label == "SECRET TROPHY" && l.quiet && v.hint.find("Its name") == 0); l = at(4); CHECK(l.label == "A NAME THAT IS MUCH LONG..." && l.value == "Silver" && v.hint == "A name that is much longer than its place.  Ram them.  Only in games over the network: this port has none, and Sony's servers are gone."); l = at(5); CHECK(l.value == "Bronze" && !l.quiet);
    CHECK(b.press(Press::OK) == Did::CHANGED && b.view().title == "TROPHIES   1 / 6" && b.view().focus == 5);
    // what the game has counted: the garage and the gunners. Without memory, and in other versions, there is no number that is wrong
    l = at(2); CHECK(l.value == "0 / 25" && v.hint == "Use it 25 times.  So far: 0 of 25."); g = (u8*)VirtualAlloc(nullptr, 1ull << 32, MEM_RESERVE, PAGE_READWRITE); CHECK(g != nullptr); int have = 9, of = 9; CHECK(trophies::game::progress(13, have, of) && have == 0); for (u32 x : { 0x12A0000u, 0x1220000u, 0x11F0000u }) VirtualAlloc(g + x, 0x10000, MEM_COMMIT, PAGE_READWRITE);
    g[0x12ACA26] = 12; CHECK(trophies::game::progress(13, have, of) && have == 12 && of == 25); g[0x12ACA26] = 200; CHECK(trophies::game::progress(13, have, of) && have == 25); g[0x1220AB7] = 1; g[0x11F73F4 + 448 + 3] = 77; g[0x11F73F4 + 3] = 5; CHECK(trophies::game::progress(28, have, of) && have == 77 && of == 100); CHECK(!trophies::game::progress(1, have, of)); 
    // where the message goes: in a quarter with three or four players, else as with one
    VirtualAlloc(g + 0xF50000, 0x10000, MEM_COMMIT, PAGE_READWRITE); auto views = [](u32 n) { st32(g + 0xF5A620, 0x1220000); st32(g + 0x1220004, n); return trophies::game::first_view(); }; cars = 1; CHECK(views(4).right == 1); cars = 3; CHECK(views(4).right == 0.5f && views(4).wide == 0.5f); CHECK(views(2).right == 0.8f && views(1).right == 1 && views(3).right == 1); st32(g + 0xF5A620, 7); CHECK(trophies::game::first_view().right == 1);
    int lost = 0; for (uint32_t i = 0; i < 40; i++) lost += trophies::game::needs_servers(i); CHECK(lost == 12 && trophies::game::needs_servers(27) && !trophies::game::needs_servers(30) && !trophies::game::needs_servers(12));
    // a trophy comes while the page is open
    CHECK(!b.tick(1)); list.list[4].when = 1766620800; list.earned = 2; grown++; CHECK(b.tick(1.1) && b.view().title == "TROPHIES   2 / 6"); l = at(4); CHECK(!l.quiet && v.hint.find("Sony") == string::npos);
    // the picture beside it: grey until it is earned, none for a secret one, gone with the page
    auto beside = [&](int i, double now) { b.point(i); std::shared_ptr<const trophies::Card> c; for (int k = 0; k < 200; k++) { b.tick(now); c = trophy_beside(now); if (c && c->colour == (uint32_t)list.list[(size_t)i].grade && c->picture.width == (list.list[(size_t)i].secret ? 0u : 2u) && c->head.empty() == (list.list[(size_t)i].when < 2)) break; Sleep(5); } return c; };
    auto c = beside(1, 2); CHECK(c && c->picture.width == 2 && c->picture.px[0] == 0xFFFF0001 && c->head.size() == 10 && c->name == "Gold trophy"); c = beside(0, 2.1); CHECK(c && c->picture.width && (c->picture.px[0] & 255) == (c->picture.px[0] >> 16 & 255) && c->head.empty()); c = beside(3, 2.2); CHECK(c && !c->picture.width); CHECK(!trophy_beside(9)); b.press(Press::BACK); b.tick(9.1); CHECK(!trophy_beside(9.1));
    // the words, in the languages of the game
    for (int k : { FRENCH, SPANISH }) { speak(k); for (auto s : { "TROPHIES", "Secret trophy", "Platinum", "Gold", "Silver", "Platinum trophy", "Gold trophy", "Silver trophy", "Bronze trophy", "So far: %1 of %2." }) CHECK(known(s) && tr(s) != s); More m = o.more("trophies", false); CHECK(m.title == upper(tr("TROPHIES")) + "   2 / 6"); for (auto& x : m.lines) CHECK(letters(x.hint) < 200); } speak(ENGLISH);
    // pictures: the five ways a line can be written, all kinds of colour, damaged ones
    Png p; const string five = string("\0", 1) + "\x0A\x14\x1E" + "\x05\x05\x05" + "\x01" + "\x01\x02\x03" + "\x01\x01\x01" + "\x02" + "\x01\x01\x01" + "\x01\x01\x01" + "\x03" + "\x04\x04\x04" + "\x02\x02\x02" + "\x04" + "\xFE\x01\x01" + "\x03\x02\x01"; CHECK(read(png(2, 5, 2, five), p) && p.width == 2 && p.height == 5);
    if (p.px.size() == 10) { CHECK(p.px[0] == 0xFF0A141E && p.px[1] == 0xFF050505 && p.px[2] == 0xFF010203 && p.px[3] == 0xFF020304 && p.px[4] == 0xFF020304 && p.px[5] == 0xFF030405); CHECK(p.px[6] == 0xFF050506 && p.px[7] == 0xFF060607 && p.px[8] == 0xFF030607 && p.px[9] == 0xFF060808); }
    CHECK(read(png(1, 1, 6, string("\0\x01\x02\x03\x80", 5)), p) && p.px[0] == 0x80010203); CHECK(read(png(1, 1, 0, string("\0\x07", 2)), p) && p.px[0] == 0xFF070707); CHECK(read(png(1, 1, 4, string("\0\x07\x40", 3)), p) && p.px[0] == 0x40070707); CHECK(read(png(2, 1, 3, string("\0\0\1", 3), chunk("PLTE", "\x01\x02\x03\x04\x05\x06") + chunk("tRNS", "\x11")), p) && p.px[0] == 0x11010203 && p.px[1] == 0xFF040506);
    const string good = png(2, 5, 2, five); for (size_t i = 0; i < good.size() - 12; i++) CHECK(!read(good.substr(0, i), p) || i > good.size() - 16); for (size_t i = 8; i < good.size(); i++) { string x = good; x[i] = (char)~x[i]; read(x, p); } CHECK(!read(png(2, 5, 2, five.substr(1)), p) && !read(png(1, 1, 2, "\x09\x01\x01\x01"), p) && !read(png(0, 1, 2, ""), p) && !read(png(1, 1, 3, string(2, 0)), p));
    p.width = p.height = 2; p.px = { 0xFF0000FF, 0x00FFFFFF, 0xFF0000FF, 0x00FFFFFF }; Png s = png_scaled(p, 1, 1); CHECK(s.px.size() == 1 && s.px[0] == 0x80000080); s = png_scaled(p, 4, 4); CHECK(s.px.size() == 16 && s.px[0] == 0xFF0000FF && s.px[3] == 0);
    // the player's own copy: all of its pictures
    string f = string(a[2]) + "/disc/PS3_GAME/TROPDIR/NPWR00295_00/TROPHY.TRP", d; if (FILE* h = fopen(f.c_str(), "rb")) { d.resize(8 << 20); d.resize(fread(d.data(), 1, d.size(), h)); fclose(h); int seen = 0; for (size_t i = 0; (i = d.find("\x89PNG\r\n", i)) != string::npos; i++) { const bool ok = png_read((const uint8_t*)d.data() + i, d.size() - i, p); seen += ok; CHECK(ok && (p.width == 240 || p.width == 320)); } CHECK(seen == 41); } else printf("no game here: its pictures are not tried\n");
    printf("%d of %d checks right\n", all_ - bad, all_); return bad != 0;
}
