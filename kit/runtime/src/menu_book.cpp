// See menu_book.h
#include "menu_book.h"
#include "input.h"
#include "menu_texts.h"
#include "../../launcher/src/pc_settings.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
namespace tmx::rt::menus {
using std::string; using std::vector;
// The settings whose wrong value can leave the player without a picture. If they work at once the question comes at once, else at the next start. A window or a picture over the whole screen is not one: both use the desktop's own mode
static const char* const kRisky[] = { "monitor" }; static bool risky(const string& k) { for (auto r : kRisky) if (k == r) return true; return false; }
static const char kNotSaved[] = "The settings cannot be saved: settings.ini is write-protected or another program holds it.";
// Six pages as in the port's other games: where the rows of each page of the table go. A page of the table that is not known here goes to SYSTEM, so nothing is ever lost
static const char* const kPages[] = { "DISPLAY", "GRAPHICS", "COLOUR", "SOUND", "CONTROLS", "KEYS", "BUTTONS", "EXTRAS", "SYSTEM" };
static string page_of(const pc::Row& r) { if (r.key == "overlay" || r.key == "language" || r.key == "notify_updates" || r.key == "pause_background" || r.key == "skip_intro") return "SYSTEM"; if (r.page == "Display" || r.page == "Performance") return "DISPLAY"; if (r.page == "Graphics" || r.page == "Effects") return "GRAPHICS"; if (r.page == "Colour") return "COLOUR"; if (r.page == "Extras") return "EXTRAS"; if (r.page == "Audio") return "SOUND"; if (r.page == "Controls") return "CONTROLS"; if (r.page == "Keys") return "KEYS"; if (r.page == "Buttons") return "BUTTONS"; return "SYSTEM"; }
static string title_of(const string& page) { return page == "KEYS" ? "KEYBOARD AND MOUSE" : page == "BUTTONS" ? "CONTROLLER BUTTONS" : page; }
static vector<pc::Row> rows_of(const string& page) { vector<pc::Row> v; for (auto& r : pc::rows()) if (page_of(r) == page) v.push_back(r); return v; }
string brief(const string& value, size_t most) {
    string t = value, star; if (t.size() > 2 && !t.compare(t.size() - 2, 2, " *")) { star = " *"; t.resize(t.size() - 2); } if (letters(t) > most) if (size_t a = t.rfind('('); a != string::npos && a) t.resize(t.find_last_not_of(' ', a - 1) + 1);
    if (letters(t) > most) { size_t n = 0, k = 0; while (n < t.size() && (k < most - 3 || ((unsigned char)t[n] & 0xC0) == 0x80)) k += ((unsigned char)t[n++] & 0xC0) != 0x80; t = t.substr(0, n) + "..."; } return t + star;
}
static vector<string> keys_in(const string& list) {                   // "W, Up arrow". The input layer takes four, so what an old file has behind them does nothing and is not shown
    vector<string> v; for (size_t a = 0; a < list.size() && v.size() < (size_t)MOST_KEYS;) { size_t e = std::min(list.find(',', a), list.size()), i = list.find_first_not_of(' ', a), j = list.find_last_not_of(' ', e - 1); string k = i < e ? list.substr(i, j - i + 1) : ""; a = e + 1; if (!k.empty() && _stricmp(k.c_str(), "none") && std::find(v.begin(), v.end(), k) == v.end()) v.push_back(k); } return v;
}
static bool of_pads(const pc::Row& r) { return r.page == "Buttons"; }
static string plain(double x) { char b[32]; snprintf(b, sizeof b, "%g", x); return b; }
static string joined(const vector<string>& v) { string s; for (auto& k : v) s += (s.empty() ? "" : ", ") + k; return s.empty() ? "none" : s; }
static bool of_the_window(int key) { return key == 0x71 || key == 0x7A; }       // F2: performance display, F11: full screen
string Book::pad_keys(const vector<string>& v) const { string s; for (auto& k : v) s += (s.empty() ? "" : ", ") + tr(out.pad_label(k, false)); return s; }
string Book::shown_keys(const vector<string>& v) const { string s; for (auto& k : v) s += (s.empty() ? "" : ", ") + tr(out.key_label ? out.key_label(k) : k); return s; }
static int percent_of(const pc::Row& r) { if (r.choices.size() < 5) return -1; int top = 0, now = 0; for (size_t i = 0; i < r.choices.size(); i++) { int v = 0; auto& s = r.choices[i].label; if (i && (sscanf(s.c_str(), "%d%%", &v) != 1 || s.find('%') == string::npos)) return -1; if (!i && s != "Off" && sscanf(s.c_str(), "%d%%", &v) != 1) return -1; top = std::max(top, v); if ((int)i == r.index) now = v; } return top == 100 ? now : -1; }      // a bar only where 100% is all there is
Book::Book(Outside o) : out(std::move(o)), tongue(pc::value("language")) { for (auto k : kRisky) { pc::Row r; if (pc::row(k, r)) at_start[k] = pc::value(k); } }
std::map<string, string> Book::old_picture() const {
    std::map<string, string> m; if (out.check_file.empty()) return m; if (FILE* f = fopen(out.check_file.c_str(), "rb")) { char l[256]; while (fgets(l, sizeof l, f)) { string s(l); while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back(); size_t e = s.find('='); if (e != string::npos && risky(s.substr(0, e))) m[s.substr(0, e)] = s.substr(e + 1); } fclose(f); } return m;
}
void Book::note(const string& key) {                                  // a change that only the next start uses: what this start has is kept until the next one was confirmed
    if (!risky(key) || out.check_file.empty()) return; bool any = false; for (auto& [k, v] : at_start) any |= pc::value(k) != v; if (!any) { remove(out.check_file.c_str()); return; } if (FILE* f = fopen(out.check_file.c_str(), "wb")) { for (auto& [k, v] : at_start) fprintf(f, "%s=%s\n", k.c_str(), v.c_str()); fclose(f); }
}
void Book::away_is(const string& page) { if (page == away_now) return; if (!away_now.empty() && out.away) out.away(away_now, false); away_now = page; if (!page.empty() && out.away) out.away(page, true); }
void Book::let_go() { away_is({}); if (waiting) end_waiting(); if (learning) { learning = false; if (out.teach) out.teach(false); } }
void Book::open(bool in_match) { let_go(); match = in_match; stack.clear(); stack.push_back({ TOP, {} }); refused.clear(); build(); }
void Book::open_exit(bool in_match) { let_go(); match = in_match; stack.clear(); stack.push_back({ EXIT, {}, 1 }); refused.clear(); build(); }
void Book::open_more(const string& page, bool in_match) { let_go(); match = in_match; stack.clear(); stack.push_back({ MORE, page, 0 }); refused.clear(); build(); }
string Book::real(const string& key) const { return out.now ? out.now(key) : string(); }
string Book::for_restart() { string s; for (auto& r : pc::rows()) if (pc::restart_needed(r.key)) s += r.key + "=" + pc::value(r.key) + ";"; return s; }
bool Book::open_check() { before = old_picture(); bool differs = false; for (auto& [k, v] : before) differs |= pc::value(k) != v; if (!differs) { if (!out.check_file.empty()) remove(out.check_file.c_str()); return false; } match = false; stack.clear(); stack.push_back({ CHECK, {} }); until = 0; left = SECONDS; build(); return true; }
void Book::build() {
    seen_changes = pc::changes(); const bool unsaved = pc::unsaved();
    if (string t = pc::value("language"); t != tongue) speak_as((tongue = t).c_str());       // our own texts at once
    Place& p = stack.back(); View v; items.clear(); auto line = [&](Kind k, const string& key, const string& label, const string& value = {}) { items.push_back({ k, key }); v.lines.push_back({ upper(tr(label)), value }); };
    auto ask = [&](const char* title, const char* yes, const char* no) { v.title = tr(title); v.asks = true; line(YES, {}, yes); line(NO, {}, no); };
    switch (p.what) {
    case TOP: v.title = tr("PC SETTINGS"); for (auto g : kPages) if (string(g) == "SYSTEM" || (string(g) != "KEYS" && string(g) != "BUTTONS" && !rows_of(g).empty())) line(OPEN, g, g); if (out.more_on_top) for (auto& x : out.more_on_top()) { line(MORE_LINE, x.id, x.label, x.value); if ((int)items.size() - 1 == p.focus) more_hint = x.hint; } if (pc::restart_needed() && out.restart) line(RESTART, {}, "RESTART THE GAME NOW"); if (unsaved) { line(APPLY, {}, "APPLY"); v.apply = true; } if (!out.exit_line.empty() && out.quit) line(QUIT, {}, out.exit_line); break;
    case PAGE: {
        v.title = tr(title_of(p.page)); const bool pads = p.page == "BUTTONS" && out.pad_label; for (auto& r : rows_of(p.page)) {
            string value = pads ? pad_keys(keys_in(r.text())) : r.is_key ? shown_keys(keys_in(r.text())) : tr(r.text()); line(r.is_key ? KEY : SETTING, r.key, pads ? out.pad_label(r.key.substr(4), true) : r.label, r.is_key && value.empty() ? tr("None") : value); Line& l = v.lines.back(); int can = 0; for (size_t i = 0; i < r.choices.size(); i++) can += r.choices[i].unavailable.empty(); if (typing && r.key == typed_row) l.value = typed + "_"; l.chooses = !r.is_key && can > 1 && r.grey.empty(); l.fixed = (!r.is_key && can < 2) || !r.grey.empty(); l.percent = r.is_key ? -1 : percent_of(r); if (!r.live && pc::restart_needed(r.key)) l.value += " *"; v.defaults = true; if (out.more_after) for (auto& x : out.more_after(r.key)) { line(MORE_LINE, x.id, x.label, x.value); if ((int)items.size() - 1 == p.focus) more_hint = x.hint; } }
        if (p.page == "CONTROLS") { for (auto g : { "KEYS", "BUTTONS" }) if (!rows_of(g).empty()) line(OPEN, g, title_of(g)); if (out.teach) line(TEACH, {}, "SET UP A CONTROLLER"); }
        if (p.page == "GRAPHICS" && out.shaders_again) line(SHADERS, {}, "PREPARE SHADERS AGAIN");
        if (match && p.page != "SYSTEM") line(PAGE_DEFAULTS, {}, "DEFAULT");       // the pause menu's line of buttons has no word for it
        if (p.page == "SYSTEM" && out.add_update) line(UPDATE, {}, "GAME VERSION", out.version);
        if (p.page == "SYSTEM" && out.more_on_system) for (auto& x : out.more_on_system()) { line(MORE_LINE, x.id, x.label, x.value); if ((int)items.size() - 1 == p.focus) more_hint = x.hint; }
        if (p.page == "SYSTEM") { if (out.shaders_again) line(SHADERS, {}, "PREPARE SHADERS AGAIN"); if (out.setup_again) line(SETUP, {}, "SETUP AGAIN"); line(DEFAULTS_ALL, {}, "ALL SETTINGS TO DEFAULT"); v.defaults = false; }
        if (unsaved) { line(APPLY, {}, "APPLY"); v.apply = true; } break; }
    case MORE: { More x = out.more(p.page, match); v.title = tr(x.title); v.asks = x.asks; v.away = x.away; more_seen = out.more_news ? out.more_news() : 0; if (const string first = x.lines.empty() ? "" : x.lines[0].id; true) { if (p.page == more_page && first != more_first && x.focus) p.focus = x.focus; more_page = p.page; more_first = first; }      /* the page has become another one while it was open (a licence has come): the line it asks for */ p.focus = std::clamp(p.focus, 0, std::max((int)x.lines.size() - 1, 0)); for (auto& l : x.lines) { line(MORE_LINE, l.id, l.label, l.value); v.lines.back().fixed = l.fixed; v.lines.back().quiet = l.quiet; if ((int)items.size() - 1 == p.focus) more_hint = l.hint; } if (items.empty()) line(MORE_LINE, "<", "GO BACK"), more_hint.clear(); break; }
    case EXIT: ask(out.exit_line.empty() ? "EXIT GAME" : out.exit_line.c_str(), "YES", "NO"); break;
    case KEEP: case CHECK: ask("KEEP THIS PICTURE?", "KEEP", "GO BACK"); v.lines[1].label += "  (" + std::to_string(left) + ")"; break;
    case ALL_DEFAULTS: ask("DEFAULT SETTINGS", "YES", "NO"); break; case SURE: ask(asked == SHADERS ? "PREPARE SHADERS AGAIN?" : match ? "LEAVE THIS MATCH?" : "CLOSE THE GAME?", "YES", "NO"); break; case RESTARTS: ask("RESTART THE GAME?", "RESTART NOW", "LATER"); break; case SAVE: ask("SAVE THE CHANGES?", "YES", "NO"); break; }
    p.focus = std::clamp(p.focus, 0, std::max((int)items.size() - 1, 0)); v.focus = p.focus; const Item& i = items[(size_t)p.focus]; pc::Row r;
    static const struct { const char *page, *hint; } kAbout[] = { { "EXTRAS", "All levels, invincible, endless ammunition. With a saved game of its own." }, { "DISPLAY", "Window and full screen, frame rate, vertical sync." }, { "GRAPHICS", "How sharp and how rich the picture is." }, { "COLOUR", "Brightness and colours of the 3D scene, seen at once." }, { "SOUND", "Sound output and volume." }, { "CONTROLS", "Controllers, button pictures, vibration, mouse." }, { "KEYS", "Every key of the game can be changed." }, { "BUTTONS", "Every button of the controller can be changed." }, { "SYSTEM", "Performance display, language, setup, default settings." } };
    switch (i.kind) {
    case QUIT: v.hint = tr("Closes the game and goes back to the desktop. You are asked first."); break;
    case OPEN: for (auto& a : kAbout) if (i.key == a.page) v.hint = tr(a.hint); break;
    case SETTING: if (pc::row(i.key, r)) { auto& c = r.choices[(size_t)std::clamp(r.index, 0, (int)r.choices.size() - 1)]; v.hint = tr(c.tip.empty() ? r.help : c.tip); if (r.from < r.to) v.hint = typing ? filled(tr("Type a number from %1, then Enter.  Esc: leave it as it is."), plain(r.from) + " - " + plain(r.to)) : v.hint + "  " + tr("Left, right: one less or more.  Select: type a number."); if (!r.grey.empty()) { v.hint = tr(r.grey); break; } if (v.lines[(size_t)p.focus].fixed) for (auto& x : r.choices) if (!x.unavailable.empty()) { v.hint = tr(x.unavailable); break; } if (!r.live) v.hint += (v.hint.empty() ? "" : "  ") + tr(pc::restart_needed(r.key) ? "* From the next start." : "Counts from the next start."); if (told_now = real(i.key); !told_now.empty()) v.hint += (v.hint.empty() ? "" : "  ") + told_now; } break;
    case KEY: if (pc::row(i.key, r) && of_pads(r)) { const string own = out.pad_label ? tr(out.pad_label(i.key.substr(4), true)) : ""; if (waiting) { v.lines[(size_t)p.focus].value = "..."; v.hint = filled(tr("Press the button of your controller that is to do the job of %1.  Esc, or wait: leave it as it is."), own); } else v.hint = (r.help.empty() ? string() : tr(r.help) + "  ") + tr("Select: another button; the two change places."); break; }
        if (pc::row(i.key, r)) { if (waiting) { v.lines[(size_t)p.focus].value = add ? shown_keys(keys_in(r.text())) + ", ..." : "..."; string pad = out.pad_cancels ? out.pad_cancels() : ""; v.hint = filled(tr("Press the key or mouse button for \"%1\".  %2: leave it as it is."), tr(r.label), pad.empty() ? tr("Esc") : tr("Esc") + ", " + pad); } else { v.hint = (r.help.empty() ? "" : tr(r.help) + "  ") + tr("Select: another key.  Right: one more key.  Left: take the last one away."); string twice; for (auto& k : keys_in(r.text())) for (auto& o : pc::key_used_by(k, i.key)) if (o != r.label && twice.find(tr(o)) == string::npos) twice += (twice.empty() ? "" : ", ") + tr(o); if (!twice.empty()) v.hint += "  " + filled(tr("Also used for: %1."), twice); } } break;
    case TEACH: v.hint = tr("For a controller that does nothing or has its buttons mixed up: you are asked for one button after the other."); break; case MORE_LINE: v.hint = more_hint; break; case SHADERS: v.hint = tr("Throws the finished shaders away and makes all of them new, if the picture has faults or stutters. The game starts again for it."); break; case SETUP: v.hint = tr("Opens the setup window: another copy of the game, repair, prepare everything again. The game closes for it."); break;
    case UPDATE: v.hint = tr(out.version == "1.06" ? "The last update of the game, 1.06, is there. Select to choose another copy of it. The game closes for it; saves and settings stay." : "The game runs without update 1.06: some things may not work. Select to add the update. The game closes for it; saves and settings stay."); break;
    case APPLY: v.hint = tr("Keeps the changes. Without it everything goes back to what it was when you leave."); break; case PAGE_DEFAULTS: v.hint = tr("Sets everything on this page back to what suits this PC."); break; case DEFAULTS_ALL: v.hint = tr("Sets everything on all pages back to what suits this PC."); break; case RESTART: v.hint = tr("Settings marked with * count from the next start."); break;
    case YES: case NO: if (p.what == RESTARTS) { v.hint = tr("Some changes take effect after a restart.") + (match ? "  " + tr("This match is lost with it.") : ""); break; } v.hint = filled(tr(p.what == EXIT ? (match ? out.exit_lost.empty() ? "Do you want to leave the game? This match is lost." : out.exit_lost.c_str() : "Do you want to leave the game and go back to the desktop?") : p.what == SAVE ? "Do you want to save the changes?" : p.what == SURE ? (asked == SHADERS ? (match ? "This match is lost. The game starts again and shows how far it is; it takes some minutes at most, and Esc stops it." : "The game starts again and shows how far it is. It takes some minutes at most, and Esc stops it.") : match ? "The game closes for this. This match is lost." : "The game closes for this. Saved games and settings stay.") : p.what == ALL_DEFAULTS ? "Do you want to set everything on all pages back?" : "Without an answer the old picture comes back in %1 seconds."), std::to_string(left)); break; default: break; }
    if (learning) { bool over = false; v.hint = out.teaching(over); v.lines[(size_t)p.focus].value = "..."; } if (!refused.empty()) v.hint = refused; seen = std::move(v); away_is(seen.away ? p.page : string());
}
Did Book::go(What w, const string& page) { stack.push_back({ w, page, w == EXIT || w == ALL_DEFAULTS || w == SURE || (w == RESTARTS && match) ? 1 : 0 }); if (w == KEEP) { until = 0; left = SECONDS; } build(); return Did::OPENED; }
Did Book::ask_save(Then t) { then = t; return go(SAVE); }
Did Book::more_line(const string& id) {
    if (id == "saves" && pc::unsaved()) return ask_save(STAY);       // this page may restart the game: first what is to become of the changes
    const string to = out.more_ok && !id.empty() ? out.more_ok(id) : ""; if (to.empty()) { build(); return id.empty() ? Did::NOTHING : Did::CHANGED; } if (to == "<") return back(); if (to == "=") return leave_for(RESTART); if (to == "?") return begin(RESTART); if (to == "!") return begin(RENEW); stack.push_back({ MORE, to, out.more ? out.more(to, match).focus : 0 }); build(); return Did::OPENED;
}
Did Book::back() {
    const What w = stack.back().what; if (w == KEEP || w == CHECK || w == RESTARTS) return answer(false); if (w == SAVE) { stack.pop_back(); build(); return Did::WENT_BACK; }       // neither yes nor no: the page stays as it is
    if ((w == PAGE || w == TOP) && pc::unsaved()) return ask_save(STEP_BACK);
    if (stack.size() < 2) { if (string s = for_restart(); w == TOP && out.restart && !s.empty() && s != answered) { answered = s; return go(RESTARTS); } return Did::LEFT; }       // once, at the end, for everything that was changed
    stack.pop_back(); build(); return Did::WENT_BACK;
}
void Book::back_out() { while (stack.size() > 1) stack.pop_back(); build(); }
Did Book::leave_all() {
    if (stack.empty()) return Did::LEFT; let_go(); if (stack.back().what == KEEP) answer(false); if (stack.back().what == SAVE) { then = LEAVE; return Did::NOTHING; } if (pc::unsaved()) return ask_save(LEAVE); back_out(); return Did::LEFT;
}
Did Book::begin(Kind k) { asked = k; if (match || k != RESTART) return go(SURE); return pc::unsaved() ? ask_save(GO_ON) : leave_for(k); }      // what closes the game: first whether, then the changes
Did Book::leave_for(Kind k) { auto& f = k == RESTART ? out.restart : k == SETUP ? out.setup_again : k == UPDATE ? out.add_update : k == RENEW ? out.renew : out.shaders_again; if (f) f(); return Did::CHANGED; }
Did Book::answer(bool yes) {
    What w = stack.back().what;
    if (w == SAVE) {
        stack.pop_back(); if (yes) { if (!pc::save()) { refused = tr(kNotSaved); if (stack.back().what == SURE) stack.pop_back(); build(); return Did::WENT_BACK; } } else { pc::revert(); for (auto k : kRisky) note(k); }
        switch (then) {
        case STAY: break; case STEP_BACK: return back(); case LEAVE: back_out(); return Did::LEFT; case END: if (out.quit) out.quit(); build(); return Did::NOTHING;
        case GO_ON: if (stack.back().what == SURE) stack.pop_back(); build(); if (asked == RESTART && !pc::restart_needed()) break; return leave_for(asked); } build(); return Did::WENT_BACK; }       // a restart that nothing needs any more is not made
    if (w == RESTARTS) { if (yes) return leave_for(RESTART); stack.pop_back(); build(); return Did::LEFT; } if (w == SURE) return !yes ? back() : pc::unsaved() ? ask_save(GO_ON) : leave_for(asked); if (w == EXIT) { if (yes && pc::unsaved()) return ask_save(END); if (yes) { if (out.quit) out.quit(); return Did::NOTHING; } return back(); } if (w == ALL_DEFAULTS) { if (yes) { pc::defaults(); for (auto k : kRisky) note(k); } stack.pop_back(); build(); return Did::WENT_BACK; }
    if (w == KEEP) { if (!yes) for (auto& [k, v] : before) pc::set_value(k, v); before.clear(); stack.pop_back(); build(); return Did::WENT_BACK; }
    if (w == CHECK) { if (!yes) for (auto& [k, v] : before) pc::keep(k, v); before.clear(); if (!out.check_file.empty()) remove(out.check_file.c_str()); stack.clear(); if (!yes && pc::restart_needed() && out.restart) out.restart(); return Did::LEFT; } return Did::NOTHING;
}
Did Book::change(int by) {
    if (const Item i = items[(size_t)stack.back().focus]; i.kind == SETTING) if (pc::Row r; pc::row(i.key, r) && r.from < r.to && r.grey.empty()) { if (!pc::step(i.key, by, clock)) return Did::NOTHING; note(i.key); build(); return Did::CHANGED; }
    const Item i = items[(size_t)stack.back().focus]; pc::Row r; if (i.kind != SETTING || !pc::row(i.key, r) || !r.grey.empty()) return Did::NOTHING; int n = (int)r.choices.size(), to = r.index; bool bar = seen.lines[(size_t)stack.back().focus].percent >= 0; for (int k = 0; k < n; k++) { to += by; if (bar && (to < 0 || to >= n)) return Did::NOTHING; to = (to + n) % n; if (r.choices[(size_t)to].unavailable.empty()) break; }
    if (to == r.index || !r.choices[(size_t)to].unavailable.empty()) return Did::NOTHING; string old = pc::value(i.key); if (!pc::set(i.key, to)) return Did::NOTHING; if (r.live && risky(i.key)) { before = { { i.key, old } }; return go(KEEP); } note(i.key); build(); return Did::CHANGED;
}
// The chosen line is a number. Such a row needs a quick repeat while left or right is held; a menu whose own repeat is slow gives it itself (every 0.06 s after 0.35 s)
bool Book::on_number() const { if (stack.empty() || waiting || learning || seen.away) return false; const Item& i = items[(size_t)stack.back().focus]; pc::Row r; return i.kind == SETTING && pc::row(i.key, r) && r.grey.empty() && r.from < r.to; }
Did Book::press(Press p) {
    if (!stack.empty() && seen.away && out.away_press) { const Did d = out.away_press(stack.back().page, p); return d == Did::WENT_BACK ? back() : d; }
    if (stack.empty() || waiting || learning) return Did::NOTHING; refused.clear(); Place& at = stack.back(); int n = (int)items.size(); const Item i = items[(size_t)at.focus]; pc::Row r;
    switch (p) {
    case Press::UP: case Press::DOWN: if (n < 2) return Did::NOTHING; at.focus = (at.focus + (p == Press::UP ? n - 1 : 1)) % n; build(); return Did::MOVED;
    case Press::LEFT: case Press::RIGHT:
        if (i.kind == KEY && pc::row(i.key, r) && of_pads(r)) return Did::NOTHING;
        if (i.kind == KEY && pc::row(i.key, r)) {
            vector<string> k = keys_in(r.text()); if (p == Press::RIGHT) { if (k.size() >= (size_t)MOST_KEYS) { refused = tr("Four keys at most. Left takes the last one away."); build(); return Did::CHANGED; } add = !k.empty(); waiting = true; waiting_until = 0; if (out.capture) out.capture(true); build(); return Did::CHANGED; }
            if (k.empty()) return Did::NOTHING; k.pop_back(); pc::set_keys(i.key, joined(k)); build(); return Did::CHANGED; }
        return change(p == Press::LEFT ? -1 : 1);
    case Press::OK:
        switch (i.kind) { case OPEN: return go(PAGE, i.key); case SETTING: if (pc::row(i.key, r) && r.from < r.to && r.grey.empty() && out.capture) { typing = waiting = true; typed.clear(); typed_row = i.key; waiting_until = 0; out.capture(true); build(); return Did::CHANGED; } return change(1); case KEY: { add = false; waiting = true; waiting_until = 0; const bool pad = pc::row(i.key, r) && of_pads(r); if (pad && out.capture_pad) out.capture_pad(true); else if (out.capture) out.capture(true); build(); return Did::CHANGED; } case TEACH: learning = true; refused.clear(); if (out.teach) out.teach(true); build(); return Did::CHANGED; case PAGE_DEFAULTS: return press(Press::DEFAULTS); case QUIT: return go(EXIT); case MORE_LINE: return i.key == "<" ? back() : more_line(i.key); case DEFAULTS_ALL: return go(ALL_DEFAULTS); case YES: return answer(true); case NO: return answer(false); case BACK_LINE: return back();
        case APPLY: return ask_save(STAY); case RESTART: case SETUP: case UPDATE: case SHADERS: return begin(i.kind); } return Did::NOTHING;
    case Press::BACK: return back();
    case Press::APPLY: return (at.what == PAGE || at.what == TOP) && pc::unsaved() ? ask_save(STAY) : Did::NOTHING;
    case Press::DEFAULTS: if (at.what != PAGE || !seen.defaults) return Did::NOTHING; for (auto& x : rows_of(at.page)) if (!x.is_key && x.grey.empty() && x.original >= 0 && x.original != x.index) { pc::set(x.key, x.original); note(x.key); } if (at.page == "KEYS") pc::defaults("Keys"); if (at.page == "BUTTONS") pc::defaults("Buttons"); build(); return Did::CHANGED; }
    return Did::NOTHING;
}
Did Book::point(int line) { if (stack.empty() || waiting || learning || line < 0 || line >= (int)items.size() || line == stack.back().focus) return Did::NOTHING; refused.clear(); stack.back().focus = line; build(); return Did::MOVED; }
void Book::end_waiting() { waiting = typing = false; if (out.capture) out.capture(false); }
bool Book::tick(double now) {
    clock = now; if (stack.empty()) return false; What w = stack.back().what; if (out.more_at) out.more_at(w == MORE && items[(size_t)stack.back().focus].kind == MORE_LINE ? items[(size_t)stack.back().focus].key : string(), now);
    if (w == KEEP || w == CHECK) { if (!until) until = now + SECONDS; int s = std::max(0, (int)ceil(until - now)); if (s == left) return false; left = s; if (!s) { answer(false); return true; } build(); return true; }
    if (learning) { bool over = false; const string now_said = out.teaching(over); if (over) { learning = false; if (out.teach) out.teach(false); refused = now_said; build(); return true; } if (now_said == seen.hint) return false; build(); return true; }
    if (w == MORE && out.more_news && out.more_news() != more_seen) { build(); return true; }
    if (w == MORE && out.more_news && out.more_news() != more_seen) { build(); return true; }
    if (!waiting) { if (seen_changes != pc::changes()) { build(); return true; } const Item& i = items[(size_t)stack.back().focus]; if (i.kind == SETTING && refused.empty() && real(i.key) != told_now) { build(); return true; } return false; } if (!waiting_until) waiting_until = now + WAITING; int k = out.captured ? out.captured() : 0; if (!k && now < waiting_until) return false;
    if (typing && k == tmx::input::NUMPAD_ENTER) k = 13;
    if (typing) {                                                     // a number, digit by digit. Enter, a click or a long wait ends it
        const int digit = k >= '0' && k <= '9' ? k - '0' : k >= 0x60 && k <= 0x69 ? k - 0x60 : -1; const bool point = k == 0x6E || k == 0xBC || k == 0xBE;
        if (digit >= 0 || point || k == 8 || (k && k != CANCELLED && k != 27 && k != 13 && k != 1)) { if (digit >= 0 && typed.size() < 6) typed += (char)('0' + digit); if (point && !typed.empty() && typed.find('.') == string::npos) typed += '.'; if (k == 8 && !typed.empty()) typed.pop_back(); waiting_until = now + WAITING; out.capture(true); build(); return true; }
        const string row = typed_row, v = k == CANCELLED || k == 27 ? string() : typed; end_waiting(); pc::Row r; if (!v.empty() && pc::row(row, r)) { if (pc::set_value(row, plain(std::round(atof(v.c_str()) * 10) / 10))) note(row); else if (atof(v.c_str()) < r.from || atof(v.c_str()) > r.to) refused = filled(tr("Only from %1."), plain(r.from) + " - " + plain(r.to)); } build(); return true; }
    end_waiting(); const string key = items[(size_t)stack.back().focus].key; pc::Row r; if (!k) refused = tr("No key was pressed: everything stays as it was."); if (!k || k == CANCELLED || k == 27 || !pc::row(key, r)) { build(); return true; }       // 27: Esc
    if (of_pads(r)) {                                                 // whose button that was gets the one this row had, so none is lost
        const string name = out.key_name ? out.key_name(k) : "", old = joined(keys_in(r.text())); if (name.empty()) { refused = tr("No button of a controller was pressed: everything stays as it was."); build(); return true; } if (keys_in(r.text()) == vector<string>{ name }) { build(); return true; }
        for (auto& o : pc::rows("Buttons")) if (auto have = keys_in(o.text()); o.key != key && std::find(have.begin(), have.end(), name) != have.end()) { std::erase(have, name); for (auto& x : keys_in(old)) if (x != name && std::find(have.begin(), have.end(), x) == have.end()) have.push_back(x); pc::set_keys(o.key, joined(have)); } pc::set_keys(key, name); build(); return true; }
    string name = out.key_name ? out.key_name(k) : ""; if (name.empty()) refused = tr("This key cannot be used."); else if (of_the_window(k)) refused = filled(tr("%1 cannot be used: this key belongs to the window (F2 performance display, F11 full screen)."), name);
    else { vector<string> all = add ? keys_in(r.text()) : vector<string>(); if (std::find(all.begin(), all.end(), name) == all.end()) all.push_back(name); if (!pc::set_keys(key, joined(all))) refused = tr("This key cannot be used."); } build(); return true;
}
}
