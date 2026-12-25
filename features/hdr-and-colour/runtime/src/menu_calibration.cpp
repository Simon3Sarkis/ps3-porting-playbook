#include "menu_calibration.h"
#include "hdr.h"
#include "input.h"
#include "menu_texts.h"
#include "pads.h"
#include "../../launcher/overlay/panel.h"
#include "../../launcher/src/pc_settings.h"
#include <algorithm>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <windowsx.h>
namespace tmx::rt { void log(const char* format, ...); }
namespace tmx::rt::menus {
using std::string; namespace {
struct Step { const char *key, *label, *hint; int pattern; };
const Step kSteps[] = {
    { "hdr_peak", "BRIGHTEST LIGHT", "Raise it until the square in the middle can just no longer be seen. That is all your display can do.", 1 },
    { "hdr_scene", "SCENE", "White in the scene. Above: steps up to white. Below: fire, brighter than white. Watch the game beside it: as bright as you like to look at.", 2 },
    { "hdr_menus", "MENUS AND SIGNS", "How bright texts, map, weapons, menus and films are. They should not dazzle beside the scene.", 3 },
    { "hdr_black", "DARK PARTS", "Lifts the darkest tones a little. Raise it only if you see fewer than four of the six squares.", 4 },
    { "hdr_look", "LIGHT ABOVE WHITE", "How far the lights go beyond white.", 0 } };
constexpr int kCount = (int)std::size(kSteps); std::mutex lock; bool open, wanted, covered; int focus; ULONGLONG clicked, seen;    // lock guards all. wanted: the book is at our page. open: the window is there. covered: another one has its place. seen: when a menu last drew that page. clicked: when the mouse button went down: the input layer makes an OK of it as well
int place_of_auto(const pc::Row& r) {                                  // where the bar stands, and where a step begins: at "Auto" the value next to what the display says
    if (r.key != "hdr_peak" || r.index) return std::max(r.index, 0); const float p = hdr::peak_first(); int best = 0; float off = 1e9f; for (size_t i = 1; i < r.choices.size(); i++) if (const float d = std::abs((float)atof(r.choices[i].value.c_str()) - p); d < off) { off = d; best = (int)i; } return best;
}
string shown(const pc::Row& r) { const string& v = r.text(); if (r.key == "hdr_look") return tr(v); if (r.key == "hdr_peak" && r.index == 0) return tr("Auto") + " (" + std::to_string((int)hdr::peak_first()) + ")"; return tr(v); }
void draw_now() {                                                     // lock held
    if (!open) { ui::overlay::panel(nullptr); hdr::pattern = 0; hdr::bare = false; return; } ui::overlay::Panel p; p.title = upper(tr("HDR calibration")); p.focus = focus; p.corner = 0; p.keys = input::pictures() == input::KEYBOARD; const Step& s = kSteps[focus]; p.field = s.pattern ? 0.42f : 0;
    for (const Step& x : kSteps) { pc::Row r; if (!pc::row(x.key, r)) continue; ui::overlay::PanelLine l; l.label = upper(tr(x.label)); l.value = shown(r); l.chooses = r.choices.size() > 1; if (r.choices.size() > 3) l.bar = (float)place_of_auto(r) / (float)(r.choices.size() - 1); if (&x == &s) { p.hint = tr(x.hint); if (!x.pattern) p.hint += "  " + tr(r.text()) + ": " + tr(r.choices[(size_t)std::max(r.index, 0)].tip); } p.lines.push_back(l); }
    const auto k = input::pictures(); auto by = [&](input::Input i, const string& key) { return k == input::KEYBOARD ? tr(key) : tr(input::label(k, i)); }; p.buttons = { { by(input::CIRCLE, "Esc"), tr("back") }, { by(input::SQUARE, k == input::KEYBOARD ? input::key_name(input::prompt_key(input::SQUARE, input::IN_MENU, input::CLASSIC)) : ""), tr("Standard values") } };
    ui::overlay::panel(&p); hdr::pattern = s.pattern; hdr::bare = s.pattern != 3;      // signs and menus are to be seen where their brightness is chosen
}
bool change(int by) {                                                 // lock held. The ends of a row are ends: no step from the brightest to the darkest
    pc::Row r; if (!pc::row(kSteps[focus].key, r)) return false; const int to = std::clamp(place_of_auto(r) + by, r.index == 0 && r.key == "hdr_peak" ? 1 : 0, (int)r.choices.size() - 1); return to != r.index && pc::set(r.key, to);
}
void reset() { for (const Step& x : kSteps) { pc::Row r; if (pc::row(x.key, r) && r.original >= 0 && r.original != r.index) pc::set(x.key, r.original); } }
constexpr ULONGLONG kGone = 1000; std::condition_variable news;       // milliseconds
void turn(bool on) { if (on == open) return; open = on; log("menus: HDR calibration %s", on ? "opens" : "closes"); draw_now(); if (on) news.notify_all(); }      // lock held
void watch() {                                                        // a match that ends, a connection that breaks, a game that is held: nobody closes the menu then, it is only not drawn any more. The signs must not stay away and the mouse not be taken
    std::unique_lock l(lock); for (;;) { news.wait(l, [] { return open; }); news.wait_for(l, std::chrono::milliseconds(100)); if (open && GetTickCount64() - seen > kGone) turn(false); }
}
void show(bool on) { std::lock_guard l(lock); if (on == wanted) return; wanted = on; if (on) { focus = 0; seen = GetTickCount64(); static bool watched; if (!watched) { watched = true; std::thread(watch).detach(); } } turn(on && !covered); }
Did press(Press p) {
    std::lock_guard l(lock); if (!open || (p == Press::OK && GetTickCount64() - clicked < 400)) return Did::NOTHING; Did d = Did::NOTHING;
    switch (p) { case Press::UP: case Press::DOWN: focus = (focus + (p == Press::UP ? kCount - 1 : 1)) % kCount; d = Did::MOVED; break; case Press::LEFT: d = change(-1) ? Did::CHANGED : Did::NOTHING; break; case Press::RIGHT: d = change(1) ? Did::CHANGED : Did::NOTHING; break;
    case Press::OK: focus = (focus + 1) % kCount; d = Did::MOVED; break; case Press::DEFAULTS: reset(); d = Did::CHANGED; break; case Press::BACK: return Did::WENT_BACK; default: break; }
    draw_now(); return d;
}
string no_effects() { return pc::value("gpu_effects") == "gpu" ? "" : "Needs \"Effects on the graphics card\"."; }
}
bool calibration_message(UINT m, LPARAM b) {
    static bool held = false; if (m != WM_MOUSEMOVE && m != WM_LBUTTONDOWN && m != WM_LBUTTONDBLCLK && m != WM_LBUTTONUP) return false; std::lock_guard l(lock); if (!open) { held = false; return false; }
    int part = 0; float share = 0; const int at = ui::overlay::panel_at(GET_X_LPARAM(b), GET_Y_LPARAM(b), part, &share); const bool down = m == WM_LBUTTONDOWN || m == WM_LBUTTONDBLCLK; if (down) clicked = GetTickCount64(); if (m == WM_LBUTTONUP) { const bool was = held; held = false; return was; }
    auto to_share = [&] { pc::Row r; if (pc::row(kSteps[focus].key, r) && r.choices.size() > 1) change((int)std::lround(share * (float)(r.choices.size() - 1)) - place_of_auto(r)); };
    if (at == ui::overlay::PANEL_NOTHING) { held &= !down; return false; } if (at >= ui::overlay::PANEL_BUTTON && at < ui::overlay::PANEL_ITSELF) { if (down) { if (at == ui::overlay::PANEL_BUTTON) pads_send(PAD_CIRCLE); else { reset(); draw_now(); } } return down; }
    if (at < 0 || at >= kCount) return down; if (down) { focus = at; held = part == 2; if (part == 2) to_share(); else if (part) change(part); draw_now(); return true; } if (held && at == focus && part == 2) { to_share(); draw_now(); } else if (!held && at != focus) { focus = at; draw_now(); } return false;
}
void calibration_frame(bool shown) {
    if (hdr::wish.on && !hdr::why_not().empty() && pc::unsaved("hdr") && pc::value("hdr") == "1") { log("menus: HDR cannot be used here: the row goes back to off"); pc::set_value("hdr", "0"); }      // one that was kept earlier stays: the player may have two displays
    if (!shown) return; std::lock_guard l(lock); seen = GetTickCount64(); if (wanted && !covered) turn(true);
}
void calibration_covered(bool on) { std::lock_guard l(lock); covered = on; if (on) turn(false); }
void calibration_draw() { std::lock_guard l(lock); if (open) draw_now(); }
void calibration_into(Outside& o) {
    hdr::pattern_at = [](int (&q)[4]) { RECT f{}; if (!ui::overlay::panel_field(f)) return false; q[0] = f.left; q[1] = f.top; q[2] = f.right; q[3] = f.bottom; return true; };
    pc::grey("hdr", [] { const string e = no_effects(); return e.empty() ? hdr::why_not() : e; }); for (const Step& s : kSteps) pc::hide(s.key, [] { return true; });      // their place is the window; the Configuration program, where no picture is beside them, shows them as rows
    for (const char* k : { "exposure", "contrast", "highlights", "shadows", "saturation", "temperature", "gamma", "black" }) pc::grey(string("colour_") + k, no_effects);
    auto after = o.more_after; o.more_after = [after](const string& key) { auto v = after ? after(key) : std::vector<MoreLine>{}; pc::Row r; if (key == "hdr" && pc::value("hdr") == "1" && pc::row("hdr", r) && r.grey.empty()) v.push_back({ "hdr:", "HDR calibration", "", false, tr("Fits HDR to your display: a small window with test pictures, the game beside it.") }); return v; };
    auto more = o.more; o.more = [more](const string& id, bool match) { if (id != "hdr:") return more ? more(id, match) : More{}; More m; m.title = " "; m.away = true; m.lines = { { "", " ", "", false, " " } }; return m; };
    auto ok = o.more_ok; o.more_ok = [ok](const string& id) { return id == "hdr:" ? id : ok ? ok(id) : string(); };
    o.away = [](const string&, bool on) { show(on); }; o.away_press = [](const string&, Press p) { return press(p); };
}
}
