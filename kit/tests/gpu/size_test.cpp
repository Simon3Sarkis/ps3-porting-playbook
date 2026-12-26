// How large the pictures are drawn (runtime/src/picture_size.h), without a graphics card:  size_test
#include "picture_size.h"
#include <cstdio>
using namespace tmx::rt::gpu; static int bad, all;
#define CHECK(x) (all++, (x) ? (void)0 : (void)(bad++, printf("line %d: %s\n", __LINE__, #x)))
static SizeWish wish(uint32_t lines, double scale, double shape = 0, uint32_t sw = 0, uint32_t sh = 0) { return { lines, scale, shape, true, sw, sh, 720 }; }
int main() {
    // what an older file may say
    CHECK(scale_kept(1) == 1 && scale_kept(1.25) == 1.25 && scale_kept(2) == 2 && scale_kept(2.25) == 2 && scale_kept(3) == 2 && scale_kept(4) == 2 && scale_kept(0) == 1 && scale_kept(-2) == 1 && scale_kept(0.5) == 0.5 && scale_kept(0.25) == 0.25 && scale_kept(0.1) == 0.25);
    // below 100 % only the scene gets smaller: everything else keeps the resolution, whatever its shape
    { SizeLimits any; for (uint32_t lines : { 720u, 1080u, 1440u, 2160u }) for (int p : { 25, 50, 75 }) { Size2 s = size_for(wish(lines, p / 100.), any); CHECK(s.w == lines * 16 / 9 && s.h == lines && s.scale * 100 == p && s.scene_h == lines * p / 100 && s.scene_w == lines * 16 / 9 * p / 100); }
      Size2 s = size_for(wish(0, .5, 3440 / 1440., 3439, 1440), any); CHECK(s.w == 3439 && s.h == 1440 && s.scene_w == 1720 && s.scene_h == 720); s = size_for(wish(1440, .25, 32 / 9.), any); CHECK(s.w == 5120 && s.scene_w == 1280 && s.scene_h == 360); for (double x : { 1., 1.5, 2. }) { s = size_for(wish(1080, x), any); CHECK(s.scene_w == s.w && s.scene_h == s.h); }
      s = size_for(wish(800, .5, 1.6, 1280, 800), any); CHECK(s.w == 1280 && s.h == 800 && s.scene_w == 640 && s.scene_h == 400);      // the Steam Deck
      SizeWish c = wish(1440, .25); c.least = 720; s = size_for(c, any); CHECK(s.h == 1440 && s.scene_w == 1280 && s.scene_h == 720 && s.scale == .5); c = wish(1440, .75); c.least = 720; s = size_for(c, any); CHECK(s.scene_h == 1080 && s.scale == .75); c = wish(720, .25); c.least = 720; s = size_for(c, any); CHECK(s.scene_h == 720 && s.scale == 1); c = wish(720, 2); c.least = 720; s = size_for(c, any); CHECK(s.scene_h == 1440 && s.scale == 2);      // the processor makes the effects
      any.room = 900 << 20; any.each = 140; any.less = true; s = size_for(wish(2160, .5), any); CHECK(s.h < 2160 && s.scene_h * 2 >= s.h - 1 && s.scene_h * 2 <= s.h + 1 && s.scale < .5 && s.scale > .4); }
    // every step of every resolution, exactly
    SizeLimits wide; wide.most = 0; for (uint32_t lines : { 720u, 1080u, 1440u, 2160u }) for (int p = 100; p <= 200; p += 25) { Size2 s = size_for(wish(lines, p / 100.), wide); CHECK(s.h == (lines * p + 50) / 100 && s.w == (lines * 16 / 9 * p + 50) / 100 && s.scale * 100 == p); }
    { Size2 s = size_for(wish(2160, 3), wide); CHECK(s.w == 7680 && s.h == 4320); }
    // as large as the window: an exact multiple of its picture, also with an odd one (3439 in a window of 21:9)
    for (int p = 100; p <= 200; p += 25) { Size2 s = size_for(wish(0, p / 100., 3440 / 1440., 3439, 1440), wide); CHECK(s.w == (uint32_t)lround(3439 * p / 100.) && s.h == 1440u * p / 100); } { Size2 s = size_for(wish(1080, 1, 0, 2560, 1440), wide); CHECK(s.w == 1920 && s.h == 1080); } { Size2 s = size_for(wish(0, 1), wide); CHECK(s.w == 1280 && s.h == 720); }
    // wide pictures get more across, narrow ones never less than the console's
    { Size2 s = size_for(wish(1440, 2, 21 / 9.), wide); CHECK(s.w == 6720 && s.h == 2880); s = size_for(wish(720, 1, 4 / 3.), wide); CHECK(s.w == 1280 && s.h == 720); SizeWish a = wish(1440, 1, 21 / 9.); a.across = false; s = size_for(a, wide); CHECK(s.w == 2560); }
    // the largest picture of the card: AMD and Intel have 16384. The shadows, 1472 of the console's pixels, have to fit too
    SizeLimits amd; amd.most = 0; amd.across = amd.down = 16384; { Size2 s = size_for(wish(2160, 2), amd); CHECK(s.w == 7680 && s.scale == 2); s = size_for(wish(2160, 2, 32 / 9.), amd); CHECK(s.scale == 1.75 && s.w == 13440 && s.w * 1472ull <= 16384ull * 1280); s = size_for(wish(2160, 2, 21 / 9.), amd); CHECK(s.scale == 2); s = size_for(wish(2160, 2, 32 / 9.), wide); CHECK(s.w == 15360 && s.scale == 2); amd.widest = 3200; s = size_for(wish(2160, 2), amd); CHECK(s.scale == 1.5 && s.w == 5760); }
    // memory: steps of 25 %, then the resolution itself, never below the console's
    SizeLimits small; small.most = 0; small.each = 140; small.room = 3ull << 30; { Size2 s = size_for(wish(2160, 2), small); CHECK(s.scale == 1.5 && (uint64_t)s.w * s.h * 140 <= small.room); s = size_for(wish(2160, 1.6), small); CHECK(s.scale == 1.6); s = size_for(wish(2160, 1.9), small); CHECK(s.scale == 1.5); s = size_for(wish(1440, 2), small); CHECK(s.scale == 2); small.room = 900 << 20; s = size_for(wish(2160, 2), small); CHECK(s.scale == 1 && s.h == 2160); s = size_for(wish(1080, 1), small); CHECK(s.h == 1080); small.room = 1; s = size_for(wish(1080, 1), small); CHECK(s.w == 1920 && s.h == 1080 && s.scale == 1); small.room = 900 << 20; small.less = true; s = size_for(wish(2160, 2), small); CHECK(s.scale < 1 && s.scale > .85 && s.h > 720 && size_fits(s, small)); small.room = 1; s = size_for(wish(2160, 3), small); CHECK(s.w == 1280 && s.h == 720); small.room = 0; s = size_for(wish(2160, 2), small); CHECK(s.scale == 2); }
    // the largest screen, a guard: no step of today reaches it at 4K or below. What the player chose as the resolution stays, only the card's own limit takes from it
    SizeLimits card; { Size2 s = size_for(wish(2160, 2), card); CHECK(s.w == 7680 && s.h == 4320 && s.scale == 2); s = size_for(wish(2880, 2), card); CHECK(s.scale == 1.5 && s.w == 7680); s = size_for(wish(2430, 2), card); CHECK(s.scale == 2 && s.w == 8640 && s.h == 4860); s = size_for(wish(2440, 2), card); CHECK(s.scale == 1.75);
      s = size_for(wish(5760, 1), card); CHECK(s.h == 5760 && s.scale == 1); s = size_for(wish(5760, 2), card); CHECK(s.h == 5760 && s.scale == 1); card.across = card.down = 8192; s = size_for(wish(5760, 1), card); CHECK(s.h < 5760 && s.h > 720 && s.w * 1472ull <= 8192ull * 1280); }
    printf("%d of %d checks failed\n", bad, all); return bad != 0;
}
