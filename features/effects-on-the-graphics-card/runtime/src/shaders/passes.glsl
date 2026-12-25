// What every effect shader begins with: #include "passes.glsl". See passes.h
#extension GL_EXT_control_flow_attributes : enable
#ifndef GROUP
#define GROUP 8
#endif
layout(local_size_x = GROUP, local_size_y = GROUP) in;
#include "passes_block.h"
layout(push_constant) uniform Push { vec4 push0, push1; };           // floatBitsToInt/Uint for whole numbers
#define W int(size.x)
#define H int(size.y)
#ifdef ONE                                                              // post_one_*.comp: only for the console's own size
#define S 1.0
#else
#define S size.z                                                        // host pixels for one of the console's
#endif
ivec2 there(ivec2 p) { return clamp(p + ivec2(origin.xy), ivec2(alone.xy), ivec2(alone.zw)); }                          // a pixel of this view -> its place in COLOUR .. NUMBERS, which hold all views; never one of another view
ivec2 in_smoke(ivec2 p) { return clamp(p + ivec2(origin.zw), ivec2(alone_smoke.xy), ivec2(alone_smoke.zw)); }          // the same for SMOKE
const vec3 GREY = vec3(0.2126, 0.7152, 0.0722);
vec2 glow_at(vec2 px) { return px / (2.0 * S) * glow_size.zw; }      // px: a place in the full picture in pixels (centres at .5) -> coordinates in BRIGHT, GLOW.. (their right edge may lie a little outside the picture)
vec3 light_of(vec4 c) { return c.rgb * (c.a * (255.0 * 255.0 / 256.0)); }      // an 8-bit picture of the game read as 0 .. 1 -> light in 0 .. 255
#define CONSOLE (S == 1.0)                                              // the console's own size: the picture has to be the console's, so its rounding is repeated; other sizes stay smooth
// 1 / x as the SPU programs compute it (a line through a table of 32, a little below the true value), for positive ordinary numbers; the numbers were fitted by us (kEstimates in tmx/spu.h)
const uint RECIPROCAL[32] = uint[](0x7FFBE1, 0x7F87A7, 0x70EF71, 0x708B40, 0x638B13, 0x633AEA, 0x5792C4, 0x574AA0, 0x4CCA7F, 0x4C8E61, 0x430A45, 0x42D62A, 0x3A2E12, 0x3A01FB, 0x3215E5, 0x31EDD1, 0x2AA9BE, 0x2A85AC, 0x23D59B, 0x23B58B, 0x1D897C, 0x1D6D6E, 0x17B561, 0x179954, 0x124949, 0x12313D, 0xD3D32, 0xD2928, 0x8891E, 0x87515, 0x4210C, 0x41104);
#ifdef TABLE                                                            // the table where all of a group read it without waiting (32 numbers in 32 banks); table() first
shared uint quick[32]; void table() { if (gl_LocalInvocationIndex < 32u) quick[gl_LocalInvocationIndex] = RECIPROCAL[gl_LocalInvocationIndex]; memoryBarrierShared(); barrier(); }
#else
#define quick RECIPROCAL
#endif
#ifdef ONE                                                              // the same with fewer steps: tried with every float from 2^-126 to 2^126, not one differs
float inverse(float v) { uint x = floatBitsToUint(v), t = quick[x >> 18 & 31], b = t >> 10 << 19, p = (t & 1023) * (x & 0x7FFFF), d = b - p; return uintBitsToFloat((253u << 23) - (x & 0x7F800000u) + (b >= p ? d >> 9 : uint(int(d) >> 8))); }
#else
float inverse(float v) { if (!CONSOLE) return 1.0 / v; uint x = floatBitsToUint(v), t = quick[x >> 18 & 31], b = (t >> 10) << 19, p = (t & 1023) * (x & 0x7FFFF), e = 253 - (x >> 23); return uintBitsToFloat(b >= p ? e << 23 | (b - p) >> 9 : (e - 1) << 23 | (b - p) << 1 >> 9); }
#endif
// What is left of a light after the console's four bytes (M = whole part of the brightest channel + 1, colours cut to 256 steps of it)
vec3 stored(vec3 c) { float x = max(c.r, max(c.g, c.b)), m = floor(x) + 1.0; if (!CONSOLE) return x > 255.0 ? c * (255.0 / x) : c; precise vec3 b = c * inverse(m) * 256.0; return min(floor(b), 255.0) * (min(m, 255.0) / 256.0); }
