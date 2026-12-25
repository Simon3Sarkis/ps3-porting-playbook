// What skip.h has to know about Twisted Metal. Read from the game's program:
// The start: seven pages of the game's movie, one after the other, each with its length and its beginning in seconds of the game's clock. The page itself sees that its time is over, fades out and calls the next one; the last one looks where the game goes (main menu,
// an invitation). So a page is skipped by making its time shorter, and everything the game does at its end stays as it is. Until 6 or 7 seconds after the start the game loads; the pages come after that and nothing waits for them.
// Films: one kind of object. The game has a skip of its own: any press opens the console's question "skip?", and yes sets three marks, after which the film fades out. Holding a button takes the place of the question and sets the same marks,
// so what follows is what follows on the console: skipped films give no trophy for having been seen, and the film behind one goes with it.
#include "skip.h"
#include "rt.h"
#include "pads.h"
#include "places.h"
namespace tmx::rt { bool saves_running(); }                             // saves.cpp
namespace tmx::rt::skip {
namespace {
u32 rd(u32 a) { return ld32(g + a); }
struct Notice { u32 table, frame; u32 length; double least; const char* name; };      // length: where the page keeps it; its beginning is behind it. least: so long it is seen whatever the player does
Notice notices[7];                                                     // filled by start(), when the version of the game is known
u32 film_table, film_frame_code, questions, no_question; constexpr double FADE = 0.2;      // so long before its end a page begins to fade out
Skipper skipper; std::atomic<u64> shown; bool at_once;                 // shown: the sign, for the thread that draws; when, how, filled
bool held() { return pads_held(true) & (1u << PAD_CROSS | 1u << PAD_CIRCLE | 1u << PAD_START); }
bool asks(u64 what, How how, double least) { const double t = seconds(); const bool yes = skipper.step(t, what, how, held(), least); const Sign s = skipper.sign(t); shown = micros() << 16 | (u64)s.how << 8 | (u64)s.filled; if (yes) pads_let_go(); return yes; }      // the press was for us: the next page or menu gets nothing until it is let go
void go(Ppu& c, u8* m, u32 code) { g_code[(code - g_code_begin) / 4](c, m); }
u64 notice_frame(Ppu& c, u8* m) {
    const u32 p = (u32)c.r[3], t = rd(p); for (auto& n : notices) if (t && n.table == t) {
        const double begun = ldf(m + p + n.length + 4), age = u2d(ld64(m + AT(0x17DFDE0))) - begun, length = ldf(m + p + n.length); const bool waits = n.length == 132 && rd(p + 128);      // waits: the first two begin with their first picture only
        if (!waits && age >= 0 && age < length - FADE && !saves_running() && (at_once ? age >= n.least : asks(1 + (u64)(&n - notices), How::PRESS, n.least))) { stf(m + p + n.length, (float)(age + FADE)); log("skip: %s after %.1f of %.0f s", n.name, age, length); }
        go(c, m, n.frame); break; }
    return c.r[3];
}
bool online() { return (s32)rd(AT(0x156CF24)) > 0; }                    // in a party over the network its leader skips for all, by the game's own rules: nothing is changed there
u64 film_frame(Ppu& c, u8* m) {
    const u32 f = (u32)c.r[3] + 520; if (const u32 q = rd(AT(0xF8120C)); q != no_question) { questions = q; st32(m + AT(0xF8120C), no_question); }      // the game puts its function there a moment after the start
    if (rd(f) && !ld8(m + f + 9) && !ld8(m + f + 10) && !online()) { u64 what = 14695981039346656037ull; for (u32 i = 0; i < 64; i++) { const u8 x = ld8(m + AT(0x12C2BE9) + i); if (!x) break; what = (what ^ x) * 1099511628211ull; }
        if (asks(what, How::HOLD, 0)) { st8(m + f + 9, 0); st8(m + f + 11, 1); st8(m + f + 10, 1); log("skip: the film %.40s", (const char*)m + AT(0x12C2BE9)); } }
    go(c, m, film_frame_code); return c.r[3];
}
u64 nobody_asks(Ppu& c, u8* m) { if (online() && questions) go(c, m, rd(questions)); else c.r[3] = 0; return c.r[3]; }      // "has the player pressed something that opens the question?"
}
Sign sign() { const u64 v = shown; return micros() - (v >> 16) > 500000 ? Sign{} : Sign{ (How)(v >> 8 & 255), (int)(v & 255) }; }
void start() {
    const char* e = getenv("TMX_SKIP"); if (e && !strcmp(e, "0")) return; e = getenv("TMX_SKIP_INTRO"); at_once = e && !strcmp(e, "1"); int known = 0; const u32 page = native_descriptor(notice_frame);
    const Notice all[] = {
        { AT(0xD06F18), AT(0x484898), 132, 2.0, "health warning" }, { AT(0xD06F98), AT(0x484C98), 128, 1.0, "age rating" }, { AT(0xD06C98), AT(0x4831A8), 132, 1.0, "legal notice 1" }, { AT(0xD06D18), AT(0x483658), 128, 1.0, "legal notice 2" },
        { AT(0xD06D98), AT(0x4839F0), 128, 0, "logo 1" }, { AT(0xD06E18), AT(0x483D60), 128, 0, "logo 2" }, { AT(0xD06E98), AT(0x484290), 128, 0, "logo 3" } }; static_assert(std::size(all) == std::size(notices));
    for (size_t i = 0; i < std::size(all); i++) { Notice n = all[i]; const u32 t = n.table, there = t ? rd(rd(t)) : 0; if (!there || (n.frame && n.frame != there)) continue; n.frame = there; notices[i] = n; st32(g + t, page); known++; }      // the page itself says where its function is; the list of places only has to agree
    film_table = AT(0xCFEF48); film_frame_code = AT(0x1DCA58); const bool films = film_table && film_frame_code && rd(rd(film_table + 8)) == film_frame_code; if (films) { no_question = native_descriptor(nobody_asks); st32(g + film_table + 8, native_descriptor(film_frame)); }
    if (known < (int)std::size(notices) || !films) log("skip: %d of %d pages of the start, films %s: the others keep the game's own way", known, (int)std::size(notices), films ? "yes" : "no");
}
}
