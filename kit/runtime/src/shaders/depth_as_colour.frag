#version 450
// Depth and stencil as the console would read them as a8r8g8b8
layout(set = 0, binding = 0) uniform sampler2D depth;
layout(set = 0, binding = 1) uniform usampler2D stencil;
layout(push_constant) uniform P { int x, y; };                             // where the pixel comes from: gl_FragCoord + this
layout(location = 0) out vec4 colour;
uint to_number(float f) { precise float m = f * 16777216.0, r = m - f; return uint(roundEven(r)); }
void main() { ivec2 p = ivec2(gl_FragCoord.xy) + ivec2(x, y); uint n = to_number(texelFetch(depth, p, 0).r); colour = vec4(n >> 8 & 255, n & 255, texelFetch(stencil, p, 0).r, n >> 16) / 255.0; }
