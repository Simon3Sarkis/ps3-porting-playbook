#include "pc_settings.h"
#include "options.h"
#include <algorithm>
#include <condition_variable>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include <windows.h>
#include <dxgi.h>
#pragma comment(lib, "dxgi.lib")
namespace tmx::pc {
using ui::Option; using ui::Settings;
static std::mutex m; static std::unique_ptr<Settings> s; static std::map<std::string, std::string> at_start; static std::vector<std::function<void(const std::string&, const std::string&, const std::string&)>> listeners; static std::function<void(Leave)> leaver;      // m guards all of it, nobody is called with it held
static std::condition_variable wake; static bool dirty, ends; static std::thread writer;
static Settings& model() { if (!s) { ui::options_for_display(); s = std::make_unique<Settings>(L""); } return *s; }       // before start(): the defaults, without a file
static const Option* find(std::string_view key) { for (auto& o : ui::options()) if (o.key == key && (o.ready || ui::show_unready)) return &o; return nullptr; }
static std::string low(std::string v) { for (char& c : v) if (c >= 'A' && c <= 'Z') c += 32; return v; }
// ---- what suits this PC: the values of the first start and of "defaults". Everything else is as on the console
Pc this_pc() {
    static const Pc pc = [] { Pc p; DEVMODEW d{}; d.dmSize = sizeof d; if (EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &d)) { p.width = (int)d.dmPelsWidth; p.height = (int)d.dmPelsHeight; }
        IDXGIFactory1* f = nullptr; if (SUCCEEDED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), (void**)&f))) { IDXGIAdapter1* a = nullptr; for (UINT i = 0; f->EnumAdapters1(i, &a) == S_OK; i++) { DXGI_ADAPTER_DESC1 x; if (SUCCEEDED(a->GetDesc1(&x)) && !(x.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) p.graphics_memory = std::max(p.graphics_memory, (int)(x.DedicatedVideoMemory >> 20)); a->Release(); } f->Release(); } return p; }(); return pc;
}
std::string suits(const Option& o, const Pc& p) {
    auto has = [&](const std::string& v) { for (auto& x : o.values) if (x.value == v && x.unavailable.empty()) return true; return false; }; auto first = [&](std::initializer_list<const char*> l) { for (auto v : l) if (has(v)) return std::string(v); return o.otherwise; };
    if (o.key == "screen_mode") return first({ "1" });                // the whole screen, without a frame
    if (o.key == "aspect") return first({ "auto" });                  // the shape of the display; on a 16:9 display the console's
    if (o.key == "frame_rate") return first({ "unlimited" });         // the game keeps its speed at any rate from 20 pictures a second on
    if (o.key == "gpu_effects") return p.graphics_memory >= 1500 ? first({ "gpu" }) : o.otherwise;      // the picture effects on the graphics card, if it has some memory of its own
    if (o.key == "filtering") return p.graphics_memory >= 2000 ? first({ "16" }) : o.otherwise;
    if (o.key == "resolution") {                                      // the display's own, or the next smaller one; less where the graphics card has little memory of its own
        int most = p.graphics_memory >= 7500 ? 1 << 20 : p.graphics_memory >= 3500 ? 1440 : p.graphics_memory >= 1500 ? 1080 : 720, best = 0; std::string v = o.otherwise; if (has("display") && p.height <= most) return "display";
        for (auto& x : o.values) if (int w = 0, h = 0; x.unavailable.empty() && sscanf(x.value.c_str(), "%dx%d", &w, &h) == 2 && h <= std::min(p.height, most) && h > best) { best = h; v = x.value; } return v;
    }
    if (o.key == "window_size") { int best = 0; std::string v = o.otherwise; for (auto& x : o.values) if (int w = 0, h = 0; sscanf(x.value.c_str(), "%dx%d", &w, &h) == 2 && w * 4 <= p.width * 3 && h * 4 <= p.height * 3 && h > best) { best = h; v = x.value; } return v; }      // for Alt+Enter: at most three quarters of the display
    return o.otherwise;
}
// ---- reading
std::vector<std::string> pages() { std::lock_guard l(m); model(); std::vector<std::string> r; for (auto& o : ui::options()) if ((o.ready || ui::show_unready) && std::find(r.begin(), r.end(), o.page) == r.end()) r.push_back(o.page); return r; }
static Row make(const Settings::Row& x) { Row r; auto& o = *x.option; r.key = o.key; r.page = o.page; r.label = o.label; r.help = o.help; r.live = o.live; r.is_key = o.is_key; r.index = x.index; r.original = -1; std::string own = o.is_key ? o.otherwise : suits(o, this_pc()); for (size_t i = 0; i < x.values.size(); i++) { auto& v = x.values[i]; r.choices.push_back({ v.label, v.value, v.tip, v.unavailable }); if (r.original < 0 && low(v.value) == low(own)) r.original = (int)i; } return r; }
std::vector<Row> rows(std::string_view page) { std::lock_guard l(m); std::vector<Row> r; for (auto& x : model().rows()) if (page.empty() || x.option->page == page) r.push_back(make(x)); return r; }
bool row(std::string_view key, Row& out) { std::lock_guard l(m); for (auto& x : model().rows()) if (x.option->key == key) { out = make(x); return true; } return false; }
std::string value(std::string_view key) { std::lock_guard l(m); const Option* o = find(key); return o ? model().value(*o) : std::string(); }
// ---- changing
static void tell(const std::vector<std::pair<const Option*, std::string>>& changed) { std::vector<std::function<void(const std::string&, const std::string&, const std::string&)>> to; { std::lock_guard l(m); to = listeners; } for (auto& [o, v] : changed) if (o->live) for (auto& f : to) f(o->part, o->name, v); }
static bool put(const Option& o, const std::string& v) { if (low(model().value(o)) == low(v)) return false; model().choose_value(o.key, v); dirty = true; wake.notify_all(); return true; }       // m held
bool set_value(std::string_view key, const std::string& v) {
    const Option* o; bool changed = false; { std::lock_guard l(m); model(); o = find(key); if (!o || v.find_first_of(";=\r\n[]") != v.npos) return false; if (!o->is_key) { bool there = false; for (auto& r : model().rows()) if (r.option == o) for (auto& x : r.values) there |= low(x.value) == low(v) && x.unavailable.empty(); if (!there) return false; } changed = put(*o, v); } if (changed) tell({ { o, v } }); return true;
}
bool set(std::string_view key, int i) { std::string v; { std::lock_guard l(m); bool ok = false; for (auto& r : model().rows()) if (r.option->key == key && !r.option->is_key && i >= 0 && i < (int)r.values.size() && r.values[(size_t)i].unavailable.empty()) { v = r.values[(size_t)i].value; ok = true; } if (!ok) return false; } return set_value(key, v); }
bool set_keys(std::string_view key, const std::string& names) {
    { std::lock_guard l(m); const Option* o = find(key); if (!o || !o->is_key) return false; } if (low(names) != "none") for (size_t a = 0; a <= names.size() && !names.empty();) { size_t b = std::min(names.find(',', a), names.size()), i = names.find_first_not_of(' ', a), j = names.find_last_not_of(' ', b - 1); std::string n = i >= b || i == names.npos ? "" : names.substr(i, j - i + 1); if (!ui::vk_from_key(n) && low(n) != "wheel up" && low(n) != "wheel down") return false; a = b + 1; } return set_value(key, names);
}
void defaults(std::string_view page) { std::vector<std::pair<const Option*, std::string>> c; { std::lock_guard l(m); model(); Pc p = this_pc(); for (auto& o : ui::options()) if ((o.ready || ui::show_unready) && (page.empty() || o.page == page) && o.key != "monitor") { std::string v = o.is_key ? o.otherwise : suits(o, p); if (put(o, v)) c.push_back({ &o, v }); } } tell(c); }
bool save() { std::lock_guard l(m); if (!s || s->file.empty()) return false; bool ok = s->save(); if (ok) dirty = false; return ok; }
bool restart_needed(std::string_view key) { std::lock_guard l(m); const Option* o = find(key); if (!o || o->live) return false; auto i = at_start.find(o->key); return i != at_start.end() && low(i->second) != low(model().value(*o)); }
bool restart_needed() { for (auto& o : ui::options()) if (restart_needed(o.key)) return true; return false; }
// ---- keys
std::string key_name(int vk) { return ui::key_from_vk(vk); }
std::vector<std::string> key_used_by(const std::string& name, std::string_view except) {
    std::vector<std::string> r; std::lock_guard l(m); for (auto& o : ui::options()) if (o.is_key && (o.ready || ui::show_unready) && o.key != except) { std::string v = low(model().value(o)) + ","; for (size_t a = 0, b; (b = v.find(',', a)) != v.npos; a = b + 1) { size_t i = v.find_first_not_of(' ', a), j = v.find_last_not_of(' ', b - 1); if (i < b && v.substr(i, j - i + 1) == low(name)) { r.push_back(o.label); break; } } } return r;
}
// ---- start and end
bool started() { std::lock_guard l(m); return s && !s->file.empty(); }
void start(const std::wstring& file) {
    ui::options_for_display(); std::lock_guard l(m); s = std::make_unique<Settings>(file); if (GetFileAttributesW(file.c_str()) == INVALID_FILE_ATTRIBUTES) { Pc p = this_pc(); for (auto& o : ui::options()) if (o.ready && !o.is_key) if (std::string v = suits(o, p); v != o.otherwise) s->choose_value(o.key, v); s->save(); }      // the first start
    at_start.clear(); for (auto& o : ui::options()) if (o.ready || ui::show_unready) at_start[o.key] = s->value(o); ends = dirty = false;
    if (!writer.joinable()) writer = std::thread([] { std::unique_lock l(m); while (!ends) { wake.wait(l, [] { return ends || dirty; }); if (ends) break; wake.wait_for(l, std::chrono::milliseconds(300), [] { return ends; }); if (dirty && s && !s->file.empty() && s->save()) dirty = false; else if (dirty) { wake.wait_for(l, std::chrono::seconds(2), [] { return ends; }); } } });
}
void finish() { std::unique_lock l(m, std::defer_lock); for (int i = 0; i < 200 && !l.try_lock(); i++) Sleep(5); if (!l.owns_lock()) return; if (dirty && s && !s->file.empty() && s->save()) dirty = false; ends = true; l.unlock(); wake.notify_all(); if (writer.joinable()) writer.detach(); }      // also when a thread was stopped in the middle: never waits for ever
void on_change(std::function<void(const std::string&, const std::string&, const std::string&)> f) { std::lock_guard l(m); listeners.push_back(std::move(f)); }
void on_leave(std::function<void(Leave)> f) { std::lock_guard l(m); leaver = std::move(f); }
static void leave(Leave w) { save(); std::function<void(Leave)> f; { std::lock_guard l(m); f = leaver; } if (f) f(w); } void quit() { leave(Leave::quit); } void restart() { leave(Leave::restart); } void setup_again() { leave(Leave::setup); }
bool can_set_up() { const char* v = getenv("RECOMPLAUNCHER"); return !v || !*v || !strcmp(v, "0"); }
}
