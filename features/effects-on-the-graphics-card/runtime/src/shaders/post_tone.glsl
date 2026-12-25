// Program 13, for post_tone.comp and post_bright.comp: smoke over the picture, exposure. c: light; returns how much of its brightest channel goes into the glow (b) and that channel's limit (a)
layout(binding = 0) uniform sampler2D light; layout(binding = 1) uniform sampler2D haze;
vec3 with_smoke(ivec2 p) { if (push0.x != 0) return texelFetch(light, p, 0).rgb; vec4 s = texelFetch(haze, p, 0); return texelFetch(light, p, 0).rgb * (1.0 - s.a) + s.rgb; }
vec2 bright_part(vec3 c) { float m = max(c.r, max(c.g, c.b)), a = CONSOLE ? floor(m) + 1.0 : max(m + 0.5, 1.0); return vec2(clamp(a - tone.y, 0.0, tone.z), a); }
