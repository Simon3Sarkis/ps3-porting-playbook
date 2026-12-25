// The second half of the picture effects on the graphics card: distance and occlusion (22, 33, 32), velocity (23), glow and lens (11, 18, 35, 20), final colours (34). See passes.h; each shader says what it does.
#include "places.h"
#include "passes.h"
#include "post_b_shaders.h"
#include "post_look_shaders.h"
#include <algorithm>
#include <cmath>
namespace tmx::rt::gpu::post {
static constexpr s32 kAcross[2] = { 1, 0 }, kDown[2] = { 0, 1 };
static constexpr float kCornerX = 1.1f * 1.4142f / 2, kCornerY = 0.8f * 1.4142f / 2;             // where the picture's corners are for the darkening: the same (664FE8, constants 664FD4 and 00F57910)
static std::span<const u32> code(const u32* p, size_t n) { return { p, n }; }
#define CODE(n) code(k_post_##n##_comp, std::size(k_post_##n##_comp))
std::span<const std::span<const u32>> codes_b() { static const std::span<const u32> all[] = { CODE(half), CODE(occlusion), CODE(occlusion_blur), CODE(neutral), CODE(velocity), CODE(blur), CODE(halve), CODE(add), CODE(lens), CODE(final) }; return all; }
void half_depth(Frame& f) { run(f, CODE(half), { DEPTH }, { HALF_Z }); stamp(f, "half depth"); }
void occlusion(Frame& f) {
    if (!f.options.occlusion || f.block.ao.z == 0) { run(f, CODE(neutral), {}, { OCCLUSION }); return; }
    run(f, CODE(occlusion), { HALF_Z }, { OCCLUSION }); stamp(f, "occlusion"); for (int round = 0; round < 2; round++) { run(f, CODE(occlusion_blur), { OCCLUSION, HALF_Z }, { OCCLUSION2 }, Push(kAcross[0], kAcross[1])); run(f, CODE(occlusion_blur), { OCCLUSION2, HALF_Z }, { OCCLUSION }, Push(kDown[0], kDown[1])); } stamp(f, "occlusion blur");
}
void occlusion_blur(Frame& f, u32 i) { const s32* d = i & 1 ? kDown : kAcross; run(f, CODE(occlusion_blur), { i & 1 ? OCCLUSION2 : OCCLUSION, HALF_Z }, { i & 1 ? OCCLUSION : OCCLUSION2 }, Push(d[0], d[1])); }
void velocity(Frame& f) { run(f, CODE(velocity), { DEPTH, NUMBERS }, { f.up ? UP_SPEED : VELOCITY }); stamp(f, "velocity"); }
static void blur(Frame& f, Pic from, Pic between, Pic to) { run(f, CODE(blur), { from }, { between }, Push(kAcross[0], kAcross[1])); run(f, CODE(blur), { between }, { to }, Push(kDown[0], kDown[1], 1.0f)); }
// The game's order. The pictures get smaller by halving the blurred one and blurring again, then the small ones are added up; the reflections are made of the 1/4 picture and blurred like a small glow.
void glow(Frame& f) {
    if (!f.options.glow) return;                                                                 // final_colours does not read it then
    blur(f, BRIGHT, GLOW_A0, GLOW0); run(f, CODE(halve), { GLOW0 }, { GLOW1 }); blur(f, GLOW1, GLOW_A1, GLOW1); run(f, CODE(halve), { GLOW1 }, { GLOW2 }); blur(f, GLOW2, GLOW_A2, GLOW2); run(f, CODE(halve), { GLOW2 }, { GLOW3 }); blur(f, GLOW3, GLOW_A3, GLOW3);
    run(f, CODE(add), { GLOW3 }, { GLOW2 }); run(f, CODE(add), { GLOW2 }, { GLOW1 });
    if (f.options.lens && f.block.corner.w > 0) { run(f, CODE(lens), { GLOW2 }, { LENS }); blur(f, LENS, LENS_A, LENS); run(f, CODE(halve), { LENS }, { GLOW3 }); blur(f, GLOW3, GLOW_A3, GLOW3); blur(f, GLOW3, GLOW_A3, GLOW3); run(f, CODE(add), { GLOW3 }, { LENS }); run(f, CODE(add), { LENS }, { GLOW1 }); }
    run(f, CODE(add), { GLOW1 }, { GLOW0 }); stamp(f, "glow, lens");
}
void glow_add(Frame& f, Pic from, Pic to, bool barrier) { run(f, CODE(add), { from }, { to }, Push(), barrier); }
void glow_lens(Frame& f, Pic from, Pic to) { run(f, CODE(lens), { from }, { to }); }
Push final_numbers(const Frame& f) { return Push(f.options.glow ? 1.0f : 0.0f, 0.0f, kCornerX, kCornerY); }
std::span<const std::span<const u32>> codes_look() { static const std::span<const u32> all[] = { CODE(look), code(k_post_look_comp_ONE, std::size(k_post_look_comp_ONE)), code(k_post_look_comp_LIGHT, std::size(k_post_look_comp_LIGHT)), code(k_post_look_edges_comp, std::size(k_post_look_edges_comp)), code(k_post_smooth_comp_LIGHT, std::size(k_post_smooth_comp_LIGHT)) }; return all; }
bool looked(const Frame& f) { const vec4* l = f.block.look; return f.options.light || l[0].x != 1 || l[0].y != 1 || l[0].z != 1 || l[0].w != 1 || l[1].x != 1 || l[1].y != 1 || l[1].z != 0 || l[1].w != 0 || l[4].y != 0 || l[4].z != 0; }
void final_colours(Frame& f) {
    if (looked(f)) {
        Push p = final_numbers(f); const float in = f.up && f.up->done ? 1.0f : 0.0f; memcpy(&p.v[4], &in, 4);      // 1: the smoke is in the picture already
        if (f.options.light) { run(f, codes_look()[2], { TONED, GLOW0, before_tone(f), HAZE }, { FINAL, SHINE }, p); light_shown = SHINE; } else run(f, codes_look()[one_size() ? 1 : 0], { one_size() ? TONED4 : TONED, GLOW0 }, { FINAL }, p); stamp(f, "final colours"); return;
    }
    run(f, CODE(final), { TONED, GLOW0 }, { FINAL }, final_numbers(f)); stamp(f, "final colours"); }
// The game (66BBE8) sorts the 64, leaves out a quarter at each end and moves its exposure 4 % of the way to log2(1 + 0.8 / L), L = 2^mean - 1. So these numbers hold it still: L = 0.8 / (2^exposure - 1)
bool brightness_to_game(u8* g, u32 turn, float exposure) { return brightness_to_game(g, turn, &exposure, 1); }
bool brightness_to_game(u8* g, u32 turn, const float* exposures, u32 views, bool use) {
    float v[64]; bool there = use && sums(turn, v); for (float x : v) there = there && x >= 0 && x < 64; if (!there) for (u32 i = 0; i < 64; i++) v[i] = std::log2(1 + 0.8f / (std::exp2(std::clamp(exposures[i * views / 64], 0.25f, 4.0f)) - 1));
    for (u32 i = 0; i < 64; i++) { u32 x; memcpy(&x, &v[i], 4); x = _byteswap_ulong(x); memcpy(g + AT(0x00F5A640) + 4 * i, &x, 4); } return there;
}
}
