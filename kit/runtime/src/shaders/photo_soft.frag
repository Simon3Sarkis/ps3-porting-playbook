#version 450
// The photo mode's unsharpness for a scene that ends in light_scene.inc: as through a lens that is set to one distance. Every pixel collects from the circles of its neighbours that reach it: looks on a spiral, turned a little from pixel to pixel. What lies behind the pixel's own place may not
// spread over it further than the pixel itself is unsharp, so a sharp edge stays sharp in front of an unsharp ground; what lies in front spreads freely. While a picture is taken (of > 0: of so many looks at the same point, look: which one this is) nothing is turned from pixel to pixel: all looks
// share one spiral, each takes every so-many-th place of it. Half of the places lie within the circle of what is endlessly far away, the others reach out to the largest circle, for things right in front. The sums are made of light, not of the display's code
layout(set = 0, binding = 0) uniform sampler2D scene; layout(set = 0, binding = 1) uniform sampler2D depth; layout(location = 0) out vec4 colour;      // depth: the game's own, of another size; found by its share of the picture
layout(push_constant) uniform P { vec2 size; float to_z, add_z, focus, circle, most, of, look; };      // 1 / (depth * to_z + add_z): how far away, in parts of the far plane, as focus. circle: of things endlessly far away, most: the largest one, in pixels of this picture
const int LOOKS = 128;
float far_of(vec2 uv) { ivec2 n = textureSize(depth, 0); return 1.0 / max(texelFetch(depth, clamp(ivec2(uv * vec2(n)), ivec2(0), n - 1), 0).r * to_z + add_z, 1e-6); }
float circle_at(float z) { return min(abs(1.0 - focus / max(z, 1e-9)) * circle, most); }
vec3 light_at(vec2 uv) { return pow(max(textureLod(scene, uv, 0).rgb, vec3(0)), vec3(2.2)); }
void main() {
    vec2 one = 1.0 / size, uv = gl_FragCoord.xy * one; float z = far_of(uv), own = circle_at(z); vec3 c = light_at(uv);
    float inner = min(circle, most), n_of = max(of, 1.0), turn = of > 0.0 ? 0.0 : fract(52.9829189 * fract(dot(floor(gl_FragCoord.xy), vec2(0.06711056, 0.00583715)))) * 6.2831853, area = max(own * own, 0.25); vec3 sum = c / area; float all = 1.0 / area; const float HALF = float(LOOKS / 2);
    for (int i = 0; i < LOOKS; i++) {
        bool outer = i >= LOOKS / 2; float n = (float(outer ? i - LOOKS / 2 : i) * n_of + look + 0.5) / (HALF * n_of), r = outer ? sqrt(mix(inner * inner, most * most, n)) : sqrt(n) * inner, part = (outer ? most * most - inner * inner : inner * inner) / HALF, a = fract((float(i) * n_of + look) * 0.381966011) * 6.2831853 + turn; if (part <= 0.0) continue;
        vec2 at = uv + vec2(cos(a), sin(a)) * r * one; if (any(lessThan(at, vec2(0))) || any(greaterThan(at, vec2(1)))) continue;
        float q = far_of(at), k = circle_at(q); if (q > z * 1.02) k = min(k, own); float w = smoothstep(r - 1.0 - most * 0.02, r + 1.0, k); if (w <= 0.0) continue; w *= part / (0.32 * max(k * k, 0.25)); sum += light_at(at) * w; all += w;
    }
    colour = vec4(pow(sum / all, vec3(1.0 / 2.2)), 1);
}
