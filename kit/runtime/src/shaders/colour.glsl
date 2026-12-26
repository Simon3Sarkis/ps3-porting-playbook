// The colours of the scene (colour.h), and the light above white (hdr.h). Knows no game: whoever draws the finished scene includes it and calls, in this order,
//   colour_before(light)      on linear light in front of the game's own film curve: exposure and temperature
//   shine(..)                 HDR only: the light above white
//   colour_after(shown, ..)   behind the film curve, linear, 1 = white: contrast, highlights, shadows, gamma, saturation
//   to_code / black_level     the value for the display
// look0 .. look1: Numbers of colour.h. All curves work on the brightness and turn the colour with it, so no hue moves
const vec3 LUMA = vec3(0.2126, 0.7152, 0.0722); const float PIVOT = 0.46;
vec3 to_code(vec3 c) { return mix(1.055 * pow(max(c, vec3(1e-9)), vec3(1.0 / 2.4)) - 0.055, 12.92 * c, lessThanEqual(c, vec3(0.0031308))); }      // the display's curve (sRGB), going on above 1
float to_code(float c) { return c <= 0.0031308 ? 12.92 * c : 1.055 * pow(c, 1.0 / 2.4) - 0.055; }
float to_light(float c) { return c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4); }
vec3 colour_before(vec3 c, vec4 look0) { return c * look0.rgb; }
float colour_curve(float p, vec4 k) {                                  // k: gamma, contrast, highlights, shadows. As colour::curve in colour.h
    float q = p <= 1.0 ? PIVOT * pow(pow(p, k.x) / PIVOT, k.y) : PIVOT * pow(1.0 / PIVOT, k.y) * (1.0 + k.x * k.y * (p - 1.0));
    return q * (1.0 + k.z * smoothstep(0.35, 1.0, q)) * (1.0 + k.w * (1.0 - smoothstep(0.0, 0.55, q)));
}
// white: what the curve makes of 1. With hdr the light goes on above it; else a shoulder brings it back to 1, and a colour that is too strong for the display is made paler, not cut off
vec3 colour_after(vec3 c, vec4 look0, vec4 look1, float white, bool hdr) {
    float y = dot(c, LUMA); if (look1 != vec4(1, 1, 0, 0) && y > 1e-6) { float p = colour_curve(to_code(y), look1); if (!hdr && white > 1.0) p /= 1.0 + (white - 1.0) * pow(p / white, min(3.0, 1.0 + 0.9 / (white - 1.0)));      /* the exponent: so that it never turns back */
        float z = to_light(max(p, 0.0)); c *= z / y; y = z; }
    if (look0.w != 1.0) c = max(y + (c - y) * look0.w, vec3(0));
    float m = max(c.r, max(c.g, c.b)); if (!hdr && m > 1.0) c = y >= 1.0 ? vec3(1) : y + (c - y) * ((1.0 - y) / (m - y)); return c;
}
vec3 black_level(vec3 code, float k) { return k == 0.0 ? code : k > 0.0 ? code + 0.12 * k * pow(max(1.0 - code, vec3(0)), vec3(3)) : max(code + 0.1 * k * (1.0 - min(code, vec3(1))), vec3(0)); }
// The light above white. x: brightest colour of the light with nothing cut off, 1 = what the film curve makes full white. from: up to here the game's own picture; at, slope: value and steepness of the film curve there.
// Our curve leaves the film curve without a corner and goes on in a straight line whose steepness grows from slope to slope * (1 + k)
float shine(float x, float from, float at, float slope, float k) { float d = max(x - from, 0.0); return at + slope * (d + k * d * d / (d + 0.5)); }
float noise(vec2 p) { return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715)))); }       // spread evenly over 0 .. 1 in every small neighbourhood: against steps in skies
