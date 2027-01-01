// The reader of game.txt for the program: see game_file.h, and tools/game_file.py for the same in Python with all explanations. Both give the same words for the same mistake.
#include "game_file.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#pragma comment(lib, "user32")
namespace tmx {
namespace {
using std::string; using std::string_view; using Lines = std::vector<string>;
struct Key { const char *name; char many; const char* form; }; struct Kind { const char* name; char many; bool named; std::vector<Key> keys; };      // many: 1 one, 0 at most one, + one or more, * any number
const std::vector<Kind>& kinds() {
    static const std::vector<Kind> all = {
        { "game", '1', false, { { "title", '1', "text" }, { "title_id", '1', "title_id" }, { "program", '1', "name" }, { "short_name", '1', "word" }, { "version", '1', "word" }, { "icon", '1', "path" }, { "edition", '1', "text" }, { "edition_short", '1', "text" }, { "what_to_bring", '1', "text" },
            { "same_disc", '*', "title_id" }, { "other_edition", '*', "text" }, { "sounds_like", '0', "small" }, { "lost_by_leaving", '0', "text" }, { "copy_size", '0', "text" }, { "page", '0', "page" }, { "careful_waits", '0', "yes" }, { "profile", '0', "list" } } },
        { "program", '+', true, { { "start", '1', "guest" }, { "file", '1', "exe" }, { "sha1", '1', "sha1" }, { "bytes", '1', "number" }, { "from", '1', "from" }, { "or_from", '0', "sized" }, { "started_by", '0', "starter" }, { "code", '1', "code" }, { "spu", '1', "exe" }, { "hooks", '0', "list" }, { "patches", '0', "list" }, { "frame", '0', "list" } } },
        { "system", '1', false, { { "version", '1', "version" } } },
        { "library", '*', true, { { "file", '1', "prx" }, { "sha1", '1', "sha1" }, { "bytes", '1', "number" }, { "from", '1', "from" }, { "place", '1', "hex" }, { "imports_from", '1', "number" } } },
        { "data", '*', true, { { "file", '1', "path" }, { "sha1", '1', "sha1" }, { "bytes", '1', "number" }, { "from", '1', "from" } } },
        { "update", '0', false, { { "version", '1', "version" }, { "must_have", '*', "sized" }, { "package", '*', "package" }, { "from_maker", '*', "maker" } } },
        { "extra", '0', false, { { "title", '1', "text" }, { "about", '1', "text" }, { "program", '1', "word" }, { "sha1", '1', "sha1" }, { "bytes", '1', "number" }, { "hooks", '0', "list" }, { "patches", '0', "list" }, { "natives", '0', "list" }, { "repairs", '0', "list" }, { "package", '*', "content" } } },
        { "disc", '1', false, { { "longest_name", '1', "number" }, { "names", '0', "list" }, { "sample", '*', "sized" }, { "split_sample", '*', "sized" } } },
        { "pictures", '0', false, { { "states", '0', "list" }, { "places", '0', "list" } } },
        { "spu", '0', false, { { "sizes", '0', "list" }, { "natives", '0', "list" }, { "repairs", '0', "list" }, { "not_in_picture", '0', "words" }, { "policies_apart", '0', "yes" } } },
        { "threads", '0', false, { { "second_cache", '0', "words" }, { "sound", '0', "words" } } },
        { "folders", '0', false, { { "renamed", '*', "renamed" } } },
        { "start", '0', false, { { "set", '*', "variable" } } },
    }; return all;
}
// ---- forms
bool digit(char c) { return c >= '0' && c <= '9'; } bool small(char c) { return c >= 'a' && c <= 'z'; } bool big(char c) { return c >= 'A' && c <= 'Z'; }
template <class F> bool all_of(string_view s, F f) { for (char c : s) if (!f(c)) return false; return !s.empty(); }
bool is_word(string_view s) { return all_of(s, [](char c) { return digit(c) || small(c) || big(c) || strchr("_.-", c); }); }
bool is_name(string_view s) { return all_of(s, [](char c) { return !strchr("\\/:*?\"<>|", c); }) && s.back() != '.' && s.back() != ' '; }
bool is_path(string_view s) {
    if (s.empty() || s[0] == '/' || !all_of(s, [](char c) { return !strchr("\\:*?\"<>|\t", c); }) || strchr("/. ", s.back())) return false;
    for (size_t a = 0; a <= s.size();) { size_t b = std::min(s.find('/', a), s.size()); string_view x = s.substr(a, b - a); if (x.empty() || x == "." || x == "..") return false; a = b + 1; } return true;
}
bool is_number(string_view s) { return s.size() <= 18 && s != "0" && !s.empty() && s[0] != '0' && all_of(s, digit); }
bool is_version(string_view s) { return s.size() == 5 && digit(s[0]) && digit(s[1]) && s[2] == '.' && digit(s[3]) && digit(s[4]); }
bool is_sum(string_view s) { return s.size() == 40 && all_of(s, [](char c) { return digit(c) || (c >= 'a' && c <= 'f'); }); }
bool split(string_view s, string_view& a, string_view& b) { size_t x = s.find(' '); if (x == s.npos) return false; a = s.substr(0, x); size_t y = s.find_first_not_of(' ', x); b = y == s.npos ? string_view() : s.substr(y); return !b.empty(); }      // the first word and the rest
std::vector<string> words(string_view s) { std::vector<string> v; string_view a, b; while (split(s, a, b)) { v.emplace_back(a); s = b; } v.emplace_back(s); return v; }
bool is_renamed(string_view s, string_view& a, string_view& b) { size_t x = s.find(" > "); if (x == s.npos) return false; a = s.substr(0, x); b = s.substr(x + 3); while (!a.empty() && a.back() == ' ') a.remove_suffix(1); while (!b.empty() && b[0] == ' ') b.remove_prefix(1); return is_path(a) && is_path(b); }
bool is_content(string_view s) { if (s.size() != 36) return false; for (size_t i = 0; i < 36; i++) { const char c = s[i], k = i < 2 ? 'A' : i < 6 ? '0' : i < 7 ? '-' : i < 11 ? 'A' : i < 16 ? '0' : i == 16 ? '_' : i < 19 ? '0' : i == 19 ? '-' : '*'; if (k == 'A' ? !big(c) : k == '0' ? !digit(c) : k == '*' ? !big(c) && !digit(c) : c != k) return false; } return true; }      // how the console's shop names what it sells
bool is_tight(string_view s) { return is_path(s) && s.find(' ') == s.npos; }                                       // what stands in a command of the recipe
string_view last(string_view p) { return p.substr(p.rfind('/') + 1); } string_view folder(string_view p) { size_t x = p.rfind('/'); return x == p.npos ? string_view() : p.substr(0, x); } string low(string_view s) { string t(s); for (char& c : t) if (big(c)) c = (char)(c + 32); return t; }      // Windows does not tell large letters from small ones
const char* bad_form(string_view form, string_view v) {              // null: it is right; else what it has to be, in words
    string_view a, b, c, d; auto f = [&](const char* n) { return form == n; };
    if (f("text")) return nullptr; if (f("page")) { const size_t c = v.find('/'); return c != v.npos && is_word(v.substr(0, c)) && is_word(v.substr(c + 1)) ? nullptr : "OWNER/NAME"; } if (f("yes")) return v == "yes" ? nullptr : "yes, or no line at all"; if (f("word")) return is_word(v) ? nullptr : "one word of letters, digits, _ . -"; if (f("words")) { for (auto& x : words(v)) if (!is_word(x)) return "words of letters, digits, _ . -"; return nullptr; }
    if (f("small")) { for (auto& x : words(v)) if (!all_of(x, [](char c) { return digit(c) || small(c); })) return "words of small letters and digits"; return nullptr; }
    if (f("list")) return is_tight(v) ? nullptr : "a path below the folder of the game, without a blank"; if (f("exe")) return is_tight(v) && v.starts_with("exe/") ? nullptr : "a path below exe/, without a blank"; if (f("prx")) return is_tight(v) && v.starts_with("exe/") && v.ends_with(".prx") && v[v.size() - 5] != '/' ? nullptr : "a path below exe/ that ends in .prx, without a blank";
    if (f("code")) return v.starts_with("generated/") && all_of(v.substr(10), [](char c) { return digit(c) || small(c) || c == '_'; }) ? nullptr : "generated/ and one name of small letters, digits and _";
    if (f("name")) return is_name(v) ? nullptr : "a name that a file can have"; if (f("title_id")) return v.size() == 9 && all_of(v.substr(0, 4), big) && all_of(v.substr(4), digit) ? nullptr : "four capital letters and five digits";
    if (f("version")) return is_version(v) ? nullptr : "a version as the console writes it, like 01.23"; if (f("number")) return is_number(v) ? nullptr : "a whole number above 0"; if (f("hex")) return v.size() <= 8 && all_of(v, [](char c) { return digit(c) || (c >= 'A' && c <= 'F'); }) ? nullptr : "a hexadecimal number of capital letters and digits";
    if (f("sha1")) return is_sum(v) ? nullptr : "40 hexadecimal digits in small letters"; if (f("path")) return is_path(v) ? nullptr : "a path below the folder of the game with / between the folders"; if (f("guest")) return v[0] == '/' && is_path(v.substr(1)) ? nullptr : "a path of the console, like /dev_bdvd/...";
    if (f("starter")) return split(v, a, b) && !a.empty() && a.size() <= 8 && a.find_first_not_of("0123456789ABCDEF") == a.npos && is_path(b) ? nullptr : "a hexadecimal address of capital letters and digits and a path";
    if (f("sized")) return split(v, a, b) && is_number(a) && is_path(b) ? nullptr : "a length in bytes and a path"; if (f("content")) return split(v, a, b) && is_content(a) ? nullptr : "a name of the shop like EP0000-XXXX00000_00-0000000000000000, and what the player calls it"; if (f("package")) return split(v, a, b) && split(b, c, d) && is_version(a) && is_number(c) && is_sum(d) ? nullptr : "a version, a length in bytes and a SHA-1";
    if (f("maker")) { static constexpr string_view kMaker = "http://b0.ww.np.dl.playstation.net/";      // where Sony keeps the updates of its games, and the only place from which a setup may take one
        const auto all = [](string_view x, string_view more) { for (char k : x) if (!((k >= '0' && k <= '9') || more.find(k) != more.npos || (more.size() > 6 && ((k >= 'a' && k <= 'z') || (k >= 'A' && k <= 'Z'))))) return false; return true; };
        return split(v, a, b) && a.size() == 64 && all(a, "abcdef") && b.starts_with(kMaker) && b.ends_with(".pkg") && all(b, "_./:-____") ? nullptr : "a SHA-256 and an address of Sony's update server that ends in .pkg"; }
    if (f("from")) return split(v, a, b) && (a == "disc" || a == "update" || a == "system") && is_path(b) ? nullptr : "disc, update or system, and a path in it"; if (f("renamed")) return is_renamed(v, a, b) ? nullptr : "OLD > NEW"; if (f("variable")) return split(v, a, b) && a.size() > 4 && a.starts_with("TMX_") && all_of(a, [](char c) { return digit(c) || big(c) || c == '_'; }) && is_word(b) ? nullptr : "a variable TMX_... and its value, one word"; return "of a known form";
}
// ---- lines
struct Section { const Kind* kind; string name; unsigned line; std::map<string, std::pair<unsigned, Lines>> values; };      // name -> its first line, its values
string_view trim(string_view s) { while (!s.empty() && (s[0] == ' ' || s[0] == '\t')) s.remove_prefix(1); while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.remove_suffix(1); return s; }
string joined(const std::vector<Key>& v) { string s; for (auto& k : v) s += string(s.empty() ? "" : " ") + k.name; return s; }
uint64_t number(string_view s, int base = 10) { return strtoull(string(s).c_str(), nullptr, base); }
struct Reader {
    std::vector<Section> all; unsigned end = 0; string error;
    bool wrong(unsigned n, const string& t) { if (error.empty()) error = "game.txt, line " + std::to_string(n) + ": " + t; return false; }
    bool section(string_view l, unsigned n) {
        static const char* const taken[] = { "game", "narrow", "std", "tmx", "wide" }; string_view in = l.size() > 2 && l.back() == ']' ? l.substr(1, l.size() - 2) : string_view(), kind = in.substr(0, in.find(' ')), name; if (string_view a, b; split(in, a, b)) name = b; const Kind* k = nullptr; for (auto& x : kinds()) if (x.name == kind) k = &x;
        if (!k || name.find(']') != name.npos || (!in.empty() && in.back() == ' ')) { string s; for (auto& x : kinds()) s += string(" ") + x.name; return wrong(n, string(l) + " is not a section. There are:" + s); }
        const string t = k->name; if (k->named != !name.empty()) return wrong(n, "[" + t + "] " + (k->named ? "needs a name: [" + t + " NAME]" : "has no name of its own"));
        if (k->named && t != "data") { bool ok = small(name[0]) && all_of(name, [](char c) { return digit(c) || small(c) || c == '_'; }); for (auto x : taken) ok = ok && name != x; if (!ok) { string s; for (auto x : taken) s += string(" ") + x; return wrong(n, string(name) + " cannot be the name of a " + t + ": small letters, digits and _, and none of" + s); } }
        for (auto& x : all) if (x.kind == k && x.name == name) return wrong(n, string(l) + " stands there twice, first in line " + std::to_string(x.line)); else if (k->named && x.name == name) return wrong(n, "the name " + string(name) + " is taken by line " + std::to_string(x.line));
        all.push_back({ k, string(name), n, {} }); return true;
    }
    bool line(string_view l, unsigned n) {
        for (unsigned char c : l) if (c < 32 && c != '\t') return wrong(n, "a character that is no text");
        for (size_t i = 0; i < l.size(); i++) if (l[i] == ';' && (!i || l[i - 1] == ' ' || l[i - 1] == '\t')) { l = l.substr(0, i); break; } l = trim(l); if (l.empty()) return true; if (l[0] == '[') return section(l, n);
        size_t e = l.find('='); if (e == l.npos) return wrong(n, "neither [section] nor name = value"); const string name(trim(l.substr(0, e))); string_view v = trim(l.substr(e + 1)); if (all.empty()) return wrong(n, name + " stands before the first [section]");
        Section& s = all.back(); const Key* k = nullptr; for (auto& x : s.kind->keys) if (name == x.name) k = &x; if (!k) return wrong(n, name + " is not known in [" + s.kind->name + "]. There are: " + joined(s.kind->keys)); if (v.empty()) return wrong(n, name + " has no value");
        if (auto w = bad_form(k->form, v)) return wrong(n, name + " is not " + w + ": " + string(v)); auto& to = s.values[name]; if (to.first && k->many != '*') return wrong(n, name + " stands there twice, first in line " + std::to_string(to.first)); if (!to.first) to.first = n; to.second.emplace_back(v); return true;
    }
    bool read(string_view t) {
        if (t.starts_with("\xEF\xBB\xBF")) t.remove_prefix(3); unsigned n = 0; for (size_t a = 0; a <= t.size();) { size_t b = std::min(t.find('\n', a), t.size()); string_view l = t.substr(a, b - a); if (b < t.size() && !l.empty() && l.back() == '\r') l.remove_suffix(1); n++; if (!line(l, n)) return false; if (a < t.size() || !n) end = n; a = b + 1; } if (!end) end = 0;
        for (auto& k : kinds()) { bool there = false; for (auto& s : all) there |= s.kind == &k; if (!there && (k.many == '1' || k.many == '+')) return wrong(end, string("the file ends, and [") + k.name + "] is missing"); }
        for (auto& s : all) for (auto& k : s.kind->keys) if (k.many == '1' && !s.values.count(k.name)) return wrong(s.line, string("[") + s.kind->name + (s.name.empty() ? "" : " " + s.name) + "] lacks " + k.name);
        return true;
    }
};
}
string read_game_file(string_view text, GameFile& o, string* dump) {
    o = {}; Reader r; if (!r.read(text)) return r.error;
    for (auto& s : r.all) {
        const string_view kind = s.kind->name; auto one = [&](const char* k) { auto i = s.values.find(k); return i == s.values.end() ? string() : i->second.second[0]; }; auto many = [&](const char* k) { auto i = s.values.find(k); return i == s.values.end() ? Lines() : i->second.second; }; auto several = [&](const char* k) { string v = one(k); return v.empty() ? Lines() : words(v); };
        auto sized = [&](const char* k) { std::vector<GameFile::Sized> v; for (auto& x : many(k)) { string_view a, b; split(x, a, b); v.push_back({ number(a), string(b) }); } return v; };
        auto plain = [&](GameFile::Plain& p) { p.name = s.name; p.file = one("file"); p.sha1 = one("sha1"); p.bytes = number(one("bytes")); string f = one("from"); string_view a, b; split(f, a, b); p.place_of = a; p.from = b; if (auto v = sized("or_from"); !v.empty()) { p.sealed = v[0].bytes; p.other = v[0].path; } };
        if (kind == "game") { o.title = one("title"); o.title_id = one("title_id"); o.program = one("program"); o.short_name = one("short_name"); o.version = one("version"); o.page = one("page"); o.icon = one("icon"); o.edition = one("edition"); o.edition_short = one("edition_short"); o.what_to_bring = one("what_to_bring"); o.lost_by_leaving = one("lost_by_leaving"); o.copy_size = one("copy_size"); o.same_discs = many("same_disc"); o.other_editions = many("other_edition"); o.sounds_like = several("sounds_like"); }
        else if (kind == "program") { GameFile::Program p; plain(p); if (const string v = one("started_by"); !v.empty()) { string_view a, b; split(v, a, b); p.handed = (uint32_t)number(string(a), 16); p.starter = b; } p.start = one("start"); p.code = one("code"); p.spu = one("spu"); p.hooks = one("hooks"); p.patches = one("patches"); p.frame = one("frame"); o.programs.push_back(p); }
        else if (kind == "library") { GameFile::Library l; plain(l); l.place = (uint32_t)number(one("place"), 16); l.imports_from = (uint32_t)std::min<uint64_t>(number(one("imports_from")), 0xFFFFFFFF); o.libraries.push_back(l); }
        else if (kind == "data") { GameFile::Plain p; plain(p); o.data.push_back(p); }
        else if (kind == "system") o.system_version = one("version");
        else if (kind == "update") { o.has_update = true; o.update_version = one("version"); o.update_must_have = sized("must_have"); for (auto& x : many("package")) { auto w = words(x); o.packages.push_back({ w[0], number(w[1]), w[2] }); } for (auto& x : many("from_maker")) { auto w = words(x); o.from_maker.push_back({ w[0], w[1] }); } }
        else if (kind == "extra") { auto& x = o.extra; x.title = one("title"); x.about = one("about"); x.program = one("program"); x.sha1 = one("sha1"); x.bytes = number(one("bytes")); x.hooks = one("hooks"); x.patches = one("patches"); x.natives = one("natives"); x.repairs = one("repairs"); for (auto& p : many("package")) { string_view a, b; split(p, a, b); x.packages.push_back({ string(a), string(b) }); } }
        else if (kind == "disc") { o.longest_name = number(one("longest_name")); o.names = one("names"); o.samples = sized("sample"); o.split_samples = sized("split_sample"); }
        else if (kind == "pictures") { o.states = one("states"); o.places = one("places"); } else if (kind == "spu") { o.sizes = one("sizes"); o.natives = one("natives"); o.repairs = one("repairs"); o.not_in_picture = several("not_in_picture"); }
        else if (kind == "threads") { o.second_cache = several("second_cache"); o.sound_threads = several("sound"); }
        else if (kind == "start") for (auto& x : many("set")) { string_view a, b; split(x, a, b); o.start.push_back({ string(a), string(b) }); }
        else if (kind == "folders") for (auto& x : many("renamed")) { string_view a, b; is_renamed(x, a, b); o.renamed.push_back({ string(a), string(b) }); }
    }
    auto line_of = [](const Section& s, const char* k) { return s.values.find(k)->second.first; }; auto text_of = [](const Section& s, const char* k) { return s.values.find(k)->second.second[0]; };
    auto each = [&](const char* kind, auto f) { std::vector<const Section*> v; for (auto& s : r.all) if (!strcmp(s.kind->name, kind)) { if (!f(s, v)) return false; v.push_back(&s); } return true; };
    auto twins = [&](const Section& s, const std::vector<const Section*>& before, std::initializer_list<const char*> keys, bool as_number) { for (auto* y : before) for (auto k : keys) if (as_number ? number(text_of(s, k), !strcmp(k, "place") ? 16 : 10) == number(text_of(*y, k), !strcmp(k, "place") ? 16 : 10) : low(text_of(s, k)) == low(text_of(*y, k))) return r.wrong(line_of(s, k), string(k) + " is the same as in line " + std::to_string(line_of(*y, k))); return true; };
    if (!each("library", [&](const Section& s, auto& before) {
        const uint64_t n = number(text_of(s, "imports_from")), at = number(text_of(s, "place"), 16); if (n < 1000 || n > 2047) return r.wrong(line_of(s, "imports_from"), "imports_from is not a number from 1000 to 2047: " + std::to_string(n));
        if (!at || at & 0xFFFF) { char b[16]; snprintf(b, sizeof b, "%llX", (unsigned long long)at); return r.wrong(line_of(s, "place"), string("place is not a multiple of 10000: ") + b); } if (!twins(s, before, { "imports_from", "place" }, true)) return false;
        const string first(folder(o.libraries[0].file)); return folder(text_of(s, "file")) == first || r.wrong(line_of(s, "file"), "the libraries have to lie in one folder, and the first one lies in " + first); })) return r.error;
    if (!each("program", [&](const Section& s, auto& before) { if (!twins(s, before, { "file", "code", "spu", "start" }, false)) return false;
        std::vector<string> other{ "generated/spu" }; for (auto& l : o.libraries) other.push_back("generated/" + l.name); for (auto& x : other) if (text_of(s, "code") == x) return r.wrong(line_of(s, "code"), "code is the folder of another part: " + x);
        const string first(o.libraries.empty() ? string_view() : folder(o.libraries[0].file)); return o.libraries.empty() || low(text_of(s, "spu")) != low(first) + "/spu" || r.wrong(line_of(s, "spu"), "spu is the folder for the libraries' programs: " + first + "/spu"); })) return r.error;
    std::vector<const Section*> seen; for (auto& s : r.all) if (s.values.count("file")) { if (!twins(s, seen, { "file" }, false)) return r.error; seen.push_back(&s); }      // one file is one thing
    struct Named { string name; unsigned line; }; std::vector<Named> named; for (auto& s : r.all) for (auto& k : s.kind->keys) if (!strcmp(k.form, "list") && s.values.count(k.name)) {      // they lie in one folder in the release (tools/game)
        const string n(last(text_of(s, k.name))); for (auto& y : named) if (low(y.name) == low(n)) { r.wrong(line_of(s, k.name), string(k.name) + " names a list called " + n + ", as line " + std::to_string(y.line) + " does: every list needs a name of its own"); return r.error; } named.push_back({ n, line_of(s, k.name) });
    }
    if (!each("extra", [&](const Section& s, auto&) {
        const Section* x = nullptr; for (auto& y : r.all) if (!strcmp(y.kind->name, "program") && y.name == text_of(s, "program")) x = &y; if (!x) return r.wrong(line_of(s, "program"), text_of(s, "program") + " is none of the programs");
        return number(text_of(s, "bytes")) != number(text_of(*x, "bytes")) || r.wrong(line_of(s, "bytes"), "bytes is the same as in line " + std::to_string(line_of(*x, "bytes")) + ": the two are told from each other by their length"); })) return r.error;
    if (!o.has_update) for (const char* kind : { "program", "data" }) if (!each(kind, [&](const Section& s, auto&) { return !text_of(s, "from").starts_with("update ") || r.wrong(line_of(s, "from"), "from names the update, but there is no [update]"); })) return r.error;
    if (dump) {
        dump->clear(); for (auto& s : r.all) { *dump += string("[") + s.kind->name + (s.name.empty() ? "" : " " + s.name) + "] line " + std::to_string(s.line) + "\n"; for (auto& k : s.kind->keys) if (auto i = s.values.find(k.name); i != s.values.end()) for (auto& v : i->second.second) {
            string t = v; const string_view f = k.form; string_view a, b; if (f == "hex") { char x[16]; snprintf(x, sizeof x, "%llX", (unsigned long long)number(v, 16)); t = x; } else if (f == "renamed") { is_renamed(v, a, b); t = string(a) + " > " + string(b); } else if (f == "words" || f == "small" || f == "package" || f == "variable" || f == "maker" || f == "starter") { t.clear(); for (auto& w : words(v)) t += (t.empty() ? "" : " ") + w; } else if (f == "sized" || f == "from" || f == "content") { split(v, a, b); t = string(a) + " " + string(b); }
            *dump += string("  ") + k.name + " = " + t + "\n"; } }
    }
    return {};
}
string game_file_schema() { string s; for (auto& k : kinds()) for (auto& x : k.keys) s += string(k.name) + " " + k.many + " " + (k.named ? "1" : "0") + " " + x.name + " " + x.many + " " + x.form + "\n"; return s; }
void (*game_file_tell)(const char*) = [](const char* what) { MessageBoxA(nullptr, (string("This program was put together wrongly and cannot start.\n\n") + what).c_str(), "game.txt", MB_ICONERROR | MB_SETFOREGROUND); };
const GameFile& game_file() { static const GameFile f = [] { GameFile x; if (string e = read_game_file(kGameText, x); !e.empty()) { fprintf(stderr, "%s\n", e.c_str()); fflush(stderr); if (HANDLE h = GetStdHandle(STD_ERROR_HANDLE); !h || h == INVALID_HANDLE_VALUE || GetFileType(h) == FILE_TYPE_UNKNOWN) game_file_tell(e.c_str()); TerminateProcess(GetCurrentProcess(), 3); } return x; }(); return f; }      // a program with a window has no stderr that anybody reads
string folder_of_game() { return "/dev_hdd0/game/" + game_file().title_id; }
}
