#version 450
// A pattern that depends on the console's pixel only. kind: 0 off, 1 eight bits, 2 5:6:5, 3 floats
layout(push_constant) uniform P { uint kx, seed; uint kind; uint ky; float d0, d1; };
layout(location = 0) out vec4 o0; layout(location = 1) out vec4 o1; layout(location = 2) out vec4 o2; layout(location = 3) out vec4 o3;
uint mix3(uint x, uint y, uint s) { uint h = x * 0x9E3779B1u ^ y * 0x85EBCA77u ^ s * 0xC2B2AE3Du; h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; return h; }
vec4 value(uint i, uvec2 p) {
    uint h = mix3(p.x, p.y, seed + i), n = kind >> i * 4 & 15; uvec4 b = uvec4(h & 255, h >> 8 & 255, h >> 16 & 255, h >> 24);
    if (n == 2) return vec4(float(b.x & 31) / 31.0, float(b.y & 63) / 63.0, float(b.z & 31) / 31.0, 1); if (n == 3) return vec4(b); return vec4(b) / 255.0;
}
void main() { uvec2 p = (2 * uvec2(gl_FragCoord.xy) + 1) * 11520 / (2 * uvec2(kx, ky)); o0 = value(0, p); o1 = value(1, p); o2 = value(2, p); o3 = value(3, p); gl_FragDepth = ((p.x ^ p.y) & 1) != 0 ? d1 : d0; }
