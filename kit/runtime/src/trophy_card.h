// How the message for a trophy looks: a plate of dark sheet metal that comes in from the right, a torn edge in the colour of the cup, the picture, name and text. Drawn by us; only the picture and the words are the player's own copy's.
// C: the canvas of player.cpp (box, text, width, height, blend). Sizes are for a window 720 high; s makes them larger.
#pragma once
#include "trophies.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
namespace tmx::rt::trophies {
constexpr float kCardWide = 452, kCardHigh = 112, kCardMargin = 22; constexpr int TITLE_FACE = 999;       // TITLE_FACE: as the weight of a font: the port's own narrow capitals
constexpr uint64_t kComes = 260000, kGoes = 220000, kStays = 8000000;  // microseconds
// How far to the right of its place it is, 0 to 1, by the time it has left and has been there
inline float card_away(uint64_t left) { const uint64_t been = left > kStays ? 0 : kStays - left; const float a = been < kComes ? 1 - (float)been / kComes : left < kGoes ? 1 - (float)left / kGoes : 0; return a * a; }
template <class C, class R> void draw_card(C& c, const Card& k, const std::wstring& head, const std::wstring& name, const std::wstring& detail, R r, float s, uint32_t ink, uint32_t dim) {
    auto z = [&](float v) { return (int)lroundf(v * s); }; const int w = r.right - r.left, h = r.bottom - r.top; uint32_t seed = 77; auto chance = [&] { seed = seed * 1664525u + 1013904223u; return (float)(seed >> 8) / 16777216.0f; };
    c.box({ r.left + z(4), r.top + z(5), r.right, r.bottom }, 0, 120); c.box({ r.left, r.top, r.right - z(4), r.bottom - z(5) }, 0xFF4A3C34, 255); c.box({ r.left + std::max(1, z(2)), r.top + std::max(1, z(2)), r.right - z(4) - std::max(1, z(2)), r.bottom - z(5) - std::max(1, z(2)) }, 0xFF171211, 246);
    for (int i = 0; i < 46; i++) { const int x = r.left + z(8) + (int)(chance() * (float)(w - z(30))), y = r.top + z(8) + (int)(chance() * (float)(h - z(26))), b = std::max(1, (int)(chance() * 3 * s)); c.box({ x, y, x + b * 2, y + b }, chance() < 0.5f ? 0xFF54260E : 0x000000, 70); }       // rust and dirt
    int edge = z(9), step = std::max(2, z(5)); for (int y = r.top; y < r.bottom - z(5); y += step) { edge = std::clamp(edge + (int)((chance() - 0.5f) * 7 * s), z(5), z(14)); c.box({ r.left, y, r.left + edge, std::min<int>(y + step, r.bottom - z(5)) }, k.colour, 255); }      // torn
    const int side = z(80), px = r.left + z(26), py = r.top + (h - z(5) - side) / 2; int x = px;
    if (k.picture.width) { const int e = std::max(1, z(2)); c.box({ px - e, py - e, px + side + e, py + side + e }, k.colour, 255); c.blend(px, py, png_scaled(k.picture, (uint32_t)side, (uint32_t)side)); x = px + side + z(16); }
    const int end = r.right - z(16); c.text({ x, r.top + z(9), end, r.top + z(27) }, head, z(14), 600, k.colour, DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
    int size = 27; while (size > 17 && c.width(name, z((float)size), TITLE_FACE) > end - x) size--; c.text({ x, r.top + z(26), end, r.top + z(62) }, name, z((float)size), TITLE_FACE, ink, DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
    int small = 14; while (small > 11 && c.height(detail, end - x, z((float)small), 400) > z(40)) small--; c.text({ x, r.top + z(62), end, r.top + z(103) }, detail, z((float)small), 400, dim, DT_LEFT | DT_WORDBREAK | DT_END_ELLIPSIS | DT_EDITCONTROL);
}
// The picture beside the page TROPHIES, to the right of its lines (menu_movie.h: they end at 1000 of 1280; the frame of the pause menu at 1094)
inline RECT beside_place(float left, float top, float f, bool narrow) { return { lroundf(left + (narrow ? 1106 : 1020) * f), lroundf(top + 166 * f), lroundf(left + (narrow ? 1270 : 1236) * f), lroundf(top + 440 * f) }; }
template <class C, class R> void draw_beside(C& c, const Card& k, const std::wstring& cup, const std::wstring& day, R r, float s, uint32_t ink) {
    auto z = [&](float v) { return (int)lroundf(v * s); }; const int side = r.right - r.left - z(8), e = std::max(1, z(3)); c.box({ r.left, r.top, r.left + side + 2 * e, r.top + side + 2 * e }, k.colour, 255); c.box({ r.left + e, r.top + e, r.left + e + side, r.top + e + side }, 0xFF171211, 255);
    if (k.picture.width) c.blend(r.left + e, r.top + e, png_scaled(k.picture, (uint32_t)side, (uint32_t)side)); else c.text({ r.left + e, r.top + e, r.left + e + side, r.top + e + side }, L"?", z(110), TITLE_FACE, k.colour, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    const int y = r.top + side + 2 * e; c.text({ r.left, y + z(4), r.right, y + z(30) }, cup, z(k.narrow ? 14.0f : 17.0f), 600, k.colour, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS); if (!day.empty()) c.text({ r.left, y + z(30), r.right, y + z(52) }, day, z(15), 400, ink, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
}
}
