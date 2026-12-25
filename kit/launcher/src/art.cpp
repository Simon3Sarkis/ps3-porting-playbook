// The look of a port whose game has none of its own yet: plain dark surfaces, and as its icon a light ring on a dark round plate. A game that paints its own has a file of this name in its launcher/src, which is taken instead of this one.
#include "art.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <tuple>
namespace tmx::ui {
float noise(float, float, u32) { return 0.5f; } float cloud(float, float, u32, int) { return 0.5f; }
Picture paint(Art kind, int w, int h, float, u32) {
    static const u32 kColour[] = { 0xFF101214, 0xFF1C1F22, 0xFF3A6EA5, 0xFF2A2D31, 0xFF24272B, 0xFF16181B }; return Picture(w, h, kColour[(int)kind]);      // backdrop, panel, bar_red (the lit one), bar_dark, field, head
}
static std::map<std::tuple<int, int, int>, std::unique_ptr<Texture>> kept;
const Texture& art(Art kind, int w, int h, float scale, u32 seed) { auto& t = kept[{ (int)kind, w, h }]; if (!t) t = std::make_unique<Texture>(paint(kind, w, h, scale, seed)); return *t; }
void art_forget() { kept.clear(); }
Picture icon_picture(int size) {
    Picture p(size, size); rows(size, [&](int y) { for (int x = 0; x < size; x++) {
        const float r = std::hypot(x + 0.5f - size / 2.0f, y + 0.5f - size / 2.0f) / size, soft = 1.0f / size; auto in = [&](float to) { return std::clamp((to - r) / soft + 0.5f, 0.0f, 1.0f); };
        const u32 a = (u32)(in(0.48f) * 255), light = (u32)((in(0.36f) - in(0.27f)) * 170) + a * 40 / 255; p.row(y)[x] = a << 24 | light << 16 | light << 8 | light; } });
    return p;
}
}
