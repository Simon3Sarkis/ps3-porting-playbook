// What the shaders for the console's own size share. A light there is always four bytes (stored() in passes.glsl makes it one: three colours and M), so it is kept as these four bytes: nothing is lost and a pixel
// has 4 bytes instead of 16.
// Measured on the Deck's card: an invocation should make ONE pixel, the group 8x8 that lie together. Four pixels for each, the neighbours two apart, took half as long again although it read less
#define ONE
#include "passes.glsl"
uvec4 four(vec3 c) { float x = max(c.r, max(c.g, c.b)), m = floor(x) + 1.0; vec3 b = c * (inverse(m) * 256.0); return uvec4(min(floor(b), 255.0), min(m, 255.0)); }      // stored(c) = light4(four(c))
vec3 light4(uvec4 b) { return vec3(b.rgb) * (float(b.a) / 256.0); }
// What is left of a number that is written into a picture of 16-bit floats: the cards do not round, they cut (seen on the Deck's, on NVIDIA's and in Mesa's software card)
vec3 cut(vec3 c) { return uintBitsToFloat(floatBitsToUint(c) & 0xFFFFE000u); }
uint pack(uvec4 b) { return b.r | b.g << 8 | b.b << 16 | b.a << 24; }
uvec4 unpack(uint x) { return uvec4(x & 255u, x >> 8 & 255u, x >> 16 & 255u, x >> 24); }
