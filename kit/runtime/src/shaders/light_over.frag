#version 450
// For a game that takes its scene to the screen with one draw, through a table (scene_place, light_scene.inc): what the game made of it, and on top what the scene has above white. The table's last step stands for white; above it the light goes on by itself, each colour for its own, so a bright orange stays orange
layout(set = 0, binding = 0) uniform sampler2D picture; layout(set = 0, binding = 1) uniform sampler2D scene; layout(location = 0) out vec4 colour;
layout(push_constant) uniform P { vec2 part; };      // how much of the scene's image is the picture
void main() { vec2 at = gl_FragCoord.xy / vec2(textureSize(picture, 0)) * part; colour = vec4(texelFetch(picture, ivec2(gl_FragCoord.xy), 0).rgb * max(textureLod(scene, at, 0.0).rgb, vec3(1)), 1); }
