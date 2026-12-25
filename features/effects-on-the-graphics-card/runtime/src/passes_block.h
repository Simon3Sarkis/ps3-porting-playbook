// The numbers of one view (the whole picture, or in split screen the part of one player: the passes run once for each) for the effect passes (passes.h). The same text is read by the C++ compiler and by the shaders (std140), so it holds vec4 and arrays of vec4 only.
#ifdef __cplusplus
struct alignas(16) vec4 { float x, y, z, w; };
struct Block {
#else
layout(set = 0, binding = 12, std140) uniform Block {
#endif
    vec4 size;            // w, h: the view's pixels; s = h / view.w; wide = (w / h) / (view.z / view.w), 1 on the console's shape
    vec4 pixel;           // 1 / w, 1 / h, 1 / half w, 1 / half h      (half = w / 2, h / 2, rounded up)
    vec4 glow_size;       // w, h of BRIGHT and GLOW0 (h is view.w / 2), 1 / w, 1 / h
    vec4 depth_to_z;      // 22: scale, offset  (01964430 + 0C, + 10)
    vec4 ao;              // 33: radius, range, strength (01964380 + 08, 0C, 18), -
    vec4 ao_blur;         // 32: K as the game has it (divide by s!), C (01964400 + 0C, 10), -, -
    vec4 view;            // 23: 0195C0B0: 00 viewport x, y, w, h (whole numbers there): the view in the console's pixels. 1280x704 alone, 1024x352 for two, 640x352 for three and four
    vec4 origin;          // x, y of the view's first pixel in the pictures that are handed in (COLOUR, SUN, DEPTH, NUMBERS); z, w: in SMOKE
    vec4 whole_pixel;     // 1 / w, 1 / h of COLOUR .. NUMBERS
    vec4 alone;           // first and last place in COLOUR .. NUMBERS that is this view's alone (with an odd size two views share the pixels between them); at the picture's own right and lower end one more
    vec4 alone_smoke;     // the same in SMOKE
    vec4 parts;           // 13: the 64 brightnesses are shared by the views: w of a tile in BRIGHT's pixels, tiles in a row, rows, the view's first tile
    vec4 corner00, corner01, corner10, camera;    // 10 upper left, 20 lower left, 30 upper right, 40
    vec4 speed;           // 58 k, 5C dead zone D, 60 limit L, 0
    vec4 ramps;           // 64 f1, 68 f0, 6C n0, 70 n1
    vec4 tone;            // 13: exposure, 16 * T, 16 * cap, 1 when the debug byte + 0C is set (0195BFB0 + 10, 14, 18)
    vec4 motion;          // 24: 0195C040: byte 13 (on), byte 12 (debug view); samples each way at most (option), 0
    vec4 film;            // 34: 0195BDF0: 14 A, 18 B, 1C C, 20 D
    vec4 film2;           // 24 E, 28 F, 10 W, 0C strength of the glow
    vec4 tint;            // 2C, 30, 34 colour; 38 saturation
    vec4 corner;          // 0195BE40 colour of the picture's corners; strength of the lens reflections (00F5A400, 0.05 in the game's data)
    vec4 options_a[2];    // free for gpu-effects-a
    vec4 options_b[2];    // free for gpu-effects-b
    vec4 lens[8];         // 20: 0194B410: r, g, b, size
    vec4 samples[256];    // 33: 00F5A770: dx, dy (as floats), dz, thin; index (y & 3) * 64 + k * 4 + (x & 3), the + 2 of the row is NOT in here
    vec4 matrices[512];   // 23: 0195C2B0: 128 x four rows as they stand in memory
    vec4 curve[256];      // 34: 0194CA00: 4096 bytes, entry i = byte i & 3 of the bits (floatBitsToUint) of number i / 4, lowest byte first
#if defined(__cplusplus) || defined(LOOK)      // only post_look.comp knows of it: the other shaders stay as they are
    vec4 look[6];         // post_look.comp: 0, 1 the colours (colour.h), 2, 3 the photo mode (photo_look.glsl), 4: where white goes, black level, 1 with a photo look, 0; 5: light above white: how much, colour, from where, fire (hdr.h)
#endif
#ifdef __cplusplus
};
static_assert(sizeof(Block) == 16 * (36 + 256 + 512 + 256 + 6));
#else
};
#endif
