#include "png_read.h"
#include "programs.h"
#include <algorithm>
#include <cstring>
namespace tmx {
static uint32_t be(const uint8_t* p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
bool png_read(const uint8_t* d, size_t size, Png& out) {
    out = {}; if (size < 45 || memcmp(d, "\x89PNG\r\n\x1A\n", 8)) return false; uint32_t w = 0, h = 0, kind = 0, colours = 0; uint8_t table[256 * 4]; memset(table, 255, sizeof table); std::vector<uint8_t> packed;
    for (size_t at = 8; at + 12 <= size;) {
        const uint32_t n = be(d + at); const uint8_t *name = d + at + 4, *b = name + 4; if (n > size - at - 12) return false;
        if (!memcmp(name, "IHDR", 4)) { if (n != 13 || w) return false; w = be(b); h = be(b + 4); kind = b[9]; if (!w || !h || w > 4096 || h > 4096 || b[8] != 8 || b[10] || b[11] || b[12]) return false; }
        else if (!memcmp(name, "PLTE", 4)) { if (n > 768 || n % 3) return false; colours = n / 3; for (uint32_t i = 0; i < colours; i++) memcpy(table + i * 4, b + i * 3, 3); }
        else if (!memcmp(name, "tRNS", 4)) { if (kind == 3) for (uint32_t i = 0; i < std::min(n, 256u); i++) table[i * 4 + 3] = b[i]; }
        else if (!memcmp(name, "IDAT", 4)) packed.insert(packed.end(), b, b + n); else if (!memcmp(name, "IEND", 4)) break;
        at += n + 12; }
    const uint32_t s = kind == 6 ? 4 : kind == 2 ? 3 : kind == 4 ? 2 : kind == 0 || (kind == 3 && colours) ? 1 : 0; if (!w || !s) return false; const size_t line = (size_t)w * s; std::vector<uint8_t> v((line + 1) * h); if (!rt::gpu::inflate(packed.data(), packed.size(), v.data(), v.size())) return false;
    out.px.resize((size_t)w * h); std::vector<uint8_t> none(line); const uint8_t* up = none.data();
    for (uint32_t y = 0; y < h; y++) {                                // each line was written as the difference to what is beside or above
        uint8_t* p = &v[y * (line + 1)]; const uint8_t how = *p++; if (how > 4) { out = {}; return false; }
        for (size_t x = 0; x < line; x++) { const int a = x >= s ? p[x - s] : 0, b = up[x], c = x >= s ? up[x - s] : 0; int g = 0; if (how == 1) g = a; else if (how == 2) g = b; else if (how == 3) g = (a + b) / 2; else if (how == 4) { const int q = a + b - c, da = abs(q - a), db = abs(q - b), dc = abs(q - c); g = da <= db && da <= dc ? a : db <= dc ? b : c; } p[x] = (uint8_t)(p[x] + g); } up = p;
        for (uint32_t x = 0; x < w; x++) { const uint8_t* q = p + (size_t)x * s; uint32_t r, g, b, a = 255; if (kind == 3) { const uint8_t* t = table + *q * 4; r = t[0], g = t[1], b = t[2], a = t[3]; } else if (s < 3) { r = g = b = q[0]; if (s == 2) a = q[1]; } else { r = q[0], g = q[1], b = q[2]; if (s == 4) a = q[3]; } out.px[(size_t)y * w + x] = a << 24 | r << 16 | g << 8 | b; } }
    out.width = w; out.height = h; return true;
}
Png png_scaled(const Png& p, uint32_t w, uint32_t h) {
    Png o; if (!p.width || !w || !h) return o; o.width = w; o.height = h; o.px.resize((size_t)w * h); const float sx = (float)p.width / (float)w, sy = (float)p.height / (float)h;
    for (uint32_t y = 0; y < h; y++) for (uint32_t x = 0; x < w; x++) {
        const float x0 = (float)x * sx, x1 = x0 + std::max(sx, 1.0f), y0 = (float)y * sy, y1 = y0 + std::max(sy, 1.0f); float sum[4]{}, all = 0;
        for (uint32_t j = (uint32_t)y0; j < std::min((float)p.height, y1); j++) for (uint32_t i = (uint32_t)x0; i < std::min((float)p.width, x1); i++) {
            const float k = (std::min(x1, (float)i + 1) - std::max(x0, (float)i)) * (std::min(y1, (float)j + 1) - std::max(y0, (float)j)); const uint32_t c = p.px[(size_t)j * p.width + i]; const float a = (float)(c >> 24) * k; all += k; sum[3] += a; for (int b = 0; b < 3; b++) sum[b] += (float)(c >> 8 * b & 255) * a / 255; }
        uint32_t r = 0; for (int b = 0; b < 4; b++) r |= std::min(255u, (uint32_t)(sum[b] / std::max(all, 1e-6f) + 0.5f)) << 8 * b; o.px[(size_t)y * w + x] = r; }
    return o;
}
}
