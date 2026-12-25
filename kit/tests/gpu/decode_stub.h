// Stands in for decode.cpp in the tests of surfaces.cpp: plain pixels only, no compression.
#pragma once
#include "gpu.h"
#include <cstring>
namespace tmx::rt::gpu {
extern VkSamplerCreateInfo stub_sampler;
struct Plain { u32 bytes, unit; VkFormat format; };
inline Plain plain_of(u32 chip) { switch (chip) { case 0x81: return { 1, 1, VK_FORMAT_R8_UNORM }; case 0x84: return { 2, 2, VK_FORMAT_R5G6B5_UNORM_PACK16 }; case 0x85: return { 4, 4, VK_FORMAT_B8G8R8A8_UNORM }; case 0x8B: return { 2, 2, VK_FORMAT_R8G8_UNORM }; case 0x90: return { 4, 4, VK_FORMAT_D32_SFLOAT }; case 0x92: return { 2, 2, VK_FORMAT_D16_UNORM }; case 0x94: return { 2, 2, VK_FORMAT_R16_UNORM }; case 0x9A: return { 8, 2, VK_FORMAT_R16G16B16A16_SFLOAT }; case 0x9B: return { 16, 4, VK_FORMAT_R32G32B32A32_SFLOAT }; case 0x9C: return { 4, 4, VK_FORMAT_R32_SFLOAT }; } return { 0, 0, VK_FORMAT_UNDEFINED }; }
// The place of a pixel in a swizzled picture, written differently from surfaces.cpp on purpose
inline u32 stub_swizzle(u32 x, u32 y, u32 w, u32 h) { u32 at = 0, bit = 1; for (u32 m = 1; m < w || m < h; m <<= 1) { if (m < w) { if (x & m) at |= bit; bit <<= 1; } if (m < h) { if (y & m) at |= bit; bit <<= 1; } } return at; }
}
