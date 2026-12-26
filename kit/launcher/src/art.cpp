// The look of a port whose game has none of its own yet: plain dark surfaces, and where the program has no icon a light ring on a dark round plate. A game that paints its own has a file of this name in its launcher/src, which is taken instead of this one.
#include "art.h"
#include "resources.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <tuple>
#include <windows.h>
namespace tmx::ui {
float noise(float, float, u32) { return 0.5f; } float cloud(float, float, u32, int) { return 0.5f; }
Picture paint(Art kind, int w, int h, float, u32) {
    static const u32 kColour[] = { 0xFF101214, 0xFF1C1F22, 0xFF3A6EA5, 0xFF2A2D31, 0xFF24272B, 0xFF16181B }; return Picture(w, h, kColour[(int)kind]);      // backdrop, panel, bar_red (the lit one), bar_dark, field, head
}
static std::map<std::tuple<int, int, int>, std::unique_ptr<Texture>> kept;
const Texture& art(Art kind, int w, int h, float scale, u32 seed) { auto& t = kept[{ (int)kind, w, h }]; if (!t) t = std::make_unique<Texture>(paint(kind, w, h, scale, seed)); return *t; }
void art_forget() { kept.clear(); }
// The program's icon in its largest size; nothing in a program without one (tests)
static Picture from_icon() {
    Picture p; HICON i = (HICON)LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(ID_ICON), IMAGE_ICON, 256, 256, 0); if (!i) return p; ICONINFO n{}; if (GetIconInfo(i, &n)) {
        BITMAP b{}; if (n.hbmColor && GetObjectW(n.hbmColor, sizeof b, &b) && b.bmWidth > 0) { p = Picture(b.bmWidth, b.bmHeight); BITMAPINFO f{}; f.bmiHeader = { sizeof(BITMAPINFOHEADER), b.bmWidth, -b.bmHeight, 1, 32, BI_RGB, 0, 0, 0, 0, 0 }; HDC d = GetDC(nullptr); if (!GetDIBits(d, n.hbmColor, 0, (UINT)b.bmHeight, p.px.data(), &f, DIB_RGB_COLORS)) p = Picture(); ReleaseDC(nullptr, d); }
        if (n.hbmColor) DeleteObject(n.hbmColor); if (n.hbmMask) DeleteObject(n.hbmMask); } DestroyIcon(i);
    for (u32& c : p.px) { const u32 a = c >> 24; u32 v = a << 24; for (int k = 0; k < 24; k += 8) v |= ((c >> k & 255) * a + 127) / 255 << k; c = v; } return p;
}
Picture icon_picture(int size) {
    static const Picture own = from_icon(); if (own.width) return own.width == size ? own : scaled(own, size, size);
    Picture p(size, size); rows(size, [&](int y) { for (int x = 0; x < size; x++) {
        const float r = std::hypot(x + 0.5f - size / 2.0f, y + 0.5f - size / 2.0f) / size, soft = 1.0f / size; auto in = [&](float to) { return std::clamp((to - r) / soft + 0.5f, 0.0f, 1.0f); };
        const u32 a = (u32)(in(0.48f) * 255), light = (u32)((in(0.36f) - in(0.27f)) * 170) + a * 40 / 255; p.row(y)[x] = a << 24 | light << 16 | light << 8 | light; } });
    return p;
}
}
