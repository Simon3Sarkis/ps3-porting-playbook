#version 450
layout(set = 0, binding = 0) uniform samplerCube t;
layout(set = 0, binding = 1, std430) buffer O { vec4 o[]; };
layout(push_constant) uniform P { uint w, h; float level; float at; };      // at: the face, 0..5 : +x -x +y -y +z -z
void main() {
    uvec2 p = uvec2(gl_FragCoord.xy); vec2 c = (vec2(p) + 0.5) / vec2(w, h) * 2.0 - 1.0; int f = int(at);
    vec3 d = f == 0 ? vec3(1, -c.y, -c.x) : f == 1 ? vec3(-1, -c.y, c.x) : f == 2 ? vec3(c.x, 1, c.y) : f == 3 ? vec3(c.x, -1, -c.y) : f == 4 ? vec3(c.x, -c.y, 1) : vec3(-c.x, -c.y, -1);
    o[p.y * w + p.x] = textureLod(t, d, level);
}
