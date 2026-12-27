// cellL10n: the four conversions that games have used. Lengths are in units of their side (bytes or 16-bit characters); a zero is a character like any other.
//   (source, length*, destination, length*): when it fails, the lengths are what is left of the source and what was written; when it succeeds, the source's stays.
// The game converts seven names in a row without setting the lengths again, so that last point matters. Destination 0 only counts.
#include "rt.h"
namespace tmx::rt {
enum : u64 { CONVERTED, SOURCE_ILLEGAL, DESTINATION_FULL };           // ConversionOK, SRCIllegal, DSTExhausted
static bool surrogate(u32 x) { return (x & 0xF800) == 0xD800; }       // half of a character that 16 bits cannot hold
static u32 from_utf8(const u8* p, u32 left, u32& x) {                 // bytes used, 0 = not UTF-8 or not a 16-bit character
    u32 a = p[0], n = a < 0x80 ? 1 : a >= 0xC2 && a < 0xE0 ? 2 : (a & 0xF0) == 0xE0 ? 3 : 0; if (!n || n > left) return 0;
    x = n == 1 ? a : a & (0xFF >> (n + 1)); for (u32 i = 1; i < n; i++) { if ((p[i] & 0xC0) != 0x80) return 0; x = x << 6 | (p[i] & 0x3F); }
    return n == 3 && (x < 0x800 || surrogate(x)) ? 0 : n;
}
static u32 to_utf8(u32 x, u8* o) {
    if (surrogate(x)) return 0; if (x < 0x80) { o[0] = (u8)x; return 1; } if (x < 0x800) { o[0] = (u8)(0xC0 | x >> 6); o[1] = (u8)(0x80 | (x & 0x3F)); return 2; }
    o[0] = (u8)(0xE0 | x >> 12); o[1] = (u8)(0x80 | (x >> 6 & 0x3F)); o[2] = (u8)(0x80 | (x & 0x3F)); return 3;
}
static u64 finish(u8* m, u64 result, u32 left_at, u32 left, u32 made_at, u32 made) { if (result) st32(m + left_at, left); st32(m + made_at, made); return result; }
LIB(UTF8stoUCS2s) {
    u32 from = A(0), size = (u32)ld32(m + A(1)), to = A(2), room = (u32)ld32(m + A(3)), i = 0, n = 0; u64 r = CONVERTED;
    while (i < size) { u32 x, k = from_utf8(m + from + i, size - i, x); if (!k) { r = SOURCE_ILLEGAL; break; } if (to) { if (n == room) { r = DESTINATION_FULL; break; } st16(m + to + 2 * n, x); } i += k; n++; }
    return finish(m, r, A(1), size - i, A(3), n);
}
LIB(UCS2stoUTF8s) {
    u32 from = A(0), size = (u32)ld32(m + A(1)), to = A(2), room = (u32)ld32(m + A(3)), i = 0, n = 0; u64 r = CONVERTED; u8 b[3];
    while (i < size) { u32 k = to_utf8((u32)ld16(m + from + 2 * i), b); if (!k) { r = SOURCE_ILLEGAL; break; } if (to) { if (k > room - n) { r = DESTINATION_FULL; break; } memcpy(m + to + n, b, k); } i++; n += k; }
    return finish(m, r, A(1), size - i, A(3), n);
}
// The same with UTF-16: a character above FFFF is two units there and four bytes in UTF-8. It is taken whole or not at all
LIB(UTF8stoUTF16s) {
    u32 from = A(0), size = (u32)ld32(m + A(1)), to = A(2), room = (u32)ld32(m + A(3)), i = 0, n = 0; u64 r = CONVERTED;
    while (i < size) {
        const u8* p = m + from + i; u32 x = 0, k = 0; const bool pair = p[0] >= 0xF0 && p[0] < 0xF5;
        if (!pair) k = from_utf8(p, size - i, x); else if (size - i >= 4 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80 && (p[3] & 0xC0) == 0x80) { x = (p[0] & 7) << 18 | (p[1] & 0x3F) << 12 | (p[2] & 0x3F) << 6 | (p[3] & 0x3F); k = x >= 0x10000 && x < 0x110000 ? 4 : 0; }
        if (!k) { r = SOURCE_ILLEGAL; break; } const u32 units = pair ? 2 : 1;
        if (to) { if (units > room - n) { r = DESTINATION_FULL; break; } if (pair) { st16(m + to + 2 * n, 0xD800 | (x - 0x10000) >> 10); st16(m + to + 2 * n + 2, 0xDC00 | (x & 0x3FF)); } else st16(m + to + 2 * n, x); }
        i += k; n += units;
    }
    return finish(m, r, A(1), size - i, A(3), n);
}
LIB(UTF16stoUTF8s) {
    u32 from = A(0), size = (u32)ld32(m + A(1)), to = A(2), room = (u32)ld32(m + A(3)), i = 0, n = 0; u64 r = CONVERTED; u8 b[4];
    while (i < size) {
        u32 x = (u32)ld16(m + from + 2 * i), units = 1, k;
        if ((x & 0xFC00) == 0xD800 && size - i >= 2 && (ld16(m + from + 2 * i + 2) & 0xFC00) == 0xDC00) { x = 0x10000 + ((x & 0x3FF) << 10 | (u32)(ld16(m + from + 2 * i + 2) & 0x3FF)); units = 2; b[0] = (u8)(0xF0 | x >> 18); b[1] = (u8)(0x80 | (x >> 12 & 0x3F)); b[2] = (u8)(0x80 | (x >> 6 & 0x3F)); b[3] = (u8)(0x80 | (x & 0x3F)); k = 4; }
        else k = to_utf8(x, b);
        if (!k) { r = SOURCE_ILLEGAL; break; } if (to) { if (k > room - n) { r = DESTINATION_FULL; break; } memcpy(m + to + n, b, k); } i += units; n += k;
    }
    return finish(m, r, A(1), size - i, A(3), n);
}
}
