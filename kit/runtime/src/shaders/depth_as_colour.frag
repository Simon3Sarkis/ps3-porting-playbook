#version 450
// Depth and stencil as the console would read them as a8r8g8b8
layout(set = 0, binding = 0) uniform sampler2D depth;
layout(set = 0, binding = 1) uniform usampler2D stencil;
layout(push_constant) uniform P { int x, y, floats; };                     // where the pixel comes from: gl_FragCoord + this
layout(location = 0) out vec4 colour;
uint to_number(float f, bool floats) { if (floats) return floatBitsToUint(max(f, 0.0)) >> 7; precise float m = f * 16777216.0, r = m - f; return uint(roundEven(r)); }      // floats: the console keeps 8 bits of exponent and 16 of mantissa
void main() { ivec2 p = ivec2(gl_FragCoord.xy) + ivec2(x, y); uint n = to_number(texelFetch(depth, p, 0).r, floats != 0); colour = vec4(n >> 8 & 255, n & 255, texelFetch(stencil, p, 0).r, n >> 16) / 255.0; }
