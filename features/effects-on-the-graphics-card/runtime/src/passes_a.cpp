// The first half of the picture effects on the graphics card: light and smoke (14), blur by distance (17), motion blur (24), smoke, exposure and bright part (13), edges; and all passes in their order. See passes.h; each shader says what it does.
#include "passes.h"
#include "post_a_shaders.h"
namespace tmx::rt::gpu::post {
#define CODE(n) std::span<const u32>(k_post_##n##_comp)
std::span<const std::span<const u32>> codes_a() { static const std::span<const u32> all[] = { CODE(photo_soft), CODE(light), CODE(soft_down), CODE(soft_blur), CODE(soft_mix), CODE(tiles), CODE(motion), CODE(tone), CODE(bright), CODE(marks), CODE(edges_find), CODE(edges_blend), CODE(smooth_find), CODE(smooth) }; return all; }
std::span<const std::span<const u32>> codes_one() { static const std::span<const u32> all[] = { CODE(one_half), CODE(one_occlusion), CODE(one_light), CODE(one_velocity), CODE(one_soft), CODE(one_mix), CODE(one_motion), CODE(one_blur), CODE(one_final), CODE(one_blend), CODE(one_marks), CODE(one_first), CODE(one_runs), CODE(one_shade) }; return all; }
// The picture a pass starts from when the ones before it are switched off
static Pic lit(const Frame& f) { return f.up && f.up->done ? UP : LIGHT; }
static Pic soft(const Frame& f) { return f.options.distance_blur ? SOFT : lit(f); }
static Pic moved(const Frame& f) { return f.options.motion_blur ? MOVED : soft(f); } Pic before_tone(const Frame& f) { return moved(f); }
void light_and_smoke(Frame& f) { run(f, CODE(light), { COLOUR, SUN, DEPTH, OCCLUSION, SMOKE }, { LIGHT, HAZE }); stamp(f, "light, smoke"); }
void photo_soft(Frame& f) {
    const Options& o = f.options; const Pic from = lit(f); run(f, CODE(photo_soft), { from, DEPTH }, { SOFT }, Push(o.lens_focus, o.lens_circle, o.lens_most, 0.0f, o.lens_of, o.lens_look)); if (from == LIGHT) run(f, CODE(photo_soft), { HAZE, DEPTH }, { MOVED }, Push(o.lens_focus, o.lens_circle, o.lens_most, 1.0f, o.lens_of, o.lens_look), false); stamp(f, "unsharp for a photo");
}
static bool lens(const Frame& f) { return f.options.distance_blur && f.options.lens_circle > 0; }
void distance_blur(Frame& f) {
    if (lens(f)) return photo_soft(f);
    run(f, CODE(soft_down), { lit(f), VELOCITY }, { A0 }); run(f, CODE(soft_blur), { A0 }, { A1 }, Push(1.0f, 0.0f, 0.0f)); run(f, CODE(soft_blur), { A1 }, { A2 }, Push(0.0f, 1.0f, 1.0f)); run(f, CODE(soft_mix), { lit(f), VELOCITY, A2 }, { SOFT }); stamp(f, "distance blur");
}
void motion_blur(Frame& f) {
    if (f.block.size.z == 1) { const u32 across = ((u32)f.block.size.x + 63) / 64; run(f, CODE(tiles), { VELOCITY, A3 }, { A5 }, across, (u32)f.block.size.y, Push(0)); run(f, CODE(tiles), { VELOCITY, A5 }, { A3 }, across, ((u32)f.block.size.y + 87) / 88, Push(1)); } run(f, CODE(motion), { soft(f), VELOCITY, A3 }, { MOVED }); stamp(f, "motion blur");
}
void tone(Frame& f) { const Pic haze = lens(f) && !(f.up && f.up->done) ? MOVED : HAZE; const Push smoke(f.up && f.up->done ? 1.0f : 0.0f);      /* 1: it is in the picture already */ run(f, CODE(tone), { moved(f), haze }, { TONED }, smoke); run(f, CODE(bright), { moved(f), haze }, { BRIGHT }, smoke, false); stamp(f, "exposure, bright part"); }
// The columns first, then the rows, both with the marks of the picture as it was
void edges(Frame& f) {
    if (f.options.edges == 2) { run(f, CODE(smooth_find), { FINAL }, { A3 }); run(f, CODE(smooth), { FINAL, A3 }, { SMOOTH }); if (f.options.light) { run(f, codes_look()[4], { SHINE, A3 }, { SHINE2 }); light_shown = SHINE2; } stamp(f, "edges"); return; }
    run(f, CODE(marks), { FINAL }, { A3 }); for (s32 rows = 0; rows < 2; rows++) { run(f, CODE(edges_find), { A3 }, { A5 }, Push(rows)); run(f, CODE(edges_blend), { rows ? A4 : FINAL, A5 }, { rows ? SMOOTH : A4 }, Push(rows)); if (f.options.light) run(f, codes_look()[3], { rows ? SHINE2 : SHINE, A5 }, { rows ? SHINE : SHINE2 }, Push(rows)); } stamp(f, "edges");
}
static void glow_one(Frame& f) {                                       // glow() in passes_b.cpp, across and down in one, halving and blurring too
    const auto blur = [&](Pic from, Pic to, u32 halve, bool barrier = true) { run(f, CODE(one_blur), { from }, { to }, size_of(to).w, size_of(to).h, Push(halve ? 1.0f : 0.0f), barrier, 16); }; const bool lens = f.options.lens && f.block.corner.w > 0;
    blur(BRIGHT, GLOW0, 0); blur(GLOW0, GLOW1, 1); blur(GLOW1, GLOW2, 1); blur(GLOW2, GLOW3, 1); glow_add(f, GLOW3, GLOW2); if (lens) glow_lens(f, GLOW2, LENS_A);
    glow_add(f, GLOW2, GLOW1, !lens); if (lens) { blur(LENS_A, LENS, 0); blur(LENS, GLOW3, 1); blur(GLOW3, GLOW_A3, 0); glow_add(f, GLOW_A3, LENS); glow_add(f, LENS, GLOW1); } glow_add(f, GLOW1, GLOW0); stamp(f, "glow, lens");
}
// Everything at the console's own size: the same picture with less work. Passes that need only the pixel itself are one, a light is four bytes, and what does not wait for each other runs beside each other
static Pic one(Frame& f) {
    const Options& o = f.options; const Size apart = size_of(APART); const bool shade = o.occlusion && f.block.ao.z != 0, moves = o.distance_blur || o.motion_blur;
    run(f, CODE(one_half), { DEPTH }, { HALF_Z, FARTHEST, APART, TILES4 }); stamp(f, "half depth");
    if (shade) run(f, CODE(one_occlusion), { APART }, { OCCLUSION }, apart.w / 4, apart.h / 4, Push(), true, 8, 16); else occlusion(f); stamp(f, "occlusion"); if (moves) { run(f, CODE(one_velocity), { DEPTH, NUMBERS }, { WAY4, AMOUNT, TILES4 }, Push(o.motion_blur ? 1.0f : 0.0f), false); stamp(f, "velocity"); }
    if (shade) for (u32 i = 0; i < 4; i++) run(f, CODE(one_shade), { i & 1 ? OCCLUSION2 : OCCLUSION, HALF_Z }, { i & 1 ? OCCLUSION : OCCLUSION2 }, Push((i & 1) ^ 1, i & 1)); stamp(f, "occlusion blur");
    run(f, CODE(one_light), { COLOUR, SUN, DEPTH, OCCLUSION, SMOKE, FARTHEST }, { LIGHT4, HAZE4 }); stamp(f, "light, smoke");
    if (o.distance_blur) { run(f, CODE(one_soft), { LIGHT4, AMOUNT }, { FAR4 }, size_of(FAR4).w, size_of(FAR4).h, Push(), true, 16);
    run(f, CODE(one_mix), { AMOUNT, FAR4 }, { LIGHT4 }); stamp(f, "distance blur"); }
    run(f, CODE(one_motion), { LIGHT4, HAZE4, TILES4, WAY4 }, { TONED4, BRIGHT }, size_of(BRIGHT).w * 2, size_of(BRIGHT).h * 2, Push(o.motion_blur ? 1.0f : 0.0f)); stamp(f, "motion blur, exposure, bright part");
    if (o.glow) glow_one(f); if (looked(f)) final_colours(f); else { run(f, CODE(one_final), { TONED4, GLOW0 }, { FINAL }, final_numbers(f)); stamp(f, "final colours"); } if (!o.edges) return FINAL; if (o.edges == 2) { edges(f); return SMOOTH; }
    run(f, CODE(one_marks), { FINAL }, { MARKS4 }); run_list(f, CODE(one_first), { MARKS4 }, { A5, ROWS4 }, kFill); run_list(f, CODE(one_runs), { MARKS4 }, { A5, ROWS4 }, kUse); run(f, CODE(one_blend), { FINAL, A5 }, { A4 }, Push(0)); run(f, CODE(one_blend), { A4, ROWS4 }, { SMOOTH }, Push(1)); stamp(f, "edges"); return SMOOTH;
}
// Everything in the game's order; what is switched off is left out
Pic all(Frame& f) {
    if (one_size()) return one(f);
    const Options& o = f.options; half_depth(f); occlusion(f); light_and_smoke(f); if (f.up && enlarge(f)) ; else if (o.distance_blur || o.motion_blur) velocity(f); if (o.distance_blur) distance_blur(f); if (o.motion_blur) motion_blur(f); tone(f); glow(f); final_colours(f);
    if (!o.edges) return FINAL; edges(f); return SMOOTH;
}
}
