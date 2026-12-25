// See menu_movie.h. The format is SWF 8 with some tags of Scaleform; only placements, sprites, text fields and names are read.
#include "menu_movie.h"
#include "button_pictures.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <set>
namespace tmx::rt::menus {
using Bytes = std::vector<uint8_t>; using std::string;
namespace {
u32 w16(const u8* p) { return p[0] | p[1] << 8; } u32 w32(const u8* p) { return w16(p) | w16(p + 2) << 16; }
struct Tag { u32 code; size_t at, body; u32 n; };                     // at: its header
bool read_tags(const Bytes& d, size_t p, size_t end, std::vector<Tag>& out) {
    while (p + 2 <= end) { u32 h = w16(&d[p]), n = h & 63; size_t b = p + 2; if (n == 63) { if (p + 6 > end) return false; n = w32(&d[p + 2]); b = p + 6; } if (b + n > end) return false; out.push_back({ h >> 6, p, b, n }); p = b + n; if (!(h >> 6)) return true; } return false;
}
struct In { const u8 *p, *end; u32 n = 0; bool bad = false; u32 bits(u32 k) { u32 v = 0; while (k--) { if (p >= end) { bad = true; return 0; } v = v << 1 | (*p >> (7 - n) & 1); if (++n == 8) n = 0, p++; } return v; } s32 sbits(u32 k) { if (!k) return 0; u32 v = bits(k); return (s32)(v << (32 - k)) >> (32 - k); } void align() { if (n) n = 0, p++; } u32 u8_() { align(); if (p >= end) { bad = true; return 0; } return *p++; } u32 u16_() { u32 a = u8_(); return a | u8_() << 8; } string str() { string s; align(); while (p < end && *p) s += (char)*p++; if (p < end) p++; else bad = true; return s; } };
struct Out {
    Bytes d; u32 n = 0; void bits(u32 v, u32 k) { while (k--) { if (!n) d.push_back(0); d.back() |= (v >> k & 1) << (7 - n); n = (n + 1) & 7; } } void u8_(u32 v) { n = 0; d.push_back((u8)v); } void u16_(u32 v) { u8_(v & 255); u8_(v >> 8 & 255); } void u32_(u32 v) { u16_(v & 65535); u16_(v >> 16); } void raw(const u8* p, size_t k) { n = 0; d.insert(d.end(), p, p + k); } void str(const string& s) { raw((const u8*)s.c_str(), s.size() + 1); }
    void tag(u32 code, const Bytes& b) { u16_(code << 6 | 63); u32_((u32)b.size()); raw(b.data(), b.size()); }
};
u32 need(std::initializer_list<s32> v) { u32 k = 1; for (s32 x : v) while (x < -(1 << (k - 1)) || x >= 1 << (k - 1)) k++; return k; }
struct Place {                                                        // PlaceObject2, and the beginning of PlaceObject3
    u32 flags = 0, depth = 0, id = 0, ratio = 0; s32 a = 65536, b = 0, c = 0, d = 65536, x = 0, y = 0; bool scale = false, turn = false; s32 mul[4] = { 256, 256, 256, 256 }, add[4]{}; bool has_mul = false, has_add = false; string name; Bytes rest;
    bool read(const u8* p, u32 n, bool third = false) {
        In i{ p, p + n }; flags = i.u8_(); if (third && i.u8_() & 8) return false; depth = i.u16_(); if (flags & 2) id = i.u16_();
        if (flags & 4) { i.align(); if ((scale = i.bits(1))) { u32 k = i.bits(5); a = i.sbits(k); d = i.sbits(k); } if ((turn = i.bits(1))) { u32 k = i.bits(5); b = i.sbits(k); c = i.sbits(k); } u32 k = i.bits(5); x = i.sbits(k); y = i.sbits(k); i.align(); }
        if (flags & 8) { i.align(); has_add = i.bits(1); has_mul = i.bits(1); u32 k = i.bits(4); if (has_mul) for (s32& v : mul) v = i.sbits(k); if (has_add) for (s32& v : add) v = i.sbits(k); i.align(); }
        if (flags & 16) ratio = i.u16_(); if (flags & 32) name = i.str(); if (!i.bad && i.p < i.end) rest.assign(i.p, i.end); return !i.bad;
    }
    Bytes write() const {
        Out o; o.u8_(flags); o.u16_(depth); if (flags & 2) o.u16_(id);
        if (flags & 4) { o.n = 0; o.bits(scale, 1); if (scale) { u32 k = need({ a, d }); o.bits(k, 5); o.bits(a, k); o.bits(d, k); } o.bits(turn, 1); if (turn) { u32 k = need({ b, c }); o.bits(k, 5); o.bits(b, k); o.bits(c, k); } u32 k = need({ x, y }); o.bits(k, 5); o.bits(x, k); o.bits(y, k); }
        if (flags & 8) { o.n = 0; o.bits(has_add, 1); o.bits(has_mul, 1); u32 k = 1; if (has_mul) k = std::max(k, need({ mul[0], mul[1], mul[2], mul[3] })); if (has_add) k = std::max(k, need({ add[0], add[1], add[2], add[3] })); o.bits(k, 4); if (has_mul) for (s32 v : mul) o.bits(v, k); if (has_add) for (s32 v : add) o.bits(v, k); }
        if (flags & 16) o.u16_(ratio); if (flags & 32) o.str(name); o.raw(rest.data(), rest.size()); return o.d;
    }
    static Place put(u32 depth, u32 id, const string& name, float x, float y, float sx, float sy, float alpha) { Place p; p.flags = 2 | 4 | 8 | (name.empty() ? 0 : 32); p.depth = depth; p.id = id; p.name = name; p.x = lroundf(x * 20); p.y = lroundf(y * 20); p.scale = true; p.a = lroundf(sx * 65536); p.d = lroundf(sy * 65536); p.has_mul = true; p.mul[3] = lroundf(alpha * 256); return p; }
    static Place fade(u32 depth, float alpha) { Place p; p.flags = 1 | 8; p.depth = depth; p.has_mul = true; p.mul[3] = lroundf(alpha * 256); return p; }
};
// ---- a function of ours for the class of the game's pages: where the buttons of a page stand, for the pointer (menu_mouse.cpp; menu_spots.h reads the answer and says its form). Written here as the movie's own kind of code
struct Script {
    Bytes d; void u8_(u32 v) { d.push_back((u8)v); } void u16_(u32 v) { u8_(v & 255); u8_(v >> 8 & 255); } void str(const string& s) { d.insert(d.end(), s.begin(), s.end()); u8_(0); }
    Script& push(const string& s) { u8_(0x96); u16_((u32)s.size() + 2); u8_(0); str(s); return *this; } Script& push(int v) { u8_(0x96); u16_(5); u8_(7); for (int i = 0; i < 4; i++) u8_((u32)v >> 8 * i & 255); return *this; }
    Script& op(std::initializer_list<int> v) { for (int x : v) u8_((u32)x); return *this; } Script& var(const string& n) { return push(n).op({ 0x1C }); } Script& of(const string& n) { return push(n).op({ 0x4E }); } Script& text(const string& n) { return push(n).op({ 0x47 }); }      // 1C the variable, 4E the member, 47 plus
    size_t jump(int kind) { u8_((u32)kind); u16_(2); u16_(0); return d.size(); } void to(size_t from, size_t at) { int n = (int)at - (int)from; d[from - 2] = (u8)n; d[from - 1] = (u8)(n >> 8); }      // 99 always, 9D when true
};
Bytes places_script() {
    enum { NOT = 0x12, SET = 0x1D, LOCAL = 0x3C, RETURN = 0x3E, PLUS = 0x47, LESS = 0x48, MEMBER = 0x4E, PUT = 0x4F, INC = 0x50, CALL = 0x52, JUMP = 0x99, IF = 0x9D }; Script f;
    auto add = [&](auto what) { f.push("s").var("s"); what(); f.op({ PLUS }).text(",").op({ SET }); };                            // s = s + what + ","
    auto bounds = [&](auto what) { f.push("b").var("_root").push(1); what(); f.push("getBounds").op({ CALL, LOCAL }); }; auto sides = [&](std::initializer_list<const char*> l) { for (const char* n : l) add([&] { f.var("b").of(n); }); };
    auto each = [&](auto more, auto body) { f.push("i").push(0).op({ LOCAL }); size_t again = f.d.size(); f.var("i"); more(); f.op({ LESS, NOT }); size_t end = f.jump(IF); body(); f.push("s").var("s").text(";").op({ SET }); f.push("i").var("i").op({ INC, SET }); size_t back = f.jump(JUMP); f.to(back, again); f.to(end, f.d.size()); };
    f.push("s").push("").op({ LOCAL }); each([&] { f.var("this").of("m_childNames").of("length"); }, [&] {
        f.push("c").var("this").of("m_child").var("this").of("m_childNames").var("i").op({ MEMBER, MEMBER, LOCAL }); bounds([&] { f.var("c"); }); sides({ "xMin", "yMin", "xMax", "yMax" }); add([&] { f.var("c").of("_parent").of("_visible"); }); add([&] { f.var("c").of("_visible"); }); add([&] { f.var("c").of("enabled"); });
        for (const char* side : { "tmxLeft", "tmxRight" }) for (bool inner : { false, true }) { bounds([&] { f.var("c"); if (inner) f.of("Button1"); f.of(side); }); sides({ "xMin", "xMax" }); } for (bool own : { true, false }) { bounds([&] { if (own) f.var("c").of("slider"); else f.var("this").var("this").of("m_childNames").var("i").op({ MEMBER }).text("Slider").op({ MEMBER }); }); sides({ "xMin", "xMax" }); } });
    f.push("s").var("s").var("this").of("m_currentFocus").op({ PLUS }).text("|").op({ SET });
    each([&] { f.push(8); }, [&] {                                      // the line with the pictures of the buttons: lgd1 to lgd6, then the two pictures that belong to no text
        f.push("c").var("this").of("legend").push("lgd").var("i").op({ PLUS, MEMBER, LOCAL }); bounds([&] { f.var("c"); }); sides({ "xMin", "yMin", "xMax", "yMax" }); add([&] { f.var("c").of("_visible"); }); add([&] { f.var("c").of("DynText").of("text").of("length"); }); add([&] { f.var("c").of("xORcirImg").of("_currentframe"); }); });
    for (const char* n : { "btn_tri", "triBtn" }) { f.push("c").var("this").of("legend").of(n).op({ LOCAL }); bounds([&] { f.var("c"); }); sides({ "xMin", "yMin", "xMax", "yMax" }); add([&] { f.var("c").of("_visible"); }); f.push("s").var("s").text(";").op({ SET }); }
    f.var("s").op({ RETURN });
    Script s; s.var("_global").of("EspPage").of("prototype").push(kPlaces); s.u8_(0x9B); s.u16_(5); s.str(""); s.u16_(0); s.u16_((u32)f.d.size()); s.d.insert(s.d.end(), f.d.begin(), f.d.end()); s.op({ PUT });
    Script dim; for (const char* part : { "Button0", "Button1" }) dim.var("this").var("n").op({ MEMBER }).of(part).push("_alpha").var("a").op({ PUT });      // tmxDim(line, alpha): a line that cannot be used now
    s.var("_global").of("EspPage").of("prototype").push("tmxDim"); s.u8_(0x9B); s.u16_(9); s.str(""); s.u16_(2); s.str("n"); s.str("a"); s.u16_((u32)dim.d.size()); s.d.insert(s.d.end(), dim.d.begin(), dim.d.end()); s.op({ PUT });
    Script lit; lit.var("this").var("n").op({ MEMBER }).push("_alpha").push(100).op({ PUT }); s.var("_global").of("EspPage").of("prototype").push("tmxShow"); s.u8_(0x9B); s.u16_(7); s.str(""); s.u16_(1); s.str("n"); s.u16_((u32)lit.d.size()); s.d.insert(s.d.end(), lit.d.begin(), lit.d.end()); s.op({ PUT }); return s.d;      // tmxShow(line): fully there
}
}
Bytes movie(const Bytes& file, string* why) {
    auto fail = [&](const string& s) { if (why) *why = s; return Bytes{}; }; if (file.size() < 32 || memcmp(file.data() + 1, "FX", 2) || (file[0] != 'C' && file[0] != 'G')) return fail("not a movie of this kind");
    Bytes d(file.begin(), file.begin() + 8); if (file[0] == 'C') { Bytes b = pictures::inflate(&file[8], file.size() - 8, w32(&file[4]) - 8); if (b.size() + 8 != w32(&file[4])) return fail("damaged"); d.insert(d.end(), b.begin(), b.end()); d[0] = 'G'; } else d = file;
    size_t start = 8 + (5 + 4 * (d[8] >> 3) + 7) / 8 + 4; std::vector<Tag> tags; if (!read_tags(d, start, d.size(), tags)) return fail("damaged");
    std::map<string, u32> exported; std::map<u32, const Tag*> sprite, text; std::map<string, const Tag*> on_stage; std::set<u32> depths; u32 last = 0; const Tag *end_frame = nullptr;
    for (auto& t : tags) {
        const u8* p = &d[t.body]; if (t.code == 1 && !end_frame) end_frame = &t; if (t.code == 56) { In i{ p, p + t.n }; for (u32 k = i.u16_(); k-- && !i.bad;) { u32 id = i.u16_(); exported[i.str()] = id; } }
        if (t.code == 39 && t.n > 4) sprite[w16(p)] = &t; if (t.code == 37 && t.n > 2) text[w16(p)] = &t; if (t.code == 26 && !end_frame) { Place q; if (q.read(p, t.n)) { depths.insert(q.depth); if (!q.name.empty()) on_stage[q.name] = &t; } }
        static const u32 with_id[] = { 2, 6, 7, 10, 11, 14, 20, 21, 22, 32, 33, 34, 35, 36, 37, 39, 46, 48, 60, 75, 83, 84, 87, 90, 91, 1001, 1008, 1009 }; if (t.n > 1) for (u32 c : with_id) if (t.code == c) last = std::max(last, w16(p)); }
    auto kids = [&](u32 id) { std::vector<Tag> v; auto s = sprite.find(id); if (s != sprite.end()) read_tags(d, s->second->body + 4, s->second->body + s->second->n, v); return v; };
    auto child = [&](u32 id, const string& name, Place& out) { for (auto& t : kids(id)) if (t.code == 26 || t.code == 70) { Place p; if (p.read(&d[t.body], t.n, t.code == 70) && p.name == name && p.flags & 2) { out = p; return true; } } return false; };
    for (const char* n : { "audioMenu", "optionsMenu", "mainMenu", "TwoFieldSwitch_options", "menuBtn1" }) if (!exported.count(n) || !sprite.count(exported[n])) return fail(string("it has no ") + n); for (const char* n : { "audioMenu", "OptionsMenu", "MainMenu" }) if (!on_stage.count(n)) return fail(string(n) + " is not on its stage");
    if (on_stage.count(kPage)) return fail("it has the page already"); const u32 sound = exported["audioMenu"], options = exported["optionsMenu"], first = exported["mainMenu"], pair = exported["TwoFieldSwitch_options"], single = exported["menuBtn1"]; Place music, bar, hint, hint_in, words, title, legend, value, arrow; bool have_arrow = false;
    if (!child(sound, "musicBtn", music) || !child(music.id, "slider", bar)) return fail("the sound page has no bars"); if (!child(sound, "hint_anim", hint) || !child(hint.id, "hint_text", hint_in) || !child(hint_in.id, "DynText", words) || !text.count(words.id)) return fail("the sound page has no hint");
    if (!child(sound, "Title", title) || !child(sound, "legend", legend)) return fail("the sound page has no title or no legend"); if (child(pair, "Button1", value)) for (auto& t : kids(value.id)) if (t.code == 26) { Place p; if (p.read(&d[t.body], t.n) && p.flags & 2 && p.flags & 16 && p.a > 0 && p.a < 0x8000) { arrow = p; have_arrow = true; break; } } if (!have_arrow) return fail("the two-part lines have no arrows");
    if (last > 65000) return fail("too many parts"); u32 page = last + 1, note = last + 2, note_text = last + 3, dark = last + 4, shade = last + 5, stage_depth = 0; Place on; on.read(&d[on_stage["audioMenu"]->body], on_stage["audioMenu"]->n); for (stage_depth = on.depth + 1; depths.count(stage_depth);) stage_depth++;
    float ox = on.x / 20.f, oy = on.y / 20.f;                         // the page's own origin on the stage
    Out made;                                                         // the new page and what it needs
    { const Tag& t = *text[words.id]; In i{ &d[t.body] + 2, &d[t.body] + t.n }; u32 k = i.bits(5); i.bits(4 * k); i.align(); Out o; o.u16_(note_text); s32 r[4] = { -470 * 20, 470 * 20, 0, 76 * 20 }; k = need({ r[0], r[1], r[2], r[3] }); o.bits(k, 5); for (s32 v : r) o.bits(v, k); size_t at = o.d.size(); o.raw(i.p, i.end - i.p); if ((o.d[at] & 0x61) != 0x61) return fail("the hint is another kind of text"); o.d[at + 4] = 390 & 255; o.d[at + 5] = 390 >> 8; made.tag(37, o.d);       // wide enough for two lines, a little smaller
      Out s; s.u16_(note); s.u16_(1); Place q; q.flags = 2 | 4 | 32; q.depth = 1; q.id = note_text; q.name = "DynText"; s.tag(26, q.write()); s.tag(1, {}); s.tag(0, {}); made.tag(39, s.d); }
    {                                                                 // a dark strip: a question stands in the middle of the picture, where the clown's face is, and white on white cannot be read
        const s32 w = 490 * 20, h = 62 * 20; Out o; o.u16_(dark); u32 k = need({ -w, w, 0, h }); o.bits(k, 5); for (s32 v : { -w, w, 0, h }) o.bits(v, k); o.u8_(1); o.u8_(0); for (u32 v : { 0, 0, 0, 178 }) o.u8_(v); o.u8_(0); o.u8_(0x10); o.n = 0;      // one fill, black, seven tenths; no lines; a bit for the number of the fill
        o.bits(0b000101, 6); o.bits(k, 5); o.bits(-w, k); o.bits(0, k); o.bits(1, 1); auto line = [&](bool up, s32 v) { u32 n = need({ v }); o.bits(3, 2); o.bits(n - 2, 4); o.bits(0, 1); o.bits(up, 1); o.bits(v, n); }; line(false, 2 * w); line(true, h); line(false, -2 * w); line(true, -h); o.bits(0, 6); made.tag(32, o.d);
        Out s; s.u16_(shade); s.u16_(1); Place q; q.flags = 2 | 4; q.depth = 1; q.id = dark; s.tag(26, q.write()); s.tag(1, {}); s.tag(0, {}); made.tag(39, s.d); }
    {
        Out s; s.u16_(page); std::vector<Tag> v = kids(sound); int frame = 0; s.u16_(w16(&d[sprite[sound]->body + 2])); struct Part { Place p; int from; }; std::vector<Part> parts; const float scale = 1.2f;
        for (int i = 0; i < kRows; i++) {                             // the text's middle is 109 units above the origin of a line, the bar's 14.7 below its own
            float middle = kRowTop + kRowPitch * (i + 0.5f); string n = std::to_string(i); parts.push_back({ Place::put(20 + i * 4, pair, "row" + n, kValueLeft + 22 - 89.5f * scale - ox, middle + 109 * scale - oy, scale, scale, 0), i / 2 }); parts.push_back({ Place::put(22 + i * 4, bar.id, "bar" + n, kValueLeft + 20 - ox, middle - 18 - oy, 1.25f, 1.25f, 0), i / 2 });
            parts.push_back({ Place::put(21 + i * 4, single, "act" + n, kValueLeft + 22 + kActBefore - ox, middle + 108 * scale - oy, scale, scale, 0), i / 2 }); }
        float size = 0.3f; for (int down : { 0, 1 }) { Place q = Place::put(80 + down, arrow.id, down ? "arrowDown" : "arrowUp", 0, 0, 1, 1, 0); q.scale = q.turn = true; q.a = q.d = 0; q.b = (s32)(size * (down ? -65536 : 65536)); q.c = (s32)(size * (down ? 65536 : 65536)); q.x = lroundf((kValueMiddle - ox) * 20); q.y = lroundf(((down ? kRowTop + kRows * kRowPitch + 8 : kRowTop - 8) - oy) * 20); parts.push_back({ q, 4 }); }
        parts.push_back({ Place::put(89, shade, "shade", 640 - ox, kRowTop + kRows * kRowPitch + 8 - oy, 1, 1, 0), 4 });
        parts.push_back({ Place::put(90, note, "Hint", 640 - ox, kRowTop + kRows * kRowPitch + 14 - oy, 1, 1, 0), 4 });
        auto alpha = [](int f, int from) { return f >= 15 ? std::max(0.f, 1 - (f - 15) / 3.f) : std::clamp((f - from) / 8.f, 0.f, 1.f); }; bool first_frame = true;
        for (auto& t : v) {
            if (t.code == 26 || t.code == 28 || t.code == 70) { u32 depth = w16(&d[t.body + (t.code == 28 ? 0 : t.code == 26 ? 1 : 2)]); if (depth != title.depth && depth != legend.depth) continue; }
            if (t.code == 1) { for (auto& p : parts) if (first_frame) s.tag(26, p.p.write()); else if (float x = alpha(frame, p.from); x != alpha(frame - 1, p.from)) s.tag(26, Place::fade(p.p.depth, x).write()); first_frame = false; frame++; }
            s.raw(&d[t.at], t.body + t.n - t.at); }
        if (frame < 19) return fail("the sound page is another one"); made.tag(39, s.d); Out e; e.u16_(1); e.u16_(page); e.str(kPage); made.tag(56, e.d);
    }
    struct Extra { u32 id; const char *of, *before, *name; }; static const Extra kExtra[] = { { 0, "MoviesBtn", "AudioBtn", "PcBtn" }, { 1, "btn3", "btn2", "btn4" } };      // one more line under the last: the same tags once more, lower and at a depth of its own
    std::map<const Tag*, Bytes> changed; for (auto& e : kExtra) {
        u32 id = e.id ? first : options; Place a, b; if (!child(id, e.of, a) || !child(id, e.before, b)) return fail(string("no line ") + e.of); s32 step = a.y - b.y; std::vector<Tag> v = kids(id); std::set<u32> used; for (auto& t : v) if (t.code == 26) used.insert(w16(&d[t.body + 1])); u32 depth = a.depth - 1; while (depth && used.count(depth)) depth--; if (!depth || step < 600 || step > 1000) return fail(string("no room under ") + e.of);
        const Tag& t0 = *sprite[id]; Out s; s.raw(&d[t0.body], 4); for (auto& t : v) {
            if (Place p; !e.id && t.code == 26 && p.read(&d[t.body], t.n) && p.name == "legend" && p.flags & 4) { p.y += 26 * 20; s.tag(26, p.write()); continue; }       // the buttons' words make room for the sixth line
            s.raw(&d[t.at], t.body + t.n - t.at); if (t.code == 26 && w16(&d[t.body + 1]) == a.depth) { Place p; p.read(&d[t.body], t.n); p.depth = depth; if (p.flags & 4) p.y += step; if (p.flags & 32) p.name = e.name; s.tag(26, p.write()); } } changed[&t0] = s.d; }
    int arrows = 0; for (auto& [id, t] : sprite) {                    // << and >> beside a value are pictures without a name: ours lets the function above find them
        if (id == options || id == first) continue; bool any = false; Out s; s.raw(&d[t->body], 4); for (auto& k : kids(id)) { Place p; if (k.code == 26 && p.read(&d[k.body], k.n) && p.flags & 2 && !(p.flags & 32) && p.id == arrow.id && p.flags & 4 && p.a) { p.flags |= 32; p.name = p.a > 0 ? "tmxLeft" : "tmxRight"; s.tag(26, p.write()); any = true; arrows++; } else s.raw(&d[k.at], k.body + k.n - k.at); } if (any) changed[t] = s.d; }
    if (arrows < 2) return fail("the values have no arrows");
    Out w; w.raw(d.data(), tags[0].at); const Tag* after = nullptr; for (auto& t : tags) if (t.code == 56 && w16(&d[t.body + 2]) == sound) after = &t; if (!after) return fail("no name for the sound page"); bool told = false;
    for (auto& t : tags) {
        if (&t == end_frame) { Place p = on; p.depth = stage_depth; p.id = page; p.name = kPage; w.tag(26, p.write()); } auto c = changed.find(&t); if (c != changed.end()) w.tag(39, c->second); else w.raw(&d[t.at], t.body + t.n - t.at); if (&t == after) w.raw(made.d.data(), made.d.size());
        if (t.code == 59 && w16(&d[t.body]) == sound) { Bytes b(&d[t.body], &d[t.body] + t.n); b[0] = (u8)page; b[1] = (u8)(page >> 8); static_assert(sizeof kPage == sizeof "audioMenu"); for (size_t i = 2; i + sizeof kPage <= b.size(); i++) if (!memcmp(&b[i], "audioMenu", sizeof kPage)) { memcpy(&b[i], kPage, sizeof kPage); told = true; break; } if (b.back()) return fail("the sound page's class ends in another way"); b.pop_back(); Bytes more = places_script(); b.insert(b.end(), more.begin(), more.end()); b.push_back(0); w.tag(59, b); }       // the page's class, and the function for all pages
    }
    if (!told) return fail("the sound page has no class"); u32 n = (u32)w.d.size(); for (int i = 0; i < 4; i++) w.d[4 + i] = (u8)(n >> 8 * i); return w.d;
}
}
