#version 450
// Reads every pixel of a texture through its sampler, the way the game's programs do
layout(set = 0, binding = 0) uniform sampler2D t;
layout(set = 0, binding = 1, std430) buffer O { vec4 o[]; };
layout(push_constant) uniform P { uint w, h; float level; };
void main() { uvec2 p = uvec2(gl_FragCoord.xy); o[p.y * w + p.x] = textureLod(t, (vec2(p) + 0.5) / vec2(w, h), level); }
