// How large the pictures of the game are drawn: the resolution, the internal resolution in parts of it, the shape of the window, and what the graphics card can do. Only arithmetic, so that it can be tested without a card
// (tests/gpu/size_test.cpp); surfaces.cpp uses it.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace tmx::rt::gpu {
constexpr double kScaleLeast = 0.25, kScaleMost = 2, kScaleStep = 0.25;   // the internal resolution: 0.25 (25 %) to 2 (200 %). From 1 on everything is drawn that large; below 1 only the 3D scene is smaller, the signs, texts and menus stay at the resolution
constexpr uint32_t kWidestMade = 1472, kHighestMade = 1472;           // the largest picture the game draws, in the console's pixels: the shadows. It grows by the same factors as the screen
struct SizeWish { uint32_t lines; double scale; double shape; bool across; uint32_t shown_w, shown_h, had_h, least = 0; double ratio = 0, rounding = 0; bool operator==(const SizeWish&) const = default; };       // lines: height of the resolution, 0 = that of the picture in the window (shown_h, before the first one had_h). shape: width / height, 0 = 16:9. across: a wide picture gets more pixels across. least: the scene gets no fewer lines than that, whatever the internal resolution. ratio: an upscaler is on, and the scene is that many times smaller than the resolution; the internal resolution does not count then
struct SizeLimits { uint32_t across = 32768, down = 32768, widest = kWidestMade, highest = kHighestMade; uint64_t room = 0; uint32_t each = 0; uint64_t most = 8640ull * 4860; bool less = false; };       // the largest picture of the card; the largest one the game made; bytes there are for the pictures (0: not known), and what one pixel of the screen needs in all of them. most: pixels of the largest screen (0: no matter), above it the effects' shaders become many times slower at once (RTX 4090 at 4K: 225 % 22 ms a picture, 250 % 109, 300 % 357). less: an allocation has failed, so even the player's own resolution must give way
struct Size2 { uint32_t w, h; double scale; uint32_t scene_w, scene_h; };       // w, h: everything that is not the scene, never below the resolution unless even that is too much; scale: what is left of the internal resolution
// A file of an older version may say up to 4: that counts as the most there is now. 0 and less is no value
inline double scale_kept(double x) { return x > 0 ? std::clamp(x, kScaleLeast, kScaleMost) : 1; }
inline Size2 size_plain(const SizeWish& a, double scale) {
    const uint32_t lines = a.lines ? a.lines : a.shown_h ? a.shown_h : a.had_h; const double z = std::max(lines / 720. * scale, 1.), shape = a.shape > 0 && a.across ? a.shape : 16 / 9.; const uint32_t h = (uint32_t)lround(720 * z); double w = std::max(h * shape, 1280.);
    if (lines == a.shown_h && a.across && std::abs(w - a.shown_w * scale) <= 2 * scale) w = std::max(1280., a.shown_w * scale); return { (uint32_t)lround(w), h, scale, (uint32_t)lround(w), h };      // pixel for pixel in the window, or an exact multiple of it
}
inline bool size_fits(const Size2& s, const SizeLimits& l) {
    const uint32_t widest = std::max(l.widest, 1280u), highest = std::max(l.highest, 720u); return (uint64_t)s.w * widest <= (uint64_t)l.across * 1280 && (uint64_t)s.h * highest <= (uint64_t)l.down * 720 && (!l.room || (uint64_t)s.w * s.h * l.each <= l.room) && (!l.most || (uint64_t)s.w * s.h <= l.most);
}
// The size that is wanted or, in steps of the internal resolution, the next smaller one that fits. The resolution itself, 100 %, is what the player chose: it gives way only to what the card cannot do at all or when its memory has really run out, never below the console's own
inline Size2 size_for(const SizeWish& wish, const SizeLimits& l) {
    SizeWish a = wish; if (a.ratio > 0) a.scale = 1;
    const double part = std::min(scale_kept(a.scale), 1.); double x = std::max(scale_kept(a.scale), 1.); Size2 s = size_plain(a, x); while (x > 1 && !size_fits(s, l)) { x = std::max(1., std::ceil(x / kScaleStep - 1.001) * kScaleStep); s = size_plain(a, x); }
    SizeLimits must = l; if (!l.less) must.room = must.most = 0;
    while (!size_fits(s, must) && s.h > 720) { x -= 0.05; s = size_plain(a, std::max(x, 0.01)); }
    if (a.ratio > 0) { s.scene_w = std::max(1u, (uint32_t)(s.w / a.ratio + a.rounding)); s.scene_h = std::max(1u, (uint32_t)(s.h / a.ratio + a.rounding)); if (s.scene_h < a.least) { s.scene_w = (uint32_t)lround((double)s.w * std::min(a.least, s.h) / s.h); s.scene_h = std::min(a.least, s.h); } s.scale = (double)s.scene_h / s.h; return s; }
    const double share = std::max(part, (double)a.least / s.h); s.scene_w = (uint32_t)lround(s.w * share); s.scene_h = (uint32_t)lround(s.h * share); s.scale *= share; return s;
}
}
