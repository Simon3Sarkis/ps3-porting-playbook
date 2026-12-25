// The looks of the photo mode, behind the player's colours: for SDR and HDR alike. light: linear, 1.0 = the white of an SDR picture, more in HDR. uv: 0 .. 1 over the picture.
// a: grey, warm (+) or cold (-), faded, hard; b: dark corners, grain, scratches, -. All 0 .. 1 (warm or cold -1 .. 1). At 0 each part does nothing at all
float photo_dice(vec2 p) { return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715))) + fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453)); }
vec3 photo_look(vec3 light, vec2 uv, vec4 a, vec4 b) {
    float y = dot(light, vec3(0.2126, 0.7152, 0.0722)); light = mix(light, vec3(y), a.x);
    if (a.y != 0.0) { vec3 t = a.y > 0.0 ? vec3(1.13, 0.99, 0.72) : vec3(0.80, 0.98, 1.28); light *= mix(vec3(1), t / dot(t, vec3(0.2126, 0.7152, 0.0722)), abs(a.y)); }
    if (a.w != 0.0) light *= pow(clamp(max(y, 1e-5) / 0.18, 0.02, 4.0), a.w * 0.45);       // around middle grey: darker below, brighter above
    if (a.z != 0.0) light = mix(light, light * 0.86 + vec3(0.0135, 0.0120, 0.0100), a.z);      // black is no longer black, white not quite white
    if (b.x != 0.0) { vec2 d = (uv - 0.5) * 2.0; light *= mix(1.0, 1.0 - 0.85 * smoothstep(0.25, 1.9, dot(d, d)), b.x); }
    vec2 cell = floor(uv * vec2(1920, 1080)); if (b.y != 0.0) { float n = photo_dice(cell) + photo_dice(cell + 61.0) - 1.0, m = clamp(y, 0.0, 1.0); light += light * n * b.y * 0.30 + n * b.y * 0.012 * (1.0 - m); }      // two dice: small steps are more frequent than large ones; most of it where it is neither black nor white
    if (b.z != 0.0) { float x = uv.x * 1920.0; for (int i = 0; i < 3; i++) { float at = photo_dice(vec2(i * 37 + 5, 11)) * 1920.0, w = 0.5 + 0.8 * photo_dice(vec2(i, 3)); light = mix(light, vec3(0.5 * max(y, 0.12) + 0.12), b.z * 0.35 * smoothstep(w + 0.6, w, abs(x - at)) * step(0.35, photo_dice(vec2(i, floor(uv.y * 14.0))))); } }
    return max(light, vec3(0));
}
