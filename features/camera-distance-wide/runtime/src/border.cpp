// The black border around every picture is the game's own, made for old televisions whose case hid the edge: Options, Display, Screen Borders. The last step of a picture (675070) draws it over the finished picture, by the four
// words at F812A4: left, right, top, bottom. They come from two places: 40, 40, 24, 24 for 720 lines when the display is set up (688960), and 39, 24, 39, 24 (left, top, right, bottom) in the options of a new player (15A7A4), which
// count from the title on (4CE410). Here nothing is the default for both: the game allows 0 itself, so the 3D picture fills the window. A player who chose any other size keeps it, and the option works as before; its "default" is 0 too.
// Only exactly 39 and 24 on all sides counts as "never chosen", also in a saved player. TMX_BORDER=1: as on the console, for comparing
#include "places.h"
#include "rt.h"
#include "border.h"
namespace tmx::rt {
#define kWords AT(0xF812A4)
#define kOptions AT(0x11F71F0)
static const u32 kPage = 0x11C; static Fn *title, *reset; static bool none_;
static bool words(const u8* m, u32 side, u32 top) { return (u32)ld32(m + kWords) == side && (u32)ld32(m + kWords + 4) == side && (u32)ld32(m + kWords + 8) == top && (u32)ld32(m + kWords + 12) == top; }
static void nothing(u8* m) { for (u32 i = 0; i < 4; i++) st32(m + kWords + 4 * i, 0); }
void border_boot(u8* m) { if (none_ && words(m, 40, 24)) nothing(m); }
static TM_FUNC(begin_title) {                                          // the options have been read and used
    c.pad0 = 1; title(c, m); if (words(m, 39, 24)) nothing(m); u8* o = m + kOptions; if (o[0] == 39 && o[1] == 24 && o[2] == 39 && o[3] == 24) memset(o, 0, 4);
}
static TM_FUNC(reset_page) { u32 page = (u32)c.r[3]; c.pad0 = 1; reset(c, m); if (words(m, 39, 24)) { nothing(m); memset(m + page + kPage, 0, 16); } }       // "default" on the game's page: the four sizes stand there as floats
void border_start() {                                                 // both are only called through the table
    const char* s = getenv("TMX_BORDER"); if (none_ || (s && atoi(s))) return; none_ = true; auto take = [](u32 at, Fn* f, Fn*& before) { Fn*& e = g_code[(at - g_code_begin) / 4]; before = e; e = f; }; take(AT(0x4CE410), begin_title, title); take(AT(0x49ADD0), reset_page, reset);
}
}
