// What Sony's font libraries (libfont, libfontFT, libfreetype) import and no other part has, and the first step of the graphics library's start.
// All 17 cellFont functions are Sony's own code; they draw on the calling thread, never on an SPU.
#include "rt.h"
#include <algorithm>

namespace tmx::rt {
LIB(_sys_memchr) { u32 at = A(0), n = A(2); if (!at) return 0; void* p = memchr(m + at, (u8)A(1), n); return p ? (u32)((u8*)p - m) : 0; }
LIB(_sys_strrchr) { char* p = strrchr(text(m, A(0)), (char)A(1)); return p ? (u32)((u8*)p - m) : 0; }
// Kinds of a character: 1 upper case, 2 lower case, 4 digit, 8 white space, 0x10 punctuation, 0x20 control, 0x40 letter of a hexadecimal number, 0x80 the space itself
LIB(__sys_look_ctype_table) {
    s32 k = (s32)A(0); if (k < 0 || k > 127) return 0; auto in = [&](char a, char b) { return k >= a && k <= b; }; u64 r = 0;
    if (in('A', 'Z')) r |= 1; if (in('a', 'z')) r |= 2; if (in('0', '9')) r |= 4; if (in(9, 13) || k == ' ') r |= 8; if (in('A', 'F') || in('a', 'f')) r |= 0x40; if (k == ' ') r |= 0x80; if (k < 32 || k == 127) r |= 0x20; return r ? r : 0x10;
}
// (first, count, size, compare): sorts numbers of the elements, whose bytes lie still in a copy while the library compares them
LIB(_sys_qsort) {
    u32 base = A(0), n = A(1), size = A(2), compare = A(3); if (n < 2 || !size) return 0; if ((u64)n * size > 0x10000000) stop("_sys_qsort of %u elements of %u bytes", n, size); u32 copy = library_memory.take(n * size, 16); if (!copy) stop("no memory to sort %u elements", n); memcpy(m + copy, m + base, n * size);
    std::vector<u32> order(n); for (u32 i = 0; i < n; i++) order[i] = copy + i * size; std::stable_sort(order.begin(), order.end(), [&](u32 a, u32 b) { return (s32)guest_call(c, compare, { a, b }) < 0; });
    for (u32 i = 0; i < n; i++) memcpy(m + base + i * size, m + order[i], size); library_memory.give(copy); return 0;
}
// (address of the pointer to the current context). In Sony's library this is the first step of _cellGcmInitBody: it clears the library's own state and notes the address, and does nothing once the library
// has started. Here _cellGcmInitBody does all of that itself, so nothing is left to do before it or behind it.
LIB(_cellGcmFunc15) { return OK; }

// Sony's job queue library asks whether it runs inside a fiber (cellFiber); the game has none
LIB(cellFiberPpuSelf) { return 0; }
}
