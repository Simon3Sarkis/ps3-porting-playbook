#version 450
layout(set = 0, binding = 0) uniform sampler3D t;
layout(set = 0, binding = 1, std430) buffer O { vec4 o[]; };
layout(push_constant) uniform P { uint w, h; float level; float at; };      // at: the slice, 0..1
void main() { uvec2 p = uvec2(gl_FragCoord.xy); o[p.y * w + p.x] = textureLod(t, vec3((vec2(p) + 0.5) / vec2(w, h), at), level); }
