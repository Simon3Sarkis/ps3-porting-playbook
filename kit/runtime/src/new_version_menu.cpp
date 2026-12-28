// See new_version_menu.h
#include "new_version_menu.h"
#include "dialogs.h"
#include "menu_texts.h"
#include "new_version.h"
#include "../../launcher/src/pc_settings.h"
#include "rt.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#endif
#include "game_file.h"
namespace tmx::rt::menus {
using std::string; namespace nv = tmx::newer;
static bool asked_here; static size_t note_at; static int note_lines = 2; static bool capitals;      // asked_here: since the page was opened
static string megabytes(uint64_t b) { return std::to_string((b + 500000) / 1000000) + " MB"; }
static string plain_letters(const string& t) {                        // what is new, as the page has it, in the letters that the menus of games have, in one piece
    string o; bool start = true; for (size_t i = 0; i < t.size(); i++) { const unsigned char c = (unsigned char)t[i]; if (c == '\n' || c == '\r') { if (!start && !o.empty()) { while (!o.empty() && o.back() == ' ') o.pop_back(); if (!o.empty()) o += strchr(".:!?", o.back()) ? "  " : ".  "; } start = true; continue; } if (start && (c == '#' || c == ' ' || c == '-')) continue; if (c == '*' || c == '`' || c == '#' || c == '_') continue; start = false;
        if (c < 0x80) { o += c < ' ' ? ' ' : (char)c; continue; } const int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0; if (more == 1 && c <= 0xC3 && i + 1 < t.size()) { o += (char)c; o += t[++i]; continue; } if (more == 2 && i + 2 < t.size() && c == 0xE2 && (unsigned char)t[i + 1] == 0x80) { const unsigned char x = (unsigned char)t[i + 2]; o += x == 0x98 || x == 0x99 ? "'" : x == 0x9C || x == 0x9D ? "\"" : x == 0xA6 ? "..." : "-"; } i += (size_t)more; } return o;
}
static std::vector<string> pages_of(const string& t) {                // so much on one as has room below the lines
    std::vector<string> v; const size_t room = (size_t)(note_lines * (capitals ? 60 : 84)); for (size_t at = 0; at < t.size() && v.size() < 40;) { while (at < t.size() && t[at] == ' ') at++; size_t end = std::min(at + room, t.size()); if (end < t.size()) { const size_t b = t.rfind(' ', end); if (b != t.npos && b > at) end = b; } if (end > at) v.push_back(t.substr(at, end - at)); at = end; } return v;
}
static string trouble(const string& t) { return t == "none" ? tr("There is no public release of this port yet.") : t == "busy" ? tr("The page has had too many questions for the moment. Try again in an hour.") : t == "odd" ? tr("The page's answer was not understood. Nothing was changed.") : tr("The page cannot be reached. Is there a connection to the internet?"); }
static More page() {
    More p; p.title = "CHECK FOR UPDATES"; if (!asked_here) { asked_here = true; note_at = 0; if (nv::state() != nv::State::ASKING) nv::ask(); } const string mine = tmx::game_file().version;
    if (nv::state() != nv::State::ASKED) { p.lines = { { "", "VERSION", mine, true, tr("Asking the page of the port...") }, { "<", "GO BACK", "", false, tr("Asking the page of the port...") } }; p.focus = 1; return p; }
    const nv::Release r = nv::found(); if (!r.trouble.empty()) { const string t = trouble(r.trouble); p.lines = { { "nv.again", "ASK AGAIN", "", false, t }, { "<", "GO BACK", "", false, t } }; p.focus = 1; return p; }
    if (!r.newer) { const string t = tr("This is the newest version."); p.lines = { { "", "VERSION", mine, true, t }, { "<", "GO BACK", "", false, t } }; p.focus = 1; return p; }
    const auto n = pages_of(plain_letters(r.notes)); if (note_at >= n.size()) note_at = 0; const string t = filled(tr("Version %1 is there; you have %2. The game closes, brings it, checks it and installs it. Saved games and settings stay."), r.version, mine);
    p.lines = { { "nv.go", "DOWNLOAD AND INSTALL", megabytes(r.bytes), false, t } }; if (!n.empty()) p.lines.push_back({ "nv.notes", "WHAT IS NEW", n.size() > 1 ? std::to_string(note_at + 1) + " / " + std::to_string(n.size()) : "", false, n[note_at] }); p.lines.push_back({ "<", "LATER", "", false, t }); return p;
}
static string ok(const string& id) {
    if (id == "nv:") { asked_here = false; return id; } if (id == "nv.go") return "!"; if (id == "nv.again") { asked_here = false; return ""; } if (id == "nv.notes") { note_at++; return ""; } return "";
}
void updates_into(Outside& o) {
    if (!nv::has_page()) return; note_lines = o.text_lines; capitals = o.capitals;
    auto sys = o.more_on_system; o.renew = [] { nv::wanted = true; log("updates: the player wants version %s", nv::found().version.c_str()); pc::restart(); }; o.more_on_system = [sys] { auto v = sys ? sys() : std::vector<MoreLine>(); const bool other = nv::brought_by_launcher(); const nv::Release r = nv::found(); const bool there = nv::state() == nv::State::ASKED && r.newer && r.there; v.insert(v.begin(), { "nv:", "CHECK FOR UPDATES", there ? r.version : tmx::game_file().version, other, other ? tr("RecompLauncher brings the updates of this game.") : there ? filled(tr("Version %1 is there."), r.version) : tr("Asks the page of the port whether there is a newer version. Nothing is downloaded before you say yes.") }); return v; };
    auto more = o.more; o.more = [more](const string& id, bool match) { return id == "nv:" ? page() : more ? more(id, match) : More{}; }; auto more_ok = o.more_ok; o.more_ok = [more_ok](const string& id) { return id.starts_with("nv") ? ok(id) : more_ok ? more_ok(id) : string(); };
    auto news = o.more_news; o.more_news = [news] { return (news ? news() : 0u) * 31u + (unsigned)nv::state(); };
}
// ---- the notice. Which version was told already stands in a small file beside the settings; the first start only says that the row exists, and asks nothing yet
static string told_file() { const char* u = getenv("TMX_USER"); return u && *u ? string(u) + "/updates.txt" : string(); }
static string told() { string s; if (FILE* f = fopen(told_file().c_str(), "rb")) { char b[64]; const size_t n = fread(b, 1, sizeof b, f); fclose(f); s.assign(b, n); while (!s.empty() && (unsigned char)s.back() <= ' ') s.pop_back(); } return s; }
static void tell(const string& v) { if (FILE* f = fopen(told_file().c_str(), "wb")) { fprintf(f, "%s\n", v.c_str()); fclose(f); } }
void updates_tick(bool main_menu) {
    static int step; static double since; if (step > 2 || !main_menu) return; if (step == 0) {
        const char* t = getenv("TMX_FETCH_FROM"); const bool test = getenv("TMX_SECONDS") || getenv("TMX_PRESS"); if (!nv::has_page() || nv::brought_by_launcher() || told_file().empty() || (test && !t) || pc::value("notify_updates") != "1") { step = 3; return; }      // a test asks nobody
        if (since == 0) { since = seconds(); return; } if (seconds() - since < 2) return; const string was = told(); if (was.empty()) { tell("first"); notice(tr("This game asks once at each start whether there is a new version. PC settings, System, turns that off.")); step = 3; return; } nv::ask(); step = 1; return; }
    if (nv::state() != nv::State::ASKED) return; step = 3; const nv::Release r = nv::found(); if (!r.there || !r.newer || told() == r.version) return; tell(r.version); log("updates: version %s is there", r.version.c_str()); notice(filled(tr("Version %1 is there: PC settings, System, Check for updates."), r.version));
}
}
