// See panel.h
#include "panel.h"
#include "style.h"
#include "world.h"
#include "../src/resources.h"
#include "../src/pointer.h"
#include <ui/overlay/pause_menu_draw.h>
#include <rex/ui/fonts_inter.h>
#include <atomic>
#include <memory>
#include <cmath>
#include <mutex>
namespace tmx::ui::overlay {
using std::string; namespace pm = rex::ui::pause_menu;
static std::mutex lock; static Panel now; static bool there; static std::atomic<unsigned> news{ 1 }; void (*panel_wake)() = nullptr;
struct Spot { RECT r{}; int what = PANEL_NOTHING, part = 0; }; static struct { std::vector<Spot> spots; RECT all{}, field{}; bool any = false, has_field = false; } laid;      // of the picture drawn last; with the lock
void panel(const Panel* p) { { std::lock_guard l(lock); there = p; if (p) now = *p; else laid = {}; news++; } if (panel_wake) panel_wake(); }
unsigned panel_news() { return news; } bool panel_there() { std::lock_guard l(lock); return there; }
bool panel_field(RECT& r) { std::lock_guard l(lock); if (!there || !laid.has_field) return false; r = laid.field; return true; }
int panel_at(int x, int y, int& part, float* share) {
    std::lock_guard l(lock); part = 0; POINT p{ x, y }; if (!there || !laid.any || !PtInRect(&laid.all, p)) return PANEL_NOTHING;
    for (auto& s : laid.spots) if (PtInRect(&s.r, p)) { part = s.part; if (share && s.part == 2) *share = std::clamp((float)(x - s.r.left) / (float)std::max((LONG)1, s.r.right - s.r.left), 0.f, 1.f); return s.what; } return PANEL_ITSELF;
}
// The colours of the panel, 0xRRGGBBAA. A game's own look (launcher/look/look.h) may bring them: it defines LOOK_PANEL and panel_ink(), and the panel stands on its part `box` then
#ifdef LOOK_PANEL
static const PanelInk ink = panel_ink(); constexpr bool on_box = true;
#else
struct PanelInk { uint32_t title, line, tab, tab_open, tab_line, text, focused, grey, arrow, track, bar, bar_focused, knob, thumb, hint, note; }; static const PanelInk ink{ 0xF2ECE2FF, 0xB4181AFF, 0xB9B0A6FF, 0xFFFFFFFF, 0x8A6A5490, 0xDED6CAFF, 0xFFFFFFFF, 0x81796FFF, 0xB9B0A6B0, 0xF2ECE230, 0xC4302AFF, 0xFFE6D6FF, 0xFFFFFFFF, 0xB8241FFF, 0xE2DACFFF, 0xCE1D1CFF }; constexpr bool on_box = false;
#endif
static ImFont* heavy; static ImFont* games;                           // games: the letters of the game's own menu, for a whole page
static std::vector<std::unique_ptr<Texture>> images; static string letters; static bool have; void panel_look(std::vector<PanelImage> p, string l) { std::lock_guard g(lock); if (have || p.empty() || l.empty()) return; for (auto& x : p) { Picture q; q.width = x.width; q.height = x.height; q.px.assign(x.px.begin(), x.px.end()); images.push_back(std::make_unique<Texture>(std::move(q))); } letters = std::move(l); have = true; news++; }
bool panel_has_screen() {
#ifdef LOOK_SCREEN
    std::lock_guard g(lock); return have;
#else
    return false;
#endif
}
void panel_let_go() { heavy = games = nullptr; }
static ImU32 of(uint32_t c) { return IM_COL32(c >> 24, c >> 16 & 255, c >> 8 & 255, c & 255); }       // 0xRRGGBBAA
struct Pen {
    ImDrawList* d; World& w; float u; ImVec2 size(ImFont* f, float s, const char* a, const char* b = nullptr) const { return f->CalcTextSizeA(s, FLT_MAX, 0, a, b); }
    float wide(ImFont* f, float s, const string& t) const { return size(f, s, t.c_str()).x; }
    void text(ImFont* f, float s, float x, float y, uint32_t colour, const string& t) const { d->AddText(f, s, { x + 1.5f * u, y + 1.5f * u }, of(0x000000D0), t.c_str()); d->AddText(f, s, { x, y }, of(colour), t.c_str()); }
    string cut(ImFont* f, float s, string t, float room) const {      // shortened to the room it has, never in the middle of a letter
        if (room <= 0) return ""; if (wide(f, s, t) <= room) return t; while (!t.empty() && wide(f, s, t + "...") > room) { while (!t.empty() && ((unsigned char)t.back() & 0xC0) == 0x80) t.pop_back(); if (!t.empty()) t.pop_back(); } while (!t.empty() && t.back() == ' ') t.pop_back(); return t.empty() ? "" : t + "..."; }
    std::vector<string> wrap(ImFont* f, float s, const string& t, float room) const { std::vector<string> v; string l; for (size_t a = 0; a < t.size();) { size_t e = std::min(t.find(' ', a), t.size()); string x = t.substr(a, e - a); a = e + 1; if (x.empty()) continue; if (!l.empty() && wide(f, s, l + " " + x) > room) { v.push_back(l); l.clear(); } l += (l.empty() ? "" : " ") + x; } if (!l.empty()) v.push_back(l); return v; }
};
// A button as it is drawn: the four signs, a letter in a circle, a stick, else its name on a key. Returns how wide it is; draw = false only measures
static float button(const Pen& p, const string& name, float x, float y, float s, bool draw, bool key) {
    auto& d = *p.d; const float r = s * 0.62f; const ImVec2 c{ x + r, y + s * 0.5f }; static const struct { const char* name; int kind; uint32_t colour; } signs[] = { { "Cross", 1, 0x8FB2FFFF }, { "Circle", 2, 0xFF7A70FF }, { "Square", 3, 0xF0A0D8FF }, { "Triangle", 4, 0x70E0B8FF }, { "A", 5, 0x9BE06AFF }, { "B", 5, 0xFF7A70FF }, { "X", 5, 0x7FB4FFFF }, { "Y", 5, 0xFFD55AFF } };
    for (auto& i : signs) if (!key && name == i.name) { if (draw) { d.AddCircleFilled(c, r, of(0x171313F0), 32); d.AddCircle(c, r, of(0xB9A898A0), 32, 1.5f * p.u); const float k = r * 0.5f, t = 2.2f * p.u; const ImU32 q = of(i.colour); if (i.kind == 1) d.AddLine({ c.x - k, c.y - k }, { c.x + k, c.y + k }, q, t), d.AddLine({ c.x + k, c.y - k }, { c.x - k, c.y + k }, q, t); else if (i.kind == 2) d.AddCircle(c, k * 1.1f, q, 24, t); else if (i.kind == 3) d.AddRect({ c.x - k, c.y - k }, { c.x + k, c.y + k }, q, 0, 0, t); else if (i.kind == 4) d.AddTriangle({ c.x, c.y - k * 1.15f }, { c.x + k * 1.1f, c.y + k * 0.8f }, { c.x - k * 1.1f, c.y + k * 0.8f }, q, t); else { ImVec2 z = p.size(p.w.strong, s * 0.85f, i.name); d.AddText(p.w.strong, s * 0.85f, { c.x - z.x / 2, c.y - z.y / 2 }, q, i.name); } } return 2 * r; }
    const bool left = name == "Left stick", right = name == "Right stick"; if (left || right) { if (draw) { d.AddCircle(c, r, of(0xB9A898C0), 32, 1.5f * p.u); d.AddCircleFilled(c, r * 0.68f, of(0x2B2522FF), 32); d.AddCircle(c, r * 0.68f, of(0xDED6CAFF), 32, 1.5f * p.u); const char* t = left ? "L" : "R"; ImVec2 z = p.size(p.w.strong, s * 0.72f, t); d.AddText(p.w.strong, s * 0.72f, { c.x - z.x / 2, c.y - z.y / 2 }, of(0xFFFFFFFF), t); } return 2 * r; }
    const float f = s * 0.8f, w = std::max(p.wide(p.w.strong, f, name) + s * 0.55f, 2 * r); if (draw) { d.AddRectFilled({ x, y - s * 0.1f }, { x + w, y + s * 1.1f }, of(0xDED6CAFF), 3 * p.u); d.AddRect({ x, y - s * 0.1f }, { x + w, y + s * 1.1f }, of(0x5A4A40FF), 3 * p.u, 0, 1.5f * p.u); ImVec2 z = p.size(p.w.strong, f, name.c_str()); d.AddText(p.w.strong, f, { x + (w - z.x) / 2, y + (s - z.y) / 2 }, of(0x1A1412FF), name.c_str()); } return w;
}
static void marks(const Pen& p, const Panel::Marks& m, float W, float H) {
    auto& d = *p.d; float x0 = m.area[0] * W, y0 = m.area[1] * H, x1 = m.area[2] * W, y1 = m.area[3] * H; if (x1 - x0 < 2 || y1 - y0 < 2) return;
    if (m.shape > 0) { const float a = (x1 - x0) / (y1 - y0); const ImU32 dark = of(0x000000B8); if (m.shape < a * 0.999f) { const float e = ((x1 - x0) - (y1 - y0) * m.shape) / 2; d.AddRectFilled({ x0, y0 }, { x0 + e, y1 }, dark); d.AddRectFilled({ x1 - e, y0 }, { x1, y1 }, dark); x0 += e; x1 -= e; } else if (m.shape > a * 1.001f) { const float e = ((y1 - y0) - (x1 - x0) / m.shape) / 2; d.AddRectFilled({ x0, y0 }, { x1, y0 + e }, dark); d.AddRectFilled({ x0, y1 - e }, { x1, y1 }, dark); y0 += e; y1 -= e; } d.AddRect({ x0, y0 }, { x1, y1 }, of(0xF2ECE270), 0, 0, 1.5f * p.u); }
    if (m.thirds) for (int i = 1; i < 3; i++) { const float x = x0 + (x1 - x0) * i / 3, y = y0 + (y1 - y0) * i / 3; for (float o : { 1.f, 0.f }) { const ImU32 c = of(o > 0 ? 0x00000060 : 0xFFFFFF80); d.AddLine({ x + o, y0 }, { x + o, y1 }, c); d.AddLine({ x0, y + o }, { x1, y + o }, c); } }
    if (m.at[0] >= 0) { const ImVec2 c{ m.area[0] * W + (m.area[2] - m.area[0]) * W * m.at[0], m.area[1] * H + (m.area[3] - m.area[1]) * H * m.at[1] }; const float r = 16 * p.u, k = 7 * p.u; for (int o = 1; o >= 0; o--) { const ImU32 q = of(o ? 0x000000A0 : 0xFFFFFFFF); const float t = (o ? 4.f : 2.f) * p.u; for (int sx : { -1, 1 }) for (int sy : { -1, 1 }) { d.AddLine({ c.x + sx * r, c.y + sy * r }, { c.x + sx * (r - k), c.y + sy * r }, q, t); d.AddLine({ c.x + sx * r, c.y + sy * r }, { c.x + sx * r, c.y + sy * (r - k) }, q, t); } d.AddCircleFilled(c, t, q); } }
    if (!m.note.empty()) { const float s = 21 * p.u, room = W * 0.7f; auto v = p.wrap(p.w.strong, s, m.note, room); float wide = 0; for (auto& l : v) wide = std::max(wide, p.wide(p.w.strong, s, l)); const float h = (float)v.size() * s * 1.3f, x = (W - wide) / 2, y = 34 * p.u; d.AddRectFilled({ x - 20 * p.u, y - 10 * p.u }, { x + wide + 20 * p.u, y + h + 8 * p.u }, of(0x0E0B0AE0)); d.AddRectFilled({ x - 20 * p.u, y - 10 * p.u }, { x - 15 * p.u, y + h + 8 * p.u }, of(ink.note)); for (size_t i = 0; i < v.size(); i++) p.text(p.w.strong, s, x, y + (float)i * s * 1.3f, 0xFFFFFFFF, v[i]); }
    if (m.flash > 0) d.AddRectFilled({ 0, 0 }, { W, H }, IM_COL32(255, 255, 255, (int)(255 * std::min(m.flash, 1.f))));
}
#ifdef LOOK_SCREEN
// A whole page as the game's own: its pictures on its grid of 1280x720, its letters, its places (screen_look() in launcher/look/look.h). Wider windows get the middle, the rest is dark
static void screen_draw(World& world, const Panel& v, float W, float H) {
    static const ScreenLook k = screen_look(); decltype(laid) at; if (!games) { ImFontConfig own, rest; own.FontDataOwnedByAtlas = false; own.OversampleH = 2; auto* fonts = ImGui::GetIO().Fonts; games = fonts->AddFontFromMemoryTTF(letters.data(), (int)letters.size(), 24, &own); rest.MergeMode = true; rest.OversampleH = 2; if (games) fonts->AddFontFromMemoryCompressedBase85TTF(rex::ui::GetInterBoldCompressedBase85(), 24, &rest); else games = world.strong; }
    const float u = std::min(W / 1280, H / 720), ox = (W - 1280 * u) / 2, oy = (H - 720 * u) / 2; auto X = [&](float x) { return ox + x * u; }; auto Y = [&](float y) { return oy + y * u; }; auto* d = ImGui::GetForegroundDrawList(); const Pen p{ d, world, u }; const pm::Rect window{ 0, 0, W, H }, page{ X(0), Y(0), X(1280), Y(720) };
    std::vector<pm::PictureRef> r; for (auto& t : images) r.push_back({ t->id(), (float)t->width, (float)t->height }); pm::SetPictures(std::move(r)); d->AddRectFilled({ 0, 0 }, { W, H }, of(k.beside)); pm::DrawShapes(d, k.page, page, window, u); pm::SetPictures({});
    // the size of the letters by how high a capital stands: every game's file counts its size in another way
    const float probe = 100; float cap = 70; if (ImFontBaked* b = games->GetFontBaked(24)) if (const ImFontGlyph* g = b->FindGlyph('H')) cap = (g->Y1 - g->Y0) / 24 * probe; auto size = [&](float high) { return high * u * probe / std::max(cap, 20.f); }; auto middle = [&](float s, float y) { float top = 0; if (ImFontBaked* b = games->GetFontBaked(24)) if (const ImFontGlyph* g = b->FindGlyph('H')) top = (g->Y0 + g->Y1) / 2 / 24 * s; return Y(y) - top; };
    const float ts = size(k.title_high), ls = size(k.row_high), hs = size(k.hint_high), bs = size(k.button_high), left = X(k.left), right = X(k.right), room = right - left; auto spot = [&](float x, float y, float w, float h, int what, int part) { at.spots.push_back({ { (LONG)floorf(x), (LONG)floorf(y), (LONG)ceilf(x + w), (LONG)ceilf(y + h) }, what, part }); }; at.any = true; at.all = { 0, 0, (LONG)W, (LONG)H };
    p.text(games, ts, left, middle(ts, k.title), k.ink_title, p.cut(games, ts, v.title, room * 0.8f)); d->AddRectFilled({ X(k.bar_left), Y(k.line) }, { X(k.bar_right), Y(k.line) + 2 * u }, of(k.ink_line));
    const size_t n = v.lines.size(), most = std::min(n, (size_t)k.rows); int first = 0; if (v.focus >= (int)most) first = v.focus - (int)most + 1; const float step = k.step * u;
    for (size_t i = (size_t)first; i < (size_t)first + most; i++) {
        const PanelLine& l = v.lines[i]; const bool on = (int)i == v.focus; const float c = k.first + (float)(i - (size_t)first) * k.step, top = Y(c) - step / 2; const uint32_t q = l.grey ? k.ink_grey : on ? k.ink_focused : k.ink_text;
        if (on) { const float a = X(k.bar_left), e = X(k.bar_right), m = a + (e - a) * 0.12f, z = a + (e - a) * 0.88f, y0 = Y(c - k.bar_high / 2), y1 = Y(c + k.bar_high / 2); const ImU32 full = of(k.bar), none = of(k.bar & ~255u); d->AddRectFilledMultiColor({ a, y0 }, { m, y1 }, none, full, full, none); d->AddRectFilled({ m, y0 }, { z, y1 }, full); d->AddRectFilledMultiColor({ z, y0 }, { e, y1 }, full, none, none, full); }
        spot(X(k.bar_left), top, X(k.bar_right) - X(k.bar_left), step, (int)i, 0); float end = right;
        if (l.bar >= 0) { const float w = 150 * u, b = end - w, m = Y(c); d->AddRectFilled({ b, m - 2 * u }, { b + w, m + 2 * u }, of((q & ~255u) | 0x50)); d->AddRectFilled({ b, m - 2 * u }, { b + w * std::min(l.bar, 1.f), m + 2 * u }, of(q)); d->AddRectFilled({ b + w * std::min(l.bar, 1.f) - 2 * u, m - 7 * u }, { b + w * std::min(l.bar, 1.f) + 2 * u, m + 7 * u }, of(q)); spot(b - 4 * u, top, w + 8 * u, step, (int)i, 2); end = b - 14 * u; }
        if (!l.value.empty()) { const bool arrows = on && l.chooses; const string t = p.cut(games, ls, l.value, room * 0.7f); const float w = p.wide(games, ls, t), arrow = arrows ? p.wide(games, ls, "< ") : 0; p.text(games, ls, end - w - arrow, middle(ls, c), q, t); if (arrows) { p.text(games, ls, end - w - 2 * arrow, middle(ls, c), q, "<"); p.text(games, ls, end - p.wide(games, ls, ">"), middle(ls, c), q, ">"); spot(end - w - 2 * arrow - 8 * u, top, arrow + 8 * u, step, (int)i, -1); spot(end - arrow, top, arrow + 12 * u, step, (int)i, 1); } end -= w + 2 * arrow; }
        p.text(games, ls, left, middle(ls, c), q, p.cut(games, ls, l.label, end - left - 16 * u));
    }
    if (first + most < n || v.more) { const string v_ = "v"; p.text(games, ts * 0.8f, X(k.right) - p.wide(games, ts * 0.8f, v_), middle(ts * 0.8f, k.title + 1), k.ink_title, v_); }      // more lines below
    if (most < n) { const float a = Y(k.first - k.step / 2), b = Y(k.first + ((float)most - 0.5f) * k.step), x = X(k.bar_right) + 5 * u; d->AddRectFilled({ x, a }, { x + 3 * u, b }, of(0x00000080)); d->AddRectFilled({ x, a + (b - a) * (float)first / (float)n }, { x + 3 * u, a + (b - a) * (float)(first + (int)most) / (float)n }, of(k.ink_line)); }
    if (!v.hint.empty()) { auto lines = p.wrap(games, hs, v.hint, room); const bool tight = lines.size() > 2; for (size_t i = 0; i < lines.size(); i++) p.text(games, hs, left, middle(hs, (tight ? k.hint_tight : k.hint) + (tight ? k.tight_step : k.hint_step) * (float)i), k.ink_text, lines[i]); }
    const float first_button = X(k.button_left); int shown = 0, words = 0; for (auto& b : v.buttons) words += !b.second.empty(); const float apart = words > 3 ? (k.bar_right - k.button_left) / (float)words * 1.06f : k.button_step; float x = first_button; for (size_t i = 0; i < v.buttons.size(); i++) {
        const float from = x; const string& name = v.buttons[i].first; if (v.keys) { string key = name; for (char& c : key) if (c >= 'a' && c <= 'z') c -= 32; const float s = 12 * u, w = name == "Enter" ? 20 * u : std::max(p.wide(world.strong, s, key) + 6 * u, 20 * u), h = 17 * u, y = Y(k.buttons) - h / 2; d->AddRectFilled({ x, y }, { x + w, y + h }, of(0x14150EE0), 2 * u); d->AddRect({ x, y }, { x + w, y + h }, of(k.ink_text), 2 * u, 0, u); if (name == "Enter") { const ImVec2 c{ x + w / 2, y + h / 2 }; const ImU32 q = of(k.ink_focused); d->AddLine({ c.x + 5 * u, c.y - 4 * u }, { c.x + 5 * u, c.y + 2 * u }, q, 1.5f * u); d->AddLine({ c.x + 5 * u, c.y + 2 * u }, { c.x - 4 * u, c.y + 2 * u }, q, 1.5f * u); d->AddTriangleFilled({ c.x - 7 * u, c.y + 2 * u }, { c.x - 2 * u, c.y - 1.5f * u }, { c.x - 2 * u, c.y + 5.5f * u }, q); } else d->AddText(world.strong, s, { x + (w - p.wide(world.strong, s, key)) / 2, y + (h - s) / 2 }, of(k.ink_focused), key.c_str()); x += w + 6 * u; } else x += button(p, name, x, Y(k.buttons) - 9 * u, 18 * u, true, false) + 6 * u;
        if (v.buttons[i].second.empty()) continue; p.text(games, bs, x, middle(bs, k.buttons), k.ink_button, v.buttons[i].second); x += p.wide(games, bs, v.buttons[i].second); spot(from, Y(k.buttons) - 18 * u, x - from, 36 * u, PANEL_BUTTON + (int)i, 0); x = std::max(x + 20 * u, first_button + apart * u * (float)++shown); }
    std::lock_guard l(lock); if (there) laid = std::move(at);
}
#endif
void panel_draw(World& world, float W, float H) {
    Panel v; { std::lock_guard l(lock); if (!there) return; v = now; } if (!heavy) { static string ttf; if (ttf.empty()) ttf = resource(ID_FONT_TITLE); if (!ttf.empty()) { ImFontConfig f; f.FontDataOwnedByAtlas = false; heavy = ImGui::GetIO().Fonts->AddFontFromMemoryTTF(ttf.data(), (int)ttf.size(), 24, &f); } if (!heavy) heavy = world.strong; }
#ifdef LOOK_SCREEN
    if (v.screen && !v.hidden && panel_has_screen()) { screen_draw(world, v, W, H); return; }
#endif
    static const auto style = make_pause_style(); auto* d = ImGui::GetForegroundDrawList(); float u = H / 1080; decltype(laid) at; const Pen p0{ d, world, u }; marks(p0, v.marks, W, H); if (v.hidden) { std::lock_guard l(lock); laid = {}; return; }
    const float wide = std::min(std::max(v.wide * H, std::min(420.f, W * 0.6f)), W * 0.94f); u = std::max(u, wide / 760 * (v.wide < 0.5f ? 1.25f : 1.f)); const Pen p{ d, world, u }; const float in = 24 * u, room = wide - 2 * in, ts = 32 * u, ls = 20 * u, row = 36 * u, hs = 17.5f * u, bs = 17 * u, gap = 26 * u;
    // heights first: hint and buttons need as many lines as they need
    const auto hint = p.wrap(world.plain, hs, v.hint, room); struct Hand { size_t from, to; float w; }; std::vector<Hand> hands; for (size_t i = 0; i < v.buttons.size();) { size_t e = i; while (e + 1 < v.buttons.size() && v.buttons[e].second.empty()) e++; float w = 0; for (size_t k = i; k <= e; k++) w += button(p, v.buttons[k].first, 0, 0, bs, false, v.keys) + 6 * u; hands.push_back({ i, e + 1, w + p.wide(world.plain, bs, v.buttons[e].second) }); i = e + 1; }
    std::vector<std::pair<float, float>> where; { float x = 0, y = 0; for (auto& h : hands) { if (x > 0 && x + h.w > room) x = 0, y += bs * 1.75f; where.push_back({ x, y }); x += h.w + gap; } if (!hands.empty()) where.push_back({ 0, y + bs * 1.75f }); }
    const float title = v.title.empty() ? 0 : ts * 1.35f, tabs = v.tabs.empty() ? 0 : 38 * u, field = v.field > 0 ? v.field * wide : 0; size_t most = v.lines.size(); const float rest = in * 1.6f + title + tabs + (field > 0 ? field + 12 * u : 0) + (hint.empty() ? 0 : (float)hint.size() * hs * 1.35f + 14 * u) + (hands.empty() ? 0 : where.back().second + 12 * u);
    const float over = H * 0.95f; while (most > 1 && rest + (float)most * row > over) most--; int first = 0; if (v.focus >= (int)most) first = v.focus - (int)most + 1; const float high = rest + (float)most * row, edge = (on_box ? 46 : 30) * u;
    const float x0 = v.corner == 0 || v.corner == 3 ? edge : W - edge - wide, y0 = v.corner < 2 ? H - edge - high : std::max((H - high) / 2, 4.f); const pm::Rect window{ 0, 0, W, H }, box{ x0, y0, x0 + wide, y0 + high }; pm::DrawShapes(d, on_box ? style.box : style.settings_panel, box, window, u);
    auto spot = [&](float x, float y, float w, float h, int what, int part) { at.spots.push_back({ { (LONG)floorf(x), (LONG)floorf(y), (LONG)ceilf(x + w), (LONG)ceilf(y + h) }, what, part }); }; float x = x0 + in, y = y0 + in * 0.7f; at.any = true; at.all = { (LONG)x0, (LONG)y0, (LONG)ceilf(x0 + wide), (LONG)ceilf(y0 + high) };
    if (title > 0) { p.text(heavy, ts, x, y, ink.title, p.cut(heavy, ts, v.title, room)); d->AddRectFilled({ x, y + ts * 1.2f }, { x + room * 0.42f, y + ts * 1.2f + 3 * u }, of(ink.line)); y += title + 4 * u; }
    if (tabs > 0) { const float w = room / (float)v.tabs.size(); float s = 18 * u; for (auto& t : v.tabs) while (s > 9 * u && p.wide(heavy, s, t) > w - 12 * u) s *= 0.96f; for (size_t i = 0; i < v.tabs.size(); i++) { const float tx = x + w * (float)i; const bool open = (int)i == v.tab; if (open) pm::DrawShapes(d, style.tab_open_part, { tx + 2 * u, y, tx + w - 2 * u, y + tabs - 8 * u }, window, u); else d->AddRectFilled({ tx + 2 * u, y + tabs - 9 * u }, { tx + w - 2 * u, y + tabs - 7 * u }, of(ink.tab_line)); const float n = p.wide(heavy, s, v.tabs[i]); p.text(heavy, s, tx + (w - n) / 2, y + (tabs - 8 * u - s * 1.5f) / 2 + 1 * u, open ? ink.tab_open : ink.tab, v.tabs[i]); spot(tx, y, w, tabs, PANEL_TAB + (int)i, 0); } y += tabs; }
    if (field > 0) { d->AddRectFilled({ x, y }, { x + room, y + field }, IM_COL32(0, 0, 0, 255)); at.has_field = true; at.field = { (LONG)ceilf(x), (LONG)ceilf(y), (LONG)floorf(x + room), (LONG)floorf(y + field) }; y += field + 12 * u; }
    for (size_t i = (size_t)first; i < (size_t)first + most; i++) {
        const PanelLine& l = v.lines[i]; const bool on = (int)i == v.focus; const pm::Rect r{ x, y + 1.5f * u, x + room, y + row - 1.5f * u }; pm::DrawShapes(d, on ? style.setting_focused_part : style.setting_part, r, window, u); const uint32_t c = l.grey ? ink.grey : on ? ink.focused : ink.text; const float ty = y + (row - ls * 1.22f) / 2, arrow = 26 * u, pad = 10 * u; float right = x + room - pad;
        if (l.chooses) { const float m = y + row / 2, k = 6 * u; const ImU32 q = of(l.grey ? (ink.grey & ~255u) | 0x90 : on ? ink.focused : ink.arrow); const float bar = l.bar >= 0 ? room * 0.26f : 0, value = std::max(p.wide(world.strong, ls, l.value), (l.bar >= 0 ? 62.f : 100.f) * u), all = 2 * arrow + bar + (bar > 0 ? 8 * u : 0) + value, a = right - all; d->AddTriangleFilled({ a + arrow * 0.3f, m }, { a + arrow * 0.3f + k * 1.2f, m - k }, { a + arrow * 0.3f + k * 1.2f, m + k }, q); d->AddTriangleFilled({ right - arrow * 0.3f, m }, { right - arrow * 0.3f - k * 1.2f, m - k }, { right - arrow * 0.3f - k * 1.2f, m + k }, q);
            if (bar > 0) { const float b = a + arrow; d->AddRectFilled({ b, m - 3 * u }, { b + bar, m + 3 * u }, of(on ? 0x00000090 : ink.track)); d->AddRectFilled({ b, m - 3 * u }, { b + bar * std::min(l.bar, 1.f), m + 3 * u }, of(l.grey ? ink.grey : on ? ink.bar_focused : ink.bar)); d->AddRectFilled({ b + bar * std::min(l.bar, 1.f) - 3 * u, m - 8 * u }, { b + bar * std::min(l.bar, 1.f) + 3 * u, m + 8 * u }, of(l.grey ? ink.grey : ink.knob)); spot(b - 4 * u, y, bar + 8 * u, row, (int)i, 2); }
            const float n = p.wide(world.strong, ls, l.value); p.text(world.strong, ls, right - arrow - value + (value - n) / 2, ty, c, l.value); spot(a, y, arrow, row, (int)i, -1); spot(right - arrow, y, arrow + pad, row, (int)i, 1); right = a; }
        else if (!l.value.empty()) { const string t = p.cut(world.strong, ls, l.value, room * 0.7f); const float n = p.wide(world.strong, ls, t); p.text(world.strong, ls, right - n, ty, c, t); right -= n; }
        p.text(world.strong, ls, x + pad, ty, c, p.cut(world.strong, ls, l.label, right - x - 2 * pad)); spot(x, y, room, row, (int)i, 0); y += row;
    }
    if (most < v.lines.size()) { const float h = (float)most * row, n = (float)v.lines.size(), t = y - h; d->AddRectFilled({ x + room + 6 * u, t }, { x + room + 10 * u, y }, of(0x00000080)); d->AddRectFilled({ x + room + 6 * u, t + h * (float)first / n }, { x + room + 10 * u, t + h * (float)(first + (int)most) / n }, of(ink.thumb)); }
    if (!hint.empty()) { y += 9 * u; for (auto& l : hint) { p.text(world.plain, hs, x, y, ink.hint, l); y += hs * 1.35f; } y += 5 * u; }
    if (!hands.empty()) { y += 6 * u; for (size_t i = 0; i < hands.size(); i++) { float bx = x + where[i].first; const float by = y + where[i].second, from = bx; for (size_t k = hands[i].from; k < hands[i].to; k++) bx += button(p, v.buttons[k].first, bx, by, bs, true, v.keys) + 6 * u; p.text(world.plain, bs, bx, by - bs * 0.1f, ink.hint, v.buttons[hands[i].to - 1].second); spot(from, by - bs * 0.3f, hands[i].w, bs * 1.6f, PANEL_BUTTON + (int)hands[i].to - 1, 0); } }
    std::lock_guard l(lock); if (there) laid = std::move(at);
}
}
