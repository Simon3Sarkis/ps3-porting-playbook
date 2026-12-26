#version 450
// The way of a thing that moved by itself: from where a point of it is to where it was, in pixels of the scene, down is positive (the space of the vertex programs counts upwards)
layout(location = 0) in vec4 now_; layout(location = 1) in vec4 was_; layout(location = 2) flat in vec2 half_size;
layout(set = 0, binding = 3) uniform sampler2D scene;
layout(location = 0) out vec2 way;
// Only where the scene shows just this thing: leaves and fences are cards with holes, and what is seen through a hole is not theirs
void main() { float z = gl_FragCoord.z; if (abs(texelFetch(scene, ivec2(gl_FragCoord.xy), 0).r - z) > 1e-6 + 0.75 * (abs(dFdx(z)) + abs(dFdy(z)))) discard; way = was_.w > 0.0 ? clamp((was_.xy / was_.w - now_.xy / now_.w) * half_size * vec2(1, -1), vec2(-8000.0), vec2(8000.0)) : vec2(0.0); }
