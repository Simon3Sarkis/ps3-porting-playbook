// See menu_book.h
#include "menu_book.h"
#include "menu_texts.h"
#include "../../launcher/src/pc_settings.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
namespace tmx::rt::menus {
using std::string; using std::vector;
// The settings whose wrong value can leave the player without a picture. If they work at once the question comes at once, else at the next start
static const char* const kRisky[] = { "monitor", "screen_mode", "window_size" }; static bool risky(const string& k) { for (auto r : kRisky) if (k == r) return true; return false; }
static const char kNotSaved[] = "The settings cannot be saved: settings.ini is write-protected or another program holds it.";
// Five pages as in the port's other games: where the rows of each page of the table go. A page of the table that is not known here goes to SYSTEM, so nothing is ever lost
static const char* const kPages[] = { "DISPLAY", "GRAPHICS", "SOUND", "CONTROLS", "KEYS", "SYSTEM" };
static string page_of(const pc::Row& r) { if (r.key == "overlay" || r.key == "language") return "SYSTEM"; if (r.page == "Display" || r.page == "Performance") return "DISPLAY"; if (r.page == "Graphics" || r.page == "Effects") return "GRAPHICS"; if (r.page == "Audio") return "SOUND"; if (r.page == "Controls") return "CONTROLS"; if (r.page == "Keys") return "KEYS"; return "SYSTEM"; }
static vector<pc::Row> rows_of(const string& page) { vector<pc::Row> v; for (auto& r : pc::rows()) if (page_of(r) == page) v.push_back(r); return v; }
string brief(const string& value, size_t most) {
    string t = value, star; if (t.size() > 2 && !t.compare(t.size() - 2, 2, " *")) { star = " *"; t.resize(t.size() - 2); } if (letters(t) > most) if (size_t a = t.rfind('('); a != string::npos && a) t.resize(t.find_last_not_of(' ', a - 1) + 1);
    if (letters(t) > most) { size_t n = 0, k = 0; while (n < t.size() && (k < most - 3 || ((unsigned char)t[n] & 0xC0) == 0x80)) k += ((unsigned char)t[n++] & 0xC0) != 0x80; t = t.substr(0, n) + "..."; } return t + star;
}
static vector<string> keys_in(const string& list) {                   // "W, Up arrow". The input layer takes four, so what an old file has behind them does nothing and is not shown
    vector<string> v; for (size_t a = 0; a < list.size() && v.size() < (size_t)MOST_KEYS;) { size_t e = std::min(list.find(',', a), list.size()), i = list.find_first_not_of(' ', a), j = list.find_last_not_of(' ', e - 1); string k = i < e ? list.substr(i, j - i + 1) : ""; a = e + 1; if (!k.empty() && _stricmp(k.c_str(), "none") && std::find(v.begin(), v.end(), k) == v.end()) v.push_back(k); } return v;
}
static string joined(const vector<string>& v) { string s; for (auto& k : v) s += (s.empty() ? "" : ", ") + k; return s.empty() ? "none" : s; }
static bool of_the_window(int key) { return key == 0x70 || key == 0x71 || key == 0x7A; }       // F1: the menu over the game, F2: performance display, F11: full screen
string Book::shown_keys(const vector<string>& v) const { string s; for (auto& k : v) s += (s.empty() ? "" : ", ") + tr(out.key_label ? out.key_label(k) : k); return s; }
static int percent_of(const pc::Row& r) { if (r.choices.size() < 5) return -1; int top = 0, now = 0; for (size_t i = 0; i < r.choices.size(); i++) { int v = 0; auto& s = r.choices[i].label; if (i && (sscanf(s.c_str(), "%d%%", &v) != 1 || s.find('%') == string::npos)) return -1; if (!i && s != "Off" && sscanf(s.c_str(), "%d%%", &v) != 1) return -1; top = std::max(top, v); if ((int)i == r.index) now = v; } return top == 100 ? now : -1; }      // a bar only where 100% is all there is
Book::Book(Outside o) : out(std::move(o)) { for (auto k : kRisky) { pc::Row r; if (pc::row(k, r)) at_start[k] = pc::value(k); } }
std::map<string, string> Book::old_picture() const {
    std::map<string, string> m; if (out.check_file.empty()) return m; if (FILE* f = fopen(out.check_file.c_str(), "rb")) { char l[256]; while (fgets(l, sizeof l, f)) { string s(l); while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back(); size_t e = s.find('='); if (e != string::npos && risky(s.substr(0, e))) m[s.substr(0, e)] = s.substr(e + 1); } fclose(f); } return m;
}
void Book::note(const string& key) {                                  // a change that only the next start uses: what this start has is kept until the next one was confirmed
    if (!risky(key) || out.check_file.empty()) return; bool any = false; for (auto& [k, v] : at_start) any |= pc::value(k) != v; if (!any) { remove(out.check_file.c_str()); return; } if (FILE* f = fopen(out.check_file.c_str(), "wb")) { for (auto& [k, v] : at_start) fprintf(f, "%s=%s\n", k.c_str(), v.c_str()); fclose(f); }
}
void Book::open(bool in_match) { match = in_match; stack.clear(); stack.push_back({ TOP, {} }); waiting = false; refused.clear(); build(); }
void Book::open_exit(bool in_match) { match = in_match; stack.clear(); stack.push_back({ EXIT, {}, 1 }); waiting = false; refused.clear(); build(); }
bool Book::open_check() { before = old_picture(); bool differs = false; for (auto& [k, v] : before) differs |= pc::value(k) != v; if (!differs) { if (!before.empty()) remove(out.check_file.c_str()); return false; } match = false; stack.clear(); stack.push_back({ CHECK, {} }); until = 0; left = SECONDS; build(); return true; }
void Book::build() {
    Place& p = stack.back(); View v; items.clear(); auto line = [&](Kind k, const string& key, const string& label, const string& value = {}) { items.push_back({ k, key }); v.lines.push_back({ upper(tr(label)), value }); };
    auto ask = [&](const char* title, const char* yes, const char* no) { v.title = tr(title); v.asks = true; line(YES, {}, yes); line(NO, {}, no); };
    switch (p.what) {
    case TOP: v.title = tr("PC SETTINGS"); for (auto g : kPages) if (string(g) == "SYSTEM" || (string(g) != "KEYS" && !rows_of(g).empty())) line(OPEN, g, g); break;
    case PAGE:
        v.title = tr(p.page == "KEYS" ? "KEYBOARD AND MOUSE" : p.page); for (auto& r : rows_of(p.page)) {
            string value = r.is_key ? shown_keys(keys_in(r.text())) : tr(r.text()); line(r.is_key ? KEY : SETTING, r.key, r.label, r.is_key && value.empty() ? tr("None") : value); Line& l = v.lines.back(); int can = 0; for (size_t i = 0; i < r.choices.size(); i++) can += r.choices[i].unavailable.empty(); l.chooses = !r.is_key && can > 1; l.fixed = !r.is_key && can < 2; l.percent = r.is_key ? -1 : percent_of(r); if (!r.live && pc::restart_needed(r.key)) l.value += " *"; v.defaults = true; }
        if (p.page == "CONTROLS" && !rows_of("KEYS").empty()) line(OPEN, "KEYS", "KEYBOARD AND MOUSE");
        if (match && p.page != "SYSTEM") line(PAGE_DEFAULTS, {}, "DEFAULT");       // the pause menu's line of buttons has no word for it
        if (p.page == "SYSTEM") { if (out.shaders_again) line(SHADERS, {}, "PREPARE SHADERS AGAIN"); if (out.setup_again) line(SETUP, {}, "SETUP AGAIN"); line(DEFAULTS_ALL, {}, "ALL SETTINGS TO DEFAULT"); v.defaults = false; }
        if (pc::restart_needed() && out.restart) line(RESTART, {}, "RESTART THE GAME NOW"); break;
    case EXIT: ask("EXIT GAME", "YES", "NO"); break;
    case KEEP: case CHECK: ask("KEEP THIS PICTURE?", "KEEP", "GO BACK"); v.lines[1].label += "  (" + std::to_string(left) + ")"; break;
    case ALL_DEFAULTS: ask("DEFAULT SETTINGS", "YES", "NO"); break; case SURE: ask("LEAVE THIS MATCH?", "YES", "NO"); break; }
    p.focus = std::clamp(p.focus, 0, std::max((int)items.size() - 1, 0)); v.focus = p.focus; const Item& i = items[(size_t)p.focus]; pc::Row r;
    static const struct { const char *page, *hint; } kAbout[] = { { "DISPLAY", "Window and full screen, frame rate, vertical sync." }, { "GRAPHICS", "How sharp and how rich the picture is." }, { "SOUND", "Sound output and volume." }, { "CONTROLS", "Controllers, button pictures, vibration, mouse." }, { "KEYS", "Every key of the game can be changed." }, { "SYSTEM", "Performance display, language, setup, default settings." } };
    switch (i.kind) {
    case OPEN: for (auto& a : kAbout) if (i.key == a.page) v.hint = tr(a.hint); break;
    case SETTING: if (pc::row(i.key, r)) { auto& c = r.choices[(size_t)std::clamp(r.index, 0, (int)r.choices.size() - 1)]; v.hint = tr(c.tip.empty() ? r.help : c.tip); if (v.lines[(size_t)p.focus].fixed) for (auto& x : r.choices) if (!x.unavailable.empty()) { v.hint = tr(x.unavailable); break; } if (!r.live) v.hint += (v.hint.empty() ? "" : "  ") + tr(pc::restart_needed(r.key) ? "* From the next start." : "Counts from the next start."); } break;
    case KEY: if (pc::row(i.key, r)) { if (waiting) { v.lines[(size_t)p.focus].value = add ? shown_keys(keys_in(r.text())) + ", ..." : "..."; string pad = out.pad_cancels ? out.pad_cancels() : ""; v.hint = filled(tr("Press the key or mouse button for \"%1\".  %2: leave it as it is."), tr(r.label), pad.empty() ? tr("Esc") : tr("Esc") + ", " + pad); } else { v.hint = (r.help.empty() ? "" : tr(r.help) + "  ") + tr("Select: another key.  Right: one more key.  Left: take the last one away."); string twice; for (auto& k : keys_in(r.text())) for (auto& o : pc::key_used_by(k, i.key)) if (o != r.label && twice.find(tr(o)) == string::npos) twice += (twice.empty() ? "" : ", ") + tr(o); if (!twice.empty()) v.hint += "  " + filled(tr("Also used for: %1."), twice); } } break;
    case SHADERS: v.hint = tr("Goes through all shaders of the game and makes what is missing or damaged. The game closes for it and starts again."); break; case SETUP: v.hint = tr("Opens the setup window: another copy of the game, repair, prepare everything again. The game closes for it."); break;
    case PAGE_DEFAULTS: v.hint = tr("Sets everything on this page back to what suits this PC."); break; case DEFAULTS_ALL: v.hint = tr("Sets everything on all pages back to what suits this PC."); break; case RESTART: v.hint = tr("Settings marked with * count from the next start."); break;
    case YES: case NO: v.hint = filled(tr(p.what == EXIT ? (match ? "Do you want to leave the game? This match is lost." : "Do you want to leave the game and go back to the desktop?") : p.what == SURE ? "The game closes for this. This match is lost." : p.what == ALL_DEFAULTS ? "Do you want to set everything on all pages back?" : "Without an answer the old picture comes back in %1 seconds."), std::to_string(left)); break; default: break; }
    if (!refused.empty()) v.hint = refused; seen = std::move(v);
}
Did Book::go(What w, const string& page) { stack.push_back({ w, page, w == EXIT || w == ALL_DEFAULTS || w == SURE ? 1 : 0 }); if (w == KEEP) { until = 0; left = SECONDS; } build(); return Did::OPENED; }
Did Book::back() { if (stack.back().what == KEEP || stack.back().what == CHECK) return answer(false); if (stack.size() < 2) return Did::LEFT; stack.pop_back(); build(); return Did::WENT_BACK; }
Did Book::leave_for(Kind k) { bool ok = pc::save(); if (!ok && k == RESTART && pc::started()) { bool from_question = stack.size() > 1 && stack.back().what == SURE; if (from_question) stack.pop_back(); refused = tr(kNotSaved); build(); return from_question ? Did::WENT_BACK : Did::CHANGED; } auto& f = k == RESTART ? out.restart : k == SETUP ? out.setup_again : out.shaders_again; if (f) f(); return Did::CHANGED; }
Did Book::answer(bool yes) {
    What w = stack.back().what; if (w == SURE) return yes ? leave_for(asked) : back(); if (w == EXIT) { if (yes) { if (out.quit) out.quit(); return Did::NOTHING; } return back(); } if (w == ALL_DEFAULTS) { if (yes) { pc::defaults(); saving = 1; save_at = 0; for (auto k : kRisky) note(k); } stack.pop_back(); build(); return Did::WENT_BACK; }
    if (w == KEEP) { if (!yes) for (auto& [k, v] : before) pc::set_value(k, v); before.clear(); stack.pop_back(); build(); return Did::WENT_BACK; }
    if (w == CHECK) { if (!yes) for (auto& [k, v] : before) pc::set_value(k, v); before.clear(); if (!out.check_file.empty()) remove(out.check_file.c_str()); stack.clear(); if (!yes && pc::restart_needed() && out.restart) out.restart(); return Did::LEFT; } return Did::NOTHING;
}
Did Book::change(int by) {
    const Item i = items[(size_t)stack.back().focus]; pc::Row r; if (i.kind != SETTING || !pc::row(i.key, r)) return Did::NOTHING; int n = (int)r.choices.size(), to = r.index; bool bar = seen.lines[(size_t)stack.back().focus].percent >= 0; for (int k = 0; k < n; k++) { to += by; if (bar && (to < 0 || to >= n)) return Did::NOTHING; to = (to + n) % n; if (r.choices[(size_t)to].unavailable.empty()) break; }
    if (to == r.index || !r.choices[(size_t)to].unavailable.empty()) return Did::NOTHING; string old = pc::value(i.key); if (!pc::set(i.key, to)) return Did::NOTHING; saving = 1; save_at = 0; if (r.live && risky(i.key)) { before = { { i.key, old } }; return go(KEEP); } note(i.key); build(); return Did::CHANGED;
}
Did Book::press(Press p) {
    if (stack.empty() || waiting) return Did::NOTHING; refused.clear(); Place& at = stack.back(); int n = (int)items.size(); const Item i = items[(size_t)at.focus]; pc::Row r;
    switch (p) {
    case Press::UP: case Press::DOWN: if (n < 2) return Did::NOTHING; at.focus = (at.focus + (p == Press::UP ? n - 1 : 1)) % n; build(); return Did::MOVED;
    case Press::LEFT: case Press::RIGHT:
        if (i.kind == KEY && pc::row(i.key, r)) {
            vector<string> k = keys_in(r.text()); if (p == Press::RIGHT) { if (k.size() >= (size_t)MOST_KEYS) { refused = tr("Four keys at most. Left takes the last one away."); build(); return Did::CHANGED; } add = !k.empty(); waiting = true; waiting_until = 0; if (out.capture) out.capture(true); build(); return Did::CHANGED; }
            if (k.empty()) return Did::NOTHING; k.pop_back(); pc::set_keys(i.key, joined(k)); saving = 1; save_at = 0; build(); return Did::CHANGED; }
        return change(p == Press::LEFT ? -1 : 1);
    case Press::OK:
        switch (i.kind) { case OPEN: return go(PAGE, i.key); case SETTING: return change(1); case KEY: add = false; waiting = true; waiting_until = 0; if (out.capture) out.capture(true); build(); return Did::CHANGED; case PAGE_DEFAULTS: return press(Press::DEFAULTS); case QUIT: return go(EXIT); case DEFAULTS_ALL: return go(ALL_DEFAULTS); case YES: return answer(true); case NO: return answer(false); case BACK_LINE: return back();
        case RESTART: case SETUP: case SHADERS: if (!match) return leave_for(i.kind); asked = i.kind; return go(SURE); } return Did::NOTHING;
    case Press::BACK: return back();
    case Press::DEFAULTS: if (at.what != PAGE || !seen.defaults) return Did::NOTHING; for (auto& x : rows_of(at.page)) if (!x.is_key && x.original >= 0 && x.original != x.index) { pc::set(x.key, x.original); note(x.key); } if (at.page == "KEYS") pc::defaults("Keys"); saving = 1; save_at = 0; build(); return Did::CHANGED; }
    return Did::NOTHING;
}
Did Book::point(int line) { if (stack.empty() || waiting || line < 0 || line >= (int)items.size() || line == stack.back().focus) return Did::NOTHING; refused.clear(); stack.back().focus = line; build(); return Did::MOVED; }
void Book::end_waiting() { waiting = false; if (out.capture) out.capture(false); }
bool Book::look_after_saving(double now) {                            // a file that is write-protected would lose every change without a word
    if (!saving || !out.save || !out.saved || stack.back().what == KEEP || stack.back().what == CHECK || waiting) return false; if (saving == 1) { if (!save_at) save_at = now + 0.6; if (now < save_at) return false; out.save(); saving = 2; return false; }
    int how = out.saved(); if (!how) return false; saving = 0; if (how > 0) return false; refused = tr(kNotSaved); build(); return true;
}
bool Book::tick(double now) {
    clock = now; if (stack.empty()) return false; if (look_after_saving(now)) return true; What w = stack.back().what;
    if (w == KEEP || w == CHECK) { if (!until) until = now + SECONDS; int s = std::max(0, (int)ceil(until - now)); if (s == left) return false; left = s; if (!s) { answer(false); return true; } build(); return true; }
    if (!waiting) return false; if (!waiting_until) waiting_until = now + WAITING; int k = out.captured ? out.captured() : 0; if (!k && now < waiting_until) return false;
    end_waiting(); const string key = items[(size_t)stack.back().focus].key; pc::Row r; if (!k) refused = tr("No key was pressed: everything stays as it was."); if (!k || k == CANCELLED || k == 27 || !pc::row(key, r)) { build(); return true; }       // 27: Esc
    string name = out.key_name ? out.key_name(k) : ""; if (name.empty()) refused = tr("This key cannot be used."); else if (of_the_window(k)) refused = filled(tr("%1 cannot be used: this key belongs to the window (F1 menu, F2 performance display, F11 full screen)."), name);
    else { vector<string> all = add ? keys_in(r.text()) : vector<string>(); if (std::find(all.begin(), all.end(), name) == all.end()) all.push_back(name); if (pc::set_keys(key, joined(all))) { saving = 1; save_at = 0; } else refused = tr("This key cannot be used."); } build(); return true;
}
}
