// same_rule_test.exe FOLDER [FILES]      menus and setup (Ini in options.cpp) against the game's own reader: when settings.ini holds a name several times, all of them must take the same entry. The game's settings_load() is asked, not a copy of its rule.
// same_rule_test.exe --read FOLDER       what the game takes out of FOLDER/settings.ini, a line each: part/name = value. For other tests
#include "rt.h"
#include "input.h"
#include "options.h"
#define TMX_SETTINGS_RULE_ONLY
#include "../../runtime/src/settings.cpp"
#include <cstdarg>
#include <filesystem>
#include <map>
#include <random>
#include <windows.h>
namespace tmx::rt { Paths paths; void log(const char*, ...) {} void settings_load(); static int wrongs; void settings_wrong(const std::string&) { wrongs++; } }
using namespace tmx; using rt::paths; using std::string; using Values = std::map<string, string>; static int checks, failed;
static void check(bool ok, const char* what, const string& more = "") { checks++; if (!ok && failed++ < 12) printf("FAILED: %s   %s\n", what, more.c_str()); }
static string key_of(const input::Option& o) { return o.name.starts_with("key.") ? "keys/" + o.name.substr(4) : o.name.starts_with("pad.") ? "buttons/" + o.name.substr(4) : "controls/" + o.name; }
static string name_of(const string& key) { return key.starts_with("keys/") ? "key." + key.substr(5) : key.starts_with("buttons/") ? "pad." + key.substr(8) : key.substr(9); }
static Values game(const string& text) {                               // the file on the drive, then as at the start of the game
    for (auto& s : rt::kSettings) _putenv_s(s.variable, ""); for (auto& o : input::options()) input::set(o.name, o.standard); FILE* f = fopen((paths.user + "/settings.ini").c_str(), "wb"); if (!f || fwrite(text.data(), 1, text.size(), f) != text.size()) printf("cannot write\n"), exit(2); fclose(f);      // not ui::write_file: that waits for the drive each time
    rt::settings_load(); Values v; for (auto& s : rt::kSettings) if (const char* x = getenv(s.variable); x && *x) v[string(s.part) + "/" + s.name] = x; for (auto& o : input::options()) v[key_of(o)] = o.value; return v;
}
static string layer(const string& key, const string& value) { const string n = name_of(key), was = input::get(n); string r = input::set(n, rt::lower(value)) ? input::get(n) : "?"; input::set(n, was); return r; }      // in the layer's own words
static void same(const Values& g, const ui::Ini& i, const string& text, const char* what) {
    for (auto& s : rt::kSettings) { const string k = string(s.part) + "/" + s.name; string v; const bool there = i.find(s.part, s.name, v); auto x = g.find(k); if (x != g.end()) check(there && rt::lower(v) == x->second, what, k + ": the game " + x->second + ", the menu " + (there ? v : "nothing") + "\n" + text); else check(!there || !rt::fits(s, rt::lower(v)), what, k + ": the game nothing, the menu " + v + "\n" + text); }
    for (auto& o : input::options()) { const string k = key_of(o); string v; if (o.name == "triggers" || !i.find(k.substr(0, k.find('/')), k.substr(k.find('/') + 1), v)) continue; const string l = layer(k, v); if (l != "?") check(l == g.at(k), what, k + ": the game " + g.at(k) + ", the menu " + v + "\n" + text); else check(g.at(k) == o.standard, what, k + ": the menu says " + v + ", which the game cannot use, and the game " + g.at(k) + "\n" + text); }
}
int main(int n, char** a) {
    if (n < 2) return printf("same_rule_test.exe FOLDER [FILES] | --read FOLDER\n"), 2; if (n > 2 && !strcmp(a[1], "--read")) { std::error_code e; std::filesystem::path d = std::filesystem::temp_directory_path(e) / ("same_rule_" + std::to_string(GetCurrentProcessId())); std::filesystem::create_directories(d, e); string t; if (!ui::read_file((std::filesystem::path(a[2]) / "settings.ini").wstring(), t)) return printf("cannot read\n"), 2; paths.user = d.generic_string(); for (auto& [k, v] : game(t)) printf("%s = %s\n", k.c_str(), v.c_str()); std::filesystem::remove_all(d, e); return 0; }
    std::error_code e; std::filesystem::create_directories(a[1], e); paths.user = std::filesystem::path(a[1]).generic_string(); const int files = n > 2 ? atoi(a[2]) : 600;
    // by hand: what the review found
    auto fps = [](const string& t) { auto g = game(t); ui::Ini i; i.parse(t); string v; i.find("picture", "fps", v); check(v == g["picture/fps"], "fps", t); return g["picture/fps"]; };
    check(fps("[picture]\nfps = 144\n[game]\n[picture]\nfps = 120\n") == "144", "the first one counts"); check(fps("[picture]\nfps = 144\nfps = 120\n") == "144", "also inside one part"); check(fps("[picture]\nfps = 144\n[picture]\nfps = nonsense\n") == "144", "a later one that cannot be used takes nothing away"); check(fps("[picture]\nfps = nonsense\n[picture]\nfps = 120\n") == "120", "the first one that can be used"); check(game("[controls]\nvibration = 25\n[controls]\nvibration = 50\n")["controls/vibration"] == "50", "in the input layer's parts the last one"); check(game("[controls]\nvibration = 25\n[controls]\nvibration = 999\n")["controls/vibration"] == "25", "of those that it takes");
    // thousands of files: parts several times, names several times, values right and wrong
    std::mt19937 r(7); auto any = [&](size_t k) { return (size_t)(r() % k); }; std::vector<input::Option> layer_ = input::options(); const string bad[] = { "", "nonsense", "-5", "99999", "1.5", "W,", ",", "Pad nothing", "none", "0", "1", "on", "off" };
    auto value = [&](const rt::Setting& s) -> string { if (any(4) == 0) return bad[any(std::size(bad))]; if (s.kind == 0) return any(2) ? "1" : "0"; if (s.kind == 2) return any(2) ? "1280x720" : "2560x1440"; if (s.kind == 4) return any(2) ? "auto" : "21:9"; if (s.kind == 5) { const char* v[] = { "30", "120", "144", "unlimited", "Display" }; return v[any(5)]; } if (s.kind == 6) return any(2) ? "auto" : "1000"; if (s.kind == 1) { char b[32]; snprintf(b, sizeof b, "%g", s.low + (s.high - s.low) * (double)any(5) / 4); return b; } string t = s.text; t = t.substr(t.rfind(':') + 1) + ","; std::vector<string> w; for (size_t p = 0, q; (q = t.find(',', p)) != t.npos; p = q + 1) w.push_back(rt::trim(t.substr(p, q - p))); return w[any(w.size())]; };
    auto key = [&](bool pad) { string v; for (size_t k = 1 + any(3); k--;) { string x; while (x.empty() || (x[0] == 'P' && x.starts_with("Pad ")) != pad) x = input::key_name(pad ? input::PAD_CODE + (int)any(26) : 1 + (int)any(600)); v += (v.empty() ? "" : any(2) ? ", " : ",") + x; } return v; };
    for (int f = 0; f < files; f++) {
        string t = any(5) ? "" : "\xEF\xBB\xBF"; const char* nl = any(3) ? "\n" : "\r\n"; std::vector<std::pair<string, string>> used;
        for (size_t p = 2 + any(6); p--;) {
            const size_t what = any(6); const char* parts[] = { "picture", "sound", "game", "controls", "keys", "buttons" }; string part = parts[what], shown = part; if (!any(4)) shown[0] -= 32; t += "[" + shown + "]" + (any(5) ? "" : "   ; a word beside it") + nl;
            for (size_t k = any(7); k--;) {
                string name, v; if (what < 3) { const rt::Setting* s; do s = &rt::kSettings[any(std::size(rt::kSettings))]; while (part != s->part || (what == 0 && any(3) && strcmp(s->name, "fps") && strcmp(s->name, "resolution") && strcmp(s->name, "effects"))); name = s->name; v = value(*s); }
                else { const input::Option* o; do o = &layer_[any(layer_.size())]; while (!key_of(*o).starts_with(part + "/") || (what > 3 && any(8) && o->name != "key.fire" && o->name != "key.photo" && o->name != "pad.cross" && o->name != "pad.photo")); name = key_of(*o).substr(part.size() + 1); v = !any(4) ? bad[any(std::size(bad))] : what > 3 ? key(what == 5) : o->choices.empty() ? std::to_string(o->from + (int)any((size_t)(o->to - o->from + 1))) : o->choices[any(o->choices.size())]; }
                if (!any(5)) name[0] = (char)toupper(name[0]); if (v.find(';') != v.npos) v = "none"; t += name + (any(2) ? " = " : "=") + v + (any(3) ? "" : "   ; why") + nl; used.push_back({ part, name }); }
            if (any(2)) t += nl; }
        const Values g = game(t); ui::Ini i; i.parse(t); same(g, i, t, "read"); const string joined = i.text(); const Values h = game(joined); check(h == g, "joined: the game takes the same as before", t + "\n--- joined:\n" + joined); ui::Ini j; j.parse(joined); check(!j.joined && j.text() == joined, "joined once, then nothing changes", joined);
        if (!used.empty()) { auto& [part, name] = used[any(used.size())]; const rt::Setting* s = nullptr; for (auto& x : rt::kSettings) if (part == x.part && rt::lower(name) == x.name) s = &x; if (s) { string v; do v = value(*s); while (!rt::fits(*s, rt::lower(v))); i.set(part, name, v); Values w = g; w[part + "/" + s->name] = rt::lower(v); check(game(i.text()) == w, "a change in the menu is what the game takes, and nothing else changes", t + "\n--- set " + name + " = " + v + ":\n" + i.text()); } }
    }
    for (int c = 1; c < 600; c++) if (string k = input::key_name(c); !k.empty()) { const bool pad = k.starts_with("Pad "); const string p = pad ? "buttons" : "keys", t = "[" + p + "]\nphoto = F9\nphoto = " + k + "\n"; if (k.find(';') != k.npos) continue; const Values g = game(pad ? "[buttons]\nphoto = Pad L1\nphoto = " + k + "\n" : t); ui::Ini i; i.parse(pad ? "[buttons]\nphoto = Pad L1\nphoto = " + k + "\n" : t); string v; i.find(p, "photo", v); check(layer(p + "/photo", v) == g.at(p + "/photo"), "every key's name", k + ": the menu " + v + ", the game " + g.at(p + "/photo")); }
    for (auto& s : rt::kSettings) _putenv_s(s.variable, ""); printf("%d files, %d checks, %d failed\n", files, checks, failed); return failed != 0;
}
