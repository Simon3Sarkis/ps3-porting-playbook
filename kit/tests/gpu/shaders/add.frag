#version 450
// Reads the picture that is being drawn into
layout(set = 0, binding = 3) uniform sampler2D t;
layout(location = 0) out vec4 o;
void main() { o = 1.0 - texelFetch(t, ivec2(gl_FragCoord.xy), 0); }
