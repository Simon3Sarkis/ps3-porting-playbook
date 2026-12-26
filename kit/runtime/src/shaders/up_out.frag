#version 450
// The upscaler's picture, light again made into the game's colours, into the place where the game goes on with it. Its fourth number is the scene's own
layout(set = 0, binding = 0) uniform sampler2D large; layout(set = 0, binding = 1) uniform sampler2D scene;
layout(push_constant) uniform P { vec2 size, unused; uint show; };       // show: tests, 1 the way of each pixel as colours
layout(location = 0) out vec4 colour;
void main() { vec2 at = gl_FragCoord.xy / size; vec3 c = texelFetch(large, ivec2(gl_FragCoord.xy), 0).rgb; colour = vec4(pow(clamp(c, 0.0, 1.0), vec3(1.0 / 2.2)), textureLod(scene, at, 0.0).a); if (show == 1u) colour = vec4(clamp(textureLod(scene, at, 0.0).rg * 0.05 + 0.5, 0.0, 1.0), 0.5, 1.0); }
