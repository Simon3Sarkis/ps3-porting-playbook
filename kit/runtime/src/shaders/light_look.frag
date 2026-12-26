#version 450
// The finished scene with its light above white (light_scene.inc) and the player's colours in it. In and out: the display's code, 1 = white; for HDR it goes on above. Neutral colours and hdr = 0 give the game's own picture
#extension GL_GOOGLE_include_directive : require
#include "colour.glsl"
#include "photo_look.glsl"
layout(set = 0, binding = 0) uniform sampler2D scene; layout(location = 0) out vec4 colour;
layout(push_constant) uniform P { vec4 look0, look1, photo0, photo1; float white, black, above; uint hdr; };      // above: how much of the light beyond white is shown, 1 = as the game works it out
void main() {
    vec3 c = colour_before(pow(max(texelFetch(scene, ivec2(gl_FragCoord.xy), 0).rgb, vec3(0)), vec3(2.2)), look0); bool light = hdr != 0u; float m = max(c.r, max(c.g, c.b));
    if (light) { if (m > 1.0) c *= (1.0 + (m - 1.0) * above) / m; } else c = min(c, vec3(1));
    if (look1 != vec4(1, 1, 0, 0) || look0.w != 1.0) c = colour_after(c, look0, look1, white, light);
    if (photo0 != vec4(0) || photo1 != vec4(0)) { c = photo_look(c, gl_FragCoord.xy / vec2(textureSize(scene, 0)), photo0, photo1); if (!light) c = min(c, vec3(1)); }      // a look of the photo mode
    c = black_level(pow(max(c, vec3(0)), vec3(1.0 / 2.2)), black); colour = vec4(light ? c : c + (noise(gl_FragCoord.xy) - 0.5) / 255.0, 1);
}
