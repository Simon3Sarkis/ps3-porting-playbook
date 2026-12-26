// What moved, in a game with one matrix from the thing to the screen (moves.cpp, MoveMark::product). Two made-up pictures with a camera that turns, a wall, a thing that slides, two bodies whose points lie elsewhere every time, a sky with another depth and a weapon in the hands. No card, no game.
#include "../../runtime/src/moves.h"
#include "../../runtime/src/photo_hooks.h"
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>
namespace tmx::rt { void log(const char*, ...) {} }
namespace tmx::rt::gpu { bool scene_two_samples = false, scene_marked = true; }
using namespace tmx::rt::gpu; static int bad, done;
static void right(bool x, const char* what) { done++; if (!x) { bad++; printf("BAD %s\n", what); } }
struct M { float m[4][4]; };                                           // as the game's constants stand: what each axis becomes; a point is x * m[0] + y * m[1] + z * m[2] + m[3]
static M times(const M& a, const M& b) { M r; for (int i = 0; i < 4; i++) for (int k = 0; k < 4; k++) { double x = 0; for (int j = 0; j < 4; j++) x += (double)a.m[i][j] * b.m[j][k]; r.m[i][k] = (float)x; } return r; }      // first a, then b
static M place(float x, float y, float z, float turn = 0) { const float c = cosf(turn), s = sinf(turn); return { { { c, s, 0, 0 }, { -s, c, 0, 0 }, { 0, 0, 1, 0 }, { x, y, z, 1 } } }; }
static M lens(float up, float wide, float near_, float far_) { const float a = far_ / (far_ - near_); return { { { up / wide, 0, 0, 0 }, { 0, 0, a, 1 }, { 0, up, 0, 0 }, { 0, 0, -near_ * a, 0 } } }; }      // looks along y, z is up
static std::unique_ptr<State> s = std::make_unique<State>(); static VertexPlace where; static u32 number;
static void draw(const M& own, const M& camera, u32 program, u32 at, u32 triangles, float other = 0) {
    const M p = times(own, camera); memcpy(s->constants[256], p.m, 64); memcpy(s->constants[260], own.m, 64); s->constants[467][0] = other; s->reg[0x1680 >> 2] = at; s->reg[0x1740 >> 2] = 0x1832; s->reg[0x181C >> 2] = 0x1000 * program; const Primitive part{ .first = 0, .count = triangles }; VertexBlock b{}; b.attribute[0][0] = (s32)at; b.first_index = (s32)number; Again g{}; g.indexed = true; g.base = 7; g.block = number++;
    moves_note(*s, where, program, 1, true, std::span<const Primitive>(&part, 1), g, b);
}
int main() {
    move_mark.product = 256; move_mark.own = 260; for (u32 k = 256; k < 260; k++) where.fixed[k >> 6] |= 1ull << (k & 63); where.fixed[467 >> 6] |= 1ull << (467 & 63); where.known = true; moves_on = true; s->constants[467][0] = 0;
    const M l = lens(2.4142f, 16.f / 9, 0.1f, 500), sky = lens(2.4142f, 16.f / 9, 0.5f, 900), hand = lens(3.7f, 16.f / 9, 0.05f, 50), one = place(0, 0, 0); const M views[2] = { times(place(-100, 40, -2), place(0, 0, 0, 0.30f)), times(place(-100.4f, 40.1f, -2), place(0, 0, 0, 0.33f)) }; std::vector<u32> of[2];
    const auto picture = [&](int k, bool new_thing) {
        const M c = times(views[k], l), h = times(views[k], hand); number = 100 * (u32)k; draw(one, times(views[k], sky), 1, 0x100, 9); moves_part++;
        draw(one, c, 2, 0x200, 50); draw(one, c, 2, 0x300, 60); draw(place(110, -20, 1, 0.5f), c, 3, 0x400, 30); draw(place(120.f + (float)k * 0.2f, -20, 1), c, 4, 0x500, 30);      // 1, 2 walls; 3 a thing that stands; 4 one that slides
        const u32 at = 0x9000 + 0x4000 * (u32)k; if (k) { draw(place(130.1f, -10, 0), c, 5, at + 0x800, 80); draw(place(105.1f, -12, 0), c, 5, at, 80); } else { draw(place(105, -12, 0), c, 5, at, 80); draw(place(130, -10, 0), c, 5, at + 0x800, 80); }      // 5, 6 two bodies of the same kind, the other way round in the second picture
        draw(one, c, 6, 0x600, 20, (float)k); if (new_thing) draw(place(111, -21, 1), c, 7, 0x700, 12); moves_part++;      // 7 a flag: a constant for the wind; perhaps 8, new
        const M in_hand = times(place(0.2f, 0.5f, -0.2f), [&] { M i = views[k]; M r = place(0, 0, 0); for (int a = 0; a < 3; a++) for (int b = 0; b < 3; b++) r.m[a][b] = i.m[b][a]; for (int b = 0; b < 3; b++) { r.m[3][b] = 0; for (int a = 0; a < 3; a++) r.m[3][b] -= i.m[3][a] * i.m[b][a]; } return r; }());
        draw(in_hand, h, 8, 0x800 + 0x40000 * (u32)k, 70); if (new_thing) draw(in_hand, h, 9, 0x900, 5); };
    picture(0, false); moves_picture(); moves_part = 0; picture(1, true); MoveCamera c; const std::vector<Moved>& f = moves_found(c); right(c.both, "both cameras are known"); double back[4][4];
    const M now = times(views[1], l), was = times(views[0], l); float worst = 0; for (int i = 0; i < 4; i++) for (int k = 0; k < 4; k++) worst = std::max({ worst, fabsf(c.now[k][i] - now.m[i][k]), fabsf(c.was[k][i] - was.m[i][k]) }); right(worst < 1e-3f, "the cameras are those of the world, not of the sky or the weapon"); right(moves_inverse(c.now, back), "the camera can be turned round");
    auto find = [&](u32 block) -> const Moved* { for (auto& m : f) if (moves_again(m.again).block == block) return &m; return nullptr; }; auto before = [&](u32 block) { const Moved* m = find(block); return m && m->before != ~0u ? moves_stream(m->before, true).first : -1; };
    right(!find(100), "the sky is still"); right(!find(101) && !find(102) && !find(103), "what stands is still although the camera moves"); right(before(104) == 4, "the thing that slides"); right(before(105) == 6 && before(106) == 5, "each body is compared with itself, though its points lie elsewhere and the order is another one"); right(before(107) == 7, "a constant of its own moves it"); right(!find(108), "a new thing in the world counts as still");
    right(before(109) == 8, "the weapon, always"); const Moved* n = find(110); right(n && n->before == ~0u && !n->count, "something new in the hands: it stands still on the screen"); right(f.size() == 6, "nothing else"); right(find(104) && find(104)->part == 1 && find(109) && find(109)->part == 2, "before and after the depth was cleared");
    if (const Moved* m = find(104)) { float p[4][4] = {}; for (u32 k = 0; k < m->count; k++) { const u32 to = moves_slots()[m->slots + k]; if (to >= 256 && to < 260) memcpy(p[to - 256], moves_values()[m->values + k], 16); } const M w = times(place(120, -20, 1), was); right(!memcmp(p, w.m, 64), "it is drawn once more with the matrix of the last picture"); }
    const float view[8] = { 1, -1, 1, 0, 0, 0, 0, 0 }; float a, b, angle; right(moves_lens_of(c, view, a, b, angle) && fabsf(a - 0.1f) < 1e-3f && fabsf(b - 500) < 25 && fabsf(angle - 2 * atanf(1 / 2.4142f)) < 1e-3f, "near, far and the angle come out of the camera"); printf("near %.4f far %.1f angle %.4f\n", a, b, angle);
    moves_picture(); moves_part = 0; draw(place(105, -12, 0), now, 5, 0x9000, 80); right(moves_found(c).size() == 0 && c.both, "a camera from a thing with a matrix of its own, when nothing else is drawn");
    // nothing lies in the world as it is: the first is the sky, the others agree. Nothing moves, only the weapon is looked at always; and two things of one kind go on, each from its own place
    const auto still = [&](float x0, float x1) { number = 300; draw(place(3, 3, 0, 0.2f), times(views[0], sky), 1, 0x100, 9); moves_part++; draw(place(110, -20, 1, 0.5f), was, 3, 0x400, 30); draw(place(112, -20, 1, 0.1f), was, 4, 0x500, 30); draw(place(x0, 0, 0, 0.1f), was, 5, 0x600, 30); draw(place(x1, 0, 0, 0.1f), was, 5, 0x600, 30); moves_part++; draw(place(100, -40, 2, 0.3f), times(views[0], hand), 8, 0x800, 70); };
    for (int i = 0; i < 2; i++) { moves_picture(); moves_part = 0; if (i) still(120.9f, 122); else still(120, 121); } const std::vector<Moved>& g = moves_found(c); worst = 0; for (int i = 0; i < 4; i++) for (int k = 0; k < 4; k++) worst = std::max(worst, fabsf(c.now[k][i] - was.m[i][k])); right(worst < 0.02f, "the camera that most agree with, not the first one");
    auto from = [&](u32 block) { for (auto& m : g) if (moves_again(m.again).block == block) return m.before == ~0u ? -2 : (int)moves_stream(m.before, true).first; return -1; }; right(from(305) == 305, "a weapon that keeps still is drawn all the same"); right(from(303) == 304 && from(304) == 303, "two of one kind never come from the same one"); right(g.size() == 3, "the rest is still");
    printf("%d checks, %d wrong\n", done, bad); return bad != 0;
}
