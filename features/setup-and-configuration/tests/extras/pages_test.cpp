// The two pages behind SYSTEM, pressed through as a player does, with the real book of pages, the real saves from a made-up RPCS3 and a real report. In all three languages every line fits its place.
#include "menu_book.h"
#include "menu_extras.h"
#include "menu_texts.h"
#include "pc_settings.h"
#include "bring_saves.h"
#include "options.h"
#include <cstdio>
#include <cstdlib>
#include <windows.h>
using namespace tmx::rt::menus; namespace fs = std::filesystem; namespace ui = tmx::ui; using std::string; static int bad;
#define CHECK(x) do { if (!(x)) { bad++; printf("  WRONG line %d: %s\n", __LINE__, #x); } } while (0)
namespace tmx::rt { void log(const char*, ...) {} }
static void spill(const fs::path& p, const string& s) { fs::create_directories(p.parent_path()); if (!ui::write_file(p.wstring(), s)) exit(2); } static string slurp(const fs::path& p) { string t; ui::read_file(p.wstring(), t); return t; }
static string sfo() { string d("\0PSF\1\1\0\0", 8); auto n = [&](uint32_t x, int k) { while (k--) { d += (char)x; x >>= 8; } }; n(36, 4); n(56, 4); n(1, 4); n(0, 2); n(0x204, 2); n(17, 4); n(17, 4); n(0, 4); d += string("SAVEDATA_DIRECTORY\0\0", 20) + string("BCUS98106-FIXED-\0", 17); return d; }
static string save(int story, char c) { string d("TwkBin\0\0", 8); d.resize(0x8000, c); memcpy(&d[0x308A], "\x0B\0\xCE\x01\0\0\0", 7); d[0x3090] = (char)story; return d; }
static int line_of(Book& b, const string& label) { for (size_t i = 0; i < b.view().lines.size(); i++) if (b.view().lines[i].label == label) return (int)i; return -1; }
static bool pick(Book& b, const string& label) { int i = line_of(b, label); if (i < 0) { printf("  no line %s on page %s\n", label.c_str(), b.view().title.c_str()); return false; } b.point(i); b.press(Press::OK); return true; }
static bool until(Book& b, const std::function<bool()>& f) { static double t = 100; for (int i = 0; i < 600; i++) { b.tick(t += .01); if (f()) return true; Sleep(10); } return false; }
static void fits(Book& b, const char* where) { auto& v = b.view(); if (letters(v.title) > 20) bad++, printf("  %s: the title is too long: %s\n", where, v.title.c_str()); if (letters(v.hint) > 190) bad++, printf("  %s: the hint has %zu letters: %s\n", where, letters(v.hint), v.hint.c_str()); for (auto& l : v.lines) { if (letters(l.label) > 26) bad++, printf("  %s: too long: %s\n", where, l.label.c_str()); if (letters(l.value) > 28) bad++, printf("  %s: too long: %s\n", where, l.value.c_str()); } }
// Where the settings are only kept by APPLY (the part "menus" is in): what is not kept yet is asked for before a page that may restart the game
static void unsaved_first([[maybe_unused]] Book& b) {
#if __has_include("menu_spots.h")
    tmx::pc::set_value("vsync", tmx::pc::value("vsync") == "0" ? "1" : "0"); b.open(false); CHECK(pick(b, "SYSTEM")); CHECK(pick(b, "SAVED GAMES FROM RPCS3")); CHECK(b.view().asks && b.view().title != "USE THIS SAVED GAME?"); CHECK(pick(b, "YES")); CHECK(pick(b, "SAVED GAMES FROM RPCS3")); CHECK(b.view().title == "SAVED GAMES"); printf("  with APPLY: asked first\n");
#endif
}
int main() {
    const char* d = getenv("TMX_TEST_DIR"); const fs::path base = fs::absolute(fs::path(d ? d : "build/tests/extras/files") / "pages"), user = base / "port/data/user", emu = base / "RPCS3", old = emu / "dev_hdd0/home/00000001/savedata/BCUS98106-FIXED-", mine = user / "dev_hdd0/home/00000001/savedata/BCUS98106-FIXED-"; std::error_code e; fs::remove_all(base, e);
    spill(emu / "rpcs3.exe", "x"); spill(old / "PARAM.SFO", sfo()); spill(old / "SYS-DATA", save(9, 'o')); spill(user / "setup.ini", "[setup]\ndecrypt = " + ui::narrow(emu.wstring()) + "\n"); spill(user.parent_path() / "build/run/log.txt", "  0.002 -  Twisted Metal, PC port 9.9.9\n");
    tmx::pc::start((user / "settings.ini").wstring()); int restarts = 0; auto made = [&](bool set_up) { Outside o; o.restart = [&] { restarts++; }; extras_into(o, user, set_up); return o; };
    { Book b(made(false)); b.open(false); CHECK(pick(b, "SYSTEM")); CHECK(line_of(b, "SAVED GAMES FROM RPCS3") < 0); CHECK(line_of(b, "SAVE A REPORT") >= 0); }      // the setup was never here
    Book b(made(true)); b.open(false); CHECK(pick(b, "SYSTEM")); CHECK(until(b, [&] { b.open(false); pick(b, "SYSTEM"); return line_of(b, "SAVED GAMES FROM RPCS3") >= 0; }));
    // no save of our own: YES stands first, the game restarts and the save lies ready
    CHECK(pick(b, "SAVED GAMES FROM RPCS3")); CHECK(b.view().title == "SAVED GAMES"); CHECK(b.view().lines[0].label == "SAVED GAME 1" && b.view().lines[0].value == ui::day_of(ui::old_saves_of(user).at(0).written)); CHECK(b.view().hint.find("Story: 50%.") == 0); CHECK(b.view().hint.find("copied") != string::npos); CHECK(pick(b, "SAVED GAME 1")); CHECK(b.view().title == "USE THIS SAVED GAME?" && b.view().asks && b.view().focus == 0);
    b.press(Press::BACK); CHECK(b.view().title == "SAVED GAMES"); CHECK(!restarts && !ui::brought(user)); CHECK(pick(b, "SAVED GAME 1")); CHECK(pick(b, "NO")); CHECK(b.view().title == "SAVED GAMES" && !restarts && !ui::brought(user)); CHECK(pick(b, "SAVED GAME 1")); CHECK(pick(b, "YES")); CHECK(restarts == 1); CHECK(ui::brought(user)); CHECK(slurp(mine.parent_path() / "BCUS98106-FIXED-~coming/SYS-DATA") == save(9, 'o')); ui::take_back(user);
    // one of our own: it is shown, NO stands first, and the question says what becomes of it. In a match also that this is lost
    spill(mine / "PARAM.SFO", sfo()); spill(mine / "SYS-DATA", save(18, 'm')); b.open(true); CHECK(pick(b, "SYSTEM")); CHECK(pick(b, "SAVED GAMES FROM RPCS3")); CHECK(line_of(b, "YOUR SAVED GAME HERE") == 1 && b.view().lines[1].fixed); b.point(1); CHECK(b.view().hint == "Story: 100%."); b.press(Press::OK); CHECK(b.view().title == "SAVED GAMES"); CHECK(pick(b, "SAVED GAME 1")); CHECK(b.view().focus == 1); CHECK(b.view().hint.find("kept as a copy") != string::npos && b.view().hint.find("match is lost") != string::npos); CHECK(slurp(mine / "SYS-DATA") == save(18, 'm'));
    // it is gone in the meantime: said on the page, nothing restarts
    fs::rename(old / "SYS-DATA", old / "away"); CHECK(pick(b, "YES")); CHECK(restarts == 1); CHECK(b.view().title == "SAVED GAMES"); b.point(1); b.point(0); CHECK(b.view().hint.find("cannot be read") != string::npos); CHECK(!ui::brought(user)); fs::rename(old / "away", old / "SYS-DATA"); { Outside again; extras_into(again, user, true); CHECK(until(b, [&] { b.open(false); pick(b, "SYSTEM"); return line_of(b, "SAVED GAMES FROM RPCS3") >= 0; })); }      // looked for anew: the list may have been made while it was away
    // the report: its parts first, then saved, then the folder
    b.open(false); CHECK(pick(b, "SYSTEM")); CHECK(pick(b, "SAVE A REPORT")); CHECK(until(b, [&] { return line_of(b, "LOG OF THE GAME") > 0 && line_of(b, "SAVE THE REPORT") == 0; })); CHECK(line_of(b, "WHAT THE SETUP REMEMBERS") > 0); CHECK(b.view().hint.find("Nothing is sent") != string::npos); CHECK(!fs::exists(user.parent_path() / "reports")); CHECK(pick(b, "SAVE THE REPORT")); CHECK(until(b, [&] { return line_of(b, "OPEN THE FOLDER") == 0; })); int n = 0; for (auto& f : fs::directory_iterator(user.parent_path() / "reports", e)) { n++; CHECK(b.view().hint.find(ui::utf8(f.path().filename())) != string::npos); } CHECK(n == 1);
    // the folder reports cannot be made
    fs::remove_all(user.parent_path() / "reports", e); spill(user.parent_path() / "reports", "a file"); b.press(Press::BACK); CHECK(pick(b, "SAVE A REPORT")); CHECK(until(b, [&] { return line_of(b, "SAVE THE REPORT") == 0; })); CHECK(pick(b, "SAVE THE REPORT")); CHECK(until(b, [&] { return b.view().hint.find("cannot be written") != string::npos; })); CHECK(line_of(b, "SAVE THE REPORT") == 0); fs::remove(user.parent_path() / "reports", e);
    unsaved_first(b);
    // every page in every language: words of its own, and room for them
    for (auto l : { "english", "french", "spanish" }) { tmx::pc::set_value("language", l); tmx::pc::save(); speak_as(l); auto page = [&](const char* name) { b.open(true); return pick(b, upper(tr("SYSTEM"))) && pick(b, upper(tr(name))); };
        CHECK(page("SAVED GAMES FROM RPCS3")); for (int i = 0; i < (int)b.view().lines.size(); i++) { b.point(i); fits(b, l); } b.point(0); b.press(Press::OK); fits(b, l); CHECK(page("SAVE A REPORT")); CHECK(until(b, [&] { return b.view().lines.size() > 3; })); for (int i = 0; i < (int)b.view().lines.size(); i++) { b.point(i); fits(b, l); CHECK(l[0] == 'e' || b.view().hint.find("Nothing is sent") == string::npos); }
        CHECK(pick(b, upper(tr("SAVE THE REPORT")))); CHECK(until(b, [&] { return line_of(b, upper(tr("OPEN THE FOLDER"))) == 0; })); fits(b, l); for (auto& x : b.view().lines) CHECK(l[0] == 'e' || (x.label != "WHAT THE SETUP REMEMBERS" && x.label != "PICTURES A SECOND")); Sleep(1100); }
    // what the running game puts into the row "Sound output"
    tmx::pc::set_choices("sound_device", 1, { { "Speakers", "{0}.{a}", "", "" }, { "Headphones", "{0}.{b}", "", "" } }, { "Not connected", "", "gone", "" }); tmx::pc::Row r; CHECK(tmx::pc::row("sound_device", r) && r.choices.size() == 3 && r.index == 0); CHECK(tmx::pc::set_value("sound_device", "{0}.{b}")); tmx::pc::set_choices("sound_device", 1, { { "Speakers", "{0}.{a}", "", "" } }, { "Not connected", "", "gone", "" }); CHECK(tmx::pc::row("sound_device", r) && r.choices.size() == 3 && r.index == 2 && r.text() == "Not connected"); tmx::pc::set_choices("sound_device", 1, { { "Speakers", "{0}.{a}", "", "" }, { "Headphones", "{0}.{b}", "", "" } }, { "Not connected", "", "gone", "" }); CHECK(tmx::pc::row("sound_device", r) && r.choices.size() == 3 && r.text() == "Headphones");
    printf(bad ? "pages: %d WRONG\n" : "pages: all right\n", bad); fflush(stdout); TerminateProcess(GetCurrentProcess(), bad != 0);
}
