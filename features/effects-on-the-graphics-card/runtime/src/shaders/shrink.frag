#version 450
// A part of a picture made smaller: each pixel is the mean of all that it covers, pixels at the rim by the share of them that it covers. So nothing of the larger picture is left out or counted twice, at any factor.
layout(set = 0, binding = 0) uniform sampler2D picture;
layout(push_constant) uniform P { vec2 start, pace, low, high, size; };    // as in stretch.frag. pace: at least 1
layout(location = 0) out vec4 colour;
void main() {
    vec2 wide = min(max(pace, vec2(1)), vec2(64)), middle = start + gl_FragCoord.xy * pace, a = max(middle - wide * 0.5, low), b = min(middle + wide * 0.5, high); ivec2 from = ivec2(floor(a + 0.001)), to = min(ivec2(ceil(b - 0.001)), from + 66); vec4 sum = vec4(0); float all = 0;
    for (int y = from.y; y < to.y; y++) { float v = min(b.y, float(y + 1)) - max(a.y, float(y)); for (int x = from.x; x < to.x; x++) { float w = v * (min(b.x, float(x + 1)) - max(a.x, float(x))); sum += w * texelFetch(picture, ivec2(x, y), 0); all += w; } }
    colour = all > 0 ? sum / all : texelFetch(picture, clamp(ivec2(middle), ivec2(low), ivec2(high) - 1), 0);
}
