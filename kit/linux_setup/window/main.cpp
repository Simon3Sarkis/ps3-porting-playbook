// The window of the setup. It knows nothing of games and files: engine/pages.py sends pages as lines of JSON (standard input), this program draws them in the game's own look and says what was pressed (standard output).
//   {"page": NAME, "title", "sub", "items": [..], "buttons": [{"id", "text", "main", "on"}], "back": ID, "focus": ID, "words": {"choose", "back"}}
//   items: {"t": "row", "id", "state": ok|warn|none|bad|busy|"", "name", "where", "text", "more", "act"}   {"t": "item", "id", "text", "right"}   {"t": "check", "id", "on", "text"}   {"t": "text", "text", "dim", "big"}   {"t": "bar", "done", "text", "right"}   {"t": "line"}
//   for tests: {"snap": FILE.png}   {"key": up|down|left|right|ok|back}   {"point": [x, y]}   {"click": ID}   {"size": [w, h]}
// answers: {"press": ID}   {"close": 1}   {"ready": [w, h]}   {"snapped": FILE}
// Drawn by the processor (raster.h), so no graphics driver is needed. The game brings art.h (backdrop, panel, bar_red, bar_dark), overlay/cursor.h and its font.
#include "art.h"
#include "../overlay/cursor.h"
#include <SDL3/SDL.h>
#include <rex/ui/fonts_inter.h>
#include <algorithm>
#include <atomic>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <unistd.h>
#include <vector>
#define FILE_IN(name, path) __asm__(".section .rodata\n.balign 16\n" #name "_begin:\n.incbin \"" path "\"\n" #name "_end:\n.byte 0\n.text\n"); extern "C" __attribute__((visibility("hidden"))) const char name##_begin[], name##_end[];
FILE_IN(port_font, PORT_FONT)
using namespace tmx::ui; using tmx::u32;
// ---- JSON, as much as the pages need
struct V {
    enum K { NIL, NUM, TEXT, LIST, MAP } k = NIL; double n = 0; std::string s; std::vector<V> l; std::vector<std::pair<std::string, V>> m;
    const V& operator[](const char* name) const { static const V none; for (auto& [a, b] : m) if (a == name) return b; return none; }
    explicit operator bool() const { return k == NUM ? n != 0 : k == TEXT ? !s.empty() : k != NIL; }
};
struct Reader {
    const char *p, *e; bool bad = false;
    void space() { while (p < e && strchr(" \t\r\n", *p)) p++; }
    static void put(std::string& s, unsigned c) { if (c < 0x80) s += (char)c; else if (c < 0x800) { s += (char)(0xC0 | c >> 6); s += (char)(0x80 | (c & 63)); } else if (c < 0x10000) { s += (char)(0xE0 | c >> 12); s += (char)(0x80 | (c >> 6 & 63)); s += (char)(0x80 | (c & 63)); } else { s += (char)(0xF0 | c >> 18); s += (char)(0x80 | (c >> 12 & 63)); s += (char)(0x80 | (c >> 6 & 63)); s += (char)(0x80 | (c & 63)); } }
    unsigned hex() { unsigned v = 0; for (int i = 0; i < 4 && p < e; i++, p++) v = v << 4 | (unsigned)(*p <= '9' ? *p - '0' : (*p | 32) - 'a' + 10); return v; }
    std::string text() {
        std::string s; p++; while (p < e && *p != '"') { if (*p != '\\') { s += *p++; continue; } if (++p >= e) break; char c = *p++; if (c == 'u') { unsigned v = hex(); if (v >= 0xD800 && v < 0xDC00 && e - p > 6 && p[0] == '\\' && p[1] == 'u') { p += 2; v = 0x10000 + ((v - 0xD800) << 10) + (hex() - 0xDC00); } put(s, v); } else s += c == 'n' ? '\n' : c == 't' ? '\t' : c; } if (p < e) p++; else bad = true; return s;
    }
    V value(int deep = 0) {
        V v; space(); if (p >= e || deep > 20) { bad = true; return v; }
        if (*p == '"') { v.k = V::TEXT; v.s = text(); }
        else if (*p == '[') { v.k = V::LIST; p++; for (space(); p < e && *p != ']' && !bad; space()) { v.l.push_back(value(deep + 1)); space(); if (p < e && *p == ',') p++; } p++; }
        else if (*p == '{') { v.k = V::MAP; p++; for (space(); p < e && *p == '"' && !bad; space()) { std::string n = text(); space(); if (p < e && *p == ':') p++; V x = value(deep + 1); v.m.push_back({ n, std::move(x) }); space(); if (p < e && *p == ',') p++; } p++; }
        else if (!strncmp(p, "true", 4)) { v.k = V::NUM; v.n = 1; p += 4; } else if (!strncmp(p, "false", 5)) { v.k = V::NUM; p += 5; } else if (!strncmp(p, "null", 4)) p += 4;
        else { char* q; v.n = strtod(p, &q); v.k = V::NUM; if (q == p) bad = true; p = q; } return v;
    }
};
static std::string quoted(const std::string& s) { std::string r = "\""; for (char c : s) { if (c == '"' || c == '\\') r += '\\'; if ((unsigned char)c < 32) { r += ' '; continue; } r += c; } return r + "\""; }
static void say(const std::string& s) { fputs((s + "\n").c_str(), stdout); fflush(stdout); }
// ---- what comes in
static std::mutex lock; static std::vector<V> inbox; static std::atomic<bool> over = false; static Uint32 wake;
static void listen() {
    std::string line; char b[65536]; ssize_t n; auto push = [] { SDL_Event e{}; e.type = wake; SDL_PushEvent(&e); };
    while ((n = read(0, b, sizeof b)) > 0) for (ssize_t i = 0; i < n; i++) { if (b[i] != '\n') { line += b[i]; continue; } Reader r{ line.data(), line.data() + line.size() }; V v = r.value(); line.clear(); if (r.bad) continue; { std::lock_guard l(lock); inbox.push_back(std::move(v)); } push(); }
    over = true; push();
}
// ---- the look
#if __has_include("setup_colours.h")
#include "setup_colours.h"                                             // the game's own colours, with the same names
#else
constexpr ImU32 kLight = 0xFFF0F7FC, kText = 0xFFD6E0E8, kDim = 0xFF98A3AE, kGood = 0xFF5CC294, kWarn = 0xFF3DADED, kBad = 0xFF5773FF, kAccent = 0xFF2A36D8, kInk = 0xEB050505;
#endif
enum class Dev { mouse, keys, pad }; enum class Family { xbox, playstation, nintendo };
struct Hit { std::string id; float x0, y0, x1, y1; bool in_list; bool on; };
struct Window {
    SDL_Window* w = nullptr; SDL_Surface* s = nullptr; Picture pic, back; ImFont *head = nullptr, *plain = nullptr, *strong = nullptr; V page; std::string focus, down, name; std::vector<Hit> hits; float mx = -1, my = -1, scroll = 0, want = 0, tall = 0, room = 0; Dev dev = Dev::keys; Family family = Family::xbox; bool dirty = true, still = false;
    std::map<SDL_JoystickID, SDL_Gamepad*> pads; std::string held; Uint64 next = 0, last_press = 0; int last_source = -1; SDL_Cursor *arrow = nullptr, *pressed = nullptr; int cursor_size = 0; float drag_y = -1; bool dragged = false; std::string snap;
    float k = 1, left = 0, top = 0;                                    // everything is laid out on 1280 x 800
    float z(float v) const { return std::round(v * k); }
    void cursor() {
        const int size = (int)std::clamp(30 * k, 20.f, 90.f); if (size == cursor_size) return; cursor_size = size; auto style = make_menu_cursor();
        auto make = [&](const auto& layers) -> SDL_Cursor* { auto i = rex::ui::RenderMenuCursor(layers, (float)size); if (i.width <= 0) return nullptr; SDL_Surface* f = SDL_CreateSurfaceFrom(i.width, i.height, SDL_PIXELFORMAT_RGBA32, i.rgba.data(), i.width * 4); SDL_Cursor* c = SDL_CreateColorCursor(f, i.hot_x, i.hot_y); SDL_DestroySurface(f); return c; };
        SDL_Cursor *a = arrow, *b = pressed; arrow = make(style.normal); pressed = make(style.pressed); if (arrow) SDL_SetCursor(arrow); if (a) SDL_DestroyCursor(a); if (b) SDL_DestroyCursor(b);
    }
    void device(Dev d) { if (dev == d) return; dev = d; dirty = true; if (d == Dev::pad) SDL_HideCursor(); else if (d == Dev::mouse) SDL_ShowCursor(); }
    const Hit* at(float x, float y) const { for (auto i = hits.rbegin(); i != hits.rend(); ++i) if (i->on && x >= i->x0 && x < i->x1 && y >= i->y0 && y < i->y1) return &*i; return nullptr; }
    const Hit* find(const std::string& id) const { for (auto& h : hits) if (h.id == id && h.on) return &h; return nullptr; }
    void press(const std::string& id, int source) {                    // the Deck's own controls can come as a key and as a controller at once: the second one is the same press
        const Uint64 now = SDL_GetTicks(); if (source != last_source && now - last_press < 90) return; last_press = now; last_source = source; if (!id.empty()) say("{\"press\": " + quoted(id) + "}");
    }
    void go(const std::string& what, int source) {
        if (what == "ok") { if (find(focus)) press(focus, source); return; } if (what == "back") { press(page["back"].s, source); return; }
        const Uint64 now = SDL_GetTicks(); if (source != last_source && now - last_press < 90) return; last_press = now; last_source = source; const Hit* f = find(focus); const Hit* best = nullptr; float least = FLT_MAX; const bool side = what == "left" || what == "right"; const float sign = what == "down" || what == "right" ? 1.f : -1.f;
        if (!f) { for (auto& h : hits) if (h.on) { best = &h; break; } } else for (auto& h : hits) { if (!h.on || h.id == f->id) continue; const float dx = (h.x0 + h.x1 - f->x0 - f->x1) / 2, dy = (h.y0 + h.y1 - f->y0 - f->y1) / 2; const float along = (side ? dx : dy) * sign, across = side ? (h.y1 <= f->y0 || h.y0 >= f->y1 ? 1e6f : 0) : std::max(0.f, std::max(h.x0 - f->x1, f->x0 - h.x1)); if (along <= 1) continue; const float d = along + across * 3 + (side ? 0 : std::abs(dx) * 0.05f); if (d < least && across < 1e6f) least = d, best = &h; }
        if (best) { focus = best->id; if (best->in_list) { const float a = z(34), y0 = best->y0 - a, y1 = best->y1 + a; if (y0 < top) want = std::max(0.f, want - (top - y0)); else if (y1 > top + room) want = std::min(std::max(0.f, tall - room), want + (y1 - top - room)); } dirty = true; } else if (!side && (what == "up" ? want > 0 : want < tall - room)) want = std::clamp(want + sign * z(80), 0.f, std::max(0.f, tall - room)), dirty = true;
    }
    void set(V v) {
        const std::string n = v["page"].s; const bool other = n != name; name = n; page = std::move(v); if (other) { scroll = want = 0; focus = page["focus"].s; down.clear(); } dirty = true; const std::string f = page["refocus"].s; if (!f.empty()) focus = f;
    }
    // ---- drawing
    static float width(ImFont* f, float px, const std::string& t) { return f->CalcTextSizeA(px, FLT_MAX, 0, t.c_str()).x; }
    void word(ImDrawList* d, ImFont* f, float px, float x, float y, ImU32 c, const std::string& t, bool shadow = false) { if (shadow) d->AddText(f, px, { std::round(x + px * .05f), std::round(y + px * .06f) }, 0xD0000000, t.c_str()); d->AddText(f, px, { std::round(x), std::round(y) }, c, t.c_str()); }
    std::string cut(ImFont* f, float px, std::string t, float most) { if (width(f, px, t) <= most) return t; while (t.size() > 3 && width(f, px, t + "...") > most) { do t.pop_back(); while (!t.empty() && ((unsigned char)t.back() & 0xC0) == 0x80); if (!t.empty() && (unsigned char)t.back() >= 0xC0) t.pop_back(); } return t + "..."; }
    float para(ImDrawList* d, ImFont* f, float px, float x, float y, float most, ImU32 c, const std::string& t) { if (t.empty()) return 0; const ImVec2 e = f->CalcTextSizeA(px, FLT_MAX, most, t.c_str()); if (d) d->AddText(f, px, { std::round(x), std::round(y) }, c, t.c_str(), nullptr, most); return e.y; }
    void art_at(ImDrawList* d, Art a, float x, float y, float w_, float h_, u32 seed, ImU32 tint = 0xFFFFFFFF) { const Texture& t = art(a, std::max(8, (int)w_), std::max(8, (int)h_), k, seed); d->AddImage(t.id(), { std::round(x), std::round(y) }, { std::round(x) + t.width, std::round(y) + t.height }, { 0, 0 }, { 1, 1 }, tint); }
    void sign(ImDrawList* d, const std::string& st, float cx, float cy) {
        const float r = z(13); auto line = [&](float a, float b, float c, float e) { d->AddLine({ cx + a * r, cy + b * r }, { cx + c * r, cy + e * r }, 0xFF101010, z(3)); };
        if (st == "ok") { d->AddCircleFilled({ cx, cy }, r, kGood, 24); line(-.45f, .02f, -.1f, .38f); line(-.1f, .38f, .5f, -.35f); } else if (st == "warn") { d->AddCircleFilled({ cx, cy }, r, kWarn, 24); line(0, -.55f, 0, .12f); line(0, .42f, 0, .55f); } else if (st == "bad") { d->AddCircleFilled({ cx, cy }, r, kBad, 24); line(-.38f, -.38f, .38f, .38f); line(-.38f, .38f, .38f, -.38f); }
        else if (st == "none") d->AddCircle({ cx, cy }, r - z(1), kDim, 24, z(2)); else if (st == "busy") { still = false; const float a = (float)(SDL_GetTicks() % 1200) / 1200 * 6.2831853f; d->PathArcTo({ cx, cy }, r - z(1), a, a + 4.2f, 24); d->PathStroke(kWarn, 0, z(3)); }
    }
    void key_cap(ImDrawList* d, float& x, float y, const std::string& what, const std::string& label) {      // the sign of the device in the player's hands, and what it does
        const float h = z(26); std::string t = what; if (dev == Dev::pad) {
            const bool ok = what == "Enter"; const float r = h / 2, cx = x + r, cy = y + r; d->AddCircleFilled({ cx, cy }, r, 0xFFD5DEE4, 28); if (family == Family::playstation) { const float q = r * .45f; if (ok) { d->AddLine({ cx - q, cy - q }, { cx + q, cy + q }, 0xFF202020, z(2.4f)); d->AddLine({ cx - q, cy + q }, { cx + q, cy - q }, 0xFF202020, z(2.4f)); } else d->AddCircle({ cx, cy }, q * 1.15f, 0xFF202020, 20, z(2.4f)); }
            else { const char* c = ok ? "A" : "B"; word(d, strong, z(18), cx - width(strong, z(18), c) / 2, cy - z(11), 0xFF202020, c); } x += h;
        } else { const float w_ = std::max(h, width(strong, z(15), t) + z(16)); d->AddRectFilled({ x, y + z(2) }, { x + w_, y + h + z(2) }, 0xFF5C666E, z(4)); d->AddRectFilled({ x, y }, { x + w_, y + h - z(1) }, 0xFFD5DEE4, z(4)); word(d, strong, z(15), x + (w_ - width(strong, z(15), t)) / 2, y + z(3), 0xFF202020, t); x += w_; }
        x += z(9); word(d, head, z(19), x, y + z(0), kText, label, true); x += width(head, z(19), label) + z(30);
    }
    void draw() {
        SDL_GetWindowSizeInPixels(w, &pic.width, &pic.height); const int W = std::max(320, pic.width), H = std::max(240, pic.height); if (pic.px.size() != (size_t)W * H || back.width != W || back.height != H) { pic = Picture(W, H, 0xFF000000); art_forget(); const int q = std::max(1, H / 540); k = std::min(W / 1280.f, H / 800.f); back = scaled(paint(Art::backdrop, W / q, H / q, k / q, 1), W, H); } pic.px = back.px;
        k = std::min(W / 1280.f, H / 800.f); left = std::round((W - 1280 * k) / 2); const float X = left + z(48), WD = z(1184); cursor(); still = true; auto& io = ImGui::GetIO(); io.DisplaySize = { (float)W, (float)H }; io.DeltaTime = .016f; ImGui::NewFrame(); ImDrawList* d = ImGui::GetBackgroundDrawList(); hits.clear();
        // heading
        float y = z(26); const std::string title = page["title"].s; float px = z(56); while (px > z(26) && width(head, px, title) > WD) px -= z(2); word(d, head, px, X, y, kLight, title, true); y += px * 1.24f; art_at(d, Art::bar_red, X - z(8), y, std::min(WD, width(head, px, title) * .92f), z(9), 5); y += z(17); if (const std::string& t = page["sub"].s; !t.empty()) y += para(d, plain, z(19), X, y, WD, kText, t) + z(6);
        // panel
        const auto& B = page["buttons"].l; const float bottom = H - z(56) - (B.empty() ? 0 : z(72)); top = y + z(18); room = bottom - top - z(16); art_at(d, Art::panel, X - z(26), y - z(6), WD + z(52), bottom - y + z(12), 3); d->PushClipRect({ X, top }, { X + WD, top + room }, true); float at_y = top + z(5) - scroll; const float x0 = X + z(16), wide = WD - z(32); int n = 0;
        auto lit = [&](const std::string& id) { return !id.empty() && focus == id; };
        auto add = [&](const std::string& id, float a, float b, bool on = true) { if (!id.empty()) hits.push_back({ id, x0 - z(8), std::max(a, top - z(400)), x0 + wide + z(8), b, true, on }); };
        for (auto& i : page["items"].l) {
            const std::string& t = i["t"].s; const std::string& id = i["id"].s; const bool l = lit(id); n++;
            if (t == "row") {
                const float tx = x0 + z(46), act = i["act"].s.empty() ? 0 : width(head, z(20), i["act"].s) + z(26), most = wide - z(56) - act; const std::string &a = i["text"].s, &m = i["more"].s; float h = z(36); h += para(nullptr, plain, z(18), 0, 0, most, 0, a) + (m.empty() ? 0 : para(nullptr, plain, z(16), 0, 0, most, 0, m) + z(2)) + z(a.empty() && m.empty() ? 4 : 9);
                if (l) art_at(d, Art::bar_red, x0 - z(8), at_y, wide + z(16), h, 2 + (u32)n, 0xB0FFFFFF); else d->AddRectFilled({ x0 - z(8), at_y }, { x0 + wide + z(8), at_y + h - z(3) }, 0x58000000);
                sign(d, i["state"].s, x0 + z(16), at_y + (a.empty() && m.empty() ? z(19) : z(26))); word(d, head, z(23), tx, at_y + z(3), l ? kLight : kText, i["name"].s, true); if (const std::string& o = i["where"].s; !o.empty()) { const float nx = tx + width(head, z(23), i["name"].s) + z(18); word(d, plain, z(16), nx, at_y + z(9), l ? kLight : kDim, cut(plain, z(16), o, x0 + wide - act - z(20) - nx)); } if (act) word(d, head, z(20), x0 + wide - width(head, z(20), i["act"].s) - z(10), at_y + z(5), l ? kLight : kDim, i["act"].s, true);
                float q = at_y + z(34); q += para(d, plain, z(18), tx, q, most, i["state"].s == "bad" ? 0xFF9DAFFF : l ? kLight : kText, a); if (!m.empty()) para(d, plain, z(16), tx, q + z(2), most, l ? kLight : kDim, m); add(id, at_y, at_y + h); at_y += h + z(3);
            } else if (t == "item" || t == "check") {
                const float h = z(46); if (l) art_at(d, Art::bar_red, x0 - z(8), at_y, wide + z(16), h - z(3), 2 + (u32)n % 7); else d->AddRectFilled({ x0 - z(8), at_y }, { x0 + wide + z(8), at_y + h - z(3) }, 0x58000000); float tx = x0 + z(12); if (t == "check") { const float r = z(11), cy = at_y + h / 2 - z(2); d->AddRect({ tx, cy - r }, { tx + 2 * r, cy + r }, l ? kLight : kText, z(3), 0, z(2)); if (i["on"]) { d->AddLine({ tx + r * .4f, cy }, { tx + r * .85f, cy + r * .5f }, kLight, z(3)); d->AddLine({ tx + r * .85f, cy + r * .5f }, { tx + r * 1.65f, cy - r * .5f }, kLight, z(3)); } tx += z(38); }
                const std::string& r = i["right"].s; const float rw = r.empty() ? 0 : width(plain, z(17), r) + z(20); word(d, head, z(21), tx, at_y + z(8), l ? kLight : kText, cut(head, z(21), i["text"].s, x0 + wide - tx - rw), true); if (rw) word(d, plain, z(17), x0 + wide - rw + z(8), at_y + z(11), l ? kLight : kDim, r); add(id, at_y, at_y + h); at_y += h;
            } else if (t == "text") { const bool big = (bool)i["big"]; at_y += z(5) + para(d, big ? head : plain, z(big ? 26 : 19), x0, at_y + z(5), wide, i["dim"] ? kDim : big ? kLight : kText, i["text"].s) + z(7); }
            else if (t == "bar") { const float h = z(28), done = (float)std::clamp(i["done"].n, 0., 1.); at_y += z(8); art_at(d, Art::bar_dark, x0, at_y, wide, h, 6); d->PushClipRect({ x0, at_y }, { x0 + wide * done, at_y + h }, true); art_at(d, Art::bar_red, x0, at_y, wide, h, 6); d->PopClipRect(); at_y += h + z(8); word(d, strong, z(19), x0, at_y, kText, i["text"].s); const std::string& r = i["right"].s; word(d, plain, z(19), x0 + wide - width(plain, z(19), r), at_y, kText, r); at_y += z(34); }
            else if (t == "line") { at_y += z(6); d->AddLine({ x0, at_y }, { x0 + wide, at_y }, 0x40889098, z(1)); at_y += z(8); }
        }
        d->PopClipRect(); tall = at_y + scroll - top; want = std::clamp(want, 0.f, std::max(0.f, tall - room)); if (std::abs(want - scroll) > .5f) { scroll += (want - scroll) * .35f; if (std::abs(want - scroll) < 1) scroll = want; still = false; dirty = true; }
        if (tall > room + 1) { const float bx = X + WD - z(5), bh = room * room / tall, by = top + (room - bh) * (scroll / (tall - room)); d->AddRectFilled({ bx, top }, { bx + z(5), top + room }, 0x80000000); d->AddRectFilled({ bx, by }, { bx + z(5), by + bh }, kAccent); }
        for (auto& h : hits) if (h.in_list) { h.y0 = std::max(h.y0, dev == Dev::mouse ? top : h.y0); if (dev == Dev::mouse) h.y1 = std::min(h.y1, top + room); }
        // buttons: the main one on the right
        float bx = X + WD; const float by = H - z(56) - z(58); for (auto i = B.rbegin(); i != B.rend(); ++i) {
            const V& b = *i; const bool main = (bool)b["main"], on = b["on"].k == V::NIL || b["on"], l = lit(b["id"].s); const float size = z(main ? 27 : 22), bw = std::max(z(main ? 210 : 130), width(head, size, b["text"].s) + z(48)), bh = z(54); bx -= bw; art_at(d, l || main ? Art::bar_red : Art::bar_dark, bx, by, bw, bh, (u32)bw, !on ? 0x50FFFFFF : l ? 0xFFFFFFFF : main ? 0xFFB0B0B0 : 0xFFD8D8D8); if (l) d->AddRect({ bx - z(2), by - z(2) }, { bx + bw + z(2), by + bh + z(2) }, 0xC0F0F7FC, z(3), 0, z(2));
            word(d, head, size, bx + (bw - width(head, size, b["text"].s)) / 2, by + (bh - size * 1.42f) / 2, !on ? kDim : l || main ? kLight : kText, b["text"].s, true); hits.push_back({ b["id"].s, bx, by, bx + bw, by + bh, false, on }); bx -= z(14);
        }
        if (dev != Dev::mouse) { float x = X; key_cap(d, x, H - z(42), "Enter", page["words"]["choose"].s); if (!page["back"].s.empty()) key_cap(d, x, H - z(42), "Esc", page["words"]["back"].s); }
        ImGui::Render(); ImDrawData* data = ImGui::GetDrawData(); serve_textures(data); tmx::ui::draw(data, pic);
        if (dev != Dev::mouse && !find(focus)) { focus = page["focus"].s; if (!find(focus)) for (auto& h : hits) if (h.on) { focus = h.id; break; } dirty |= (bool)find(focus); }
        if (SDL_Surface* o = SDL_GetWindowSurface(w); o && SDL_LockSurface(o)) { SDL_ConvertPixels(std::min(W, o->w), std::min(H, o->h), SDL_PIXELFORMAT_XRGB8888, pic.px.data(), W * 4, o->format, o->pixels, o->pitch); SDL_UnlockSurface(o); SDL_UpdateWindowSurface(w); }
    }
    void hover() { const Hit* h = at(mx, my); const std::string f = h ? h->id : ""; if (f != focus) focus = f, dirty = true; }
    void event(const SDL_Event& e) {
        const float dpi = SDL_GetWindowPixelDensity(w);
        switch (e.type) {
        case SDL_EVENT_QUIT: case SDL_EVENT_WINDOW_CLOSE_REQUESTED: say("{\"close\": 1}"); break;
        case SDL_EVENT_WINDOW_EXPOSED: case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED: case SDL_EVENT_WINDOW_RESIZED: dirty = true; break;
        case SDL_EVENT_MOUSE_MOTION: if (dev != Dev::mouse && std::abs(e.motion.xrel) + std::abs(e.motion.yrel) < 2) break; mx = e.motion.x * dpi; my = e.motion.y * dpi; device(Dev::mouse); if (drag_y >= 0) { if (std::abs(my - drag_y) > z(14) || dragged) { if (tall > room) want = scroll = std::clamp(scroll - (my - drag_y), 0.f, std::max(0.f, tall - room)); drag_y = my; dragged = true; down.clear(); dirty = true; } } hover(); break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN: mx = e.button.x * dpi; my = e.button.y * dpi; device(Dev::mouse); draw(); hover(); if (e.button.button == SDL_BUTTON_LEFT) { down = focus; drag_y = my; dragged = false; if (pressed) SDL_SetCursor(pressed); } dirty = true; break;
        case SDL_EVENT_MOUSE_BUTTON_UP: mx = e.button.x * dpi; my = e.button.y * dpi; hover(); if (arrow) SDL_SetCursor(arrow); if (e.button.button == SDL_BUTTON_LEFT && !down.empty() && down == focus && !dragged) press(focus, 0); down.clear(); drag_y = -1; dirty = true; break;
        case SDL_EVENT_MOUSE_WHEEL: device(Dev::mouse); want = std::clamp(want - e.wheel.y * z(90), 0.f, std::max(0.f, tall - room)); dirty = true; break;
        case SDL_EVENT_KEY_DOWN: { const char* a = nullptr; switch (e.key.key) { case SDLK_UP: a = "up"; break; case SDLK_DOWN: a = "down"; break; case SDLK_LEFT: a = "left"; break; case SDLK_RIGHT: a = "right"; break; case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE: a = "ok"; break; case SDLK_ESCAPE: case SDLK_BACKSPACE: a = "back"; break; case SDLK_F11: SDL_SetWindowFullscreen(w, !(SDL_GetWindowFlags(w) & SDL_WINDOW_FULLSCREEN)); break; default: break; } if (!a || (e.key.repeat && (*a == 'o' || *a == 'b'))) break; const bool was = dev == Dev::mouse; device(Dev::keys); if (was && !find(focus)) draw(); go(a, 1); break; }
        case SDL_EVENT_GAMEPAD_ADDED: if (!pads.count(e.gdevice.which)) if (SDL_Gamepad* g = SDL_OpenGamepad(e.gdevice.which)) pads[e.gdevice.which] = g; break;
        case SDL_EVENT_GAMEPAD_REMOVED: if (auto i = pads.find(e.gdevice.which); i != pads.end()) { SDL_CloseGamepad(i->second); pads.erase(i); } held.clear(); break;
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN: {
            const SDL_GamepadType t = SDL_GetGamepadTypeForID(e.gbutton.which); family = t == SDL_GAMEPAD_TYPE_PS3 || t == SDL_GAMEPAD_TYPE_PS4 || t == SDL_GAMEPAD_TYPE_PS5 ? Family::playstation : t == SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO || t == SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR ? Family::nintendo : Family::xbox; const int b = e.gbutton.button; const char* a = b == SDL_GAMEPAD_BUTTON_DPAD_UP ? "up" : b == SDL_GAMEPAD_BUTTON_DPAD_DOWN ? "down" : b == SDL_GAMEPAD_BUTTON_DPAD_LEFT ? "left" : b == SDL_GAMEPAD_BUTTON_DPAD_RIGHT ? "right" : nullptr;
            const bool letters = family == Family::nintendo; if (b == SDL_GAMEPAD_BUTTON_SOUTH) a = letters ? "back" : "ok"; if (b == SDL_GAMEPAD_BUTTON_EAST) a = letters ? "ok" : "back"; if (b == SDL_GAMEPAD_BUTTON_START) a = "ok"; if (!a) break; const bool was = dev == Dev::mouse; device(Dev::pad); if (was) draw(); go(a, 2); if (*a != 'o' && *a != 'b') held = a, next = SDL_GetTicks() + 380; break; }
        case SDL_EVENT_GAMEPAD_BUTTON_UP: held.clear(); break;
        case SDL_EVENT_GAMEPAD_AXIS_MOTION: { if (e.gaxis.axis != SDL_GAMEPAD_AXIS_LEFTX && e.gaxis.axis != SDL_GAMEPAD_AXIS_LEFTY) break; const bool xs = e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX; const int v = e.gaxis.value; const char* a = v > 20000 ? (xs ? "right" : "down") : v < -20000 ? (xs ? "left" : "up") : nullptr; if (a) { if (held != a) { const bool was = dev == Dev::mouse; device(Dev::pad); if (was) draw(); go(a, 3); held = a; next = SDL_GetTicks() + 380; } } else if (std::abs(v) < 12000 && (held == (xs ? "left" : "up") || held == (xs ? "right" : "down"))) held.clear(); break; }
        default: break;
        }
    }
    void take() {
        std::vector<V> all; { std::lock_guard l(lock); all.swap(inbox); } for (auto& v : all) {
            if (v["page"]) set(std::move(v)); else if (const V& c = v["key"]; c) { const bool was = dev == Dev::mouse; device(Dev::keys); if (dirty || was) draw(); go(c.s, 1); last_press = 0; } else if (v["pad"]) { device(Dev::pad); draw(); go(v["pad"].s, 2); last_press = 0; } else if (v["click"]) { draw(); if (const Hit* h = find(v["click"].s)) press(h->id, 0); else say("{\"no\": " + quoted(v["click"].s) + "}"); last_press = 0; }
            else if (v["point"].l.size() == 2) { mx = (float)v["point"].l[0].n; my = (float)v["point"].l[1].n; device(Dev::mouse); draw(); hover(); draw(); } else if (v["size"].l.size() == 2) { SDL_SetWindowSize(w, (int)v["size"].l[0].n, (int)v["size"].l[1].n); SDL_SyncWindow(w); dirty = true; }
            else if (v["family"]) { family = v["family"].s == "playstation" ? Family::playstation : v["family"].s == "nintendo" ? Family::nintendo : Family::xbox; dirty = true; }
            else if (v["snap"]) { for (int i = 0; i < 40; i++) { dirty = false; draw(); if (!dirty) break; } const std::string& f = v["snap"].s; say(save_png(std::wstring(f.begin(), f.end()), pic) ? "{\"snapped\": " + quoted(f) + "}" : "{\"no\": \"snap\"}"); }
        }
    }
};
int main(int argc, char** argv) {
    const char* title = argc > 1 ? argv[1] : "Setup"; SDL_SetHint(SDL_HINT_VIDEO_X11_NET_WM_BYPASS_COMPOSITOR, "0"); SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "0"); SDL_SetHint(SDL_HINT_APP_ID, argc > 3 ? argv[3] : "port-setup"); SDL_SetHint(SDL_HINT_FRAMEBUFFER_ACCELERATION, "0");
    if (!SDL_Init(SDL_INIT_VIDEO)) { fprintf(stderr, "no window: %s\n", SDL_GetError()); return 3; } SDL_InitSubSystem(SDL_INIT_GAMEPAD); if (argc > 2) SDL_AddGamepadMappingsFromFile(argv[2]);
    Window a; wake = SDL_RegisterEvents(1); int W = 1280, H = 800; bool full = getenv("PORT_FULL") != nullptr; SDL_Rect r{}; if (SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &r) && r.w > 0) { const float f = std::min(r.w * .8f / 1280, r.h * .8f / 800); if (f > 1) W = (int)(1280 * f), H = (int)(800 * f); if (r.w <= 1280 || r.h <= 800) { W = r.w; H = r.h; full = full || r.h <= 800; } }
    if (const char* z = getenv("PORT_SIZE")) sscanf(z, "%dx%d", &W, &H); a.w = SDL_CreateWindow(title, W, H, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | (full && !getenv("PORT_SIZE") ? SDL_WINDOW_FULLSCREEN : 0)); if (!a.w) { fprintf(stderr, "no window: %s\n", SDL_GetError()); return 3; } SDL_SetWindowMinimumSize(a.w, 800, 500);
    if (argc > 4) if (SDL_Surface* i = SDL_LoadPNG(argv[4])) { SDL_SetWindowIcon(a.w, i); SDL_DestroySurface(i); }
    ImGui::CreateContext(); auto& io = ImGui::GetIO(); io.IniFilename = io.LogFilename = nullptr; io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures | ImGuiBackendFlags_RendererHasVtxOffset; ImFontConfig f; f.OversampleH = 2; a.plain = io.Fonts->AddFontFromMemoryCompressedBase85TTF(rex::ui::GetInterRegularCompressedBase85(), 19, &f); a.strong = io.Fonts->AddFontFromMemoryCompressedBase85TTF(rex::ui::GetInterBoldCompressedBase85(), 19, &f); ImFontConfig g; g.FontDataOwnedByAtlas = false; g.OversampleH = 2; a.head = io.Fonts->AddFontFromMemoryTTF((void*)port_font_begin, (int)(port_font_end - port_font_begin), 26, &g);
    if (full) SDL_SyncWindow(a.w); SDL_GetWindowSizeInPixels(a.w, &W, &H); say("{\"ready\": [" + std::to_string(W) + ", " + std::to_string(H) + "]}"); std::thread(listen).detach();
    while (!over) {
        SDL_Event e; if (SDL_WaitEventTimeout(&e, a.dirty || !a.still ? 12 : a.held.empty() ? 500 : 30)) do a.event(e); while (SDL_PollEvent(&e)); a.take();
        if (!a.held.empty() && SDL_GetTicks() >= a.next) { a.go(a.held, 2); a.last_press = 0; a.next = SDL_GetTicks() + 110; } if (a.dirty || !a.still) { a.dirty = false; a.draw(); }
    }
    _exit(0);
}
