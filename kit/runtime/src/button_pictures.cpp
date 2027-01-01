// The buttons that the game shows, for the device that is used. The game has them in three places, and no file of it is changed:
//   ui/gfx/ui*.gfx     the menus and the HUD, a Flash movie: the symbols are drawings. The game gets a copy in which each symbol is a rectangle with a piece of a picture, ui_buttons.dds, which is ours
//   specials.rtt       characters of the game's own font: a picture with 64 x 64 cells
//   *.loc              all texts: those that name a button get room for the longest name behind the others
// The copies are made at the start from the player's own files. When the device changes, the picture, the cells and the texts are written over where the game has them in memory: they are found by a mark, and only
// written over if the whole piece is exactly what was put there. The renderer sees the change by itself. Everything runs on a thread of its own; while nothing changes nothing is done at all.
// The PlayStation set is the game's own drawings, letters are the game's own font, both read from the player's movie; the others are drawn here from circles, lines and boxes.
#include "game_file.h"
#include "button_pictures.h"
#if __has_include("button_texts.h")
#include "button_texts.h"                                             // of the game
#else
namespace tmx::rt { struct Said { u16 id[5]; const wchar_t* text[3]; }; static const Said kSaid[1] = {}; static const u16 LOST = 0xFFFF; static const wchar_t* const kLost[3] = { L"", L"", L"" }; struct Place_ { u16 from, to; input::Where where; input::Scheme scheme; }; static const Place_ kAbout[1] = {}; }      // a game without such sentences
#endif
#include "pads.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <set>
#include <string_view>
namespace tmx::rt {
using std::string; using std::vector; using std::wstring; using Bytes = vector<u8>;
static SRWLOCK lock = SRWLOCK_INIT; struct Hold { SRWLOCK* l; explicit Hold(SRWLOCK& x) : l(&x) { AcquireSRWLockExclusive(l); } ~Hold() { ReleaseSRWLockExclusive(l); } };
static u32 be32(const u8* p) { return (u32)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; } static u32 be16(const u8* p) { return p[0] << 8 | p[1]; } static u32 le32(const u8* p) { return (u32)p[3] << 24 | p[2] << 16 | p[1] << 8 | p[0]; } static u32 le16(const u8* p) { return p[1] << 8 | p[0]; }
static void put_be32(u8* p, u32 v) { p[0] = (u8)(v >> 24); p[1] = (u8)(v >> 16); p[2] = (u8)(v >> 8); p[3] = (u8)v; }
static u64 hash(const u8* p, size_t n) { u64 h = n * 0x9E3779B97F4A7C15ull; for (; n >= 8; p += 8, n -= 8) { u64 v; memcpy(&v, p, 8); h = (h ^ v) * 0xD6E8FEB86659FD93ull; h ^= h >> 32; } for (; n; n--) h = (h ^ *p++) * 0x100000001B3ull; return h ^ h >> 29; }
static u32 crc32(const u8* p, size_t n) { static u32 t[256]; if (!t[1]) for (u32 i = 0; i < 256; i++) { u32 c = i; for (int k = 0; k < 8; k++) c = c & 1 ? c >> 1 ^ 0xEDB88320 : c >> 1; t[i] = c; } u32 c = ~0u; while (n--) c = t[(u8)(c ^ *p++)] ^ c >> 8; return ~c; }

// ---- the keys and their names
struct KeyName { int key; const wchar_t *cap, *name, *french, *spanish; };   // cap: at most 5 letters, for pictures
static const KeyName kKeys[] = {
    { VK_LBUTTON, L"LMB", L"Left Mouse", L"Clic gauche", L"Clic izquierdo" }, { VK_RBUTTON, L"RMB", L"Right Mouse", L"Clic droit", L"Clic derecho" }, { VK_MBUTTON, L"MMB", L"Middle Mouse", L"Clic molette", L"Clic central" }, { VK_XBUTTON1, L"M4", L"Mouse 4", L"Souris 4", L"Rat\u00F3n 4" }, { VK_XBUTTON2, L"M5", L"Mouse 5", L"Souris 5", L"Rat\u00F3n 5" },
    { VK_SPACE, L"SPACE", L"Space", L"Espace", L"Espacio" }, { VK_RETURN, L"ENTER", L"Enter", L"Entr\u00E9e", L"Intro" }, { VK_BACK, L"BKSP", L"Backspace", L"Retour", L"Retroceso" }, { VK_ESCAPE, L"ESC", L"Esc", L"\u00C9chap", L"Esc" }, { VK_TAB, L"TAB", L"Tab", L"Tab", L"Tab" },
    { VK_SHIFT, L"SHIFT", L"Shift", L"Maj", L"May\u00FAs" }, { VK_LSHIFT, L"SHIFT", L"Left Shift", L"Maj gauche", L"May\u00FAs izq." }, { VK_RSHIFT, L"SHIFT", L"Right Shift", L"Maj droite", L"May\u00FAs der." }, { VK_CONTROL, L"CTRL", L"Ctrl", L"Ctrl", L"Ctrl" }, { VK_LCONTROL, L"CTRL", L"Left Ctrl", L"Ctrl gauche", L"Ctrl izq." }, { VK_RCONTROL, L"CTRL", L"Right Ctrl", L"Ctrl droite", L"Ctrl der." },
    { VK_MENU, L"ALT", L"Alt", L"Alt", L"Alt" }, { VK_LMENU, L"ALT", L"Left Alt", L"Alt", L"Alt" }, { VK_RMENU, L"ALT", L"Right Alt", L"Alt Gr", L"Alt Gr" }, { VK_CAPITAL, L"CAPS", L"Caps Lock", L"Verr. maj", L"Bloq May\u00FAs" },
    { VK_UP, L"\x1", L"Up Arrow", L"Haut", L"Arriba" }, { VK_DOWN, L"\x2", L"Down Arrow", L"Bas", L"Abajo" }, { VK_LEFT, L"\x3", L"Left Arrow", L"Gauche", L"Izquierda" }, { VK_RIGHT, L"\x4", L"Right Arrow", L"Droite", L"Derecha" },
    { VK_INSERT, L"INS", L"Insert", L"Inser", L"Insert" }, { VK_DELETE, L"DEL", L"Delete", L"Suppr", L"Supr" }, { VK_HOME, L"HOME", L"Home", L"D\u00E9but", L"Inicio" }, { VK_END, L"END", L"End", L"Fin", L"Fin" }, { VK_PRIOR, L"PGUP", L"Page Up", L"Page haut", L"Re P\u00E1g" }, { VK_NEXT, L"PGDN", L"Page Down", L"Page bas", L"Av P\u00E1g" },
    { 0x100, L"WHL+", L"Wheel Up", L"Molette haut", L"Rueda arriba" }, { 0x101, L"WHL-", L"Wheel Down", L"Molette bas", L"Rueda abajo" }, { 0x102, L"ENTER", L"Num Enter", L"Entr. num.", L"Intro num." },
    { VK_ADD, L"NUM+", L"Num +", L"Num +", L"Num +" }, { VK_SUBTRACT, L"NUM-", L"Num -", L"Num -", L"Num -" }, { VK_MULTIPLY, L"NUM*", L"Num *", L"Num *", L"Num *" }, { VK_DIVIDE, L"NUM/", L"Num /", L"Num /", L"Num /" }, { VK_DECIMAL, L"NUM.", L"Num .", L"Num .", L"Num ." } };
struct Key { int key = 0; wstring cap, name[3]; bool mouse() const { return key && key <= VK_XBUTTON2 && key != VK_CANCEL; } bool operator==(const Key& o) const { return key == o.key && cap == o.cap; } };
static ButtonKeys (&set_)= *new ButtonKeys{}; static Key (&tables)[PLACES][LAYOUTS][24] = *new Key[1][PLACES][LAYOUTS][24], (&actions)[ACTIONS] = *new Key[1][ACTIONS]; static const Key* key_of = tables[0][0]; static bool by_letter;   // key_of: the table for what is made now
static Key name_key(int k) {
    Key r; r.key = k; for (auto& x : kKeys) if (x.key == k) { r.cap = x.cap; r.name[0] = x.name; r.name[1] = x.french; r.name[2] = x.spanish; return r; }
    if (k >= VK_F1 && k <= VK_F24) r.cap = L"F" + std::to_wstring(k - VK_F1 + 1); else if (k >= VK_NUMPAD0 && k <= VK_NUMPAD9) r.cap = L"NUM" + std::to_wstring(k - VK_NUMPAD0);
    else if (u32 c = MapVirtualKeyW(k, MAPVK_VK_TO_CHAR) & 0x7FFF; c > 32) r.cap = wstring(1, (wchar_t)(u64)CharUpperW((LPWSTR)(u64)c)); else r.cap = k ? L"K" + std::to_wstring(k) : L"-";
    for (auto& n : r.name) n = r.cap; return r;
}
static void name_keys(const ButtonKeys& k) {
    for (int p = 0; p < PLACES; p++) for (int l = 0; l < LAYOUTS; l++) for (int i = 0; i < 24; i++) tables[p][l][i] = name_key(k.key[p][l][i]); for (int i = 0; i < ACTIONS; i++) actions[i] = name_key(k.action[i]); set_ = k; by_letter = k.letters;
}
static const Key* now_table() { return tables[std::min<int>(set_.place, PLACES - 1)][std::min<int>(set_.layout, LAYOUTS - 1)]; } static const Key* car_table() { return tables[input::IN_CAR][std::min<int>(set_.layout, LAYOUTS - 1)]; }
ButtonKeys button_keys(input::Where place, input::Scheme layout) {
    ButtonKeys k{}; for (int p = 0; p < PLACES; p++) for (int l = 0; l < LAYOUTS; l++) for (int i = 0; i < 24; i++) k.key[p][l][i] = input::prompt_key((input::Input)i, (input::Where)p, (input::Scheme)l); for (int i = 0; i < ACTIONS; i++) k.action[i] = input::prompt_key((input::Target)(input::T_FORWARD + i));
    k.place = place; k.layout = layout; k.joins = input::get("keyboard_player") == "player 1" && input::get("keyboard_shares") == "on"; k.letters = input::get("nintendo_labels") == "on"; return k;
}
static_assert((int)PAD_SQUARE == input::SQUARE && (int)PAD_RIGHT_Y_PLUS == input::RY_PLUS && input::T_FORWARD == (int)input::INPUTS);

// ---- drawing: places and lengths in the units of whoever draws; a canvas knows which part of them it shows
struct P2 { float x, y; }; using Line = vector<P2>; struct Color { float r, g, b, a; };
static Color rgb(u32 c, float a = 1) { return { (c >> 16 & 255) / 255.f, (c >> 8 & 255) / 255.f, (c & 255) / 255.f, a }; }
struct Edge { P2 a, b; int left, right, line; };                      // of a drawing of the movie: the areas on both sides and the kind of line, 0 = none
struct Canvas {
    int w, h; float x0, y0, ux, uy; vector<Color> px;                 // px: colour times alpha
    Canvas(int w_, int h_, float x, float y, float x2, float y2) : w(w_), h(h_), x0(x), y0(y), ux((x2 - x) / w_), uy((y2 - y) / h_), px(w_ * h_, Color{}) {}
    void put(int i, const Color& c, float cover) { float a = c.a * cover, k = 1 - a; Color& p = px[i]; p = { c.r * a + p.r * k, c.g * a + p.g * k, c.b * a + p.b * k, a + p.a * k }; }
    template <class F> void field(const Color& c, F&& distance) { float s = 2 / (ux + uy); for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { float d = distance(x0 + (x + 0.5f) * ux, y0 + (y + 0.5f) * uy) * s; if (d < 0.5f) put(y * w + x, c, std::min(1.f, 0.5f - d)); } }   // distance < 0 = inside
    void fill(const Color& c, const vector<Edge>& edges) {             // the inside by counting crossings, 8 lines in each row, exact along the line
        vector<float> row(w), cut; for (int y = 0; y < h; y++) {
            std::fill(row.begin(), row.end(), 0.f); bool any = false; for (int k = 0; k < 8; k++) {
                float at = y0 + (y + (k + 0.5f) / 8) * uy; cut.clear(); for (auto& e : edges) if ((e.a.y <= at) != (e.b.y <= at)) cut.push_back((e.a.x + (at - e.a.y) * (e.b.x - e.a.x) / (e.b.y - e.a.y) - x0) / ux); std::sort(cut.begin(), cut.end());
                for (size_t i = 0; i + 1 < cut.size(); i += 2) { float a = std::max(cut[i], 0.f), b = std::min(cut[i + 1], (float)w); any |= b > a; for (int x = (int)a; x < b; x++) row[x] += std::min(b, x + 1.f) - std::max(a, (float)x); } }
            if (any) for (int x = 0; x < w; x++) if (row[x] > 0) put(y * w + x, c, std::min(1.f, row[x] / 8)); }
    }
    void stroke(const Color& c, float width, const vector<Edge>& edges) {
        if (!edges.empty()) field(c, [&](float x, float y) { float best = 1e9f; for (auto& e : edges) { float dx = e.b.x - e.a.x, dy = e.b.y - e.a.y, l = dx * dx + dy * dy, t = l > 0 ? std::clamp(((x - e.a.x) * dx + (y - e.a.y) * dy) / l, 0.f, 1.f) : 0, ex = e.a.x + dx * t - x, ey = e.a.y + dy * t - y; best = std::min(best, ex * ex + ey * ey); } return sqrtf(best) - width / 2; });
    }
    void lines(const Color& c, float width, std::initializer_list<Line> all) { vector<Edge> e; for (auto& l : all) for (size_t i = 0; i + 1 < l.size(); i++) e.push_back({ l[i], l[i + 1], 0, 0, 1 }); stroke(c, width, e); }
    void polygon(const Color& c, const Line& l) { vector<Edge> e; for (size_t i = 0; i < l.size(); i++) e.push_back({ l[i], l[(i + 1) % l.size()], 0, 1, 0 }); fill(c, e); }
};
static float box(float x, float y, float cx, float cy, float hx, float hy, float r) { float a = fabsf(x - cx) - hx + r, b = fabsf(y - cy) - hy + r; return sqrtf(std::max(a, 0.f) * std::max(a, 0.f) + std::max(b, 0.f) * std::max(b, 0.f)) + std::min(std::max(a, b), 0.f) - r; }
static float around(float d, float width) { return fabsf(d) - width / 2; }   // the line along an edge

// ---- reading the movie (SWF as Scaleform writes it)
struct Bits {
    const u8 *p, *end; u32 n = 0; u32 u(u32 k) { u32 v = 0; while (k--) { v = v << 1 | (p < end ? *p >> (7 - n) & 1 : 0); if (++n == 8) { n = 0; p++; } } return v; } s32 s(u32 k) { u32 v = u(k); return k && v >> (k - 1) & 1 ? (s32)(v | (k < 32 ? ~0u << k : 0)) : (s32)v; }
    void align() { if (n) { n = 0; p++; } } u32 b() { align(); return p < end ? *p++ : (p++, 0); } u32 w() { u32 v = b(); return v | b() << 8; } bool bad() const { return p > end; }
};
struct Matrix { float a = 1, b = 0, c = 0, d = 1, x = 0, y = 0; };
static Matrix matrix(Bits& b) { Matrix m; b.align(); if (b.u(1)) { u32 n = b.u(5); m.a = b.s(n) / 65536.f; m.d = b.s(n) / 65536.f; } if (b.u(1)) { u32 n = b.u(5); m.b = b.s(n) / 65536.f; m.c = b.s(n) / 65536.f; } u32 n = b.u(5); m.x = b.s(n) / 20.f; m.y = b.s(n) / 20.f; b.align(); return m; }
static void rect(Bits& b, float* r) { b.align(); u32 n = b.u(5); for (int i = 0; i < 4; i++) r[i] = b.s(n) / 20.f; b.align(); }   // x, x2, y, y2
struct Shape { bool ok = false; float box[4]{}; vector<Color> fills, lines; vector<float> widths; vector<Edge> edges; vector<size_t> fill_at; vector<std::pair<int, int>> layers; };   // fill_at: where a plain fill colour stands in the tag; layers: how many fills and lines there are before each, a later one lies above
static bool styles(Bits& b, Shape& s, int version, const u8* tag) {    // plain colours only
    auto color = [&] { float r = b.b() / 255.f, g = b.b() / 255.f, l = b.b() / 255.f; return Color{ r, g, l, version >= 3 ? b.b() / 255.f : 1.f }; }; s.layers.push_back({ (int)s.fills.size(), (int)s.lines.size() });
    u32 k = b.b(); if (k == 255) k = b.w(); for (u32 i = 0; i < k; i++) { if (b.b() || b.bad()) return false; s.fill_at.push_back(b.p - tag); s.fills.push_back(color()); }
    k = b.b(); if (k == 255) k = b.w(); for (u32 i = 0; i < k; i++) { s.widths.push_back(b.w() / 20.f); if (version == 4) { u32 f = b.b(); b.b(); if ((f >> 4 & 3) == 2) b.w(); if (f & 8 || b.bad()) return false; } s.lines.push_back(color()); } return !b.bad();
}
static void edges_of(Bits& b, Shape& s, int version, const u8* tag = nullptr) {   // the outline itself; version 0 = a letter, in the font's units
    u32 nf = b.u(4), nl = b.u(4); int fills = 0, lines = 0; float unit = version ? 20.f : 1.f; s32 x = 0, y = 0; int f0 = 0, f1 = 0, line = 0; auto at = [&](s32 px, s32 py) { return P2{ px / unit, py / unit }; };
    while (!b.bad()) {
        if (b.u(1)) {
            s32 cx, cy, ex, ey; bool straight = b.u(1); u32 n = b.u(4) + 2; if (straight) { s32 dx = 0, dy = 0; if (b.u(1)) { dx = b.s(n); dy = b.s(n); } else if (b.u(1)) dy = b.s(n); else dx = b.s(n); ex = x + dx; ey = y + dy; s.edges.push_back({ at(x, y), at(ex, ey), f0, f1, line }); }
            else { cx = x + b.s(n); cy = y + b.s(n); ex = cx + b.s(n); ey = cy + b.s(n); P2 last = at(x, y); for (int i = 1; i <= 8; i++) { float t = i / 8.f, k = 1 - t; P2 q{ (x * k * k + 2 * cx * k * t + ex * t * t) / unit, (y * k * k + 2 * cy * k * t + ey * t * t) / unit }; s.edges.push_back({ last, q, f0, f1, line }); last = q; } }
            x = ex; y = ey; continue; }
        u32 f = b.u(5); if (!f) { s.ok = !b.bad(); return; } if (f & 1) { u32 n = b.u(5); x = b.s(n); y = b.s(n); } auto pick = [&](u32 n, int from) { u32 v = b.u(n); return v ? (int)v + from : 0; }; if (f & 2) f0 = pick(nf, fills); if (f & 4) f1 = pick(nf, fills); if (f & 8) line = pick(nl, lines); if (f & 16) { fills = (int)s.fills.size(); lines = (int)s.lines.size(); if (!tag || !styles(b, s, version, tag)) return; nf = b.u(4); nl = b.u(4); }
    }
}
static Shape shape(const u8* tag, size_t n, int version) {            // the tag's body behind the id; ok = false: something is in it that is not read here
    Shape s; Bits b{ tag, tag + n }; rect(b, s.box); float inner[4]; if (version == 4) { rect(b, inner); b.b(); } if (styles(b, s, version, tag)) edges_of(b, s, version, tag); return s;
}
static void draw(Canvas& c, const Shape& s, int only = 0) {           // in each layer areas first, then lines
    vector<Edge> e; auto area = [&](int i) { e.clear(); for (auto& x : s.edges) if ((x.left == i) != (x.right == i)) e.push_back(x); c.fill(s.fills[i - 1], e); }; if (only) return area(only);
    for (size_t l = 0; l < s.layers.size(); l++) { auto end = l + 1 < s.layers.size() ? s.layers[l + 1] : std::pair{ (int)s.fills.size(), (int)s.lines.size() }; for (int i = s.layers[l].first + 1; i <= end.first; i++) area(i); for (int i = s.layers[l].second + 1; i <= end.second; i++) { e.clear(); for (auto& x : s.edges) if (x.line == i) e.push_back(x); c.stroke(s.lines[i - 1], std::max(s.widths[i - 1], 0.05f), e); } }
}
struct Font { std::map<u32, u32> glyph; vector<Shape> shapes; vector<float> advance; float cap = 14000; };   // units: 20480 = the size of the letters; cap: height of an H
static Font font(const u8* t, size_t n) {
    Font f; if (n < 8) return f; u32 flags = t[2], name = t[4]; if (5 + name + 2 > n) return f; const u8 *q = t + 5 + name, *end = t + n; u32 count = le16(q), size = flags & 8 ? 4 : 2; const u8* table = q + 2; if (table + (count + 1) * size > end) return f;
    auto off = [&](u32 i) { return size == 4 ? le32(table + i * 4) : le16(table + i * 2); }; f.shapes.resize(count); f.advance.assign(count, 0); if (off(count) > (size_t)(end - table)) return f;
    for (u32 i = 0; i < count; i++) { if (off(i) > off(i + 1) || off(i + 1) > off(count)) return f; Bits b{ table + off(i), table + off(i + 1) }; if (b.p < b.end) edges_of(b, f.shapes[i], 0); }
    const u8* c = table + off(count); u32 wide = flags & 4 ? 2 : 1; if (c + count * (wide + (flags & 128 ? 2 : 0)) + (flags & 128 ? 6 : 0) > end) return f; for (u32 i = 0; i < count; i++) f.glyph.emplace(wide == 2 ? le16(c + i * 2) : c[i], i);
    if (flags & 128) for (u32 i = 0; i < count; i++) f.advance[i] = (s16)le16(c + count * wide + 6 + i * 2); if (auto h = f.glyph.find('H'); h != f.glyph.end()) for (auto& e : f.shapes[h->second].edges) f.cap = std::max(f.cap == 14000 ? 0 : f.cap, -e.a.y); return f;
}
static void letter(Canvas& c, const Color& ink, const Shape& s, float x, float y, float kx, float ky) { vector<Edge> e; e.reserve(s.edges.size()); for (auto& q : s.edges) if ((q.left != 0) != (q.right != 0)) e.push_back({ { x + q.a.x * kx, y + q.a.y * ky }, { x + q.b.x * kx, y + q.b.y * ky }, 0, 1, 0 }); c.fill(ink, e); }

// ---- what is taken from the movie
enum Cell : u8 { DISC, NUMBER1, CROSS, CIRCLE, TRIANGLE, SQUARE, SELECT, START, SELECT2, R2, L2, R1, L1, PAGE_TRIANGLE, PAGE_SQUARE, PAGE_CROSS, PAGE_CIRCLE, PAGE_L1, PAGE_L2, PAGE_R1, PAGE_R2, NUMBER2, MARK, CELLS };
struct Place { Cell cell; u8 col, row, wide; float cx, cy, hx, hy; };  // where it is in the picture (128 x 128 steps), and which part of the drawing's own space it shows. Wide cells of buttons: the disc is at the right end, a long name of a key grows to the left where the menus have room
#define DISC_(cx, cy, hx, hy) cx, cy, (hx) * 1.12f, (hy) * 1.12f
static const Place kPlaces[CELLS] = {
    { DISC, 0, 0, 1, DISC_(0, 0.48f, 34.9f, 34.9f) }, { NUMBER1, 1, 0, 1, 8, 12, 11, 11 }, { CROSS, 2, 0, 2, DISC_(0, 0.2f, 22.1f, 22.1f) }, { CIRCLE, 4, 0, 2, DISC_(0, -0.5f, 33.1f, 33.1f) }, { TRIANGLE, 6, 0, 2, DISC_(-7.8f, 1.45f, 16.9f, 14.7f) },
    { SQUARE, 0, 1, 2, DISC_(-6, 0, 12, 12.35f) }, { SELECT, 2, 1, 2, DISC_(-5.9f, 0, 7, 7) }, { START, 4, 1, 2, DISC_(-5.9f, 0, 7, 7) }, { SELECT2, 6, 1, 2, DISC_(-3.8f, -0.2f, 6.8f, 6.8f) },
    { R2, 0, 2, 2, 33, 25.7f, 54, 27 }, { L2, 2, 2, 2, 31, 25.7f, 54, 27 }, { R1, 4, 2, 1, 30, 25.7f, 46, 27 }, { L1, 5, 2, 1, 30, 25.7f, 46, 27 }, { PAGE_TRIANGLE, 6, 2, 1, 626.95f, 130.8f, 19, 19 }, { PAGE_SQUARE, 7, 2, 1, 580, 181.7f, 19, 19 },
    { PAGE_CROSS, 0, 3, 1, 627.25f, 228.5f, 19, 19 }, { PAGE_CIRCLE, 1, 3, 1, 674.3f, 181.3f, 19, 19 }, { PAGE_L1, 2, 3, 1, 301.7f, 44.5f, 27, 11 }, { PAGE_L2, 3, 3, 1, 310.7f, 8.5f, 27, 11 }, { PAGE_R1, 4, 3, 1, 621.7f, 44.5f, 27, 11 }, { PAGE_R2, 5, 3, 1, 613.7f, 7.5f, 27, 11 }, { NUMBER2, 6, 3, 1, 8, 12, 11, 11 }, { MARK, 7, 3, 1, 0, 0, 1, 1 } };
static const u32 AW = 1024, AH = 512, CELL = 128;
static bool on_disc(Cell c) { return c >= CROSS && c <= SELECT2; }
static void area(const Place& p, float* r) { r[0] = on_disc(p.cell) ? p.cx - 3 * p.hx : p.cx - p.hx; r[1] = p.cy - p.hy; r[2] = p.cx + p.hx; r[3] = p.cy + p.hy; }
static const struct { u32 crc; Cell cell; const char* what; } kDrawings[] = {   // the drawings by the CRC of their tag without the id: the same in the movies of all languages
    { 0xad561ffc, DISC, "disc" }, { 0x0b5cd5a8, CIRCLE, "circle" }, { 0x62d0f787, CROSS, "cross" }, { 0x3d4e3da1, TRIANGLE, "triangle" }, { 0xe2ea3889, SQUARE, "square" }, { 0xfa6a9892, SELECT, "select" }, { 0x2b2dcf70, SELECT2, "select of the invitation" }, { 0xd0b574af, START, "start" } };
static const struct { s16 box[4]; Cell cell; const char* what; } kLabels[] = { { { 70, 2127, 139, 889 }, R2, "R2" }, { { 74, 2020, 139, 889 }, L2, "L2" }, { { 70, 1688, 139, 889 }, L1, "L1" }, { { 75, 1847, 139, 889 }, R1, "R1" }, { { 29, 314, 54, 430 }, NUMBER1, "1" }, { { 9, 314, 54, 430 }, NUMBER2, "2" } };   // texts in drawings, by their box
static const struct { u32 rgb; Cell cell; } kPage[] = { { 0x339999, PAGE_TRIANGLE }, { 0xD68BD8, PAGE_SQUARE }, { 0x6666CC, PAGE_CROSS }, { 0xC9587A, PAGE_CIRCLE } };   // the drawing of the controller in the options has its symbols as areas with these colours
struct Text { Font font; float height = 0; struct G { u32 glyph; float x, y; }; vector<G> letters; Color ink{}; };
struct Art { bool have = false; Font font; Shape shapes[CELLS]; int fill[CELLS]{}; Text texts[CELLS]; }; static Art& art = *new Art;
static Text static_text(const u8* t, size_t n, const std::map<u32, std::pair<const u8*, size_t>>& fonts) {   // a text that the movie draws itself (behind the id)
    Text r; Bits b{ t, t + n }; float box_[4]; rect(b, box_); Matrix m = matrix(b); u32 gb = b.b(), ab = b.b(); float x = 0, y = 0; while (!b.bad()) {
        u32 f = b.b(); if (!f) break; if (f & 8) { u32 id = b.w(); if (auto i = fonts.find(id); i != fonts.end()) r.font = font(i->second.first, i->second.second); } if (f & 4) { float x_ = b.b() / 255.f, y_ = b.b() / 255.f; r.ink = { x_, y_, b.b() / 255.f, 1 }; }
        if (f & 1) x = (s16)b.w() / 20.f; if (f & 2) y = (s16)b.w() / 20.f; if (f & 8) r.height = b.w() / 20.f; u32 k = b.b(); while (k--) { u32 g = b.u(gb); r.letters.push_back({ g, m.x + x * m.a, m.y + y * m.d }); x += b.s(ab) / 20.f; } b.align(); } return r;
}

// ---- pictures of one button. Around (x, y), r = radius of the disc
static const u32 kDark = 0x222222, kRing = 0xCBC7C4;
static float text_width(const wstring& s, float height) { float w = 0; for (wchar_t c : s) { auto g = art.font.glyph.find(c); if (g != art.font.glyph.end()) w += art.font.advance[g->second]; } return w * height / art.font.cap; }
static void write(Canvas& c, const Color& ink, const wstring& s, float x, float y, float height, float most) {   // centred, narrower if it needs to be
    if (s.size() == 1 && s[0] <= 4) { static const s8 k[4][6] = { { 0, -7, 8, 6, -8, 6 }, { 0, 7, 8, -6, -8, -6 }, { -7, 0, 6, -8, 6, 8 }, { 7, 0, -6, -8, -6, 8 } }; const s8* q = k[s[0] - 1]; float u = height / 15; c.polygon(ink, { { x + q[0] * u, y + q[1] * u }, { x + q[2] * u, y + q[3] * u }, { x + q[4] * u, y + q[5] * u } }); return; }
    float w = text_width(s, height), k = height / art.font.cap, kx = w > most ? k * most / w : k; x -= std::min(w, most) / 2; for (wchar_t ch : s) { auto g = art.font.glyph.find(ch); if (g == art.font.glyph.end()) continue; letter(c, ink, art.font.shapes[g->second], x, y + height / 2, kx, k); x += art.font.advance[g->second] * kx; }
}
static void ring(Canvas& c, float x, float y, float r) { auto d = [&](float a, float b) { return sqrtf((a - x) * (a - x) + (b - y) * (b - y)) - r * 0.957f; }; c.field(rgb(kDark), d); c.field(rgb(kRing, 0.5f), [&](float a, float b) { return around(d(a, b), r * 0.086f); }); }
static void mouse(Canvas& c, const Color& ink, float x, float y, float r, int key, bool solid) {   // a mouse with one button filled
    float hx = r * 0.64f, hy = r * 0.93f, t = r * 0.13f, split = y - r * 0.12f; auto d = [&](float a, float b) { return box(a, b, x, y, hx, hy, r * 0.62f); }; if (solid) c.field(rgb(kDark), d);
    float side = key == VK_LBUTTON ? -1.f : 1.f; c.field(ink, [&](float a, float b) { return std::max({ d(a, b), side * (x - a), b - split }); });
    c.field(ink, [&](float a, float b) { float e = d(a, b); return std::min(around(e + t / 2, t), std::max(e, std::min(fabsf(b - split) - t * 0.4f, std::max(fabsf(a - x) - t * 0.4f, b - split)))); });
}
static void cap(Canvas& c, const Key& k, float x, float y, float r, float widest, bool middle) {   // the key; its right end stays where the disc's is, or its middle
    if (k.key == VK_LBUTTON || k.key == VK_RBUTTON) return mouse(c, rgb(kRing), x, y, r, k.key, true); float hy = r * 0.93f, height = r * (k.cap.size() > 1 ? 0.92f : 1.08f), w = std::clamp(text_width(k.cap, height) + r * 0.62f, hy * 2, r * widest), cx = middle ? x : x + hy - w / 2;
    auto d = [&](float a, float b) { return box(a, b, cx, y, w / 2, hy, r * 0.3f); }; c.field(rgb(kDark), d); c.field(rgb(kRing, 0.6f), [&](float a, float b) { return around(d(a, b) + r * 0.04f, r * 0.09f); }); write(c, rgb(kRing), k.cap, cx, y, height, w - r * 0.42f);
}
static void view(Canvas& c, const Color& ink, float x, float y, float r) {   // two windows
    float t = r * 0.13f; auto a = [&](float px, float py) { return box(px, py, x - r * 0.17f, y - r * 0.15f, r * 0.36f, r * 0.29f, r * 0.06f); }; auto b = [&](float px, float py) { return box(px, py, x + r * 0.17f, y + r * 0.15f, r * 0.36f, r * 0.29f, r * 0.06f); };
    c.field(ink, [&](float px, float py) { return std::max(around(a(px, py), t), -(b(px, py) - t * 1.2f)); }); c.field(ink, [&](float px, float py) { return around(b(px, py), t); });
}
static void menu(Canvas& c, const Color& ink, float x, float y, float r) { float t = r * 0.15f, h = r * 0.46f; c.lines(ink, t, { { { x - h, y - r * 0.33f }, { x + h, y - r * 0.33f } }, { { x - h, y }, { x + h, y } }, { { x - h, y + r * 0.33f }, { x + h, y + r * 0.33f } } }); }
static void sign(Canvas& c, const Color& ink, float x, float y, float r, bool plus) { float h = r * 0.5f, t = r * 0.2f; c.field(ink, [&](float a, float b) { float d = box(a, b, x, y, h, t / 2, 0); return plus ? std::min(d, box(a, b, x, y, t / 2, h, 0)) : d; }); }
struct Names { const wchar_t *face[4], *one[6]; };                    // cross, circle, triangle, square; L1 R1 L2 R2 L3 R3
static const Names kNames[5] = { { { L"X", L"Circle", L"Triangle", L"Square" }, { L"L1", L"R1", L"L2", L"R2", L"L3", L"R3" } }, { { L"A", L"B", L"Y", L"X" }, { L"LB", L"RB", L"LT", L"RT", L"LS", L"RS" } }, { { L"B", L"A", L"X", L"Y" }, { L"L", L"R", L"ZL", L"ZR", L"LS", L"RS" } }, {}, { { L"A", L"B", L"Y", L"X" }, { L"L", L"R", L"ZL", L"ZR", L"LS", L"RS" } } };   // the last: a Switch controller whose letters count, not their places
static const Names& names(ButtonSet set) { return kNames[set == ButtonSet::SWITCH && by_letter ? 4 : (int)set]; }
static const PadInput kFace[4] = { PAD_CROSS, PAD_CIRCLE, PAD_TRIANGLE, PAD_SQUARE }, kOne[6] = { PAD_L1, PAD_R1, PAD_L2, PAD_R2, PAD_L3, PAD_R3 };
static const u32 kXbox[4] = { 0x6DBB4C, 0xD2483F, 0xE3B53C, 0x4C93DB };   // green, red, yellow, blue, as dull as the game's own colours
static void face(Canvas& c, ButtonSet set, int i, float x, float y, float r) { write(c, rgb(set == ButtonSet::XBOX ? kXbox[i] : kRing), names(set).face[i], x, y, r * 1.12f, r * 1.5f); }
static void one(Canvas& c, const Color& ink, ButtonSet set, int i, float x, float y, float height, float most) { if (set == ButtonSet::KEYBOARD) { const Key& k = key_of[kOne[i]]; if (k.key == VK_LBUTTON || k.key == VK_RBUTTON) return mouse(c, ink, x, y, height * 0.72f, k.key, false); return write(c, ink, k.cap, x, y, height, most); } write(c, ink, names(set).one[i], x, y, height, most); }
static void original(Canvas& c, Cell cell) {                          // the game's own drawing
    const Text& t = art.texts[cell]; for (auto& g : t.letters) if (g.glyph < t.font.shapes.size()) letter(c, t.ink, t.font.shapes[g.glyph], g.x, g.y, t.height / 20480, t.height / 20480); if (t.letters.empty() && art.shapes[cell].ok) draw(c, art.shapes[cell], art.fill[cell]);
}
static void picture(Canvas& c, Cell cell, ButtonSet set) {
    const Place& p = kPlaces[cell]; float x = p.cx, y = p.cy; bool keys = set == ButtonSet::KEYBOARD; if (cell == MARK) return; key_of = cell < PAGE_TRIANGLE ? tables[input::IN_MENU][0] : car_table(); if (set == ButtonSet::PLAYSTATION) return original(c, cell);   // the controls page tells what the buttons do while driving
    if (on_disc(cell)) {                                              // in a space where the disc is round
        Canvas d(c.w, c.h, -3.36f, -1.12f, 1.12f, 1.12f); int i = cell - CROSS; static const PadInput in[7] = { PAD_CROSS, PAD_CIRCLE, PAD_TRIANGLE, PAD_SQUARE, PAD_SELECT, PAD_START, PAD_SELECT };
        if (keys) cap(d, key_of[in[i]], 0, 0, 1, 3, false); else if (i < 4) face(d, set, i, 0, 0, 1); else { ring(d, 0, 0, 1); bool start = in[i] == PAD_START; if (set == ButtonSet::SWITCH) sign(d, rgb(kRing), 0, 0, 1, start); else (start ? menu : view)(d, rgb(kRing), 0, 0, 1); } c.px = std::move(d.px); return; }
    switch (cell) {
    case DISC: if (!keys) original(c, cell); return; case NUMBER1: case NUMBER2: return;
    case R2: case L2: case R1: case L1: return one(c, art.texts[cell].ink, set, cell == L1 ? 0 : cell == R1 ? 1 : cell == L2 ? 2 : 3, x, y, 35, cell == R2 || cell == L2 ? 100.f : 76.f);
    case PAGE_L1: case PAGE_L2: case PAGE_R1: case PAGE_R2: return one(c, rgb(0xC9BDA5), set, cell == PAGE_L1 ? 0 : cell == PAGE_R1 ? 1 : cell == PAGE_L2 ? 2 : 3, x, y, 15, 46);
    default: { int i = cell == PAGE_CROSS ? 0 : cell == PAGE_CIRCLE ? 1 : cell == PAGE_TRIANGLE ? 2 : 3; if (i == 2) { y += 2.6f; c.field(rgb(0x272727), [&](float a, float b) { return sqrtf((a - x) * (a - x) + (b - y) * (b - y)) - 15.4f; }); } if (!keys) return face(c, set, i, x, y, 15.5f); const Key& k = key_of[kFace[i]]; if (k.key == VK_LBUTTON || k.key == VK_RBUTTON) return mouse(c, rgb(kRing), x, y, 13, k.key, false); return write(c, rgb(kRing), k.cap, x, y, k.cap.size() > 2 ? 12.f : 17.f, 31); } }   // the triangle is not in the middle of its disc, and it has the lighter colour of the controller inside
}

// ---- DXT5
static u32 to565(const float* c) { auto q = [](float v, int m) { return (u32)std::clamp((int)(v * m + 0.5f), 0, m); }; return q(c[0], 31) << 11 | q(c[1], 63) << 5 | q(c[2], 31); }
static void from565(u32 v, float* c) { c[0] = (v >> 11) / 31.f; c[1] = (v >> 5 & 63) / 63.f; c[2] = (v & 31) / 31.f; }
static void block(const Color* p, const Color& empty, u8* out) {      // 16 points, colour times alpha
    float a[16], c[16][3], mid[3] = {}, sum = 0; int lo = 255, hi = 0, q[16]; for (int i = 0; i < 16; i++) { a[i] = std::clamp(p[i].a, 0.f, 1.f); q[i] = (int)(a[i] * 255 + 0.5f); lo = std::min(lo, q[i]); hi = std::max(hi, q[i]); sum += a[i]; mid[0] += p[i].r; mid[1] += p[i].g; mid[2] += p[i].b; }
    if (sum < 0.01f) { mid[0] = empty.r; mid[1] = empty.g; mid[2] = empty.b; } else for (float& m : mid) m /= sum; for (int i = 0; i < 16; i++) for (int k = 0; k < 3; k++) c[i][k] = a[i] < 0.02f ? mid[k] : std::min(1.f, (&p[i].r)[k] / a[i]);
    out[0] = (u8)hi; out[1] = (u8)lo; u64 bits = 0; for (int i = 0; i < 16; i++) { int best = 0, err = 999; for (int k = 0; k < 8 && hi > lo; k++) { int v = k == 0 ? hi : k == 1 ? lo : ((8 - k) * hi + (k - 1) * lo + 3) / 7, e = abs(v - q[i]); if (e < err) { err = e; best = k; } } bits |= (u64)best << (3 * i); } for (int i = 0; i < 6; i++) out[2 + i] = (u8)(bits >> (8 * i));
    float d[3] = { 0.001f, 0.002f, 0.0005f }, cov[6] = {}; for (int i = 0; i < 16; i++) { float x = c[i][0] - mid[0], y = c[i][1] - mid[1], z = c[i][2] - mid[2]; cov[0] += a[i] * x * x; cov[1] += a[i] * x * y; cov[2] += a[i] * x * z; cov[3] += a[i] * y * y; cov[4] += a[i] * y * z; cov[5] += a[i] * z * z; }   // the direction in which the colours differ most
    for (int k = 0; k < 6; k++) { float x = cov[0] * d[0] + cov[1] * d[1] + cov[2] * d[2], y = cov[1] * d[0] + cov[3] * d[1] + cov[4] * d[2], z = cov[2] * d[0] + cov[4] * d[1] + cov[5] * d[2], l = sqrtf(x * x + y * y + z * z); if (l < 1e-12f) { d[0] = d[1] = d[2] = 0.577f; break; } d[0] = x / l; d[1] = y / l; d[2] = z / l; }
    float t0 = 1e9f, t1 = -1e9f; for (auto& x : c) { float t = 0; for (int k = 0; k < 3; k++) t += (x[k] - mid[k]) * d[k]; t0 = std::min(t0, t); t1 = std::max(t1, t); } if (t1 - t0 < 0.02f) {   // one colour: for each part of it the two steps between which it lies best, at a third of the way
        u32 v[2] = {}; static const int m[3] = { 31, 63, 31 }, sh[3] = { 11, 5, 0 }; for (int k = 0; k < 3; k++) { int lo_ = (int)(std::clamp(mid[k], 0.f, 1.f) * m[k]), hi_ = std::min(lo_ + 1, m[k]), best = 0; float err = 9; for (int j = 0; j < 4; j++) { float x = (2 * (j & 1 ? hi_ : lo_) + (j & 2 ? hi_ : lo_)) / 3.f / m[k], e_ = fabsf(x - mid[k]); if (e_ < err) { err = e_; best = j; } } v[0] |= (best & 1 ? hi_ : lo_) << sh[k]; v[1] |= (best & 2 ? hi_ : lo_) << sh[k]; }
        for (int i = 0; i < 4; i++) { out[8 + i] = (u8)(v[i >> 1] >> (8 * (i & 1))); out[12 + i] = 0xAA; } return; }
    float e[4][3]; for (int k = 0; k < 3; k++) { e[0][k] = mid[k] + d[k] * t1; e[1][k] = mid[k] + d[k] * t0; } u32 c0 = to565(e[0]), c1 = to565(e[1]); if (c0 < c1) std::swap(c0, c1); from565(c0, e[0]); from565(c1, e[1]); for (int k = 0; k < 3; k++) { e[2][k] = (2 * e[0][k] + e[1][k]) / 3; e[3][k] = (e[0][k] + 2 * e[1][k]) / 3; }
    u32 idx = 0; for (int i = 0; i < 16; i++) { float err = 1e9f; u32 best = 0; for (u32 k = 0; k < 4; k++) { float s = 0; for (int j = 0; j < 3; j++) s += (e[k][j] - c[i][j]) * (e[k][j] - c[i][j]); if (s < err) { err = s; best = k; } } idx |= best << (2 * i); } out[8] = (u8)c0; out[9] = (u8)(c0 >> 8); out[10] = (u8)c1; out[11] = (u8)(c1 >> 8); for (int i = 0; i < 4; i++) out[12 + i] = (u8)(idx >> (8 * i));
}
struct Picture { int w, h; vector<Color> px; };
static Picture half(const Picture& p) { Picture q{ std::max(1, p.w / 2), std::max(1, p.h / 2), {} }; q.px.resize(q.w * q.h); for (int y = 0; y < q.h; y++) for (int x = 0; x < q.w; x++) { Color s{}; for (int k = 0; k < 4; k++) { const Color& a = p.px[std::min(y * 2 + (k >> 1), p.h - 1) * p.w + std::min(x * 2 + (k & 1), p.w - 1)]; s.r += a.r / 4; s.g += a.g / 4; s.b += a.b / 4; s.a += a.a / 4; } q.px[y * q.w + x] = s; } return q; }
static void encode(const Picture& p, const Color& empty, u8* out, size_t step) { for (int y = 0; y < p.h; y += 4) for (int x = 0; x < p.w; x += 4) { Color b[16]; for (int k = 0; k < 16; k++) b[k] = p.px[std::min(y + (k >> 2), p.h - 1) * p.w + std::min(x + (k & 3), p.w - 1)]; block(b, empty, out + (y / 4) * step + (x / 4) * 16); } }
static const u8 kMark[64] = { 0x8D, 0x31, 0xE7, 0x5A, 0x0C, 0xF6, 0x92, 0x4B, 0x73, 0xD8, 0x1E, 0xA5, 0x69, 0xBC, 0x07, 0xF1, 0x3E, 0x84, 0xDA, 0x26, 0x57, 0xCB, 0x10, 0x9F, 0xE2, 0x4D, 0xB6, 0x78, 0x05, 0xAA, 0x63, 0xC9,
    0x1B, 0xFE, 0x70, 0x95, 0x2C, 0xD3, 0x48, 0x8E, 0xB1, 0x06, 0xEF, 0x5D, 0x34, 0xC7, 0x99, 0x62, 0xF8, 0x15, 0x7A, 0xAC, 0x43, 0xDE, 0x21, 0xB9, 0x66, 0x8B, 0x02, 0xED, 0x5F, 0x90, 0x3C, 0xD4 };
static const size_t MARK_AT = 128 + ((3 * 32 + 16) * 256 + (7 * 32 + 14)) * 16;   // in the file of the picture: the middle of its last cell
static Bytes make_atlas(ButtonSet set) {
    Picture p{ (int)AW, (int)AH, vector<Color>(AW * AH, Color{}) }; for (auto& q : kPlaces) { if (q.cell == MARK) continue; float r[4]; area(q, r); Canvas c(CELL * q.wide, CELL, r[0], r[1], r[2], r[3]); picture(c, q.cell, set); for (u32 y = 0; y < CELL; y++) memcpy(&p.px[(q.row * CELL + y) * AW + q.col * CELL], &c.px[y * c.w], c.w * sizeof(Color)); }
    size_t size = 128; u32 levels = 0; for (int w = AW, h = AH;; w = std::max(1, w / 2), h = std::max(1, h / 2)) { size += (size_t)std::max(1, (w + 3) / 4) * std::max(1, (h + 3) / 4) * 16; levels++; if (w == 1 && h == 1) break; }
    Bytes d(size); u32 head[32] = { 0x20534444, 124, 0xA1007, AH, AW, AW * AH, 0, levels, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 32, 4, 0x35545844, 0, 0, 0, 0, 0, 0x401008 }; memcpy(d.data(), head, 128); size_t at = 128; Color grey = rgb(set == ButtonSet::PLAYSTATION ? 0x666666 : kDark);
    for (u32 i = 0; i < levels; i++) { size_t step = (size_t)std::max(1, (p.w + 3) / 4) * 16; encode(p, grey, &d[at], step); at += step * std::max(1, (p.h + 3) / 4); if (i + 1 < levels) p = half(p); } memcpy(&d[MARK_AT], kMark, 64); return d;
}

// ---- the movie
// How a Huffman code's table is built and a code is read bit by bit (Huff::make, decode) follows construct() and decode() of puff 2.3, Copyright (C) 2002-2013 Mark Adler, zlib licence.
// This is an ALTERED version, rewritten and shortened in C++, and not the original software. The whole notice: launcher/packaging/licenses/puff.txt
Bytes pictures::inflate(const u8* p, size_t n, size_t size) {         // zlib; empty = damaged
    Bytes out; if (n < 6 || (p[0] & 15) != 8) return out; out.reserve(size); size_t at = 2; u64 hold = 0; u32 have = 0; bool bad = false;
    auto bits = [&](u32 k) { while (have < k) { if (at < n) hold |= (u64)p[at] << have; else if (at > n + 8) { bad = true; } at++; have += 8; } u32 v = (u32)(hold & ((1ull << k) - 1)); hold >>= k; have -= k; return v; };
    struct Huff { u16 count[16], symbol[320]; void make(const u8* len, int n) { memset(count, 0, sizeof count); for (int i = 0; i < n; i++) count[len[i]]++; count[0] = 0; u16 to[16]; to[1] = 0; for (int i = 1; i < 15; i++) to[i + 1] = to[i] + count[i]; for (int i = 0; i < n; i++) if (len[i]) symbol[to[len[i]]++] = (u16)i; } };
    auto decode = [&](const Huff& h) { int code = 0, first = 0, index = 0; for (int l = 1; l < 16; l++) { code |= bits(1); int c = h.count[l]; if (code - c < first) return (int)h.symbol[index + code - first]; index += c; first = (first + c) << 1; code <<= 1; } bad = true; return 256; };
    static const u16 lb[] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 }, le[] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
    static const u16 db[] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 }, de[] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 };
    for (bool last = false; !last && !bad;) {
        last = bits(1); u32 kind = bits(2); Huff l, d; u8 len[320] = {};
        if (kind == 0) { bits(have & 7); u32 k = bits(16); bits(16); while (k-- && !bad) out.push_back((u8)bits(8)); continue; } if (kind == 3) return {};
        if (kind == 1) { for (int i = 0; i < 288; i++) len[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8; l.make(len, 288); memset(len, 5, 30); d.make(len, 30); }
        else { static const u8 order[19] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 }; u32 nl = bits(5) + 257, nd = bits(5) + 1, nc = bits(4) + 4; u8 cl[19] = {}; for (u32 i = 0; i < nc; i++) cl[order[i]] = (u8)bits(3); l.make(cl, 19);
            for (u32 i = 0; i < nl + nd && !bad;) { int s = decode(l); if (s < 16) len[i++] = (u8)s; else { if (s == 16 && !i) return {}; u8 v = s == 16 ? len[i - 1] : 0; u32 k = s == 16 ? 3 + bits(2) : s == 17 ? 3 + bits(3) : 11 + bits(7); while (k-- && i < nl + nd) len[i++] = v; } } l.make(len, nl); d.make(len + nl, nd); }
        while (!bad) { int s = decode(l); if (s < 256) { out.push_back((u8)s); continue; } if (s == 256) break; s -= 257; if (s > 28) return {}; u32 k = lb[s] + bits(le[s]); int t = decode(d); if (t > 29) return {}; size_t far_ = db[t] + bits(de[t]); if (far_ > out.size()) return {}; for (size_t from = out.size() - far_; k--; from++) out.push_back(out[from]); } }
    if (bad) return {}; at -= have / 8; u32 a = 1, b = 0; for (size_t i = 0; i < out.size();) { size_t e = std::min(out.size(), i + 5000); for (; i < e; i++) { a += out[i]; b += a; } a %= 65521; b %= 65521; } return at + 4 <= n && be32(p + at) == (b << 16 | a) ? out : Bytes{};
}
struct Writer {                                                       // tags of a movie
    Bytes d; u32 n = 0; void bit(u32 v, u32 k) { while (k--) { if (!n) d.push_back(0); d.back() |= (v >> k & 1) << (7 - n); n = (n + 1) & 7; } } void align() { n = 0; } void b(u32 v) { align(); d.push_back((u8)v); } void w(u32 v) { b(v & 255); b(v >> 8 & 255); } void l(u32 v) { w(v & 65535); w(v >> 16); } void bytes(const u8* p, size_t k) { align(); d.insert(d.end(), p, p + k); }
    void tag(u32 code, const Bytes& body) { w(code << 6 | 63); l((u32)body.size()); bytes(body.data(), body.size()); }
};
static Bytes quad(u32 id, u32 image, const Place& p) {                // DefineShape: a rectangle with a piece of the picture
    float r[4]; area(p, r); s32 x0 = (s32)lroundf(r[0] * 20), y0 = (s32)lroundf(r[1] * 20), x1 = (s32)lroundf(r[2] * 20), y1 = (s32)lroundf(r[3] * 20); Writer w; w.w(id); w.bit(20, 5); for (s32 v : { x0, x1, y0, y1 }) w.bit(v, 20); w.align();
    double sx = (double)(x1 - x0) / (p.wide * CELL), sy = (double)(y1 - y0) / CELL; w.b(1); w.b(0x41); w.w(image); w.bit(1, 1); w.bit(24, 5); w.bit((u32)llround(sx * 65536), 24); w.bit((u32)llround(sy * 65536), 24); w.bit(0, 1); w.bit(20, 5); w.bit((u32)llround(x0 - sx * p.col * CELL), 20); w.bit((u32)llround(y0 - sy * p.row * CELL), 20); w.align();   // from points of the picture to 1/20 units
    w.b(0); w.bit(1, 4); w.bit(0, 4); w.bit(0, 1); w.bit(5, 5); w.bit(20, 5); w.bit(x0, 20); w.bit(y0, 20); w.bit(1, 1); auto line = [&](bool down, s32 v) { w.bit(3, 2); w.bit(15, 4); w.bit(0, 1); w.bit(down, 1); w.bit(v, 17); }; line(false, x1 - x0); line(true, y1 - y0); line(false, x0 - x1); line(true, y0 - y1); w.bit(0, 6); w.align(); return w.d;
}
static Bytes placed(u32 depth, u32 id) { Writer w; w.b(6); w.w(depth); w.w(id); w.b(0); return w.d; }   // PlaceObject2 with an id and a matrix that changes nothing
Bytes pictures::movie(const Bytes& file, string* told) {
    auto fail = [&](const char* why) { if (told) *told = why; return Bytes{}; }; if (file.size() < 16) return fail("too short"); u32 size = le32(&file[4]); bool packed = !memcmp(file.data(), "CFX", 3) || !memcmp(file.data(), "CWS", 3); if (!packed && memcmp(file.data(), "GFX", 3) && memcmp(file.data(), "FWS", 3)) return fail("not a movie"); if (size > 64u << 20) return fail("too long");
    Bytes d(file.begin(), file.begin() + 8); if (packed) { Bytes b = inflate(&file[8], file.size() - 8, size); d.insert(d.end(), b.begin(), b.end()); } else d = file; if (d.size() != size) return fail("damaged");
    Bits b{ &d[8], d.data() + d.size() }; float stage[4]; rect(b, stage); b.w(); b.w(); size_t start = b.p - d.data(); struct Tag { u32 code; size_t at, body, n; }; vector<Tag> tags; std::map<u32, std::pair<const u8*, size_t>> fonts; u32 most = 0; const Tag* controller = nullptr;
    for (size_t p = start; p + 2 <= d.size();) { u32 h = le16(&d[p]), n = h & 63; size_t body = p + 2; if (n == 63) { if (p + 6 > d.size()) return fail("damaged"); n = le32(&d[p + 2]); body = p + 6; } if (body + n > d.size()) return fail("damaged"); tags.push_back({ h >> 6, p, body, n }); p = body + n; if (!(h >> 6)) break; }
    auto drawing = [](u32 c) { return c == 2 ? 1 : c == 22 ? 2 : c == 32 ? 3 : c == 83 ? 4 : 0; }; static const u32 with_id[] = { 2, 6, 7, 10, 11, 14, 20, 21, 22, 32, 33, 34, 35, 36, 37, 39, 46, 48, 60, 75, 83, 84, 87, 90, 91, 1001, 1008, 1009 };
    std::map<size_t, Cell> found; Shape big; for (auto& t : tags) {
        if (t.n < 2) continue; u32 id = le16(&d[t.body]); for (u32 c : with_id) if (t.code == c) most = std::max(most, id); if (t.code == 75) fonts[id] = { &d[t.body], t.n }; if (t.code == 11) { Bits q{ &d[t.body + 2], &d[t.body] + t.n }; float r[4]; rect(q, r); for (auto& k : kLabels) if (lroundf(r[0] * 20) == k.box[0] && lroundf(r[1] * 20) == k.box[1] && lroundf(r[2] * 20) == k.box[2] && lroundf(r[3] * 20) == k.box[3]) { found[t.at] = k.cell; art.texts[k.cell] = static_text(&d[t.body + 2], t.n - 2, fonts); } } if (!drawing(t.code)) continue;
        u32 crc = crc32(&d[t.body + 2], t.n - 2); for (auto& k : kDrawings) if (k.crc == crc) { found[t.at] = k.cell; art.shapes[k.cell] = shape(&d[t.body + 2], t.n - 2, drawing(t.code)); }
        if (drawing(t.code) >= 3 && t.n > 1000 && !controller) { Shape s = shape(&d[t.body + 2], t.n - 2, drawing(t.code)); int n = 0; for (auto& k : kPage) for (auto& f : s.fills) { Color c = rgb(k.rgb); if (fabsf(c.r - f.r) + fabsf(c.g - f.g) + fabsf(c.b - f.b) < 0.001f) { n++; break; } } if (s.ok && n == 4) { controller = &t; big = s; } }
    }
    if (art.font.glyph.empty()) for (auto& f : fonts) if (Font x = font(f.second.first, f.second.second); x.glyph.size() > art.font.glyph.size()) art.font = std::move(x);   // of the first movie, so that all looks alike
    string missing; auto need = [&](Cell c, const char* what) { for (auto& f : found) if (f.second == c) return true; missing += missing.empty() ? what : string(", ") + what; return false; };
    for (auto& k : kDrawings) if (need(k.cell, k.what) && !art.shapes[k.cell].ok) return fail((string("a drawing cannot be read, ") + k.what).c_str()); for (auto& k : kLabels) if (need(k.cell, k.what) && art.texts[k.cell].letters.empty()) return fail((string("a text cannot be read, ") + k.what).c_str());
    if (art.font.glyph.size() < 100 || most > 65000) return fail("no font"); if (found.empty()) return fail("none of the drawings is in it"); if (!controller) missing += missing.empty() ? "controller page" : ", controller page";
    Writer w; w.bytes(d.data(), tags[0].at); w.d[0] = 'G'; u32 image = most + 1, next = most + 2; bool put = false;
    for (auto& t : tags) {
        auto f = found.find(t.at); bool page = &t == controller; if (!put && (f != found.end() || page)) { Writer i; i.w(image); i.w(0); i.w(14); i.w(AW); i.w(AH); i.b(0); i.b(14); i.bytes((const u8*)"ui_buttons.dds", 14); w.tag(1009, i.d); put = true; }
        if (f != found.end()) { w.tag(2, quad(le16(&d[t.body]), image, kPlaces[f->second])); continue; }
        if (page) {                                                   // the drawing under a new number, its symbols in the colour of what is around them (transparent would leave a trace of their edges), and in its place a clip with it and our rectangles
            Bytes body(d.begin() + t.body, d.begin() + t.body + t.n); u32 id = le16(&body[0]), inner = next++; body[0] = (u8)inner; body[1] = (u8)(inner >> 8); for (auto& k : kPage) for (size_t i = 0; i < big.fills.size(); i++) { Color c = rgb(k.rgb), x = big.fills[i]; if (fabsf(c.r - x.r) + fabsf(c.g - x.g) + fabsf(c.b - x.b) < 0.001f) { size_t at = big.fill_at[i], other = 0; for (auto& e : big.edges) if ((e.left == (int)i + 1) != (e.right == (int)i + 1)) other = e.left == (int)i + 1 ? e.right : e.left; if (other) memcpy(&body[2 + at], &d[t.body + 2 + big.fill_at[other - 1]], 4); else body[2 + at + 3] = 0; art.shapes[k.cell] = big; art.fill[k.cell] = (int)i + 1; } }
            w.tag(t.code, body); Writer clip; clip.w(id); clip.w(1); u32 depth = 1; clip.tag(26, placed(depth++, inner)); for (Cell c : { PAGE_TRIANGLE, PAGE_SQUARE, PAGE_CROSS, PAGE_CIRCLE, PAGE_L1, PAGE_L2, PAGE_R1, PAGE_R2 }) { u32 q = next++; w.tag(2, quad(q, image, kPlaces[c])); clip.tag(26, placed(depth++, q)); } clip.tag(1, {}); clip.tag(0, {}); w.tag(39, clip.d); continue; }
        w.bytes(&d[t.at], t.body + t.n - t.at);
    }
    w.d[4] = (u8)w.d.size(); w.d[5] = (u8)(w.d.size() >> 8); w.d[6] = (u8)(w.d.size() >> 16); w.d[7] = (u8)(w.d.size() >> 24); art.have = true; if (told) *told = missing; return w.d;
}
Bytes pictures::atlas(ButtonSet set) { return art.have ? make_atlas(set) : Bytes{}; }

// ---- the characters
static const u32 SW = 2048, SH = 64, SPECIALS = 175120;
Bytes pictures::specials(const Bytes& f, ButtonSet set) {
    if (!art.have || f.size() < SPECIALS + 0x54 || f[4] != 8 || be16(&f[8]) != SW || be16(&f[10]) != SH || f[14] != 12) return {}; Bytes d = f; if (set == ButtonSet::PLAYSTATION) return d; size_t base = f.size() - SPECIALS;
    for (int i = 0; i < 22; i++) {
        static const struct { PadInput in; int key; } kWays[4] = { { PAD_UP, VK_UP }, { PAD_DOWN, VK_DOWN }, { PAD_LEFT, VK_LEFT }, { PAD_RIGHT, VK_RIGHT } }; bool keys = set == ButtonSet::KEYBOARD, way = i >= 4 && i < 8; key_of = now_table(); if (way && (!keys || !key_of[kWays[i - 4].in].key || key_of[kWays[i - 4].in].key == kWays[i - 4].key)) continue; if (i >= 12 && i <= 19) continue;   // up, down, left, right stay arrows if these are the keys
        const float r = 25.7f; Canvas c(64, 64, -32.3f / r, -32 / r, 31.7f / r, 32 / r); Color empty = rgb(kDark);
        if (i < 4) { static const u8 f_[4] = { 0, 1, 2, 3 }; if (keys) cap(c, key_of[kFace[f_[i]]], 0, 0, 1, 2.3f, true); else { ring(c, 0, 0, 1); face(c, set, f_[i], 0, 0, 1); } }
        else if (way) cap(c, key_of[kWays[i - 4].in], 0, 0, 1, 2.3f, true);
        else if (i < 12) { static const u8 o[4] = { 0, 2, 1, 3 }; empty = rgb(0xFFFFFF); one(c, empty, set, o[i - 8], 0.02f, 0.05f, 1.27f, 1.9f); }
        else { bool start = i == 21; const wchar_t* word = set == ButtonSet::XBOX ? start ? L"MENU" : L"VIEW" : start ? L"PLUS" : L"MINUS"; Color ink = rgb(0x767472); if (keys) cap(c, key_of[start ? PAD_START : PAD_SELECT], 0, 0.05f, 0.95f, 2.4f, true); else { if (set == ButtonSet::SWITCH) sign(c, ink, 0, 0.32f, 1.25f, start); else (start ? menu : view)(c, ink, 0, 0.32f, 1.35f); write(c, ink, word, 0, -0.67f, 0.4f, 1.8f); } }
        Picture p{ 64, 64, std::move(c.px) }; size_t at = base; for (u32 w = SW, h = SH; p.w >= 4; w /= 2, h /= 2) { encode(p, empty, &d[at + (size_t)i * (p.w / 4) * 16], w / 4 * 16); at += (size_t)(w / 4) * std::max(1u, h / 4) * 16; p = half(p); }   // the smallest five sizes, 2 points and less for a character, stay
    } return d;
}

// ---- pictures inside packed archives (PSARC), DXT5, one level, stored upside down. Three sheets of 256 x 256 points for the HUD (the special weapon's triangle, and a cross and R3) in globals.psarc, the controller of the training, 1024 x 1024, in its level sandbox.psarc
struct Sheet { u64 all, first; u32 mark, size; int archive, kind; u32 at[2]; const char* name; };   // known by their content (all) and by 8 bytes at mark; at: where they are in the archive's .vram, of the update and of the disc; kind: 0 HUD, 1 HUD with R3, 2 controller
static const Sheet kSheets[4] = { { 0x5755a5572cb5b5eaull, 0xdb6092db1014f971ull, 65392, 65536, 0, 1, { 8019840, 8478592 }, "HUD sheet 1" }, { 0xe0ffe31722d39554ull, 0xdb6db6db6076ab34ull, 41552, 65536, 0, 0, { 8150912, 8609664 }, "HUD sheet 2" },
    { 0xda2ba13e18211f1bull, 0xdb6092db1014f871ull, 65392, 65536, 0, 0, { 8085376, 8281984 }, "HUD sheet 3" }, { 0x81ce7a04cf8b8e8aull, 15811494095520933404ull, 471328, 1 << 20, 1, 2, { 1398272, 1398272 }, "controller of the training" } };
static const char* const kArchives[2] = { "globals.psarc", "sandbox.psarc" };
static const struct { u8 x, y, x2, y2, cx, cy; s8 face; u8 look; } kSpots[5] = { { 28, 176, 68, 208, 49, 193, 2, 2 }, { 36, 228, 64, 0, 49, 243, 2, 1 }, { 0, 176, 28, 208, 13, 193, 0, 0 }, { 36, 92, 64, 120, 49, 106, -1, 2 }, { 36, 120, 64, 148, 49, 134, -1, 1 } };   // of the HUD. Whole blocks, y from above (0 = 256); face -1 = R3; look: 0 pale, 1 dull, 2 lit
vector<std::pair<int, Bytes>> pictures::sheets(const u8* f, size_t n, int archive) {   // which of kSheets are in the archive, and their content
    vector<std::pair<int, Bytes>> r; if (n < 32 || memcmp(f, "PSAR", 4) || memcmp(f + 8, "zlib", 4)) return r; auto be = [&](size_t at, int k) { u64 v = 0; for (int i = 0; i < k; i++) v = v << 8 | f[at + i]; return v; }; u32 toc = be32(f + 12), one_ = be32(f + 16), count = be32(f + 20), part = be32(f + 24); if (toc > n || one_ != 30 || !count || count > 1000 || 32 + (size_t)count * 30 > toc || part != 65536) return r;
    size_t sizes = 32 + (size_t)count * 30; auto read = [&](u32 entry, u64 from, u64 to) {   // a part of a file, in whole pieces of 64 KB: starts at the piece that holds "from"
        size_t e = 32 + (size_t)entry * 30, k = be32(f + e + 16); u64 size = be(e + 20, 5), at = be(e + 25, 5); Bytes d; to = std::min(to, size); for (u64 pos = 0; pos < to; pos += part) {
            if (sizes + k * 2 + 2 > toc) return Bytes{}; size_t m = be16(f + sizes + k++ * 2), want = (size_t)std::min<u64>(part, size - pos); if (!m) m = part; if (at + m > n || m < 2) return Bytes{}; if (pos + part > from) { if (m == want && !(f[at] == 0x78 && !((f[at] << 8 | f[at + 1]) % 31))) d.insert(d.end(), f + at, f + at + m); else { Bytes b = inflate(f + at, m, want); if (b.empty()) return Bytes{}; d.insert(d.end(), b.begin(), b.end()); } } at += m; } return d; };
    Bytes names = read(0, 0, 1 << 20); std::string_view list((const char*)names.data(), names.size()); for (u32 i = 1; i < count && !list.empty(); i++) {
        size_t cut = std::min(list.find('\n'), list.size()); std::string_view name = list.substr(0, cut); list.remove_prefix(std::min(cut + 1, list.size())); if (name.size() < 5 || name.substr(name.size() - 5) != ".vram") continue; u64 size = be(32 + (size_t)i * 30 + 20, 5); size_t missing = 0;
        for (int k = 0; k < 4; k++) if (auto& q = kSheets[k]; q.archive == archive) { bool have = false; for (u32 at : q.at) if (!have && (u64)at + q.size <= size) { Bytes d = read(i, at, (u64)at + q.size); u32 o = at % part; if (d.size() >= o + q.size && hash(&d[o], q.size) == q.all) { r.push_back({ k, Bytes(&d[o], &d[o] + q.size) }); have = true; } } missing += !have; }
        if (missing && size <= 64 << 20) { Bytes d = read(i, 0, size); for (int k = 0; k < 4; k++) if (auto& q = kSheets[k]; q.archive == archive) { bool have = false; for (auto& x : r) have |= x.first == k; for (size_t at = 0; !have && at + q.size <= d.size(); at += 128) if (!memcmp(&d[at + q.mark], &q.first, 8) && hash(&d[at], q.size) == q.all) { r.push_back({ k, Bytes(&d[at], &d[at] + q.size) }); have = true; } } } }   // another version of the game: a look through all of it
    return r;
}
static void unblock(const u8* in, Color* out, size_t step) {          // one block of DXT5 to 16 points, colour times alpha
    int a[8] = { in[0], in[1] }; for (int k = 2; k < 8; k++) a[k] = in[0] > in[1] ? ((8 - k) * in[0] + (k - 1) * in[1] + 3) / 7 : k < 6 ? ((6 - k) * in[0] + (k - 1) * in[1] + 2) / 5 : k == 6 ? 0 : 255; float e[4][3]; from565(in[8] | in[9] << 8, e[0]); from565(in[10] | in[11] << 8, e[1]); for (int k = 0; k < 3; k++) { e[2][k] = (2 * e[0][k] + e[1][k]) / 3; e[3][k] = (e[0][k] + 2 * e[1][k]) / 3; }
    u64 bits = 0; for (int i = 0; i < 6; i++) bits |= (u64)in[2 + i] << (8 * i); for (int i = 0; i < 16; i++) { float v = a[bits >> (3 * i) & 7] / 255.f; const float* c = e[in[12 + i / 4] >> (2 * (i & 3)) & 3]; out[(i >> 2) * step + (i & 3)] = { c[0] * v, c[1] * v, c[2] * v, v }; }
}
static Bytes training(const Bytes& f, ButtonSet set) {                  // the controller of the training: symbols and numbers away, letters on their places, everything else stays
    static const struct { s16 x, y; int cell; } k[8] = { { 783, 593, 0 }, { 861, 515, 1 }, { 783, 437, 2 }, { 705, 515, 3 }, { 248, 286, 4 }, { 776, 286, 5 }, { 264, 227, 6 }, { 761, 227, 7 } }; Bytes d = f; bool keys = set == ButtonSet::KEYBOARD; const Color plain = { 38 / 255.f, 39 / 255.f, 38 / 255.f, 1 };
    for (auto& p : k) {
        bool shoulder = p.cell > 3; int hx = shoulder ? 48 : 32, hy = shoulder ? 13 : 32, x0 = (p.x - hx) & ~3, x1 = (p.x + hx + 3) & ~3, y0 = (p.y - hy) & ~3, y1 = (p.y + hy + 3) & ~3, w = x1 - x0, h = y1 - y0; Canvas c(w * 4, h * 4, (float)x0, (float)y0, (float)x1, (float)y1);
        if (shoulder) { c.field(plain, [&](float a, float b) { return box(a, b, p.x, p.y, 13, 9.5f, 0); }); const Key& q = key_of[kOne[p.cell - 4]]; if (keys && (q.key == VK_LBUTTON || q.key == VK_RBUTTON)) mouse(c, rgb(0xC9BDA5), p.x, p.y, 13.5f, q.key, false); else one(c, rgb(0xC9BDA5), set, p.cell - 4, p.x, p.y, 23, 90); }
        else { c.field(plain, [&](float a, float b) { return sqrtf((a - p.x) * (a - p.x) + (b - p.y) * (b - p.y)) - 30.5f; }); const Key& q = key_of[kFace[p.cell]]; if (!keys) face(c, set, p.cell, p.x, p.y, 30); else if (q.key == VK_LBUTTON || q.key == VK_RBUTTON) mouse(c, rgb(kRing), p.x, p.y, 25, q.key, false); else write(c, rgb(kRing), q.cap, p.x, p.y, q.cap.size() > 2 ? 23.f : 33.f, 57); }
        for (int y = y0; y < y1; y += 4) for (int x = x0; x < x1; x += 4) {
            u8* at = &d[(1020 - y) / 4 * 4096 + x / 4 * 16]; Color q[16]; unblock(at, q, 4); bool any = false; for (int i = 0; i < 16; i++) { Color s{}; int px = x + (i & 3) - x0, py = y + 3 - (i >> 2) - y0; for (int j = 0; j < 16; j++) { const Color& t = c.px[(py * 4 + (j >> 2)) * c.w + px * 4 + (j & 3)]; s.r += t.r / 16; s.g += t.g / 16; s.b += t.b / 16; s.a += t.a / 16; } if (s.a > 0) { any = true; float l = 1 - s.a; q[i] = { s.r + q[i].r * l, s.g + q[i].g * l, s.b + q[i].b * l, s.a + q[i].a * l }; } }
            if (any) block(q, plain, at); } }
    return d;
}
Bytes pictures::sheet(const Bytes& f, ButtonSet set) {                  // the sheet with other pictures; its other blocks stay as they are
    Bytes d = f; key_of = car_table(); if (set == ButtonSet::PLAYSTATION || f.empty()) return d; int kind = -1; u64 all = hash(&f[0], f.size()); for (auto& s : kSheets) if (s.all == all && s.size == f.size()) kind = s.kind; if (kind < 0) return d; if (kind == 2) return training(f, set); bool stick = kind == 1; for (int i = 0; i < (stick ? 5 : 3); i++) {
        auto& p = kSpots[i]; int y2 = p.y2 ? p.y2 : 256, w = p.x2 - p.x, h = y2 - p.y; Canvas c(w * 4, h * 4, p.x, p.y, p.x2, (float)y2); float x = p.cx, y = p.cy, r = 11.6f; const Key* key = set == ButtonSet::KEYBOARD ? p.face == 0 ? &tables[input::IN_CAR][input::RACE][PAD_CROSS] : &actions[input::T_SPECIAL - input::T_FORWARD] : nullptr; Color base = rgb(set == ButtonSet::XBOX && p.face >= 0 ? kXbox[p.face] : kRing);
        auto dim = [&](float k) { return Color{ std::min(1.f, base.r * k), std::min(1.f, base.g * k), std::min(1.f, base.b * k), 1 }; }; Color ink = dim(p.look == 1 ? 0.75f : p.look ? 1.2f : 1.f); auto edge = [&](float a, float b) { return key ? box(a, b, x, y, 12, 11.4f, 3.5f) : sqrtf((a - x) * (a - x) + (b - y) * (b - y)) - r; };
        if (p.look == 2) for (int k = 1; k < 4; k++) { Color glow = base; glow.a = 0.14f; c.field(glow, [&](float a, float b) { return edge(a, b) - k * 0.9f; }); } c.field(p.look == 2 ? dim(0.42f) : rgb(0x050505), edge); c.field(ink, [&](float a, float b) { return around(edge(a, b), 1.8f); });
        if (!key) write(c, ink, p.face < 0 ? names(set).one[5] : names(set).face[p.face], x, y, p.face < 0 ? 11.f : 14.f, 17); else if (key->key == VK_LBUTTON || key->key == VK_RBUTTON) mouse(c, ink, x, y, 9, key->key, false); else write(c, ink, key->cap, x, y, key->cap.size() > 3 ? 10.f : key->cap.size() > 1 ? 11.f : 14.f, 20);
        Picture q{ w, h, vector<Color>(w * h, Color{}) }; for (int b = 0; b < h * 4; b++) for (int a = 0; a < w * 4; a++) { Color& t = q.px[(h - 1 - b / 4) * w + a / 4]; const Color& s = c.px[b * c.w + a]; t.r += s.r / 16; t.g += s.g / 16; t.b += s.b / 16; t.a += s.a / 16; } encode(q, dim(0.75f), &d[(256 - y2) / 4 * 1024 + p.x / 4 * 16], 1024); }
    return d;
}

// ---- texts
static bool upper_text(const wstring& s) { int up = 0, low = 0; for (wchar_t c : s) { if (iswupper(c)) up++; if (iswlower(c)) low++; } return up > low; }
struct Word { size_t at, n; wstring up; };
wstring pictures::words(const wstring& s, ButtonSet set, int language) {   // the text with other names for the buttons, or a line as it is if a button in it has no key; the sentences about sticks and pairs of buttons are in button_texts.h; language: 0 English, 1 French, 2 Spanish
    if (set == ButtonSet::PLAYSTATION) return s; vector<Word> w; for (size_t i = 0; i < s.size();) { if (!iswalnum(s[i])) { i++; continue; } size_t k = i; while (k < s.size() && iswalnum(s[k])) k++; Word x{ i, k - i, s.substr(i, k - i) }; CharUpperBuffW(x.up.data(), (DWORD)x.n); w.push_back(std::move(x)); i = k; }
    bool keys = set == ButtonSet::KEYBOARD, big = upper_text(s); auto styled = [&](wstring t) { if (big) CharUpperBuffW(t.data(), (DWORD)t.size()); return t; }; struct Change { size_t at, n; wstring to; }; vector<Change> out; const wstring empty; auto up = [&](size_t i) -> const wstring& { return i < w.size() ? w[i].up : empty; };
    auto noun = [&](const wstring& x) { return x == L"BUTTON" || x == L"BUTTONS" || x == L"TOUCHE" || x == L"TOUCHES" || x == L"BOT\u00D3N" || x == L"BOTONES"; };
    auto next_to = [&](size_t i, size_t k) { return k < w.size() && i < w.size() && w[k].at - (w[i].at + w[i].n) == 1 && s[w[k].at - 1] == L' '; };
    size_t skip = 0, done = 0; for (size_t i = 0; i < w.size(); i++) {
        if (w[i].at < skip) continue; const wstring& t = w[i].up; int input = -1; const wchar_t* name = nullptr; bool after = next_to(i, i + 1) && noun(up(i + 1)), before = i && next_to(i - 1, i) && noun(up(i - 1)), named = after || before;
        if (t.size() == 2 && (t[0] == L'L' || t[0] == L'R') && t[1] >= L'1' && t[1] <= L'3') { int k = (t[1] - L'1') * 2 + (t[0] == L'R'); input = kOne[k]; name = keys ? nullptr : names(set).one[k]; }
        else if (named && t == L"SELECT") { input = PAD_SELECT; name = set == ButtonSet::XBOX ? L"View" : L"Minus"; } else if (named && t == L"START") { input = PAD_START; name = set == ButtonSet::XBOX ? L"Menu" : L"Plus"; }
        else { int k = t == L"TRIANGLE" || t == L"TRI\u00C1NGULO" ? 2 : t == L"X" || t == L"CROSS" || t == L"CROIX" ? 0 : t == L"SQUARE" || t == L"CARR\u00C9" || t == L"CUADRADO" ? 3 : t == L"CIRCLE" || t == L"ROND" || t == L"CERCLE" || t == L"C\u00CDRCULO" ? 1 : -1; bool more = up(i + 1).size() == 2 && (up(i + 1) == L"L1" || up(i + 1) == L"R1") && k == 2; if (k >= 0 && (named || more)) { input = kFace[k]; name = keys ? nullptr : names(set).face[k]; } }
        if (input >= 0) {
            if (!keys) { out.push_back({ w[i].at, w[i].n, styled(name) }); continue; } const Key& k = key_of[input]; if (!k.key) { size_t line = s.rfind(L'\n', w[i].at); line = line == s.npos ? 0 : line; while (!out.empty() && out.back().at >= line) out.pop_back(); skip = std::min(s.find(L'\n', w[i].at), s.size()); continue; } if (before && language == 2 && !k.mouse() && w[i - 1].at >= done) {   // "el boton" of a controller is "la tecla" of a keyboard
                const wstring& q = up(i - 1); if (i > 1 && next_to(i - 2, i - 1) && (up(i - 2) == L"EL" || up(i - 2) == L"LOS")) out.push_back({ w[i - 2].at, w[i - 2].n, styled(up(i - 2) == L"EL" ? L"la" : L"las") }); if (q == L"BOT\u00D3N" || q == L"BOTONES") { bool capital = !big && iswupper(s[w[i - 1].at]); out.push_back({ w[i - 1].at, w[i - 1].n, styled(wstring(capital ? L"T" : L"t") + (q == L"BOTONES" ? L"eclas" : L"ecla")) }); } }
            done = w[i].at + w[i].n; out.push_back({ w[i].at, w[i].n, styled(k.cap[0] <= 4 || (language ? k.mouse() || named : after) ? k.name[language] : k.cap) });   // "Left Mouse button", but "LMB+Z"
            if (after && !k.mouse()) { const wstring& q = up(i + 1); if (q == L"BUTTON") out.push_back({ w[i + 1].at, w[i + 1].n, styled(L"key") }); if (q == L"BUTTONS") out.push_back({ w[i + 1].at, w[i + 1].n, styled(L"keys") }); } continue; }
    }
    if (out.empty()) return s; wstring r; size_t at = 0; for (auto& c : out) { r.append(s, at, c.at - at); r += c.to; at = c.at + c.n; } return r.append(s, at);
}
static bool touched(const wstring& s, int language) { static const Key (&some)[24] = [] () -> const Key (&)[24] { auto& k = *new Key[1][24]; for (int i = 0; i < 24; i++) k[i] = name_key('A' + i); return k; }(); key_of = some; for (ButtonSet b : { ButtonSet::XBOX, ButtonSet::KEYBOARD }) if (pictures::words(s, b, language) != s) return true; return false; }   // with any keys, so that the choice of texts never changes
static bool ours(const u8* section, u32 id) { return !memcmp(section, "trans", 6) || (!memcmp(section, "trainin", 7) && id >= 16000 && id < 17000); }   // the lists that kSaid and kAbout are about
static const Said* said(u32 id) { for (auto& x : kSaid) for (u16 i : x.id) if (i && i == id) return &x; return nullptr; }
static bool speaks_of_it(const wstring& s) {                          // the game's own text under this number is about sticks, the controller or a button: else it is another version of the game, and ours does not fit
    wstring u = s; CharUpperBuffW(u.data(), (DWORD)u.size()); for (const wchar_t* w : { L"STICK", L"CONTROLLER", L"MANETTE", L"MANDO", L"L1", L"L2", L"L3", L"R1", L"R2", L"R3", L"TRIANGLE", L"TRI\u00C1NGULO", L"DOWN BUTTON", L"RIGHT BUTTON", L"TOUCHE BAS", L"TOUCHE DROITE", L"BOT\u00D3N HACIA" }) if (u.find(w) != wstring::npos) return true; for (wchar_t c : u) if (c >= 0x10 && c <= 0x19) return true; return false;   // the last: the characters that are buttons
}
static bool say(const wchar_t* t, int language, wstring& out) {       // {action}: its first key. False = one of them has no key: the game's text stays. A page with many of them shows a line instead
    out.clear(); int many = 0; for (const wchar_t* p = t; *p; p++) many += *p == L'{'; wstring plain_; for (const wchar_t* p = t; *p; p++) if (*p == L'{') while (*p != L'}') p++; else plain_ += *p; bool big = upper_text(plain_);
    for (const wchar_t* p = t; *p; p++) {
        if (*p != L'{') { out += *p; continue; } string n; while (*++p != L'}') n += (char)*p; const Key* k = nullptr; for (int i = 0; i < ACTIONS && !k; i++) if (n == input::target_name((input::Target)(input::T_FORWARD + i))) k = &actions[i]; if (!k || (!k->key && many < 6)) return false;
        wstring x = k->key ? k->name[language] : L"-"; if (big) CharUpperBuffW(x.data(), (DWORD)x.size()); out += x; }
    return true;
}
static const u32 POOL_HEAD = 64;                                      // the mark in front of the texts with room
static const size_t MOST_TEXT = 0x6E000 - 15;                          // the game reads a list of texts into a buffer of this size and has no texts at all if it is longer (0x35A5B0). The French one is 443 kB as it is
Bytes pictures::texts(const Bytes& f, ButtonSet set, int language, size_t* pool) {   // *pool: where the part begins that changes with the set
    if (f.size() < 16) return {}; u32 sections = be32(&f[0]); if (sections > 64 || 4 + sections * 12 > f.size()) return {}; struct Text { size_t e; u32 id; bool here, lost; const Said* q; wstring s; }; vector<Text> ours_; struct Same { size_t e, p, n; }; vector<Same> same; size_t end = 0, first = f.size();
    for (u32 i = 0; i < sections; i++) {
        size_t head = 4 + i * 12 + 8, at = head + (s32)be32(&f[head]); if (at + 4 > f.size()) return {}; u32 count = be32(&f[at]); if (count > 100000 || at + 4 + (size_t)count * 8 > f.size()) return {}; end = std::max(end, at + 4 + (size_t)count * 8);
        for (u32 k = 0; k < count; k++) { size_t e = at + 4 + (size_t)k * 8 + 4, p = e + (s32)be32(&f[e]), from = p; first = std::min(first, from); wstring s; while (p + 2 <= f.size() && be16(&f[p])) { s += (wchar_t)be16(&f[p]); p += 2; } if (p + 2 > f.size()) return {}; bool maybe = false; for (size_t q = 0; q + 1 < s.size() && !maybe; q++) maybe = ((s[q] == L'L' || s[q] == L'R') && s[q + 1] >= L'1' && s[q + 1] <= L'3') || ((s[q] | 32) == L't' && ((s[q + 1] | 32) == L'i' || (s[q + 1] | 32) == L'o' || (s[q + 1] | 32) == L'\u00F3')) || ((s[q] | 32) == L'u' && (s[q + 1] | 32) == L't'); u32 id = be32(&f[e - 4]); bool here = ours(&f[4 + i * 12], id), lost = here && id == LOST; const Said* q = here && !lost && speaks_of_it(s) ? said(id) : nullptr; if (q && !q->text[language]) q = nullptr; if (!q && !lost && (!maybe || !touched(s, language))) same.push_back({ e, from, p + 2 - from }); else ours_.push_back({ e, id, here, lost, q, std::move(s) }); } }   // sTIck, buTTon, bUTton, bOTon, TOuche, L1
    if (ours_.empty() || first < end) return {}; Bytes d(f.begin(), f.begin() + end); std::map<std::string_view, size_t> have;   // the lists, then every text that stays, once: the game's file has a quarter of them twice, and that is the room for ours
    for (auto& x : same) { auto [i, fresh] = have.try_emplace(std::string_view((const char*)&f[x.p], x.n), d.size()); if (fresh) d.insert(d.end(), f.begin() + x.p, f.begin() + x.p + x.n); put_be32(&d[x.e], (u32)(i->second - x.e)); }
    while (d.size() & 15) d.push_back(0); size_t start = d.size(); *pool = start; d.resize(start + POOL_HEAD); for (u32 i = 0; i < 64; i++) d[start + i] = kMark[i ^ 21] ^ 0x5A;
    for (auto& [e, id, here, lost, q, s] : ours_) {
        size_t room = s.size() + 24 + s.size() / 2, to = d.size(); if (q) { size_t n = 16; for (const wchar_t* c = q->text[language]; *c; c++) n += *c == L'{' ? 14 : 1; room = std::max(room, n); } if (lost) room = std::max(room, wcslen(kLost[language]));
        key_of = tables[input::IN_CAR][input::CLASSIC]; if (here) for (auto& a : kAbout) if (id >= a.from && id <= a.to) key_of = tables[a.where][a.scheme]; wstring t; if (lost) t = set_.joins ? kLost[language] : s; else if (!q || set != ButtonSet::KEYBOARD || !say(q->text[language], language, t) || t.size() > room) t = words(s, set, language); if (t.size() > room) t = s; d.resize(to + (room + 1) * 2); for (size_t q = 0; q < t.size(); q++) { d[to + q * 2] = (u8)(t[q] >> 8); d[to + q * 2 + 1] = (u8)t[q]; } put_be32(&d[e], (u32)(to - e)); }
    while (d.size() & 15) d.push_back(0); return d.size() <= MOST_TEXT ? d : Bytes{};
}

// ---- keeping them up to date
struct Copy { string key; int kind = 0, language = 0; Bytes source, now; size_t base = 0, mark = 0; std::set<u64> known; vector<u32> at; u64 version = 0, good = 0; double opened = 0; int archive = 0; bool late = false; u32 tried = 0; };
// kind: 1 the picture, 2 characters, 3 texts, 4 one of kSheets, which the game reads itself, out of an archive. now[base..]: the part that changes, mark: where in it the mark is, version: by kind; known: every content it has had, at: where the game has it, late: the game may still have an older one
// All that the thread below uses is made with new and never destroyed: the thread still runs when the program ends
static auto& copies = *new vector<std::unique_ptr<Copy>>; struct Packed { wstring file; double at = -1e9; bool read = false; }; static Packed (&packed)[2] = *new Packed[1][2]; static auto& movies = *new std::map<string, wstring>; static ButtonSet shown = ButtonSet::PLAYSTATION; static u64 version[5] = { 1, 1, 1, 1, 1 }; static HANDLE bell; static bool given_up;   // packed: the archives with sheets, at: when the game opened it last
static SRWLOCK ask_lock = SRWLOCK_INIT; static ButtonSet asked = ButtonSet::PLAYSTATION; static ButtonKeys& asked_keys = *new ButtonKeys{}; static std::atomic<bool> news{ false };   // a lock of its own, so that nobody waits for a search
static const char* forced = getenv("TMX_BUTTONS"); struct Step { double at; ButtonSet set; }; static auto& steps = *new vector<Step>; static size_t step;   // for tests: TMX_BUTTONS=off, xbox or 0:ps,60:xbox,70:switch,80:keys (seconds since the start), and buttons_show() is not heard
static const char* const kSets[4] = { "ps", "xbox", "switch", "keys" };
static wstring wide(const string& s) { wstring w(s.size() + 1, 0); w.resize(MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), (int)w.size())); return w; }
static bool read_file(const wstring& w, Bytes& d) { HANDLE h = CreateFileW(w.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr); if (h == INVALID_HANDLE_VALUE) return false; LARGE_INTEGER n{}; GetFileSizeEx(h, &n); bool ok = n.QuadPart < 64 << 20; DWORD got = 0; if (ok) { d.resize((size_t)n.QuadPart); ok = ReadFile(h, d.data(), (DWORD)d.size(), &got, nullptr) && got == d.size(); } CloseHandle(h); return ok; }
static wstring store(const string& name, const Bytes& d) {            // a file of its own for each content: an older one may still be open. Those of earlier starts go first
    static wstring folder; if (folder.empty()) { folder = wide(paths.user); for (const wchar_t* p : { L"", L"/cache", L"/pictures" }) { folder += p; CreateDirectoryW(folder.c_str(), nullptr); } WIN32_FIND_DATAW f; HANDLE h = FindFirstFileW((folder + L"/tmxp_*").c_str(), &f); if (h != INVALID_HANDLE_VALUE) { do DeleteFileW((folder + L"/" + f.cFileName).c_str()); while (FindNextFileW(h, &f)); FindClose(h); } }
    char x[32]; snprintf(x, 32, "tmxp_%016llx_", hash(d.data(), d.size())); wstring w = folder + L"/" + wide(x + name); if (GetFileAttributesW(w.c_str()) != INVALID_FILE_ATTRIBUTES) return w;
    HANDLE h = CreateFileW(w.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, 0, nullptr); if (h == INVALID_HANDLE_VALUE) return {}; DWORD n = 0; bool ok = WriteFile(h, d.data(), (DWORD)d.size(), &n, nullptr) && n == d.size(); CloseHandle(h); if (!ok) { DeleteFileW(w.c_str()); return {}; } return w;
}
static void accept() {                                                // what was asked for becomes what is shown; lock held
    if (!news.exchange(false)) return; static ButtonKeys last{}; ButtonKeys k; ButtonSet before = shown; { Hold h(ask_lock); shown = asked; k = asked_keys; }
    // what changes with a new place or layout only: the characters, and for another layout also the controls page and the sheets
    bool keys = memcmp(k.key, last.key, sizeof k.key) || memcmp(k.action, last.action, sizeof k.action) || k.joins != last.joins || k.letters != last.letters, all = before != shown || keys, layout = k.layout != last.layout; const vector<Key> was(now_table(), now_table() + 24); last = k; name_keys(k); if (all) { for (u64& v : version) v++; return; } if (shown != ButtonSet::KEYBOARD) return;
    if (!std::equal(was.begin(), was.end(), now_table())) version[2]++; if (layout) { version[1]++; version[4]++; }
}
static void make(Copy& c) {                                           // its content for the set that is shown
    if (c.version == version[c.kind]) return; if (c.version) { c.late = true; c.tried = 0; } size_t pool = 0; c.now = c.kind == 1 ? make_atlas(shown) : c.kind == 2 ? pictures::specials(c.source, shown) : c.kind == 4 ? pictures::sheet(c.source, shown) : pictures::texts(c.source, shown, c.language, &pool); if (c.kind == 3) c.base = pool; c.version = version[c.kind];
    if (!c.now.empty()) { c.good = hash(&c.now[c.base], c.now.size() - c.base); c.known.insert(c.good); }
}
static bool read_memory(const u8* p, u8* to, size_t n) { SIZE_T got = 0; return ReadProcessMemory(GetCurrentProcess(), p, to, n, &got) && got == n; }   // fails instead of crashing if the game gives the memory back meanwhile
static u64 content(const Copy& c, u32 at) { size_t n = c.now.size() - c.base; if ((u64)at + n > 0xFFFFFFFF) return 0; Bytes b(n); u64 h = read_memory(g + at, b.data(), n) ? hash(b.data(), n) : 0; return c.known.count(h) ? h : 0; }   // 0 = not one of ours
static void search(Copy** all, size_t count, u64 from) {              // up to 4, through all memory of the game once, or from there
    u64 first[4]; for (size_t i = 0; i < count; i++) { memcpy(&first[i], &all[i]->now[all[i]->base + all[i]->mark], 8); all[i]->at.clear(); } for (size_t i = count; i < 4; i++) first[i] = first[0]; const size_t PART = 1 << 20; Bytes b(PART + 64); MEMORY_BASIC_INFORMATION m;
    for (u64 at = from; at < 0x100000000ull && VirtualQuery(g + at, &m, sizeof m); at = (u8*)m.BaseAddress + m.RegionSize - g) {
        if (m.State != MEM_COMMIT || m.Protect & (PAGE_NOACCESS | PAGE_GUARD)) continue; u64 end = std::min<u64>((u8*)m.BaseAddress + m.RegionSize - g, 0x100000000ull);
        for (u64 p = std::max<u64>((u8*)m.BaseAddress - g, from); p < end; p += PART) {
            size_t n = (size_t)std::min<u64>(PART + 64, end - p); if (n < 64 || !read_memory(g + p, b.data(), n)) continue; for (size_t i = 0; i + 64 <= n && i < PART; i += 4) {
                u64 v; memcpy(&v, &b[i], 8); if ((v != first[0]) & (v != first[1]) & (v != first[2]) & (v != first[3])) continue; for (size_t k = 0; k < count; k++) { Copy& c = *all[k]; if (v == first[k] && !memcmp(&b[i], &c.now[c.base + c.mark], 64) && p + i >= c.mark && content(c, (u32)(p + i - c.mark))) c.at.push_back((u32)(p + i - c.mark)); } } } }
}
static void unpack(int i) {                                           // the sheets of an archive, when they are needed for the first time; without the lock, because it takes a while
    wstring w; { Hold h(lock); accept(); if (packed[i].read || packed[i].file.empty() || shown == ButtonSet::PLAYSTATION) return; packed[i].read = true; w = packed[i].file; } double t = seconds(); vector<std::pair<int, Bytes>> all; int want = 0; for (auto& q : kSheets) want += q.archive == i;
    HANDLE f = CreateFileW(w.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr); if (f != INVALID_HANDLE_VALUE) { LARGE_INTEGER n{}; GetFileSizeEx(f, &n); if (HANDLE m = CreateFileMappingW(f, nullptr, PAGE_READONLY, 0, 0, nullptr)) { if (void* p = MapViewOfFile(m, FILE_MAP_READ, 0, 0, 0)) { all = pictures::sheets((const u8*)p, (size_t)n.QuadPart, i); UnmapViewOfFile(p); } CloseHandle(m); } CloseHandle(f); }
    Hold h(lock); for (auto& [k, d] : all) { auto c = std::make_unique<Copy>(); c->key = kSheets[k].name; c->kind = 4; c->archive = i; c->mark = kSheets[k].mark; c->source = std::move(d); c->known.insert(kSheets[k].all); c->late = true; copies.push_back(std::move(c)); }
    log("pictures: %s: %d of %d sheets read in %.0f ms%s", kArchives[i], (int)all.size(), want, (seconds() - t) * 1000, (int)all.size() < want ? "; the others keep the game's pictures" : "");
}
static const double LOADING = 60;                                     // so long after the archive was opened its content may still be on the way
static DWORD WINAPI keeper(void*) {
    SetThreadDescription(GetCurrentThread(), L"button pictures"); for (DWORD wait = INFINITE;;) {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);      // while it waits and unpacks. The swap itself is some 0.2 s of work and counts as much as the game: behind a game that fills the processor it took 42 s, and the pause menu showed the keys of the car for as long
        if (step < steps.size()) wait = std::min<DWORD>(wait, (DWORD)(std::max(steps[step].at - seconds(), 0.0) * 1000) + 1); WaitForSingleObject(bell, wait); wait = INFINITE; if (step >= steps.size() || seconds() < steps[step].at) for (int i = 0; i < 2; i++) unpack(i); SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_NORMAL); Hold h(lock); double t = seconds();
        if (step < steps.size() && t >= steps[step].at) { log("pictures: %s from TMX_BUTTONS", kSets[(int)steps[step].set]); Hold a(ask_lock); asked = steps[step++].set; news = true; SetEvent(bell); continue; }
        accept(); vector<Copy*> all, hud; int written = 0; auto write = [&](Copy& c) { for (u32 a : c.at) if (u64 x = content(c, a); x && x != c.good) { memcpy(g + a, &c.now[c.base], c.now.size() - c.base); written++; log("pictures: %s changed at %08X", c.key.c_str(), a); } };
        for (auto& p : copies) { make(*p); if (p->kind == 4) { bool had = false; write(*p); for (u32 a : p->at) had |= content(*p, a) != 0; if (had && t - packed[p->archive].at > 5) p->late = false; if (p->late) hud.push_back(p.get()); } else if (p->late) { write(*p); bool had = false; for (u32 a : p->at) had |= content(*p, a) != 0; if (p->kind == 2 && had && t - p->opened > 90) p->late = false; else all.push_back(p.get()); } }
        if (!hud.empty()) { search(hud.data(), hud.size(), 0xC0000000); for (Copy* c : hud) { write(*c); if (t - packed[c->archive].at > LOADING) c->late = false; } } for (auto& p : copies) if (p->kind == 4 && (p->late || !p->at.empty())) wait = std::min<DWORD>(wait, p->late ? (DWORD)std::clamp((t - packed[p->archive].at) * 100, 500.0, 3000.0) : 2000);   // loaded again, a sheet has the game's pictures again: a look at the places where they were costs 0.1 ms
        if (all.empty()) continue; double known = seconds();   // first where it was the last time, which takes a moment, then all of the memory: it may be somewhere else or there may be two
        for (size_t i = 0; i < all.size(); i += 4) search(&all[i], std::min<size_t>(4, all.size() - i), 0);
        for (Copy* c : all) { write(*c); if (!c->at.empty() && t - c->opened > 20) c->late = false; else if (++c->tried < 7) wait = std::min<DWORD>(wait, 250u << c->tried); else { c->late = false; if (c->at.empty()) log("pictures: %s is not in memory", c->key.c_str()); } }   // not loaded yet: again after 0.5 to 16 s. Loaded later it comes with the right set anyway
        if (written) log("pictures: %.0f ms, and %.0f ms for searching, on a thread of its own", (known - t) * 1000, (seconds() - known) * 1000);
    }
}
static void start() {
    if (forced && !strcmp(forced, "off")) { given_up = true; return; } { ButtonKeys k = button_keys(input::IN_MENU, input::CLASSIC); Hold a(ask_lock); bool none = true; for (int x : asked_keys.action) none &= !x; if (none) { asked_keys = k; news = true; } }   // the first files are read before the game looks at its controllers
    if (forced) for (const char* p = forced; *p;) { double at = 0; if (*p >= '0' && *p <= '9') { char* e; at = strtod(p, &e); p = *e == ':' ? e + 1 : e; } int k = -1; for (int i = 0; i < 4; i++) if (!strncmp(p, kSets[i], strlen(kSets[i]))) k = i; if (k >= 0) steps.push_back({ at, (ButtonSet)k }); else log("TMX_BUTTONS: \"%s\" is not known (ps, xbox, switch, keys)", p); while (*p && *p++ != ',') {} }
    if (forced) { Hold a(ask_lock); if (!steps.empty() && steps[0].at <= 0) asked = steps[step++].set; news = true; } bell = CreateEventW(nullptr, FALSE, FALSE, nullptr); HANDLE t = CreateThread(nullptr, 0, keeper, nullptr, 0, nullptr); if (t) CloseHandle(t);
}
void pictures::keys(const ButtonKeys& k) { name_keys(k); key_of = now_table(); }
ButtonSet buttons_shown() { Hold h(ask_lock); return asked; }
void buttons_show(ButtonSet set, const ButtonKeys& k) {
    { Hold h(ask_lock); ButtonKeys o = asked_keys; asked_keys = k; if (forced) { asked_keys.letters = false; if (asked != ButtonSet::KEYBOARD) return; set = asked; }
      bool same = set == asked && o.joins == k.joins && (set == ButtonSet::KEYBOARD ? !memcmp(o.key, k.key, sizeof k.key) && !memcmp(o.action, k.action, sizeof k.action) && o.place == k.place && o.layout == k.layout : set != ButtonSet::SWITCH || o.letters == k.letters); asked = set; if (same) return; news = true; } if (bell) SetEvent(bell);
}
bool buttons_file(const string& guest, wstring& out) {                // out: the game's own file, or the one instead of it
    size_t cut = guest.rfind('/'); if (cut == string::npos || guest.find("USRDIR/") == string::npos) return false; std::string_view name(guest); name.remove_prefix(cut + 1); auto ends = [&](std::string_view e) { return name.size() > e.size() && name.substr(name.size() - e.size()) == e; };
    bool gfx = ends(".gfx") && name.substr(0, 2) == "ui" && guest.find("/ui/gfx/") != string::npos, atlas = name == "ui_buttons.dds", chars = name == "specials.rtt", loc = ends(".loc") && guest.find("/localization/") != string::npos; int archive = name == kArchives[0] ? 0 : name == kArchives[1] ? 1 : -1; static thread_local bool inside; if ((!gfx && !atlas && !chars && !loc && archive < 0) || inside) return false;
    Hold h(lock); if (!bell && !given_up) start(); if (given_up) return false; if (archive >= 0) { if (GetFileAttributesW(out.c_str()) == INVALID_FILE_ATTRIBUTES) return false; if (Packed& p = packed[archive]; p.file != out) { bool have = false; for (auto& c : copies) have |= c->kind == 4 && c->archive == archive; if (!have) p.read = false; } packed[archive].file = out; packed[archive].at = seconds(); for (auto& p : copies) if (p->kind == 4 && p->archive == archive) p->late = true; SetEvent(bell); return false; }   // the game asks for its files in the update first, where many are not
    accept(); double t = seconds();
    auto movie = [&](const string& path, const wstring& w) {
        auto i = movies.find(path); if (i != movies.end()) return i->second; Bytes f; string told; wstring r; if (read_file(w, f)) { Bytes d = pictures::movie(f, &told); if (!d.empty()) r = store(path.substr(path.rfind('/') + 1), d); if (r.empty()) log("pictures: %s stays as it is: %s", path.c_str(), d.empty() ? told.c_str() : "the changed one cannot be stored"); else log("pictures: %s: %s%s, %.0f ms", path.c_str(), told.empty() ? "all drawings found" : "not found: ", told.c_str(), (seconds() - t) * 1000); } return movies[path] = r; };
    if (!art.have && !gfx) { wstring w; string path = folder_of_game() + "/USRDIR/ui/gfx/ui.gfx"; inside = true; u64 e = host_path(path, false, w); inside = false; if (!e) movie(path, w); if (!art.have) { log("pictures: without the movie the game keeps its own"); given_up = true; return false; } }
    if (gfx) { wstring r = movie(guest, out); if (r.empty()) return false; out = r; return true; }
    Copy* c = nullptr; string key(name); for (auto& p : copies) if (p->key == key) c = p.get(); if (!c) {
        auto n = std::make_unique<Copy>(); n->key = key; n->kind = atlas ? 1 : chars ? 2 : 3; n->language = key.find("french") != string::npos ? 1 : key.find("spanish") != string::npos ? 2 : 0; if (loc && !n->language && key.find("english") == string::npos) return false; if (!atlas && !read_file(out, n->source)) return false;
        if (atlas) { n->base = 128; n->mark = MARK_AT - 128; } else if (chars && n->source.size() > SPECIALS) { n->base = n->source.size() - SPECIALS; size_t best = 0; for (size_t b = 0; b < 16; b++) for (size_t x = 16 * 16; x + 4 <= 20 * 16; x++) { size_t a = (b * 512 + x) * 16; std::set<u8> s(&n->source[n->base + a], &n->source[n->base + a + 64]); if (s.size() > best) { best = s.size(); n->mark = a; } } }   // the mark there: the richest piece of the characters that never change
        make(*n); if (n->now.empty()) { log("pictures: %s is not the known one and stays as it is", key.c_str()); n->kind = 0; } else log("pictures: %s made in %.0f ms", key.c_str(), (seconds() - t) * 1000); if (!n->kind) return false; c = n.get(); copies.push_back(std::move(n)); }
    bool newer = c->version != version[c->kind]; make(*c); c->opened = seconds(); if (c->late || newer) { c->late = true; c->tried = 0; SetEvent(bell); } wstring r = store(key, c->now); if (r.empty()) return false; out = r; return true;
}
// ---- one button for a sign over the game
bool button_image(PadInput i, int size, vector<u32>& out, int& width) {
    const ButtonSet set = buttons_shown(); const Cell cell = i == PAD_CROSS ? CROSS : i == PAD_CIRCLE ? CIRCLE : i == PAD_TRIANGLE ? TRIANGLE : i == PAD_SQUARE ? SQUARE : i == PAD_START ? START : CELLS; if (cell == CELLS || size < 8 || size > 512 || !TryAcquireSRWLockExclusive(&lock)) return false;      // the thread that draws never waits for a search
    const bool have = art.have; vector<Color> px((size_t)size * size * 2); if (have) for (Cell k : { DISC, cell }) {      // the disc is a drawing of its own, at the right end of the button's place
        const Place& q = kPlaces[k]; float r[4]; area(q, r); const int w = k == DISC ? size : size * 2; Canvas c(w, size, r[0], r[1], r[2], r[3]); picture(c, k, set);
        for (int y = 0; y < size; y++) for (int x = 0; x < w; x++) { const Color& a = c.px[(size_t)y * w + x]; Color& b = px[(size_t)y * size * 2 + size * 2 - w + x]; const float n = 1 - a.a; b = { a.r + b.r * n, a.g + b.g * n, a.b + b.b * n, a.a + b.a * n }; } }
    ReleaseSRWLockExclusive(&lock); if (!have) return false; int from = size * 2; for (int y = 0; y < size; y++) for (int x = 0; x < from; x++) if (px[(size_t)y * size * 2 + x].a > 0.02f) from = x; if (from >= size * 2) return false; from = std::min(from, size); width = size * 2 - from; out.resize((size_t)width * size);
    auto b = [](float v) { return (u32)std::clamp((int)(v * 255 + 0.5f), 0, 255); }; for (int y = 0; y < size; y++) for (int x = 0; x < width; x++) { const Color& a = px[(size_t)y * size * 2 + from + x]; out[(size_t)y * width + x] = b(a.a) << 24 | b(a.r) << 16 | b(a.g) << 8 | b(a.b); } return true;
}
}
