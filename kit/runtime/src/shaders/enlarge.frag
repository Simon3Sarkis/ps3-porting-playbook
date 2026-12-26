#version 450
// The 3D scene, drawn smaller than the screen, brought up to the full size. Our own filter over the 16 pixels around the place: a cubic curve across and down (sharper than a mean between pixels), and where the light has one
// clear direction, an edge, half of a round window that is longer along the edge and so draws a line instead of steps. What goes beyond the range of the four nearest pixels is kept by a quarter only, so there are no halos.
// All of it depends on the place without any jump. Chosen by measuring (tests/gpu/wobble.py): of all that come as near to the full picture, this one changes least when the picture moves by a part of a pixel.
layout(set = 0, binding = 0) uniform sampler2D picture;
layout(push_constant) uniform P { vec2 start, pace, low, high, size; };    // as in stretch.frag. Nothing outside low .. high is looked at
layout(location = 0) out vec4 colour;
#ifdef LIGHT                                                           // hdr.h: light above white
#define TOP 60.0
#else
#define TOP 1.0
#endif
const float SHARP = 1.0, ALONG = 0.4, EDGES = 0.5, BEYOND = 0.25;       // the cubic curve; how much longer the window gets along an edge, and its share there; what is left beyond the range
vec4 curve(float f) {                                                   // weights of the four pixels at -1, 0, 1, 2; their sum is 1
    vec4 d = vec4(1.0 + f, f, 1.0 - f, 2.0 - f), q = d * d, c = q * d; vec4 near = (2.0 - SHARP) * c + (SHARP - 3.0) * q + 1.0, far = SHARP * (-c + 5.0 * q - 8.0 * d + 4.0); return vec4(far.x, near.y, near.z, far.w);
}
void main() {
    vec2 at = clamp(start + gl_FragCoord.xy * pace, low + 0.5, high - 0.5) - 0.5, base = floor(at), f = at - base; ivec2 lo = ivec2(low), hi = ivec2(high) - 1, b = ivec2(base); vec3 c[16]; float l[16];
    for (int k = 0; k < 16; k++) { c[k] = texelFetch(picture, clamp(b + ivec2(k & 3, k >> 2) - 1, lo, hi), 0).rgb; l[k] = dot(c[k], vec3(0.3, 0.6, 0.1)); }
    // which way the light changes: at each of the four nearest pixels the difference of its neighbours, mixed by how near the pixel is
    vec3 way = vec3(0); for (int k = 0; k < 4; k++) { int q = 5 + (k & 1) + (k >> 1) * 4; vec2 g = vec2(l[q + 1] - l[q - 1], l[q + 4] - l[q - 4]); float w = ((k & 1) == 0 ? 1.0 - f.x : f.x) * (k < 2 ? 1.0 - f.y : f.y); way += w * vec3(g.x * g.x, g.x * g.y, g.y * g.y); }
    float sum = way.x + way.z, apart = sqrt((way.x - way.z) * (way.x - way.z) + 4.0 * way.y * way.y), clear = sum > 0.0 ? apart / (sum + 0.002) : 0.0;      // 0: no direction or hardly any light, 1: an edge
    vec2 across = apart > 1e-6 ? vec2(way.x - way.z, 2.0 * way.y) / apart : vec2(1, 0); across = vec2(sqrt(max(0.0, 0.5 + 0.5 * across.x)), (across.y < 0.0 ? -1.0 : 1.0) * sqrt(max(0.0, 0.5 - 0.5 * across.x)));       // half the angle
    vec4 wx = curve(f.x), wy = curve(f.y); vec3 cubic = vec3(0), line = vec3(0), least = min(min(c[5], c[6]), min(c[9], c[10])), most = max(max(c[5], c[6]), max(c[9], c[10])); float n = 0.0;
    for (int k = 0; k < 16; k++) {
        cubic += wx[k & 3] * wy[k >> 2] * c[k]; vec2 d = vec2(k & 3, k >> 2) - 1.0 - f, e = max(vec2(0), 1.0 - d * d * 0.25); float u = dot(d, across), v = dot(d, vec2(-across.y, across.x)) * (1.0 - ALONG), r = u * u + v * v, h = max(0.0, 1.0 - r * 0.25), w = (1.0 - r) * h * h * e.x * e.x * e.y * e.y; line += w * c[k]; n += w;
    }
    vec3 t = mix(cubic, line / n, EDGES * clear * clear), q = clamp(t, least, most); colour = vec4(clamp(q + BEYOND * (t - q), 0.0, TOP), 0.0);
}
