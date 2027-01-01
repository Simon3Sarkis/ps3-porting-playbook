// Textures, samplers, vertex and index data out of the console's memory. Plain functions: nothing here calls Vulkan, nothing keeps state between calls (only buffers to work in).
// Facts about the chip: names of the formats (gcm: the first name is the highest bits), nouveau's nv30 driver, RPCS3's description of the layouts, and what the game's own frames show.
#include "gpu.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <immintrin.h>
namespace tmx::rt::gpu {
// ---- memory
static const u8* source(Memory& m, Space s, u32 offset, u32 bytes, std::vector<u8>& room) {   // where the bytes are, or a copy when they are not in one piece; what is not mapped is zero
    if (const u8* p = m.at(s, offset, bytes)) return p; if (room.size() < bytes) room.resize(bytes);
    for (u32 i = 0; i < bytes;) { u32 n = std::min(bytes - i, 0x10000 - ((offset + i) & 0xFFFF)); if (!m.read(s, offset + i, room.data() + i, n)) memset(room.data() + i, 0, n); i += n; }   // memory is mapped by the megabyte, so each of these is there or not
    return room.data();
}
u64 content_hash(Memory& m, Space s, u32 offset, u32 bytes) {
    static const u64 start[16] = { 0x9E3779B97F4A7C15, 0xC2B2AE3D27D4EB4F, 0x165667B19E3779F9, 0xD6E8FEB86659FD93, 0xA0761D6478BD642F, 0xE7037ED1A0B428DB, 0x8EBC6AF09C88C6E3, 0x589965CC75374CC3, 0x1D8E4E27C47D124F, 0xEB44ACCAB455D165, 0x2127599BF4325C37, 0x880355F21E6D1965, 0xFF51AFD7ED558CCD, 0xC4CEB9FE1A85EC53, 0xBF58476D1CE4E5B9, 0x94D049BB133111EB };
    __m256i sum[4], key[4], step = _mm256_set1_epi64x((long long)0x9FB21C651E98DF25); for (int i = 0; i < 4; i++) { key[i] = _mm256_loadu_si256((const __m256i*)start + i); sum[i] = _mm256_shuffle_epi32(key[i], 0x4E); }
    auto block = [&](const u8* p) {                                   // 128 bytes. The key moves on, so the same bytes at another place count differently
        for (int i = 0; i < 4; i++) { __m256i d = _mm256_loadu_si256((const __m256i*)p + i), k = _mm256_xor_si256(d, key[i]); sum[i] = _mm256_add_epi64(_mm256_add_epi64(sum[i], _mm256_shuffle_epi32(d, 0x4E)), _mm256_mul_epu32(k, _mm256_srli_epi64(k, 32))); key[i] = _mm256_add_epi64(key[i], step); }
    };
    auto stir = [&] { for (auto& x : sum) x = _mm256_mullo_epi32(_mm256_xor_si256(_mm256_xor_si256(x, _mm256_srli_epi64(x, 47)), step), _mm256_set1_epi32((int)0x9E3779B1)); };
    const u8* p = m.at(s, offset, bytes); alignas(32) u8 rest[128];
    if (p) { u32 n = bytes / 128; for (u32 i = 0; i < n; i++, p += 128) { block(p); if ((i & 63) == 63) stir(); } if (bytes & 127) { memset(rest, 0, 128); memcpy(rest, p, bytes & 127); block(rest); } }
    else { static thread_local std::vector<u8> room; for (u32 i = 0, k = 0; i < bytes;) { u32 n = std::min(bytes - i, 0x10000u); const u8* q = source(m, s, offset + i, n, room); for (u32 j = 0; j < n; j += 128, k++) { if (n - j >= 128) block(q + j); else { memset(rest, 0, 128); memcpy(rest, q + j, n - j); block(rest); continue; } if ((k & 63) == 63) stir(); } i += n; } }
    alignas(32) u64 x[16]; for (int i = 0; i < 4; i++) _mm256_store_si256((__m256i*)x + i, sum[i]); u64 h = bytes * 0x9E3779B97F4A7C15ull; for (u64 v : x) { h = (h ^ v) * 0xFF51AFD7ED558CCDull; h ^= h >> 32; } return h;
}

// ---- formats
enum Convert : u8 { COPY8, SWAP16, SWAP32, HALVES4, BC, PAIRS_BR, PAIRS_RB, R6G5B5, R5G5B5A1, Z24, Z24F, Z16F };
constexpr u8 R = VK_COMPONENT_SWIZZLE_R, G = VK_COMPONENT_SWIZZLE_G, B = VK_COMPONENT_SWIZZLE_B, A = VK_COMPONENT_SWIZZLE_A, ONE = VK_COMPONENT_SWIZZLE_ONE;
struct Format {
    u8 bytes, block, out; Convert convert; u8 from[4];                // bytes of a texel (or of a 4x4 block) in memory; bytes of it decoded; where the chip's A, R, G, B are in the Vulkan format
    VkFormat plain, srgb = VK_FORMAT_UNDEFINED, snorm = VK_FORMAT_UNDEFINED;   // srgb, snorm: 0 = there is none
    bool halves = false, floats = false, depth = false; bool morton() const { return block == 1 && convert != PAIRS_BR && convert != PAIRS_RB; }               // halves: 16 bit components with their own rules for the remap register. floats: cannot be remapped
};
static const Format* format_of(u32 f) {
    static const auto table = [] {
        std::array<Format, 32> t{}; auto set = [&](u32 f, Format x) { t[f - 0x80] = x; }; constexpr VkFormat no = VK_FORMAT_UNDEFINED, z = VK_FORMAT_D32_SFLOAT, bgra = VK_FORMAT_B8G8R8A8_UNORM, bgra_s = VK_FORMAT_B8G8R8A8_SRGB, bgra_n = VK_FORMAT_B8G8R8A8_SNORM;
        set(0x81, { 1, 1, 1, COPY8, { ONE, R, R, R }, VK_FORMAT_R8_UNORM, no, VK_FORMAT_R8_SNORM });
        set(0x82, { 2, 1, 2, SWAP16, { A, R, G, B }, VK_FORMAT_A1R5G5B5_UNORM_PACK16 }); set(0x9D, { 2, 1, 2, SWAP16, { ONE, R, G, B }, VK_FORMAT_A1R5G5B5_UNORM_PACK16 }); set(0x97, { 2, 1, 2, R5G5B5A1, { A, R, G, B }, VK_FORMAT_A1R5G5B5_UNORM_PACK16 });
        set(0x83, { 2, 1, 2, SWAP16, { B, G, R, A }, VK_FORMAT_B4G4R4A4_UNORM_PACK16 });                                                // the only order every Vulkan driver has: its B is the highest bits
        set(0x84, { 2, 1, 2, SWAP16, { ONE, R, G, B }, VK_FORMAT_R5G6B5_UNORM_PACK16 }); set(0x8F, { 2, 1, 4, R6G5B5, { ONE, R, G, B }, bgra, bgra_s });
        set(0x85, { 4, 1, 4, SWAP32, { A, R, G, B }, bgra, bgra_s, bgra_n }); set(0x9E, { 4, 1, 4, SWAP32, { ONE, R, G, B }, bgra, bgra_s, bgra_n });
        set(0x86, { 8, 4, 8, BC, { A, R, G, B }, VK_FORMAT_BC1_RGBA_UNORM_BLOCK, VK_FORMAT_BC1_RGBA_SRGB_BLOCK }); set(0x87, { 16, 4, 16, BC, { A, R, G, B }, VK_FORMAT_BC2_UNORM_BLOCK, VK_FORMAT_BC2_SRGB_BLOCK }); set(0x88, { 16, 4, 16, BC, { A, R, G, B }, VK_FORMAT_BC3_UNORM_BLOCK, VK_FORMAT_BC3_SRGB_BLOCK });
        set(0x8B, { 2, 1, 2, SWAP16, { G, R, G, R }, VK_FORMAT_R8G8_UNORM, no, VK_FORMAT_R8G8_SNORM });                                 // B is the low byte
        set(0x8D, { 2, 1, 4, PAIRS_BR, { A, R, G, B }, bgra, bgra_s }); set(0x8E, { 2, 1, 4, PAIRS_RB, { A, R, G, B }, bgra, bgra_s });
        set(0x90, { 4, 1, 4, Z24, { R, R, R, R }, z, no, no, false, false, true }); set(0x91, { 4, 1, 4, Z24F, { R, R, R, R }, z, no, no, false, false, true });
        set(0x92, { 2, 1, 2, SWAP16, { R, R, R, R }, VK_FORMAT_D16_UNORM, no, no, false, false, true }); set(0x93, { 2, 1, 4, Z16F, { R, R, R, R }, z, no, no, false, false, true });
        set(0x94, { 2, 1, 2, SWAP16, { R, ONE, R, ONE }, VK_FORMAT_R16_UNORM, no, VK_FORMAT_R16_SNORM, true });
        set(0x95, { 4, 1, 4, SWAP32, { R, G, R, G }, VK_FORMAT_R16G16_UNORM, no, VK_FORMAT_R16G16_SNORM, true });                       // red is the high half, the first in memory: a game reads its depth like that, red the upper 16 bits and green the lower 8 with the stencil
        set(0x98, { 2, 1, 2, SWAP16, { R, G, R, G }, VK_FORMAT_R8G8_UNORM, no, VK_FORMAT_R8G8_SNORM, true }); set(0x99, { 2, 1, 2, SWAP16, { R, G, R, G }, VK_FORMAT_R8G8_SNORM, no, VK_FORMAT_R8G8_SNORM, true });
        set(0x9A, { 8, 1, 8, HALVES4, { A, R, G, B }, VK_FORMAT_R16G16B16A16_SFLOAT, no, no, false, true }); set(0x9B, { 16, 1, 16, SWAP32, { A, R, G, B }, VK_FORMAT_R32G32B32A32_SFLOAT, no, no, false, true });
        set(0x9C, { 4, 1, 4, SWAP32, { R, R, R, R }, VK_FORMAT_R32_SFLOAT, no, no, false, true }); set(0x9F, { 4, 1, 4, SWAP32, { G, R, G, R }, VK_FORMAT_R16G16_SFLOAT, no, no, true, true });
        return t;
    }();
    return f < 0x80 || f > 0x9F || !table[f - 0x80].bytes ? nullptr : &table[f - 0x80];
}
constexpr u32 kBorder = 0x100, kSigned = 12;                          // extra bits of TextureInfo::chip_format, only for textures that need them: border texels in memory; bits 12..15: which of r, g, b, a are signed (when not all are)
static u32 texel_out(const TextureInfo& i, const Format& f) { switch (i.format) { case VK_FORMAT_R16G16B16A16_SFLOAT: case VK_FORMAT_R32G32_SFLOAT: return 8; case VK_FORMAT_B8G8R8A8_SRGB: return 4; default: return f.out; } }

struct Place { u32 level, face, width, height, depth, columns = 0, rows = 0; u64 at = 0, pitch = 0; u32 log_x = 0, log_y = 0, log_z = 0, skip = 0; };   // columns, rows: in texels or blocks, without borders. pitch: of linear textures and blocks. skip: border texels before the first
template<class F> static u64 places(const TextureInfo& i, const Format& f, F&& each) {   // every level of every face as it lies in memory; returns the end of the last
    u64 at = 0, end = 0; bool border = i.chip_format & kBorder; auto log = [](u32 x) { return (u32)std::bit_width(x - 1); };
    for (u32 face = 0; face < i.faces; face++) {
        for (u32 l = 0; l < i.levels; l++) {
            Place p{ l, face, std::max(i.width >> l, 1u), std::max(i.height >> l, 1u), std::max(i.depth >> l, 1u) }; p.columns = (p.width + f.block - 1) / f.block; p.rows = (p.height + f.block - 1) / f.block; p.at = at; u64 row = (u64)p.columns * f.bytes; if (f.convert == PAIRS_BR || f.convert == PAIRS_RB) row = (row + 3) & ~3ull;
            if (i.linear || !f.morton()) { p.pitch = i.linear && i.pitch ? i.pitch : row; p.skip = border ? 1 : 0; u64 rows = (u64)(p.rows + 2 * p.skip) * p.depth, last = row + 2 * p.skip * f.bytes; end = std::max(end, at + p.pitch * (rows - 1) + last); at += p.pitch * rows; }
            else { p.skip = border ? 4 : 0; p.log_x = log(p.width + 2 * p.skip); p.log_y = log(p.height + 2 * p.skip); p.log_z = log(p.depth); at += (u64)f.bytes << (p.log_x + p.log_y + p.log_z); end = std::max(end, at); }
            each(p);
        }
        if (!i.linear) at = (at + 127) & ~127ull;                     // every face of a swizzled cube map starts at a multiple of 128
    }
    return end;
}
bool texture_info(const State& s, u32 unit, bool vertex, TextureInfo& o) {
    u32 at = vertex ? 0x900 + unit * 0x20 : 0x1A00 + unit * 0x20, word = s(at + 4), size = s(at + 0x18), where = word & 3, kind = word >> 4 & 15, high = word >> 8 & 0xFF, third = vertex ? s(at + 0x10) : s(0x1840 + unit * 4), address = s(at + 8), filter = s(at + 0x14); o = {};
    const Format* f = format_of(high & 0x9F); if (!(s(at + 0xC) >> 31) || !f || (where != 1 && where != 2) || kind < 1 || kind > 3) return false;
    o.space = where == 2 ? MAIN : LOCAL; o.offset = s(at) & 0x7FFFFFFF; o.width = size >> 16; o.height = kind == 1 ? 1 : size & 0xFFFF; o.depth = kind == 3 ? std::max(third >> 20, 1u) : 1; o.linear = high & 0x20; o.unnormalised = high & 0x40; o.chip_format = high & 0x9F; o.pitch = o.linear ? third & 0xFFFFF : 0;
    o.cube = kind == 2 && (word & 4); o.faces = o.cube ? 6 : 1; if (!o.width || !o.height || o.width > 8192 || o.height > 8192 || (o.cube && o.width != o.height)) return false;
    o.levels = std::clamp(word >> 16, 1u, (u32)std::bit_width(std::max({ o.width, o.height, o.depth }))); if (!vertex && !(word & 8) && f->morton() && kind != 1) o.chip_format |= kBorder;
    o.type = kind == 1 ? VK_IMAGE_TYPE_1D : kind == 2 ? VK_IMAGE_TYPE_2D : VK_IMAGE_TYPE_3D; o.view = kind == 1 ? VK_IMAGE_VIEW_TYPE_1D : kind == 3 ? VK_IMAGE_VIEW_TYPE_3D : o.cube ? VK_IMAGE_VIEW_TYPE_CUBE : VK_IMAGE_VIEW_TYPE_2D;
    // The remap register: its low byte says where A, R, G and B come from (0..3 = A, R, G, B), the next one whether they are 0, 1 or that. Formats of two halves have only two sources, which bit 16 gives out as X Y X Y or X X X Y.
    u32 remap = vertex ? 0xAAE4 : s(at + 0x10), low = remap & 0xFF, mode = remap >> 8 & 0xFF; bool xxxy = remap >> 16;
    if (f->halves) { if (f->floats || low == 0xE4) low = xxxy ? 0x56 : 0x66; else if (low == 0x4E) low = xxxy ? 0xA9 : 0x99; else if (low == 0xEE) low = 0xAA; else if (low == 0x44) low = 0x55; } else if (f->floats) low = 0xE4;
    u8 to[4]; for (u32 k = 0; k < 4; k++) { u32 m = mode >> k * 2 & 3; to[k] = m == 0 ? (u8)VK_COMPONENT_SWIZZLE_ZERO : m == 1 ? ONE : f->from[low >> k * 2 & 3]; }
    o.swizzle = { { (VkComponentSwizzle)to[1], (VkComponentSwizzle)to[2], (VkComponentSwizzle)to[3], (VkComponentSwizzle)to[0] } };
    // Signs (A, R, G, B before the remapping), then gamma (R, G, B, A after it), then "biased" (2x - 1). Vulkan's formats do it where they can; `kind` says what is left for the shader.
    o.format = f->plain; u32 is_signed = vertex ? 0 : filter >> 28, gamma = vertex ? 0 : address >> 20 & 15;
    if (is_signed && f->snorm) {
        u32 used = 0, minus = 0; for (u32 k = 0; k < 4; k++) if (f->from[k] >= R && f->from[k] <= A) { u32 bit = 1u << (f->from[k] - R); used |= bit; if (is_signed >> k & 1) minus |= bit; }
        if (minus == used) o.format = f->snorm; else if (minus && f->snorm != f->plain) { o.format = f->bytes == 4 && f->halves ? VK_FORMAT_R32G32_SFLOAT : VK_FORMAT_R16G16B16A16_SFLOAT; o.chip_format |= minus << kSigned; }
    } else if (f->plain == f->snorm) {}                                // a format that is always signed has no gamma
    else if (gamma & 7 && !f->depth && !f->floats) {
        bool rgb = (gamma & 7) == 7 && to[0] != R && to[0] != G && to[0] != B; for (u32 k = 1; k < 4; k++) rgb &= to[k] != A;      // Vulkan converts r, g and b of the memory, not of the result
        if (f->convert == COPY8 && (gamma & 7) == 7) { o.format = VK_FORMAT_B8G8R8A8_SRGB; if (to[0] == R) { o.swizzle.a = VK_COMPONENT_SWIZZLE_A; } }       // few drivers have R8_SRGB: stored four times, the last one without gamma
        else if (f->srgb && rgb) o.format = f->srgb; else o.kind.gamma = true;
    } else if (!vertex && (address >> 12 & 15) == 1 && !f->depth && !f->floats) o.kind.is_signed = true;
    o.kind.type = o.view; o.kind.compare = f->depth && !vertex && address >> 28 && kind != 3;
    u64 end = places(o, *f, [](const Place&) {}); if (end > 0x10000000) return false; o.bytes = (u32)end; return true;                                      // more than the chip's memory: nonsense
}

// ---- texels
static void swap_words(const u8* p, u8* q, size_t n, __m256i order) {   // n bytes, a multiple of 2 or 4
    size_t i = 0; for (; i + 32 <= n; i += 32) _mm256_storeu_si256((__m256i*)(q + i), _mm256_shuffle_epi8(_mm256_loadu_si256((const __m256i*)(p + i)), order));
    if (i < n) { alignas(32) u8 t[32] = {}; memcpy(t, p + i, n - i); _mm256_store_si256((__m256i*)t, _mm256_shuffle_epi8(_mm256_load_si256((const __m256i*)t), order)); memcpy(q + i, t, n - i); }
}
static __m256i order16() { return _mm256_broadcastsi128_si256(_mm_setr_epi8(1, 0, 3, 2, 5, 4, 7, 6, 9, 8, 11, 10, 13, 12, 15, 14)); } static __m256i order32() { return _mm256_broadcastsi128_si256(_mm_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12)); }
static u32 be16(const u8* p) { return (u32)p[0] << 8 | p[1]; } static u32 be32(const u8* p) { u32 x; memcpy(&x, p, 4); return _byteswap_ulong(x); } static u32 wide(u32 x, u32 most) { return (x * 510 + most) / (2 * most); }   // 5 or 6 bits to 8, to the nearest
static void convert_row(Convert c, const u8* p, u8* q, u32 n, u32 bytes) {   // n texels or blocks, `bytes` each in memory
    auto put = [&](u32 i, u32 x) { memcpy(q + i * 4, &x, 4); };
    switch (c) {
    case COPY8: case BC: memcpy(q, p, (size_t)n * bytes); break;
    case SWAP16: case HALVES4: swap_words(p, q, (size_t)n * bytes, order16()); break;
    case SWAP32: swap_words(p, q, (size_t)n * bytes, order32()); break;
    case R5G5B5A1: for (u32 i = 0; i < n; i++) { u32 x = be16(p + i * 2); u16 y = (u16)(x >> 1 | x << 15); memcpy(q + i * 2, &y, 2); } break;
    case R6G5B5: for (u32 i = 0; i < n; i++) { u32 x = be16(p + i * 2); put(i, 0xFF000000 | wide(x >> 10, 63) << 16 | wide(x >> 5 & 31, 31) << 8 | wide(x & 31, 31)); } break;
    case PAIRS_BR: case PAIRS_RB: for (u32 i = 0; i < n; i++) { const u8* t = p + (i & ~1u) * 2; u32 k = c == PAIRS_BR ? 0 : 1, r = t[1 - k + (i & 1) * 2]; put(i, 0xFF000000 | r << 16 | (u32)t[2 + k] << 8 | t[k]); } break;   // B R G R or R B R G: two texels share blue and green
    case Z24: for (u32 i = 0; i < n; i++) { float z = (float)((be32(p + i * 4) >> 8) / 16777215.0); memcpy(q + i * 4, &z, 4); } break;
    case Z24F: for (u32 i = 0; i < n; i++) put(i, be32(p + i * 4) >> 8 << 7); break;                                                    // 8 bits of exponent, 16 of mantissa, no sign
    case Z16F: for (u32 i = 0; i < n; i++) { u32 x = be16(p + i * 2), e = x >> 12, m = x & 0xFFF; float z = e ? std::bit_cast<float>((e + 120) << 23 | m << 11) : (float)m / 262144.0f; memcpy(q + i * 4, &z, 4); } break;   // 4 bits of exponent, 12 of mantissa
    }
}
static u16 half(float x) { return (u16)_mm_extract_epi16(_mm_cvtps_ph(_mm_set_ss(x), 0), 0); }
static void mixed_row(const u8* p, u8* q, u32 n, u32 bytes, bool wide_parts, bool bgra, u32 minus) {   // some components signed: into floats, r, g, b, a in this order. p: already in the host's order
    if (wide_parts && bytes == 4) { for (u32 i = 0; i < n * 2; i++) { u16 x; memcpy(&x, p + i * 2, 2); float v = minus >> (i & 1) & 1 ? std::max((int16_t)x / 32767.0f, -1.0f) : x / 65535.0f; memcpy(q + i * 4, &v, 4); } return; }
    for (u32 i = 0; i < n; i++) for (u32 k = 0; k < 4; k++) { u32 from = bgra && k < 3 ? 2 - k : k; float v = k == 3 ? 1.0f : 0.0f; if (from < bytes) { u8 x = p[i * bytes + from]; v = minus >> k & 1 ? std::max((int8_t)x / 127.0f, -1.0f) : x / 255.0f; } u16 h = half(v); memcpy(q + i * 8 + k * 2, &h, 2); }
}
static u32 spread(u32 x, u32 own, u32 one, u32 two, u32 shift) {      // the bits of a coordinate between those of the other two, as long as they have any. shift: how many of the others come first in a round (one, two in order)
    u32 r = 0, at = 0; for (u32 b = 0; b < 16; b++) { if (shift >= 1 && b < one) at++; if (shift >= 2 && b < two) at++; if (b < own) r |= (x >> b & 1) << at++; if (shift < 1 && b < one) at++; if (shift < 2 && b < two) at++; } return r;
}
template<class T> static void gather(const u8* p, const u32* x, u32 n, u8* q) { const T* f = (const T*)p; T* t = (T*)q; for (u32 i = 0; i < n; i++) t[i] = f[x[i]]; }
std::vector<u8> decode_texture(const State& s, const TextureInfo& i, std::vector<TextureLevel>& levels) {
    static thread_local std::vector<u8> room, row, plain; static thread_local std::vector<u32> across; levels.clear(); std::vector<u8> out; const Format* f = format_of(i.chip_format & 0xFF); if (!f) return out;
    u32 texel = texel_out(i, *f), minus = i.chip_format >> kSigned & 15; bool four = f->convert == COPY8 && i.format == VK_FORMAT_B8G8R8A8_SRGB; size_t total = 0;
    places(i, *f, [&](const Place& p) { levels.push_back({ p.level, p.face, p.width, p.height, p.depth, p.columns * texel, p.rows, total }); total = (total + (size_t)p.columns * texel * p.rows * p.depth + 15) & ~(size_t)15; });
    const u8* base = source(*s.memory, i.space, i.offset, i.bytes, room); out.resize(total); size_t number = 0;
    auto texels = [&](const u8* from, u8* to, u32 n) {
        if (minus) { if (plain.size() < (size_t)n * 4) plain.resize((size_t)n * 4); convert_row(f->convert, from, plain.data(), n, f->bytes); mixed_row(plain.data(), to, n, f->bytes, f->bytes == 4 ? f->halves : false, f->plain == VK_FORMAT_B8G8R8A8_UNORM, minus); }
        else if (four) for (u32 k = 0; k < n; k++) { u32 x = from[k] * 0x01010101u; memcpy(to + k * 4, &x, 4); } else convert_row(f->convert, from, to, n, f->bytes);
    };
    places(i, *f, [&](const Place& p) {
        const TextureLevel& l = levels[number++]; u8* to = out.data() + l.at; const u8* from = base + p.at;
        if (f->block > 1 && !i.linear && i.type == VK_IMAGE_TYPE_3D) {   // four slices share a 4x4x4 block, one after the other (the last block has what is left)
            for (u32 z = 0; z < p.depth; z++) { u32 group = z & ~3u, slices = std::min(p.depth - group, 4u); for (u32 y = 0; y < p.rows; y++) for (u32 x = 0; x < p.columns; x++, to += f->bytes) memcpy(to, from + ((size_t)group * p.rows * p.columns + ((size_t)y * p.columns + x) * slices + (z - group)) * f->bytes, f->bytes); }
        } else if (i.linear || !f->morton()) {
            for (u32 z = 0; z < p.depth; z++) for (u32 y = 0; y < p.rows; y++, to += l.row_bytes) texels(from + p.pitch * ((u64)z * (p.rows + 2 * p.skip) + y + p.skip) + p.skip * f->bytes, to, p.columns);
        } else {                                                      // Morton order in units of at most 4 bytes: bigger texels lie there as several beside each other
            u32 parts = std::max(f->bytes / 4, 1), unit = f->bytes / parts, log_x = p.log_x + (u32)std::countr_zero(parts), n = p.columns * parts; if (across.size() < n) across.resize(n); if (row.size() < (size_t)n * unit) row.resize((size_t)n * unit);
            for (u32 x = 0; x < n; x++) across[x] = spread(x + p.skip * parts, log_x, p.log_y, p.log_z, 0);
            for (u32 z = 0; z < p.depth; z++) for (u32 y = 0; y < p.rows; y++, to += l.row_bytes) {
                const u8* line = from + (size_t)(spread(y + p.skip, p.log_y, log_x, p.log_z, 1) + spread(z, p.log_z, log_x, p.log_y, 2)) * unit;
                if (unit == 1) gather<u8>(line, across.data(), n, row.data()); else if (unit == 2) gather<u16>(line, across.data(), n, row.data()); else gather<u32>(line, across.data(), n, row.data()); texels(row.data(), to, p.columns);
            }
        }
    });
    return out;
}

// ---- samplers
VkSamplerCreateInfo finer_slope(VkSamplerCreateInfo c, int n) { if (n > 1 && c.minFilter == VK_FILTER_LINEAR && c.magFilter == VK_FILTER_LINEAR && c.maxLod > 0.25f && !c.compareEnable && c.maxAnisotropy < (float)n) { c.maxAnisotropy = (float)n; c.anisotropyEnable = VK_TRUE; } return c; }
VkSamplerCreateInfo sampler_info(const State& s, u32 unit, bool vertex, const TextureInfo& i) {
    u32 at = vertex ? 0x900 + unit * 0x20 : 0x1A00 + unit * 0x20, address = s(at + 8), control = s(at + 0xC), filter = s(at + 0x14), border = s(at + 0x1C), smaller = filter >> 16 & 7; VkSamplerCreateInfo o{}; o.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    auto wrap = [](u32 x) { switch (x & 15) { case 2: return VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT; case 3: case 5: return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE; case 4: return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER; case 6: case 7: case 8: return VK_SAMPLER_ADDRESS_MODE_MIRROR_CLAMP_TO_EDGE; default: return VK_SAMPLER_ADDRESS_MODE_REPEAT; } };
    o.addressModeU = wrap(address); o.addressModeV = i.type == VK_IMAGE_TYPE_1D ? VK_SAMPLER_ADDRESS_MODE_REPEAT : wrap(address >> 8); o.addressModeW = vertex || i.type != VK_IMAGE_TYPE_3D ? VK_SAMPLER_ADDRESS_MODE_REPEAT : wrap(address >> 16);   // what is not used always the same, so there are fewer samplers
    bool levels = smaller >= 3 && smaller <= 6 && i.levels > 1; o.magFilter = !vertex && (filter >> 24 & 7) != 1 ? VK_FILTER_LINEAR : VK_FILTER_NEAREST; o.minFilter = !vertex && (smaller == 2 || smaller == 4 || smaller >= 6) ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;   // 1, 2: one level; 3..6: nearest or linear inside, then between levels; 7: the chip's own soft filter
    o.mipmapMode = levels && smaller >= 5 ? VK_SAMPLER_MIPMAP_MODE_LINEAR : VK_SAMPLER_MIPMAP_MODE_NEAREST;
    if (levels) { o.minLod = std::min((control >> 19 & 0xFFF) / 256.0f, (float)(i.levels - 1)); o.maxLod = std::clamp((control >> 7 & 0xFFF) / 256.0f, o.minLod, (float)(i.levels - 1)); o.mipLodBias = std::clamp((float)((s32)(filter << 19) >> 19) / 256.0f, -15.0f, 15.0f); }
    if (!vertex && cut_outs_fine.load(std::memory_order_relaxed) && cut_out(s)) { o.maxLod = o.minLod; o.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST; }
    if (o.maxLod < 0.25f) o.maxLod = 0.25f;                           // still the first level, but Vulkan can tell between the two filters
    static const float ratio[8] = { 1, 2, 4, 6, 8, 10, 12, 16 }; o.maxAnisotropy = vertex || o.minFilter == VK_FILTER_NEAREST ? 1 : ratio[control >> 4 & 7]; o.anisotropyEnable = o.maxAnisotropy > 1;
    // The chip compares the texture with the coordinate, Vulkan the coordinate with the texture: less and greater change places (the game's shadow map: drawn with "less or equal", read with 6).
    static const VkCompareOp compare[8] = { VK_COMPARE_OP_NEVER, VK_COMPARE_OP_GREATER, VK_COMPARE_OP_EQUAL, VK_COMPARE_OP_GREATER_OR_EQUAL, VK_COMPARE_OP_LESS, VK_COMPARE_OP_NOT_EQUAL, VK_COMPARE_OP_LESS_OR_EQUAL, VK_COMPARE_OP_ALWAYS }; o.compareEnable = i.kind.compare; o.compareOp = i.kind.compare ? compare[address >> 28 & 7] : VK_COMPARE_OP_NEVER;
    bool used = o.addressModeU == VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER || o.addressModeV == VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER || o.addressModeW == VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER; int light = (int)((border >> 16 & 0xFF) + (border >> 8 & 0xFF) + (border & 0xFF)), alpha = (int)(border >> 24);
    o.borderColor = !used ? VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK : light > 382 && (light + alpha > 510 || i.kind.compare) ? VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE : alpha > 127 || i.kind.compare ? VK_BORDER_COLOR_FLOAT_OPAQUE_BLACK : VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK;
    if (used && !i.kind.compare && border != ~0u && border != 0xFF000000 && border) o.pNext = (const void*)(uintptr_t)(border | (u64)(vertex ? 0 : filter >> 28) << 32);      // none of Vulkan's fixed ones: the colour itself, A R G B. Films take the middle of their colour planes, 80808080, for what lies outside. Above it, from bit 32 on, which of A, R, G, B the texture holds with a sign: for those 80 is zero (slopes of waves: no slope where there is no wave)
    return o;
}

// ---- vertices
static u32 element_bytes(u32 type, u32 size) { static const u8 one[8] = { 4, 2, 4, 2, 1, 2, 0, 1 }; type &= 7; return type == 6 ? 4 : one[type] * std::min(size, 4u); }   // 1: 16 bit -1..1, 2: float, 3: half, 4: 8 bit 0..1, 5: 16 bit, 6: 11, 11 and 10 bits in one word, 7: 8 bit
constexpr u32 kIndexMask = 0xFFFFF, kCut = ~0u, kMostBytes = 1u << 27;   // the chip counts vertices with 20 bits
struct Range { u32 low = ~0u, high = 0; bool cuts = false; };
static void read_indices(const u8* p, u32 n, bool shorts, u32 cut, bool cutting, u32* to, Range& r) {   // into the host's order, with the lowest, the highest and whether there are restart indices
    u32 i = 0; __m256i any = _mm256_setzero_si256();
    if (shorts) {
        if (cut > 0xFFFF) cutting = false; __m256i order = order16(), c = _mm256_set1_epi16((short)cut), on = _mm256_set1_epi16(cutting ? -1 : 0), low = _mm256_set1_epi16(-1), high = _mm256_setzero_si256();
        for (; i + 16 <= n; i += 16) { __m256i x = _mm256_shuffle_epi8(_mm256_loadu_si256((const __m256i*)(p + i * 2)), order), e = _mm256_and_si256(_mm256_cmpeq_epi16(x, c), on); any = _mm256_or_si256(any, e); low = _mm256_min_epu16(low, _mm256_or_si256(x, e)); high = _mm256_max_epu16(high, _mm256_andnot_si256(e, x));
            _mm256_storeu_si256((__m256i*)(to + i), _mm256_cvtepu16_epi32(_mm256_castsi256_si128(x))); _mm256_storeu_si256((__m256i*)(to + i + 8), _mm256_cvtepu16_epi32(_mm256_extracti128_si256(x, 1))); }
        if (i) { alignas(32) u16 a[16], b[16]; _mm256_store_si256((__m256i*)a, low); _mm256_store_si256((__m256i*)b, high); u32 l = 0xFFFF, h = 0; for (u32 k = 0; k < 16; k++) { l = std::min<u32>(l, a[k]); h = std::max<u32>(h, b[k]); } if (l <= h) { r.low = std::min(r.low, l); r.high = std::max(r.high, h); } }
    } else {
        __m256i order = order32(), c = _mm256_set1_epi32((int)cut), on = _mm256_set1_epi32(cutting ? -1 : 0), low = _mm256_set1_epi32(-1), high = _mm256_setzero_si256();
        for (; i + 8 <= n; i += 8) { __m256i x = _mm256_shuffle_epi8(_mm256_loadu_si256((const __m256i*)(p + i * 4)), order), e = _mm256_and_si256(_mm256_cmpeq_epi32(x, c), on); any = _mm256_or_si256(any, e); low = _mm256_min_epu32(low, _mm256_or_si256(x, e)); high = _mm256_max_epu32(high, _mm256_andnot_si256(e, x)); _mm256_storeu_si256((__m256i*)(to + i), x); }
        if (i) { alignas(32) u32 a[8], b[8]; _mm256_store_si256((__m256i*)a, low); _mm256_store_si256((__m256i*)b, high); u32 l = ~0u, h = 0; for (u32 k = 0; k < 8; k++) { l = std::min(l, a[k]); h = std::max(h, b[k]); } if (l <= h) { r.low = std::min(r.low, l); r.high = std::max(r.high, h); } }
    }
    if (!_mm256_testz_si256(any, any)) r.cuts = true;
    for (; i < n; i++) { u32 x = shorts ? be16(p + i * 2) : be32(p + i * 4); to[i] = x; if (cutting && x == cut) r.cuts = true; else { r.low = std::min(r.low, x); r.high = std::max(r.high, x); } }
}
static void read_shorts(const u8* p, u32 n, u32 cut, bool cutting, u16* to, Range& r) {      // the same for 16 bits that stay 16 bits
    if (cut > 0xFFFF) cutting = false; u32 i = 0; __m256i any = _mm256_setzero_si256(), order = order16(), c = _mm256_set1_epi16((short)cut), on = _mm256_set1_epi16(cutting ? -1 : 0), low = _mm256_set1_epi16(-1), high = _mm256_setzero_si256();
    for (; i + 16 <= n; i += 16) { __m256i x = _mm256_shuffle_epi8(_mm256_loadu_si256((const __m256i*)(p + i * 2)), order), e = _mm256_and_si256(_mm256_cmpeq_epi16(x, c), on); any = _mm256_or_si256(any, e); low = _mm256_min_epu16(low, _mm256_or_si256(x, e)); high = _mm256_max_epu16(high, _mm256_andnot_si256(e, x)); _mm256_storeu_si256((__m256i*)(to + i), x); }
    if (i) { auto least = [](__m256i x) { return (u32)_mm_extract_epi16(_mm_minpos_epu16(_mm_min_epu16(_mm256_castsi256_si128(x), _mm256_extracti128_si256(x, 1))), 0); }; const u32 l = least(low), h = 0xFFFF - least(_mm256_xor_si256(high, _mm256_set1_epi16(-1))); if (l <= h) { r.low = std::min(r.low, l); r.high = std::max(r.high, h); } if (!_mm256_testz_si256(any, any)) r.cuts = true; }
    for (; i < n; i++) { const u32 x = be16(p + i * 2); to[i] = (u16)x; if (cutting && x == cut) r.cuts = true; else { r.low = std::min(r.low, x); r.high = std::max(r.high, x); } }
}
static void look_indices(const u32* p, u32 n, u32 cut, bool cutting, Range& r) { for (u32 i = 0; i < n; i++) if (cutting && p[i] == cut) r.cuts = true; else { r.low = std::min(r.low, p[i]); r.high = std::max(r.high, p[i]); } }
static void lower_indices(u32* p, u32 n, u32 by, u32 cut, bool cuts) {   // relative to the lowest, restart indices become Vulkan's
    if (!by && !cuts) return; u32 i = 0; __m256i b = _mm256_set1_epi32((int)by), c = _mm256_set1_epi32((int)cut), on = _mm256_set1_epi32(cuts ? -1 : 0);
    for (; i + 8 <= n; i += 8) { __m256i x = _mm256_loadu_si256((const __m256i*)(p + i)); _mm256_storeu_si256((__m256i*)(p + i), _mm256_or_si256(_mm256_sub_epi32(x, b), _mm256_and_si256(_mm256_cmpeq_epi32(x, c), on))); }
    for (; i < n; i++) p[i] = cuts && p[i] == cut ? kCut : p[i] - by;
}
// The chip's kinds of primitive: 1 points, 2 lines, 3 loop, 4 line strip, 5 triangles, 6 triangle strip, 7 fan, 8 quads, 9 quad strip, 10 polygon. A quad strip is a triangle strip with an even number of vertices.
template<class V> static void add_run(u32 kind, V v, u32 n, std::vector<u32>& to) {   // one run without restart indices, v(i): its vertices. Kinds that stay strips end with a restart index
    size_t at = to.size(); u32* q; auto more = [&](size_t m) { to.resize(at + m); q = to.data() + at; };
    switch (kind) {
    case 3: if (n < 2) return; more(n + 2); for (u32 i = 0; i < n; i++) q[i] = v(i); q[n] = v(0); q[n + 1] = kCut; break;
    case 4: case 6: case 9: if (kind == 9) n &= ~1u; if (n < (kind == 4 ? 2u : kind == 6 ? 3u : 4u)) return; more(n + 1); for (u32 i = 0; i < n; i++) q[i] = v(i); q[n] = kCut; break;
    case 7: case 10: if (n < 3) return; more((size_t)(n - 2) * 3); for (u32 i = 1; i + 1 < n; i++, q += 3) { q[0] = v(0); q[1] = v(i); q[2] = v(i + 1); } break;
    case 8: n /= 4; more((size_t)n * 6); for (u32 i = 0; i < n * 4; i += 4, q += 6) { u32 a = v(i), c = v(i + 2); q[0] = a; q[1] = v(i + 1); q[2] = c; q[3] = a; q[4] = c; q[5] = v(i + 3); } break;
    default: { u32 size = kind == 1 ? 1 : kind == 2 ? 2 : 3; n = n / size * size; more(n); for (u32 i = 0; i < n; i++) q[i] = v(i); }
    }
}
bool geometry(const State& s, u32 kind, bool with_indices, std::span<const Primitive> parts, std::span<const u32> inline_data, std::span<const u32> inline_indices, Geometry& o) {
    static thread_local std::vector<u32> list; static thread_local std::vector<u8> room; static const VkPrimitiveTopology topologies[11] = { VK_PRIMITIVE_TOPOLOGY_POINT_LIST, VK_PRIMITIVE_TOPOLOGY_POINT_LIST, VK_PRIMITIVE_TOPOLOGY_LINE_LIST, VK_PRIMITIVE_TOPOLOGY_LINE_STRIP, VK_PRIMITIVE_TOPOLOGY_LINE_STRIP, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST };
    o.pieces.clear(); o.keep = o.ready = o.as_shorts = false; o.indexed = o.restart = false; o.count = 0; o.first_index = 0; o.vertex_bytes = 0; memset(o.attribute, 0, sizeof o.attribute); memcpy(o.current, &s.reg[0x1C00 >> 2], sizeof o.current); if (kind < 1 || kind > 10) return false; o.topology = topologies[kind];
    // One draw is one stream of vertices: where a pair of `parts` ends says nothing about primitives (the game's triangle lists go on across pairs of 256, which is no multiple of 3).
    u32 enabled = 0, stride = 0, low = 0, high = 0, total = 0; for (u32 a = 0; a < kAttributes; a += 8) enabled |= (0xFFu ^ (u32)_mm256_movemask_ps(_mm256_castsi256_ps(_mm256_cmpeq_epi32(_mm256_and_si256(_mm256_loadu_si256((const __m256i*)&s.reg[(0x1740 >> 2) + a]), _mm256_set1_epi32(0xF0)), _mm256_setzero_si256())))) << a;      // those with a size
    const bool plain_list = inline_data.empty() && (with_indices || !inline_indices.empty()) && kind != 3 && kind != 7 && kind != 8 && kind != 10; if (!plain_list) o.indices.clear();      // otherwise they are overwritten: emptying first would fill them with zeros again
    if (!inline_data.empty()) for (u32 a = 0; a < kAttributes; a++) if (u32 size = s(0x1740 + a * 4) >> 4 & 15) stride += (element_bytes(s(0x1740 + a * 4), size) + 3) & ~3u;
    bool strip = kind == 4 || kind == 6 || kind == 9, rewrite = kind == 3 || kind == 7 || kind == 8 || kind == 10; u32 least = kind == 1 ? 1 : kind <= 4 ? 2 : kind == 8 || kind == 9 ? 4 : 3;
    auto trim = [&](u32 n) { return n < least ? 0 : kind == 2 || kind == 9 ? n & ~1u : kind == 5 ? n / 3 * 3 : n; };
    auto rewritten = [&](auto v, u32 n) { add_run(kind, v, n, o.indices); if (kind == 3 && !o.indices.empty()) o.indices.pop_back(); };
    if (!inline_data.empty()) { if (!stride) return false; total = (u32)(inline_data.size() * 4 / stride); if (rewrite) rewritten([](u32 i) { return i; }, total); else o.count = trim(total); high = total - 1; if (!total) return false; }
    else if (with_indices || !inline_indices.empty()) {
        u32 cut = s(0x1DB0), base = s(0x173C) & kIndexMask, *to; bool cutting = s(0x1DAC), shorts = s(0x1820) >> 4 & 15; Range r; u64 sum = inline_indices.size(); if (inline_indices.empty()) for (auto& p : parts) sum += p.count; if (!sum || sum > 1u << 25) return false; total = (u32)sum;
        if (o.find && inline_indices.empty() && (s(0x1820) & 15) != 1) {
            o.keep = true; u32 next = parts[0].first; for (auto& p : parts) { o.keep &= p.first == next; next += p.count; } o.got.key[0] = (u64)((s(0x181C) & 0x7FFFFFFF & ~(shorts ? 1u : 3u)) + parts[0].first * (shorts ? 2 : 4)) << 32 | total; o.got.key[1] = (u64)(cutting ? cut : 0) << 32 | (u32)cutting << 8 | (u32)shorts << 7 | kind;
            o.ready = o.keep && o.find(o.got) && o.got.high <= kIndexMask && (o.got.low + base <= kIndexMask) == (o.got.high + base <= kIndexMask);
        }
        if (o.narrow && shorts && plain_list && inline_indices.empty() && kind != 9) {      // most draws. Restart indices only as Vulkan wants them
            if (o.shorts.size() < total) o.shorts.resize(total); u16* to = o.shorts.data(); for (size_t k = 0; k < parts.size();) { u32 first = parts[k].first, n = parts[k].count; for (k++; k < parts.size() && parts[k].first == first + n; k++) n += parts[k].count; if (!n) continue; read_shorts(source(*s.memory, (s(0x1820) & 15) == 1 ? MAIN : LOCAL, (s(0x181C) & 0x7FFFFFFE) + first * 2, n * 2, room), n, cut, cutting, to, r); to += n; }
            if (r.low > r.high) return false; if (r.low + base <= kIndexMask && r.high + base <= kIndexMask && (!r.cuts || (strip && cut == 0xFFFF))) { o.as_shorts = o.indexed = true; o.indices.clear(); o.lowest = r.low; low = r.low + base; high = r.high + base; o.restart = r.cuts; o.count = r.cuts ? total : trim(total); } else r = {};
        }
        if (o.as_shorts) {} else if (o.ready) { o.indices.clear(); low = (o.got.low + base) & kIndexMask; high = low + (o.got.high - o.got.low); o.restart = o.got.restart; o.count = o.got.count; o.indexed = true; } else {
        std::vector<u32>& raw = rewrite ? list : o.indices; if (raw.size() < total || !rewrite) raw.resize(total); to = raw.data();
        if (!inline_indices.empty()) { memcpy(to, inline_indices.data(), sum * 4); look_indices(to, total, cut, cutting, r); }
        else for (size_t k = 0; k < parts.size();) {                  // pairs that follow each other are read at once
            u32 first = parts[k].first, n = parts[k].count; for (k++; k < parts.size() && parts[k].first == first + n; k++) n += parts[k].count; if (!n) continue; u32 size = shorts ? 2 : 4, at = (s(0x181C) & 0x7FFFFFFF & ~(size - 1)) + first * size;
            read_indices(source(*s.memory, (s(0x1820) & 15) == 1 ? MAIN : LOCAL, at, n * size, room), n, shorts, cut, cutting, to, r); to += n;
        }
        to = raw.data(); if (r.low > r.high) return false; bool plain = r.high <= kIndexMask && (r.low + base <= kIndexMask) == (r.high + base <= kIndexMask);
        if (plain) { o.got.low = r.low; o.got.high = r.high; } else o.keep = false; if (plain) { lower_indices(to, total, r.low, cut, r.cuts); low = (r.low + base) & kIndexMask; high = low + (r.high - r.low); }
        else { Range all; for (u32 i = 0; i < total; i++) if (r.cuts && to[i] == cut) to[i] = kCut; else { to[i] = (to[i] + base) & kIndexMask; all.low = std::min(all.low, to[i]); all.high = std::max(all.high, to[i]); } lower_indices(to, total, low = all.low, kCut, r.cuts); high = all.high; }   // the count of 20 bits runs over
        if (r.cuts && !strip) {                                       // only strips have restart indices in Vulkan: every run for itself
            if (!rewrite) { list.assign(to, to + total); to = list.data(); } o.indices.clear(); for (u32 i = 0; i < total;) { while (i < total && to[i] == kCut) i++; u32 n = 0; while (i + n < total && to[i + n] != kCut) n++; add_run(kind, [v = to + i](u32 k) { return v[k]; }, n, o.indices); i += n; } o.restart = kind == 3;
        } else if (r.cuts && kind == 9) { list.assign(to, to + total); to = list.data(); o.indices.clear(); for (u32 i = 0; i < total;) { u32 n = 0; while (i + n < total && to[i + n] != kCut) n++; add_run(kind, [v = to + i](u32 k) { return v[k]; }, n, o.indices); i += n + 1; } o.restart = true; }
        else if (rewrite) rewritten([to](u32 k) { return to[k]; }, total); else { o.indices.resize(r.cuts ? total : trim(total)); o.restart = r.cuts; }
        o.indexed = true; o.count = (u32)o.indices.size(); }
    } else {
        u64 sum = 0; low = ~0u; bool one = true; for (size_t k = 0; k < parts.size(); k++) if (parts[k].count) { one &= !sum || parts[k].first == high + 1; low = std::min(low, parts[k].first); high = one ? parts[k].first + parts[k].count - 1 : std::max(high, parts[k].first + parts[k].count - 1); sum += parts[k].count; }
        if (!sum || sum > 1u << 25) return false; total = (u32)sum;
        if (one) { if (rewrite) rewritten([](u32 i) { return i; }, total); else o.count = trim(total); }
        else { if (list.size() < total) list.resize(total); u32 n = 0; for (auto& p : parts) for (u32 i = 0; i < p.count; i++) list[n++] = p.first + i - low; if (rewrite) rewritten([](u32 i) { return list[i]; }, total); else o.indices.assign(list.begin(), list.begin() + trim(total)); o.indexed = true; }
    }
    if (rewrite) o.indexed = true; if (o.indexed && !o.ready && !o.as_shorts) o.count = (u32)o.indices.size(); if (!o.count) return false; o.first_index = (s32)low;
    if (!inline_data.empty()) { u32 at = 0; for (u32 a = 0; a < kAttributes; a++) if (enabled >> a & 1) { o.attribute[a][0] = (s32)at; o.attribute[a][1] = (s32)stride; at += (element_bytes(s(0x1740 + a * 4), s(0x1740 + a * 4) >> 4 & 15) + 3) & ~3u; } o.vertex_bytes = ((size_t)total * stride + 63) & ~(size_t)63; return o.vertex_bytes <= kMostBytes; }
    static constexpr u32 kVertexAddress = 0x1FFFFFFF;                // the chip adds place and base in 29 bits: a game stores "place minus base" when an array lies below the base, and the sum wraps
    // Which bytes every attribute needs; ranges that touch (interleaved attributes) become one. The program reads no others than those in 0x1FF0 (true for every draw of the recorded frames).
    struct Need { u32 space, attribute; u64 from, to; } need[kAttributes]; u32 n = 0; enabled &= s(0x1FF0);
    for (u32 bits = enabled; bits; bits &= bits - 1) {
        const u32 a = (u32)std::countr_zero(bits); u32 word = s(0x1740 + a * 4), step = word >> 8 & 0xFF, every = word >> 16, where = s(0x1680 + a * 4), l = low, h = high; if (every <= 1) every = 0;
        if (every && s(0x1FC0) >> a & 1) { if (h - l + 1 >= every || l % every > h % every) { l = 0; h = every - 1; } else { l %= every; h %= every; } } else if (every) { l /= every; h /= every; }
        u32 address = ((where & 0x7FFFFFFF) + s(0x1738)) & kVertexAddress; o.attribute[a][1] = (s32)step; o.attribute[a][2] = (s32)every; Need x{ where >> 31, a, address + (u64)l * step, address + (u64)h * step + element_bytes(word, word >> 4 & 15) }; u32 k = n++; for (; k && (need[k - 1].space > x.space || (need[k - 1].space == x.space && need[k - 1].from > x.from)); k--) need[k] = need[k - 1]; need[k] = x;
    }
    u64 room_at = 0; for (u32 k = 0; k < n;) {
        u32 j = k + 1; u64 from = need[k].from, end = need[k].to; for (; j < n && need[j].space == need[k].space && need[j].from <= end + 64; j++) end = std::max(end, need[j].to);
        room_at = ((room_at + 15) & ~15ull) + (from & 15); o.pieces.push_back({ need[k].space ? MAIN : LOCAL, (u32)from, (size_t)room_at, (u32)(end - from) });   // the same place within 16 bytes, so what was aligned stays aligned
        for (; k < j; k++) { u32 a = need[k].attribute; o.pieces.back().attributes |= 1u << a; u32 address = ((s(0x1680 + a * 4) & 0x7FFFFFFF) + s(0x1738)) & kVertexAddress; o.attribute[a][0] = (s32)(u32)(room_at + address - from); } room_at += end - from;
    }
    o.vertex_bytes = (room_at + 79) & ~63ull; return o.vertex_bytes <= kMostBytes;   // some room behind the last, for shaders that read whole words
}
void write_vertices(const State& s, const Geometry& o, std::span<const u32> inline_data, u8* to) {   // `to` may be memory of the graphics card: only written, in order
    if (!inline_data.empty()) { swap_words((const u8*)inline_data.data(), to, std::min(inline_data.size() * 4, o.vertex_bytes), order32()); return; }
    for (auto& p : o.pieces) if (!p.shelf) { if (const u8* from = s.memory->at(p.space, p.offset, p.bytes)) { memcpy(to + p.to, from, p.bytes); continue; }
        for (u32 i = 0; i < p.bytes;) { u32 n = std::min(p.bytes - i, 0x10000 - ((p.offset + i) & 0xFFFF)); if (!s.memory->read(p.space, p.offset + i, to + p.to + i, n)) memset(to + p.to + i, 0, n); i += n; } }
}
void viewport(const State& s, u32 width, u32 height, VertexBlock& o) {   // the chip: window = position / w * scale + offset, y down. Vulkan through a viewport of the target's size with its height negative: x = (X + 1) * width / 2, y = (1 - Y) * height / 2, z = Z
    float w = 2.0f / (float)std::max(width, 1u), h = 2.0f / (float)std::max(height, 1u); o.clip_scale[0] = s.f(0xA30) * w; o.clip_offset[0] = s.f(0xA20) * w - 1; o.clip_scale[1] = -s.f(0xA34) * h; o.clip_offset[1] = 1 - s.f(0xA24) * h; o.clip_scale[2] = s.f(0xA38); o.clip_offset[2] = s.f(0xA28); o.clip_scale[3] = 1; o.clip_offset[3] = 0;
}
}
