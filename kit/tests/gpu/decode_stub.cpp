#include "decode_stub.h"
#include <algorithm>
namespace tmx::rt::gpu {
VkSamplerCreateInfo stub_sampler{};
u64 content_hash(Memory& m, Space s, u32 offset, u32 bytes) { std::vector<u8> t; const u8* p = m.at(s, offset, bytes); if (!p) { t.resize(bytes); m.read(s, offset, t.data(), bytes); p = t.data(); } u64 h = bytes; for (u32 i = 0; i < bytes; i++) h = (h ^ p[i]) * 0x100000001B3ull, h ^= h >> 29; return h; }
VkSamplerCreateInfo sampler_info(const State&, u32, bool, const TextureInfo&) { return stub_sampler; }
VkSamplerCreateInfo finer_slope(VkSamplerCreateInfo c, int) { return c; }
std::vector<u8> decode_texture(const State& st, const TextureInfo& t, std::vector<TextureLevel>& levels) {
    if (t.chip_format >= 0x86 && t.chip_format <= 0x88) { std::vector<u8> b(t.bytes); st.memory->read(t.space, t.offset, b.data(), t.bytes); levels.push_back({ 0, 0, t.width, t.height, 1, t.width, t.height, 0 }); return b; }      // blocks are the same in both orders; one level is enough here
    Plain f = plain_of(t.chip_format); std::vector<u8> in(t.bytes), out; st.memory->read(t.space, t.offset, in.data(), t.bytes); size_t from = 0;
    for (u32 face = 0; face < t.faces; face++) for (u32 l = 0; l < t.levels; l++) {      // faces one after the other, each with all its levels; slices of a level follow each other
        u32 d = std::max(1u, t.depth >> l), w = std::max(1u, t.width >> l), h = std::max(1u, t.height >> l); size_t at = (out.size() + 15) & ~size_t(15); out.resize(at + (size_t)w * h * d * f.bytes); levels.push_back({ l, face, w, h, d, w * f.bytes, h, at });
        for (u32 z = 0; z < d; z++, from += t.linear ? (size_t)t.pitch * h : (size_t)w * h * f.bytes) for (u32 y = 0; y < h; y++) for (u32 x = 0; x < w; x++) { size_t p = t.linear ? from + (size_t)y * t.pitch + (size_t)x * f.bytes : from + (size_t)stub_swizzle(x, y, w, h) * f.bytes; for (u32 b = 0; b < f.bytes; b++) out[at + (((size_t)z * h + y) * w + x) * f.bytes + b] = in[p + (b / f.unit * f.unit + f.unit - 1 - b % f.unit)]; }
        if (t.chip_format == 0x90) for (size_t i = at; i < out.size(); i += 4) { u32 v; memcpy(&v, &out[i], 4); float z = (float)((v >> 8) / 16777215.0); memcpy(&out[i], &z, 4); }
    }
    return out;
}
}
