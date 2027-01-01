#include "pc_settings.h"
#include "options.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <windows.h>
#ifdef _WIN32
#include <dxgi.h>
#pragma comment(lib, "dxgi.lib")
#else
int tmx_graphics_memory();                                           // runtime/linux/window.cpp
#endif
namespace tmx::pc {
using ui::Option; using ui::Settings;
static std::mutex m; static std::unique_ptr<Settings> s; static std::map<std::string, std::string> at_start; static std::vector<std::function<void(const std::string&, const std::string&, const std::string&)>> listeners; static std::function<void(Leave)> leaver;      // m guards all of it, nobody is called with it held
static ui::Ini kept; static std::map<std::string, std::function<std::string()>, std::less<>> greys; static std::atomic<uint32_t> count{ 1 };      // kept: the file as it was saved last. s holds what is true now
uint32_t changes() { return count; }
static Settings& model() { if (!s) { ui::options_for_display(); s = std::make_unique<Settings>(L""); } return *s; }       // before start(): the defaults, without a file
static const Option* find(std::string_view key) { for (auto& o : ui::options()) if (o.key == key && (o.ready || ui::show_unready)) return &o; return nullptr; }
static std::string low(std::string v) { for (char& c : v) if (c >= 'A' && c <= 'Z') c += 32; return v; }
// Choices that only the running game knows (sound outputs). The table itself is never changed: others read it without a lock
struct Given { size_t keep; std::vector<Choice> more; Choice gone; }; static std::map<std::string, Given> given;
static bool is_number(const Option& o, const std::string& v) {       // 57 or 57.5, within what the row allows
    if (!(o.from < o.to) || v.empty() || v.size() > 7 || v.find_first_not_of("0123456789.") != v.npos) return false; char* end; const double x = strtod(v.c_str(), &end); const size_t dot = v.find('.'); return !*end && x >= o.from && x <= o.to && (dot == v.npos || dot + 2 >= v.size());
}
static std::vector<Settings::Row> rows_now() {                        // m held
    auto r = model().rows();
    for (auto& x : r) if (const std::string v = x.option->from < x.option->to ? model().value(*x.option) : ""; is_number(*x.option, v) && x.index == (int)x.option->values.size()) {      // a number that is none of the row's own ones: at its place between them
        size_t i = 0; while (i < x.option->values.size() && atof(x.values[i].value.c_str()) < atof(v.c_str())) i++; const bool percent = !x.option->values.empty() && x.option->values[0].label.find('%') != std::string::npos; x.values.pop_back(); x.values.insert(x.values.begin() + (ptrdiff_t)i, { v + (percent ? "%" : ""), v, "" }); x.index = (int)i; }
    for (auto& x : r) if (auto g = given.find(x.option->key); g != given.end()) {
        x.values = x.option->values; x.values.resize(std::min(g->second.keep, x.values.size())); for (auto& c : g->second.more) x.values.push_back({ c.label, c.value, c.tip, c.unavailable });
        const std::string now = model().value(*x.option); x.index = -1; for (size_t i = 0; i < x.values.size(); i++) if (low(x.values[i].value) == low(now)) x.index = (int)i;
        if (x.index < 0) { x.index = (int)x.values.size(); x.values.push_back({ g->second.gone.label, now, g->second.gone.tip, g->second.gone.unavailable }); }
    }
    return r;
}
void set_choices(std::string_view key, size_t keep, std::vector<Choice> more, const Choice& gone) { std::lock_guard l(m); given[std::string(key)] = { keep, std::move(more), gone }; }
// ---- what suits this PC: the values of the first start and of "defaults". Everything else is as on the console
Pc this_pc() {
    static const Pc pc = [] { Pc p; DEVMODEW d{}; d.dmSize = sizeof d; if (EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &d)) { p.width = (int)d.dmPelsWidth; p.height = (int)d.dmPelsHeight; }
#ifndef _WIN32
        p.graphics_memory = tmx_graphics_memory(); return p; }(); return pc;
#else
        IDXGIFactory1* f = nullptr; if (SUCCEEDED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), (void**)&f))) { IDXGIAdapter1* a = nullptr; for (UINT i = 0; f->EnumAdapters1(i, &a) == S_OK; i++) { DXGI_ADAPTER_DESC1 x; if (SUCCEEDED(a->GetDesc1(&x)) && !(x.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) if (const int own = (int)(x.DedicatedVideoMemory >> 20); own > p.graphics_memory || p.graphics.empty()) { p.graphics_memory = own; p.graphics.clear(); for (const WCHAR* c = x.Description; *c; c++) p.graphics += *c < 128 ? (char)*c : '?'; } a->Release(); } f->Release(); } return p; }(); return pc;
#endif
}
// Built-in graphics that are about as quick as a small card: Intel Arc, Radeon 680M, 780M, 880M, 890M and the 8000S. By the name, because the memory says nothing about them
static bool quick_built_in(const std::string& n) { if (n.find("Arc") != n.npos) return true; for (const char* x : { "680M", "780M", "880M", "890M", "8040S", "8050S", "8060S" }) if (n.find(x) != n.npos) return true; return false; }
std::string suits(const Option& o, const Pc& p) {
    auto has = [&](const std::string& v) { for (auto& x : o.values) if (x.value == v && x.unavailable.empty()) return true; return false; }; auto first = [&](std::initializer_list<const char*> l) { for (auto v : l) if (has(v)) return std::string(v); return o.otherwise; };
    if (o.key == "screen_mode") return first({ "1" });                // the whole screen, without a frame
    if (o.key == "aspect") return first({ "auto" });                  // the shape of the display; on a 16:9 display the console's
    if (o.key == "frame_rate" && ui::first_rate) return first({ ui::first_rate });
    if (o.key == "frame_rate") return p.built_in() ? first({ "60", "unlimited" }) : first({ "unlimited" });      // the game keeps its speed at any rate from 20 pictures a second on. Built-in graphics share power and heat with the processor: what they draw beyond 60 is missing elsewhere, first in the sound
    if (o.key == "gpu_effects") return p.graphics_memory >= 1500 ? first({ "gpu" }) : o.otherwise;      // (Twisted Metal chooses "gpu" on every card since 1.0.1: the processor was too slow for them, and blurred) the picture effects on the graphics card, if it has some memory of its own
    if (o.key == "resolution") {                                      // the display's own, or the next smaller one; less where the graphics card has little memory of its own
        int most = p.graphics_memory >= 7500 ? 1 << 20 : p.graphics_memory >= 3500 ? 1440 : p.graphics_memory >= 1500 || quick_built_in(p.graphics) ? 1080 : 720, best = 0; std::string v = o.otherwise; if (has("display") && p.height <= most) return "display";
        for (auto& x : o.values) if (int w = 0, h = 0; x.unavailable.empty() && sscanf(x.value.c_str(), "%dx%d", &w, &h) == 2 && h <= std::min(p.height, most) && h > best) { best = h; v = x.value; } return v;
    }
    if (o.key == "button_layout") return first({ "modern" }); if (o.key == "zoom_button") return first({ "hold" }); if (o.key == "crouch_button") return first({ "pad" });      // what new players know from other games. Who has a settings file already keeps what is in it, and a row that is missing there means the original
    if (o.key == "window_size") { int best = 0; std::string v = o.otherwise; for (auto& x : o.values) if (int w = 0, h = 0; sscanf(x.value.c_str(), "%dx%d", &w, &h) == 2 && w * 4 <= p.width * 3 && h * 4 <= p.height * 3 && h > best) { best = h; v = x.value; } return v; }      // for Alt+Enter: at most three quarters of the display
    return o.otherwise;
}
// A key or a button without an entry: what a chosen set of buttons gives it (Value::with), else its own. now: the value of a row at the moment
std::string key_default(const Option& o, const std::function<std::string(const Option&)>& now) { for (auto& x : ui::options()) for (auto& v : x.values) if (!v.with.empty() && low(v.value) == low(now(x))) for (auto& [key, value] : v.with) if (key == o.key) return value; return o.otherwise; }
static std::string key_default(const Option& o) { return key_default(o, [](const Option& x) { return model().value(x); }); }      // m held
// ---- reading
std::vector<std::string> pages() { std::lock_guard l(m); model(); std::vector<std::string> r; for (auto& o : ui::options()) if ((o.ready || ui::show_unready) && std::find(r.begin(), r.end(), o.page) == r.end()) r.push_back(o.page); return r; }
static Row make(const Settings::Row& x) { Row r; auto& o = *x.option; r.key = o.key; r.page = o.page; r.label = o.label; r.help = o.help; r.live = o.live; r.is_key = o.is_key; r.from = o.from; r.to = o.to; r.index = x.index; r.original = -1; std::string own = o.is_key ? key_default(o) : suits(o, this_pc()); for (size_t i = 0; i < x.values.size(); i++) { auto& v = x.values[i]; r.choices.push_back({ v.label, v.value, v.tip, v.unavailable }); if (r.original < 0 && low(v.value) == low(own)) r.original = (int)i; } return r; }
static std::map<std::string, std::function<void(Row&)>, std::less<>> dresses; static void dressed(Row& r) { std::function<void(Row&)> f; { std::lock_guard l(m); if (auto i = dresses.find(r.key); i != dresses.end()) f = i->second; } if (f) f(r); }
void dress(std::string key, std::function<void(Row&)> how) { { std::lock_guard l(m); dresses[std::move(key)] = std::move(how); } count++; }
static std::string why_grey(std::string_view key) { std::function<std::string()> f; { std::lock_guard l(m); if (auto i = greys.find(key); i != greys.end()) f = i->second; } return f ? f() : std::string(); }
void grey(std::string key, std::function<std::string()> why) { { std::lock_guard l(m); greys[std::move(key)] = std::move(why); } count++; }
static std::map<std::string, std::function<bool()>, std::less<>> hides; static bool hidden(const std::string& key) { std::function<bool()> f; { std::lock_guard l(m); if (auto i = hides.find(key); i != hides.end()) f = i->second; } return f && f(); }
void hide(std::string key, std::function<bool()> when) { { std::lock_guard l(m); hides[std::move(key)] = std::move(when); } count++; }
std::vector<Row> rows(std::string_view page) { std::vector<Row> r; { std::lock_guard l(m); for (auto& x : rows_now()) if (page.empty() || x.option->page == page) r.push_back(make(x)); } std::erase_if(r, [](const Row& x) { return hidden(x.key); }); for (auto& x : r) x.grey = why_grey(x.key), dressed(x); return r; }
bool row(std::string_view key, Row& out) { { std::lock_guard l(m); bool there = false; for (auto& x : rows_now()) if (x.option->key == key) { out = make(x); there = true; } if (!there) return false; } out.grey = why_grey(key); dressed(out); return true; }
std::string value(std::string_view key) { std::lock_guard l(m); const Option* o = find(key); return o ? model().value(*o) : std::string(); }
// ---- changing
static void tell(const std::vector<std::pair<const Option*, std::string>>& changed) { std::vector<std::function<void(const std::string&, const std::string&, const std::string&)>> to; { std::lock_guard l(m); to = listeners; } for (auto& [o, v] : changed) if (o->live) for (auto& f : to) f(o->part, o->name, v); }
static bool put(const Option& o, const std::string& v) { if (low(model().value(o)) == low(v)) return false; model().choose_value(o.key, v); count++; return true; }       // m held
static void along(const Option& o, const std::string& v, std::vector<std::pair<const Option*, std::string>>& changed) { for (auto& x : o.values) if (low(x.value) == low(v)) for (auto& [key, value] : x.with) if (const Option* w = find(key); w && put(*w, value)) changed.push_back({ w, value }); }      // m held
bool set_value(std::string_view key, const std::string& v, bool with) {
    const Option* o; std::vector<std::pair<const Option*, std::string>> changed; { std::lock_guard l(m); model(); o = find(key); if (!o || v.find_first_of(";=\r\n[]") != v.npos) return false; if (!o->is_key) { bool there = false; for (auto& r : rows_now()) if (r.option == o) for (auto& x : r.values) there |= low(x.value) == low(v) && x.unavailable.empty(); if (!there && !is_number(*o, v)) return false; } if (put(*o, v)) { changed.push_back({ o, v }); if (with) along(*o, v, changed); } } tell(changed); return true;
}
bool set(std::string_view key, int i) { if (!why_grey(key).empty()) return false; { bool has; { std::lock_guard l(m); has = dresses.count(std::string(key)) != 0; } if (Row r; has) return row(key, r) && !r.is_key && i >= 0 && i < (int)r.choices.size() && r.choices[(size_t)i].unavailable.empty() && set_value(key, r.choices[(size_t)i].value); } std::string v; { std::lock_guard l(m); bool ok = false; for (auto& r : rows_now()) if (r.option->key == key && !r.option->is_key && i >= 0 && i < (int)r.values.size() && r.values[(size_t)i].unavailable.empty()) { v = r.values[(size_t)i].value; ok = true; } if (!ok) return false; } return set_value(key, v); }
bool step(std::string_view key, int by, double now) {
    static std::string last; static int way, many; static double at; Row r; if (!row(key, r) || !(r.from < r.to) || !by) return false; by = by > 0 ? 1 : -1; many = last == key && way == by && now - at < 0.35 ? many + 1 : 0; last = key; way = by; at = now;
    const double s = many > 24 ? 25 : many > 12 ? 10 : many > 5 ? 5 : 1, was = atof(value(key).c_str()), to = by > 0 ? std::floor(was / s + 1.0001) * s : std::ceil(was / s - 1.0001) * s; char b[32]; snprintf(b, sizeof b, "%g", std::clamp(to, r.from, r.to)); return atof(b) != was && set_value(key, b);
}
bool set_keys(std::string_view key, const std::string& names) {
    bool pad; { std::lock_guard l(m); const Option* o = find(key); if (!o || !o->is_key) return false; pad = o->page == "Buttons"; } auto is_pad = [](const std::string& n) { for (auto& x : ui::pad_names()) if (low(x) == low(n)) return true; return false; }; if (low(names) != "none") for (size_t a = 0; a <= names.size() && !names.empty();) { size_t b = std::min(names.find(',', a), names.size()), i = names.find_first_not_of(' ', a), j = names.find_last_not_of(' ', b - 1); std::string n = i >= b || i == names.npos ? "" : names.substr(i, j - i + 1); if (pad ? !is_pad(n) : !ui::vk_from_key(n) && low(n) != "wheel up" && low(n) != "wheel down") return false; a = b + 1; } return set_value(key, names);
}
void defaults(std::string_view page) { std::vector<std::pair<const Option*, std::string>> c; { std::lock_guard l(m); model(); Pc p = this_pc(); for (auto& o : ui::options()) if ((o.ready || ui::show_unready) && (page.empty() || o.page == page) && o.key != "monitor") { std::string v = o.is_key ? key_default(o) : suits(o, p); if (put(o, v)) { c.push_back({ &o, v }); along(o, v, c); } } } tell(c); }
static std::string saved_value(const Option& o) { std::string v; return kept.find(o.part, o.name, v) ? v : o.otherwise; }      // m held
static bool differs(const Option& o) { return (o.ready || ui::show_unready) && low(saved_value(o)) != low(model().value(o)); }
bool unsaved(std::string_view key) { std::lock_guard l(m); if (!s) return false; for (auto& o : ui::options()) if ((key.empty() || o.key == key) && differs(o)) return true; return false; }
static bool write(const std::wstring& file, const std::string& text) { std::error_code e; if (auto up = std::filesystem::path(file).parent_path(); !up.empty()) std::filesystem::create_directories(up, e); return ui::write_file(file, text); }
static std::mutex writing;                                             // APPLY and Alt+Enter may come at the same moment, from two threads: one after the other, each with what the other has written. Taken before m, never while others are told of a change
static bool damaged(const std::string& t) { if (t.find('\0') != t.npos) return true; ui::Ini i; i.parse(t); std::string v; for (auto& o : ui::options()) if (i.find(o.part, o.name, v)) return false; return true; }      // zeros after a power cut, or not one setting in it (as launcher/config/config.cpp has it)
static std::string of(const ui::Ini& i, const Option& o) { std::string v; return i.find(o.part, o.name, v) ? v : o.otherwise; }
static bool known(const Option& o, const std::string& v) { if (o.is_key || is_number(o, v)) return true; for (auto& x : o.values) if (low(x.value) == low(v)) return true; if (auto g = given.find(o.key); g != given.end()) for (auto& x : g->second.more) if (low(x.value) == low(v)) return true; return false; }      // m held
// Only what the player has changed here goes into the file, as it is now: somebody else may have written into it since (RecompLauncher's page of settings), and that stays, lines that nobody knows too. What was changed outside and not here counts
// here from now on. only: this row with this value; else all that is not saved. A missing or damaged file is written whole
static bool write_down(const Option* only = nullptr, const std::string& value = {}) {
    std::vector<std::pair<const Option*, std::string>> mine, news; bool ok; {
        std::lock_guard one(writing); ui::Ini was, now; std::wstring file; { std::lock_guard l(m); if (!s || s->file.empty()) return false; file = s->file; was = only ? kept : s->ini; if (only) mine.push_back({ only, value }); else for (auto& o : ui::options()) if (differs(o)) mine.push_back({ &o, model().value(o) }); }
        std::string t; const bool there = GetFileAttributesW(file.c_str()) != INVALID_FILE_ATTRIBUTES || (GetLastError() != ERROR_FILE_NOT_FOUND && GetLastError() != ERROR_PATH_NOT_FOUND);
        if (there && !ui::read_file(file, t)) return false;            // it is there, and somebody holds it: what stands in it is not known, so nothing is written over it. The menu says that it could not be saved
        now = there && !damaged(t) ? Settings::read(t) : was; for (auto& [o, v] : mine) now.set(o->part, o->name, v);      // the drive may take its time, so nobody waits for the lock m meanwhile
        ok = write(file, now.text()); if (ok) { std::lock_guard l(m); const ui::Ini here = s->ini; kept = s->ini = now; for (auto& o : ui::options()) if (o.ready || ui::show_unready) { const std::string v = of(here, o), f = of(now, o); if (low(v) == low(f)) continue; if (low(v) != low(of(was, o))) s->ini.set(o.part, o.name, v); else if (known(o, f)) news.push_back({ &o, f }); } }      // changed here and not saved, or changed here while the file was written: that stays
    } count++; tell(news); return ok;
}
bool save() { return write_down(); }
void revert() { std::vector<std::pair<const Option*, std::string>> c; { std::lock_guard l(m); if (!s) return; for (auto& o : ui::options()) if (differs(o)) c.push_back({ &o, saved_value(o) }); s->ini = kept; } count++; tell(c); }
bool keep(std::string_view key, const std::string& v) { return set_value(key, v) && write_down(find(key), v); }
bool restart_needed(std::string_view key) { std::lock_guard l(m); const Option* o = find(key); if (!o || o->live) return false; auto i = at_start.find(o->key); return i != at_start.end() && low(i->second) != low(model().value(*o)); }
bool restart_needed() { for (auto& o : ui::options()) if (restart_needed(o.key)) return true; return false; }
// ---- keys
std::string key_name(int vk) {                                        // a button of a controller too (input.h: PAD_CODE and on; its two triggers stand behind 32 buttons): the page that asks for a new button takes the name from here
    if (vk >= 0x200) { const auto& v = ui::pad_names(); const size_t i = (size_t)(vk - 0x200), n = i >= 32 ? v.size() - 2 + (i - 32) : i; return n < v.size() && (i < 32 ? n < v.size() - 2 : i < 34) ? v[n] : ""; }
    return ui::key_from_vk(vk);
}
std::vector<std::string> key_used_by(const std::string& name, std::string_view except) {
    std::vector<std::string> r; std::lock_guard l(m); for (auto& o : ui::options()) if (o.is_key && (o.ready || ui::show_unready) && o.key != except) { std::string v = low(model().value(o)) + ","; for (size_t a = 0, b; (b = v.find(',', a)) != v.npos; a = b + 1) { size_t i = v.find_first_not_of(' ', a), j = v.find_last_not_of(' ', b - 1); if (i < b && v.substr(i, j - i + 1) == low(name)) { r.push_back(o.label); break; } } } return r;
}
// ---- start and end
bool started() { std::lock_guard l(m); return s && !s->file.empty(); }
static void put_right(const std::wstring& file) {
    if (!ui::older) return; std::string t; FILE* f = _wfopen(file.c_str(), L"rb"); if (!f) return; char b[4096]; for (size_t n; (n = fread(b, 1, sizeof b, f)) > 0;) t.append(b, n); fclose(f); const std::string s = ui::older(t); if (s.empty()) return;
    const std::wstring beside = file + L".new"; f = _wfopen(beside.c_str(), L"wb"); if (!f) return; bool ok = fwrite(s.data(), 1, s.size(), f) == s.size(); ok &= !fclose(f); if (!ok || !MoveFileExW(beside.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING)) DeleteFileW(beside.c_str());
}
void start(const std::wstring& file) {
    put_right(file);
    ui::options_for_display(); std::lock_guard l(m); s = std::make_unique<Settings>(file); if (GetFileAttributesW(file.c_str()) == INVALID_FILE_ATTRIBUTES) { Pc p = this_pc(); for (auto& o : ui::options()) if (o.ready && !o.is_key) if (std::string v = suits(o, p); v != o.otherwise) { s->choose_value(o.key, v); std::vector<std::pair<const Option*, std::string>> c; along(o, v, c); } s->save(); }      // the first start
    at_start.clear(); for (auto& o : ui::options()) if (o.ready || ui::show_unready) at_start[o.key] = s->value(o); kept = s->ini; count++;
}
void finish() {}                                                       // the player was asked before (overlay/connect.cpp), and a crash leaves the file as it was saved last
void on_change(std::function<void(const std::string&, const std::string&, const std::string&)> f) { std::lock_guard l(m); listeners.push_back(std::move(f)); }
void on_leave(std::function<void(Leave)> f) { std::lock_guard l(m); leaver = std::move(f); }
static void leave(Leave w) { std::function<void(Leave)> f; { std::lock_guard l(m); f = leaver; } if (f) f(w); } void quit() { leave(Leave::quit); } void restart() { leave(Leave::restart); } void setup_again() { leave(Leave::setup); } void add_update() { leave(Leave::update); }
bool can_set_up() { const char* v = getenv("RECOMPLAUNCHER"); return !v || !*v || !strcmp(v, "0"); }
}
