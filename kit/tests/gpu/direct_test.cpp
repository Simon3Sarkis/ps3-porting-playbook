// The card reads and writes the game's memory itself (direct.h), and what tells the shelf that vertices are still the same (still, memory_doubt in surfaces.cpp). Uses the renderer as gcm.cpp does; every case knows what a console would show.
#include "recording.h"
#include "rsx.h"
#include "direct.h"
#include "shelf.h"
#include <cstdarg>
#include <string>
static std::string said; namespace tmx::rt { void log(const char* f, ...) { char t[900]; va_list a; va_start(a, f); vsnprintf(t, sizeof t, f, a); va_end(a); said += t; said += "\n"; printf("    log: %s\n", t); fflush(stdout); }
[[noreturn]] void stop(const char* f, ...) { va_list a; va_start(a, f); printf("    STOPPED: "); vprintf(f, a); va_end(a); printf("\n"); fflush(stdout); TerminateProcess(GetCurrentProcess(), 3); abort(); } }
using namespace tmx::rt; using namespace tmx::rt::gpu;
struct Torn : RecordedMemory { bool torn = false, twice = false; u8* at(Space s, u32 o, u32 n) override { if (twice && s == MAIN) return RecordedMemory::at(s, n >= 0x100000 ? o ^ 0x400000 : o, n); return torn && s == MAIN && o >> 20 != (o + n - 1) >> 20 ? nullptr : torn && s == MAIN ? RecordedMemory::at(s, o ^ 0x100000, n) : RecordedMemory::at(s, o, n); }
    template<class F> bool each(Space s, u32 o, u32 n, F f) { for (u32 i = 0; i < n;) { u32 k = std::min(n - i, 0x100000 - ((o + i) & 0xFFFFF)); u8* p = at(s, o + i, k); if (!p) return false; f(p, i, k); i += k; } return true; }
    bool read(Space s, u32 o, void* to, u32 n) override { return each(s, o, n, [&](u8* p, u32 i, u32 k) { memcpy((u8*)to + i, p, k); }); } bool write(Space s, u32 o, const void* from, u32 n) override { return each(s, o, n, [&](u8* p, u32 i, u32 k) { memcpy(p, (const u8*)from + i, k); }); } };      // torn: pieces of a megabyte in another order
static Torn mem; static State s{}; static u32 W = 1280, H = 720, P = 5120; static int failed, cases;
static void m(u32 a, u32 v) { chip_method(s, a, v); } static u8* host(Space sp, u32 o) { return sp && mem.torn ? mem.base[1] + (o ^ 0x100000) : mem.base[sp] + o; }
static void target(Space sp, u32 off) { m(0x194, sp ? 0xFEED0001 : 0xFEED0000); m(0x210, off); m(0x20C, P); m(0x220, 1); m(0x208, 8 | 1 << 8 | 2 << 5); m(0x198, 0xFEED0000); m(0x214, 0x8000000); m(0x22C, P); m(0x200, W << 16); m(0x204, H << 16); m(0x8C0, W << 16); m(0x8C4, H << 16); m(0x324, 0x01010101); }
static void clear(u32 argb) { m(0x1D90, argb); m(0x1D94, 0xF0); }
static void copy(Space a, u32 from, Space b, u32 to, u32 w = W, u32 h = H) { m(0x2184, a ? 0xFEED0001 : 0xFEED0000); m(0x2188, b ? 0xFEED0001 : 0xFEED0000); m(0x230C, from); m(0x2310, to); m(0x2314, P); m(0x2318, P); m(0x231C, w * 4); m(0x2320, h); m(0x2324, 0x101); m(0x2328, 0); }
static void label() { chip_before_label(s); } static void flip() { chip_flip(s, { LOCAL, 0xC000000, P, W, H }); }
static u32 at(Space sp, u32 off, u32 x, u32 y) { u32 v; memcpy(&v, host(sp, off + y * P + x * 4), 4); return _byteswap_ulong(v); } static void put(Space sp, u32 off, u32 x, u32 y, u32 v) { v = _byteswap_ulong(v); memcpy(host(sp, off + y * P + x * 4), &v, 4); }
static u32 noise(u32 x, u32 y, u32 k) { return (x * 2654435761u ^ y * 40503u * k) + k; } static void paint(Space sp, u32 off, u32 k, u32 w = W, u32 h = H) { for (u32 y = 0; y < h; y++) for (u32 x = 0; x < w; x++) put(sp, off, x, y, noise(x, y, k)); }
static u32 differ(Space sp, u32 off, u32 k, u32 w = W, u32 h = H) { u32 n = 0; for (u32 y = 0; y < h; y++) for (u32 x = 0; x < w; x++) n += at(sp, off, x, y) != noise(x, y, k); return n; }
static void need(const char* what, bool ok, u32 wrong = 0) { cases++; printf("%s %s", ok ? "right" : "WRONG", what); if (wrong) printf(": %u pixels", wrong); printf("\n"); failed += !ok; } static void same(const char* what, u32 wrong) { need(what, !wrong, wrong); }
static int wanted = _putenv("TMX_SHELF=1");
int main(int, char**) {
    Settings set; set.window = false; set.vsync = false; set.check = true; s.memory = &mem; chip_start(s, set); if (!device.device) return 2; const u32 A = 0x1000000, B = 0x2000000, RESULT = 0x10000000; u64 was;
    bool can = direct(mem, MAIN, 0x100000, 64).buffer != VK_NULL_HANDLE; printf("%s\n", can ? "the card reaches the memory itself" : "NOTE: the card cannot reach the memory itself here: only the other way is tested");
    { Direct a = direct(mem, MAIN, 0x140000, 4096), b = direct(mem, MAIN, 0x141004, 64); need("one piece is imported once", !can || a.buffer == b.buffer && b.at - a.at == 0x1004); }
    target(LOCAL, A); clear(0xFF102030); target(LOCAL, B); clear(0xFF00FF00); flip();
    paint(MAIN, 0x7000000, 3); was = statistics.direct; copy(MAIN, 0x7000000, LOCAL, A); label(); paint(MAIN, 0x7000000, 5); need("a picture from main memory goes to the card directly", !can || statistics.direct - was >= (u64)P * (H - 1)); copy(LOCAL, A, MAIN, RESULT); label(); same("what the game writes there after the label is not seen", differ(MAIN, RESULT, 3));
    write_back(LOCAL, A, P * H); same("graphics memory gets the picture when it is asked for", differ(LOCAL, A, 3));
    copy(MAIN, 0x7000000, LOCAL, A, 200, 100); m(0x2310, 0); label(); write_back(LOCAL, A, P * H); { u32 n = 0; for (u32 y = 0; y < H; y++) for (u32 x = 0; x < W; x++) n += at(LOCAL, A, x, y) != noise(x, y, x < 200 && y < 100 ? 5 : 3); same("a part of a picture", n); }
    target(MAIN, 0x7000000); clear(0xFF334455); copy(MAIN, 0x7000000, LOCAL, A); label(); copy(LOCAL, A, MAIN, RESULT); label(); { u32 n = 0; for (u32 y = 0; y < H; y++) for (u32 x = 0; x < W; x++) n += at(MAIN, RESULT, x, y) != 0xFF334455; same("a picture that the chip has just drawn in main memory", n); }
    { u32 a = 0x7800000 + 0x340; target(LOCAL, B); clear(0xFF0A0B0C); m(0x8C0, 640 << 16); clear(0xFFABCDEF); m(0x8C0, W << 16); for (u32 y = 0; y < H; y++) for (u32 x = 0; x < W; x++) put(MAIN, a, x, y, 7); was = statistics.direct; copy(LOCAL, B, MAIN, a, 700, 300); label(); need("a picture for the game goes there directly", !can || statistics.direct - was >= 700 * 300 * 4); u32 n = 0; for (u32 y = 0; y < H; y++) for (u32 x = 0; x < W; x++) n += at(MAIN, a, x, y) != (x < 700 && y < 300 ? x < 640 ? 0xFFABCDEF : 0xFF0A0B0C : 7); same("nothing beside it is touched", n); }
    { u32 a = 0x7C00000, b = 0x3000000; auto narrow = [&](Space sp, u32 o) { target(sp, o); m(0x208, 3 | 1 << 8 | 1 << 5); }; auto move = [&](Space x, u32 from, Space y, u32 to) { m(0x2184, x ? 0xFEED0001 : 0xFEED0000); m(0x2188, y ? 0xFEED0001 : 0xFEED0000); m(0x230C, from); m(0x2310, to); m(0x2314, P); m(0x2318, P); m(0x231C, 1278); m(0x2320, H); m(0x2324, 0x101); m(0x2328, 0); };
        narrow(LOCAL, b); clear(0xFF000000); flip(); narrow(MAIN, a); clear(0xFFFF8040); label(); narrow(MAIN, a); clear(0xFF2060E0); move(MAIN, a, LOCAL, b); move(LOCAL, b, MAIN, RESULT); label(); u32 n = 0; u16 v; memcpy(&v, host(MAIN, a), 2); for (u32 y = 0; y < H; y++) for (u32 x = 0; x < 639; x++) { u16 w; memcpy(&w, host(MAIN, RESULT + y * P + x * 2), 2); n += w != v; } need("16 bits, rows of an odd width, drawn just now", !n && v, n); }
    // memory that goes back to Windows and comes again at the same address has other pages
    if (can) {
        u32 a = 0x9000000; target(LOCAL, A); clear(0xFF000000); flip(); paint(MAIN, a, 7); copy(MAIN, a, LOCAL, A); label(); u8* p = mem.base[1] + a; VirtualFree(p, 0x400000, MEM_DECOMMIT); VirtualAlloc(p, 0x400000, MEM_COMMIT, PAGE_READWRITE); memory_given_back++; paint(MAIN, a, 9); m(0x68, 1); chip_waited(s);
        was = statistics.imports_dropped; need("pieces are imported anew after memory was given back", was >= 1); copy(MAIN, a, LOCAL, A); label(); copy(LOCAL, A, MAIN, RESULT); label(); same("the new pages are read", differ(MAIN, RESULT, 9));
        copy(LOCAL, A, MAIN, a); label(); VirtualFree(p, 0x400000, MEM_DECOMMIT); VirtualAlloc(p, 0x400000, MEM_COMMIT, PAGE_READWRITE); said.clear(); copy(LOCAL, A, MAIN, a); label(); same("nobody said so: the picture arrives all the same", differ(MAIN, a, 9)); need("and the log says it", said.find("did not arrive") != said.npos);
        need("from then on by the processor", direct(mem, MAIN, 0x100000, 64).buffer == VK_NULL_HANDLE); paint(MAIN, a, 11); copy(MAIN, a, LOCAL, A); label(); paint(MAIN, a, 12); copy(LOCAL, A, MAIN, RESULT); label(); same("which gives the same", differ(MAIN, RESULT, 11));
    }
    chip_stop(); device_stop(); chip_start(s, set); if (!device.device) return 2;
    if (can) {                                                        // pieces that do not follow each other in the host's memory
        mem.torn = true; Direct d = direct(mem, MAIN, 0x11080000, 0x1000), e = direct(mem, MAIN, 0x11180000, 0x1000); need("torn memory: each piece for itself", d.buffer && e.buffer && !direct(mem, MAIN, 0x110FF000, 0x2000).buffer); target(LOCAL, A); clear(0xFF000001); flip(); paint(MAIN, 0x11000100, 13, W, 200); copy(MAIN, 0x11000100, LOCAL, A, W, 200); label(); copy(LOCAL, A, MAIN, RESULT, W, 200); label(); same("a picture in one torn piece", differ(MAIN, RESULT, 13, W, 200));
        paint(MAIN, 0x11300000, 14); copy(MAIN, 0x11300000, LOCAL, A); label(); copy(LOCAL, A, MAIN, RESULT); label(); same("a picture over torn pieces", differ(MAIN, RESULT, 14));  mem.torn = false; mem.twice = true; Direct t = direct(mem, MAIN, 0x12001000, 0x1000); need("larger pieces that lie elsewhere are not taken", t.buffer && t.at < 0x1000); mem.twice = false;
    }
    // is a piece of graphics memory still the same?
    chip_stop(); device_stop(); chip_start(s, set); if (!device.device) return 2; target(LOCAL, B); clear(1); flip();
    for (u32 a : { 0x0u, 0x6400000u, 0xF8F0000u }) {
        mem.base[0][a + 100] ^= 1; still(a, 256, memory_clock()); u64 t = memory_clock(); need("left alone", still(a, 256, t)); flip(); need("left alone over a flip", still(a, 256, t)); mem.base[0][a + 100] ^= 1; need("nobody has looked yet", still(a, 256, t)); memory_doubt(); need("written, and there was doubt", !still(a, 256, t)); t = memory_clock(); mem.base[0][a + 101] ^= 1; flip(); need("written before a flip", !still(a, 256, t));
        t = memory_clock(); mem.base[0][a + 102] ^= 1; m(0x68, 1); chip_waited(s); need("written while the chip waited", !still(a, 256, t)); t = memory_clock(); cpu_will_change(LOCAL, a, 4); mem.base[0][a] ^= 1; changed_by_cpu(LOCAL, a, 4); need("written by the queue", !still(a, 256, t)); t = memory_clock(); mem.base[0][(a + 0x3000000) % 0xF000000] ^= 1; flip(); need("written somewhere else", still(a, 256, t));
    }
    { u32 a = 0x2000000; still(a, 64, memory_clock()); u64 t = memory_clock(); mem.base[0][a + 5] ^= 1; memory_doubt(); need("a page that a picture looks after too", !still(a, 64, t)); u64 n = statistics.looks; still(a, 64, t); still(a, 64, t); need("one look for all that asks after it", statistics.looks == n);
      still_forget(); t = memory_clock(); mem.base[0][a + 6] ^= 1; need("forgotten and written: asked anew", !still(a, 64, t)); still(a, 64, memory_clock()); t = memory_clock(); mem.base[0][a + 7] ^= 1; memory_doubt(); need("and looked after again", !still(a, 64, t)); }
    { u32 a = 0x7000000; u64 t = memory_clock(); mem.base[0][a] ^= 1; need("written before anybody took an interest", !still(a, 64, t)); }
    printf("%d cases, %d wrong, %u validation messages\n", cases, failed, validation_messages); if (validation_messages) failed++; chip_stop(); device_stop(); return failed;
}
