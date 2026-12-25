#version 450
// A part of a picture, stretched. Coordinates are clamped to the part, so that nothing from outside is mixed in.
layout(set = 0, binding = 0) uniform sampler2D picture;
layout(push_constant) uniform P { vec2 start, pace, low, high, size; };    // in texels of the source: start + gl_FragCoord * pace
layout(location = 0) out vec4 colour;
void main() { colour = textureLod(picture, clamp(start + gl_FragCoord.xy * pace, low + 0.5, high - 0.5) / size, 0.0); }
