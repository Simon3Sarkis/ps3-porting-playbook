#version 450
// The last step to a window that has HDR: the scene as light, the signs drawn over it, what lies over the picture and the test pattern of the calibration, in the range of the display. See hdr.h.
// Everything is mixed as the display's code (sRGB, 1 = white, the scene goes on above), as the game mixes it, and becomes light at the end by the curve that displays for SDR have: 2.2.
layout(set = 0, binding = 0) uniform sampler2D screen;                // the finished picture, 8 bits, alpha: how much of the scene is left there
layout(set = 0, binding = 1) uniform sampler2D before;                // the scene in it as it was before the signs
layout(set = 0, binding = 2) uniform sampler2D light;                 // the light picture, the same places
layout(set = 0, binding = 3) uniform sampler2D over;                  // window.h: Cover
layout(push_constant) uniform P {
    vec2 start, pace, low, high;                                      // as in stretch.frag: texels of `screen` = start + gl_FragCoord * pace, the shown part low .. high. low.x < 0: no picture, black
    vec2 part, scene, more, none;                                     // a place in `before` and `light` = part + the place in `screen` * more; scene: their size, 0: there is no scene
    vec4 nits;                                                        // scene white, menus' white, peak, black (0 .. 1)
    vec4 field;                                                       // the test pattern: x0, y0, x1, y1 in pixels of the window
    vec2 cover;                                                       // where the second row of `over` begins
    int kind, pattern;                                                // kind: bit 0 scRGB, else HDR10; bit 1: something lies over the picture; bit 2: the light picture is there; bit 3: the scene without its signs
};
layout(location = 0) out vec4 colour;
float noise(vec2 p) { return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715)))); }
vec4 pick(sampler2D t, vec2 at, vec2 lo, vec2 hi, vec2 pace) {                    // one texel, between four, or the mean of all that a pixel covers
    if (pace.x <= 1.001 && pace.y <= 1.001) return textureLod(t, clamp(at, lo + 0.5, hi - 0.5) / vec2(textureSize(t, 0)), 0.0);
    vec2 wide = min(max(pace, vec2(1)), vec2(8)), a = max(at - wide * 0.5, lo), b = min(at + wide * 0.5, hi); ivec2 from = ivec2(floor(a + 0.001)), to = ivec2(ceil(b - 0.001)); vec4 sum = vec4(0); float all = 0.0;
    for (int y = from.y; y < to.y; y++) for (int x = from.x; x < to.x; x++) { float w = max(min(b.y, float(y + 1)) - max(a.y, float(y)), 0.0) * max(min(b.x, float(x + 1)) - max(a.x, float(x)), 0.0); sum += w * texelFetch(t, ivec2(x, y), 0); all += w; }
    return all > 0.0 ? sum / all : texelFetch(t, clamp(ivec2(at), ivec2(lo), ivec2(hi) - 1), 0);
}
vec3 light_of(vec3 code) { return pow(max(code, vec3(0)), vec3(2.2)); }
float pq(float nits_) { float m = pow(clamp(nits_ / 10000.0, 0.0, 1.0), 0.1593017578125); return pow((0.8359375 + 18.8515625 * m) / (1.0 + 18.6875 * m), 78.84375); }
float from_pq(float e) { float m = pow(max(e, 0.0), 1.0 / 78.84375); return 10000.0 * pow(max(m - 0.8359375, 0.0) / (18.8515625 - 18.6875 * m), 1.0 / 0.1593017578125); }
float range(float m) { float k = max(nits.z * 0.5, min(nits.x, nits.z * 0.8)); return m <= k ? m : k + (nits.z - k) * (1.0 - exp(-(m - k) / (nits.z - k))); }       // bends into the peak without a corner; the colour stays, all three are turned down alike
vec3 in_range(vec3 l) { float m = max(l.r, max(l.g, l.b)); return m > 0.0 ? l * (range(m) / m) : l; }
vec3 raised(vec3 l) {                                                 // the darkest steps a little up, for displays that swallow them: most at 0, nothing from a tenth of the scale on
    if (nits.w == 0.0) return l; float m = max(l.r, max(l.g, l.b)), e = pq(m), k = 1.0 - min(e / 0.3, 1.0), to = from_pq(e + 0.06 * nits.w * k * k * k); return m > 1e-5 ? l * (to / m) : vec3(to);
}
vec3 test(vec2 at, vec2 size, vec3 under) {                            // nits. at: 0 .. size
    vec2 u = at / size; float n = min(size.x, size.y);
    if (pattern == 1) { vec2 d = abs(at - size * 0.5); return max(d.x, d.y) < n * 0.22 || max(d.x, d.y) > n * 0.5 ? vec3(max(d.x, d.y) > n * 0.5 ? 0.0 : nits.z) : vec3(10000.0); }      // the square in the middle vanishes when the display can do no more
    if (pattern == 2) { if (u.y < 0.5) return light_of(vec3(floor(u.x * 11.0) / 10.0)) * nits.x; return in_range(light_of(vec3(u.x * 2.2) * vec3(1.0, 0.86, 0.62)) * nits.x); }        // steps up to white; below them a flame's colour that goes on above white
    if (pattern == 3) { bool line = mod(at.y, n * 0.25) < n * 0.125 && mod(at.x, n * 0.2) < n * 0.14; return line ? vec3(nits.y) : light_of(vec3(0.35)) * nits.x; }                       // like letters, over a scene of middle grey
    if (pattern == 4) { float k = floor(u.x * 6.0); vec2 d = abs(fract(vec2(u.x * 6.0, u.y)) - 0.5); return raised(vec3(max(d.x, d.y) < 0.3 ? light_of(vec3((k + 1.0) * 0.012)).r * nits.x : 0.0)); }      // six dark squares: the second from the left just to be seen
    return under;
}
void main() {
    vec2 w = gl_FragCoord.xy, at = start + w * pace; vec3 c = vec3(0); float ui = pow(nits.y / nits.x, 1.0 / 2.2);
    if (low.x >= 0.0 && all(greaterThanEqual(at, low)) && all(lessThan(at, high))) {
        vec4 s = pick(screen, at, low, high, pace); c = s.rgb * ui;
        vec2 q = part + at * more; if (scene.x > 0.0 && all(greaterThanEqual(q, vec2(0))) && all(lessThan(q, scene))) {      // where no scene lies in them, `before` and alpha are 0
            vec3 b = pick(before, q, vec2(0), scene, pace * more).rgb, l = (kind & 4) != 0 ? pick(light, q, vec2(0), scene, pace * more).rgb : b;
            l = pow(in_range(light_of(l) * nits.x) / nits.x, vec3(1.0 / 2.2)); c = (kind & 8) != 0 ? l : l * s.a + max(s.rgb - b * s.a - (1.0 - s.a) * 0.002, vec3(0)) * ui;
        }
    }
    if ((kind & 2) != 0) {                                            // laid over it: colours already multiplied by alpha
        vec4 o = texelFetch(over, ivec2(0), 0); c = c * (1.0 - o.a) + o.rgb * ui; ivec2 p = ivec2(w) - ivec2(cover) + ivec2(0, 1), z = textureSize(over, 0); if (p.x >= 0 && p.y >= 1 && p.x < z.x && p.y < z.y) { o = texelFetch(over, p, 0); c = c * (1.0 - o.a) + o.rgb * ui; }
    }
    vec3 l = raised(light_of(c) * nits.x); if (pattern != 0 && all(greaterThanEqual(w, field.xy)) && all(lessThan(w, field.zw))) l = test(w - field.xy, field.zw - field.xy, l);
    if ((kind & 1) != 0) { colour = vec4(l / 80.0, 1); return; }
    l = mat3(0.627404, 0.069097, 0.016391, 0.329283, 0.919540, 0.088013, 0.043313, 0.011362, 0.895595) * l; vec3 e = vec3(pq(l.r), pq(l.g), pq(l.b));      // BT.709 to BT.2020
    colour = vec4(min(floor(e * 1023.0 + (l == vec3(0) ? vec3(0) : vec3(noise(w)))) / 1023.0, vec3(1)), 1);
}
