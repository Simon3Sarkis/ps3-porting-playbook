#include "art.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <tuple>
namespace tmx::ui {
static float hash(int x, int y, u32 s) { u32 h = (u32)x * 374761393u + (u32)y * 668265263u + s * 2246822519u; h = (h ^ h >> 13) * 1274126177u; return (float)((h ^ h >> 16) & 0xFFFFFF) / 16777215.0f; }
float noise(float x, float y, u32 s) { float fx = std::floor(x), fy = std::floor(y); int ix = (int)fx, iy = (int)fy; x -= fx; y -= fy; x = x * x * (3 - 2 * x); y = y * y * (3 - 2 * y); float a = hash(ix, iy, s), b = hash(ix + 1, iy, s), c = hash(ix, iy + 1, s), d = hash(ix + 1, iy + 1, s); return a + (b - a) * x + (c - a + (a - b - c + d) * x) * y; }
float cloud(float x, float y, u32 s, int n) { float v = 0, a = 0.5f, sum = 0; for (int i = 0; i < n; i++) { v += a * noise(x, y, s + (u32)i * 17); sum += a; a *= 0.5f; x = x * 2.03f + 3.1f; y = y * 2.03f + 1.7f; } return v / sum; }
struct Rgb { float r, g, b; }; static Rgb rgb(u32 c) { return { (float)(c >> 16 & 255), (float)(c >> 8 & 255), (float)(c & 255) }; }
static Rgb mix(Rgb a, Rgb b, float t) { t = std::clamp(t, 0.0f, 1.0f); return { a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t }; } static Rgb lit(Rgb a, float k) { return { a.r * k, a.g * k, a.b * k }; }
static u32 pixel(Rgb c, float a) { a = std::clamp(a, 0.0f, 1.0f); auto q = [&](float v) { return (u32)(std::clamp(v, 0.0f, 255.0f) * a + 0.5f); }; return q(c.b) | q(c.g) << 8 | q(c.r) << 16 | (u32)(a * 255 + 0.5f) << 24; }
static float step(float lo, float hi, float v) { v = std::clamp((v - lo) / (hi - lo), 0.0f, 1.0f); return v * v * (3 - 2 * v); }
static float scratches(float x, float y, u32 s) {                     // long thin lines at a few angles, broken here and there
    float v = 0; for (int i = 0; i < 3; i++) { float a = 0.35f + i * 0.9f + hash(i, 5, s) * 0.5f, u = x * std::cos(a) + y * std::sin(a), w = -x * std::sin(a) + y * std::cos(a), n = noise(w * 0.9f + noise(u * 0.004f, i, s) * 6, u * 0.004f, s + 31 * i); v = std::max(v, step(0.955f, 0.99f, n) * step(0.45f, 0.75f, noise(u * 0.02f, w * 0.05f, s + 7 + i))); } return v;
}
static Picture backdrop(int w, int h, float s, u32 seed) {            // smoke over black, embers of rust low down, and the worn frame of an old film
    Picture p(w, h); rows(h, [&](int py) { u32* d = p.row(py); for (int px = 0; px < w; px++) {
        float x = px / s, y = py / s, v = (float)py / h, u = (float)px / w, n = cloud(x * 0.0035f, y * 0.006f, seed, 5), m = cloud(x * 0.012f + 9, y * 0.012f, seed + 3, 4); Rgb c = mix(rgb(0x0A0808), rgb(0x1B0F0B), v * 0.8f); c = mix(c, rgb(0x43180E), step(0.45f, 0.85f, n) * (0.25f + 0.75f * v)); c = lit(c, 0.72f + 0.55f * m);
        float cx = u - 0.5f, cy = v - 0.5f; c = lit(c, 1.12f - 1.5f * (cx * cx + cy * cy)); c = mix(c, rgb(0x6A5C50), scratches(x, y, seed + 40) * 0.35f);
        float edge = std::min({ x, y, w / s - x, h / s - y }), rag = 9 + 20 * cloud(x * 0.03f, y * 0.03f, seed + 8, 4) * noise(x * 0.008f, y * 0.008f, seed + 5), grit = cloud(x * 0.22f, y * 0.22f, seed + 11, 3), worn = step(rag + 10, rag - 4, edge) * step(0.46f, 0.62f, grit); c = mix(c, rgb(0x4B433A), worn * 0.8f); if (edge < 5) c = mix(c, rgb(0x050404), 0.8f);
        d[px] = pixel(c, 1);
    } }); return p;
}
static Picture panel(int w, int h, float s, u32 seed) {               // `pad` pixels around the sheet are for its shadow and torn rim
    Picture p(w, h); float pad = 18 * s; rows(h, [&](int py) { u32* d = p.row(py); for (int px = 0; px < w; px++) {
        float x = px / s, y = py / s, e = std::min({ px - pad, py - pad, w - pad - px, h - pad - py }) / s, tear = 7 * (cloud(x * 0.05f, y * 0.05f, seed, 4) - 0.35f) + 5 * std::max(0.0f, noise(x * 0.016f, y * 0.016f, seed + 2) - 0.72f) * 8, in = e - tear;
        float shadow = 0.75f * step(-17, 4, e); float body = std::clamp(in * s + 0.5f, 0.0f, 1.0f); if (body <= 0) { d[px] = pixel({ 0, 0, 0 }, shadow); continue; }
        float v = y / (h / s), n = cloud(x * 0.007f, y * 0.007f, seed + 9, 5), g = noise(x * 1.7f, y * 0.35f, seed + 12); Rgb c = mix(rgb(0x262221), rgb(0x141110), v); c = lit(c, 0.86f + 0.2f * g); c = mix(c, rgb(0x3A3532), step(0.55f, 0.8f, cloud(x * 0.02f + 5, y * 0.02f, seed + 14, 4)) * 0.45f);
        float near = step(110, 0, e), rust = step(0.60f - 0.22f * near, 0.80f - 0.12f * near, n); c = mix(c, mix(rgb(0x54230F), rgb(0x8A3F17), cloud(x * 0.11f, y * 0.11f, seed + 21, 3)), rust * (0.34f + 0.28f * near)); c = mix(c, rgb(0x8D847C), scratches(x, y, seed + 30) * 0.22f);
        if (in < 2.6f) c = mix(rgb(0x9B8F84), c, in / 2.6f * 0.8f); c = mix(c, rgb(0x070505), step(26, 0, in) * 0.35f); d[px] = pixel(c, std::max(body, shadow * (1 - body) + body));
    } }); return p;
}
// A strip of paint pulled over the wall with a dry brush: ragged ends with streaks, a rough black edge under it
static Picture bar(int w, int h, float s, u32 seed, Rgb paint, Rgb deep, bool edge) {
    Picture p(w, h); float H = h / s, W = w / s; rows(h, [&](int py) { u32* d = p.row(py); for (int px = 0; px < w; px++) {
        float x = px / s, y = py / s; auto inside = [&](float grow) {
            float t = 2.6f + 2.4f * (cloud(x * 0.035f, 1, seed, 3) - 0.5f) * 2 + 1.5f * (noise(x * 0.4f, 3, seed + 1) - 0.5f), b = 2.6f + 2.6f * (cloud(x * 0.03f, 7, seed + 2, 3) - 0.5f) * 2 + 1.7f * (noise(x * 0.45f, 9, seed + 3) - 0.5f), streak = noise(3, y * 0.55f, seed + 4), l = 3 + 13 * streak * streak + 3 * noise(x * 0.3f, y * 0.9f, seed + 5), r = 3 + 17 * noise(8, y * 0.5f, seed + 6) * streak + 3 * noise(x * 0.3f, y * 0.9f, seed + 7);
            return std::min({ y - t, H - b - y, x - l, W - r - x }) + grow;
        };
        float a = std::clamp(inside(0) * s + 0.5f, 0.0f, 1.0f), under = edge ? std::clamp(inside(1.9f) * s + 0.5f, 0.0f, 1.0f) * 0.85f : 0; if (a <= 0 && under <= 0) continue;
        float n = cloud(x * 0.02f, y * 0.25f, seed + 10, 4), g = cloud(x * 0.12f, y * 0.4f, seed + 12, 3); Rgb c = mix(deep, paint, 0.35f + 0.9f * n); c = lit(c, 0.88f + 0.24f * g); float bare = step(0.72f, 0.8f, cloud(x * 0.05f, y * 0.8f, seed + 15, 3)) * (0.35f + 0.65f * step(0.55f, 1, std::abs(x / W - 0.5f) * 2)); c = mix(c, lit(deep, 0.45f), bare * 0.7f);
        Rgb k = mix({ 6, 4, 4 }, c, a); d[px] = pixel(k, std::max(a, under));
    } }); return p;
}
Picture paint(Art k, int w, int h, float s, u32 seed) {
    w = std::max(w, 1); h = std::max(h, 1); if (k == Art::backdrop) return backdrop(w, h, s, seed); if (k == Art::panel) return panel(w, h, s, seed);
    if (k == Art::bar_red) return bar(w, h, s, seed, rgb(0xB02A1C), rgb(0x6E160E), true); if (k == Art::head) return bar(w, h, s * 1.6f, seed, rgb(0x9A2318), rgb(0x4E100A), true); if (k == Art::bar_dark) return bar(w, h, s, seed, rgb(0x3A3431), rgb(0x1E1A18), true);
    return bar(w, h, s, seed, rgb(0x120F0E), rgb(0x0A0808), false);
}
static std::map<std::tuple<int, int, int, int, u32>, std::unique_ptr<Texture>> kept;
const Texture& art(Art k, int w, int h, float s, u32 seed) { auto& t = kept[{ (int)k, w, h, (int)(s * 1000), seed }]; if (!t) t = std::make_unique<Texture>(paint(k, w, h, s, seed)); return *t; }
void art_forget() { kept.clear(); }
// ---- the icon. Every size is computed by itself from the same formulas, so 16 x 16 keeps clean edges; the small ones leave out what would only be dirt
Picture icon_picture(int size) {
    constexpr int kSub = 4; Picture p(size, size); bool small = size < 40; auto poly = [](std::initializer_list<ImVec2> q, float x, float y) { float best = 9; bool in = false; const ImVec2* v = q.begin(); size_t n = q.size(); for (size_t i = 0, j = n - 1; i < n; j = i++) { float ex = v[i].x - v[j].x, ey = v[i].y - v[j].y, px = x - v[j].x, py = y - v[j].y, t = std::clamp((px * ex + py * ey) / (ex * ex + ey * ey), 0.0f, 1.0f); best = std::min(best, std::hypot(px - ex * t, py - ey * t)); if ((v[j].y > y) != (v[i].y > y) && x < (v[i].x - v[j].x) * (y - v[j].y) / (v[i].y - v[j].y) + v[j].x) in = !in; } return in ? -best : best; };
    rows(size, [&](int py) { for (int px = 0; px < size; px++) { float R = 0, G = 0, B = 0, A = 0; for (int k = 0; k < kSub * kSub; k++) {
        float x = (px + (k % kSub + 0.5f) / kSub) / size, y = (py + (k / kSub + 0.5f) / kSub) / size, cx = x - 0.5f, cy = y - 0.5f, r = std::hypot(cx, cy), ang = std::atan2(cy, cx), q = std::max(std::abs(cx), std::abs(cy)); Rgb c{}; float a = 0;
        float corner = std::hypot(std::max(0.0f, std::abs(cx) - 0.37f), std::max(0.0f, std::abs(cy) - 0.37f)) + std::min(0.37f, q) - 0.37f; float rim = corner - 0.115f + (small ? 0 : 0.02f * (cloud(x * 13, y * 13, 5, 3) - 0.5f));                                   // a plate with round, chewed corners
        if (rim < 0) { a = 1; c = mix(rgb(0x37302D), rgb(0x120E0D), y); if (!small) { float n = cloud(x * 5, y * 5, 9, 5); c = mix(c, rgb(0x7A3514), step(0.5f, 0.72f, n) * 0.75f); c = lit(c, 0.85f + 0.3f * noise(x * 60, y * 14, 3)); } if (rim > (small ? -0.03f : -0.018f)) c = mix(c, rgb(0xA8988A), 0.7f); }
        float ring = std::abs(r - 0.335f) - (small ? 0.055f : 0.045f + 0.022f * (cloud(ang * 2.2f + 9, r * 26, 21, 3) - 0.5f) * 2); bool gap = !small && noise(ang * 7 + 20, r * 40, 31) > 0.86f; if (a > 0 && ring < 0 && !gap) c = lit(mix(rgb(0x7E160D), rgb(0xD23320), 0.35f + 0.65f * (1 - y) + (small ? 0 : 0.35f * (noise(ang * 5, r * 60, 4) - 0.5f))), 1);
        float t = poly({ { 0.13f, 0.245f }, { 0.91f, 0.175f }, { 0.85f, 0.345f }, { 0.625f, 0.362f }, { 0.565f, 0.90f }, { 0.375f, 0.80f }, { 0.415f, 0.378f }, { 0.185f, 0.395f } }, x, y);      // the crooked T, cut from steel
        if (a > 0 && t < (small ? 0.045f : 0.035f)) c = { 8, 5, 5 };
        if (t < 0) { a = 1; c = mix(rgb(0xF2EBE2), rgb(0x8E857D), step(0.18f, 0.85f, y)); if (!small) { c = lit(c, 0.8f + 0.4f * cloud(x * 9, y * 9, 44, 4)); c = mix(c, rgb(0x8A4A22), step(0.6f, 0.75f, cloud(x * 7 + 3, y * 7, 45, 4)) * 0.7f); if (t > -0.014f) c = lit(c, x + y < 0.75f || y < 0.27f ? 1.25f : 0.6f); for (ImVec2 b : { ImVec2(0.225f, 0.315f), ImVec2(0.795f, 0.265f), ImVec2(0.475f, 0.785f) }) { float z = std::hypot(x - b.x, y - b.y); if (z < 0.03f) c = z > 0.022f ? Rgb{ 30, 24, 22 } : mix(rgb(0xC9BFB5), rgb(0x59504A), (y - b.y + 0.022f) / 0.044f); } } }
        R += c.r * a; G += c.g * a; B += c.b * a; A += a;
    } constexpr float N = kSub * kSub; if (A > 0) p.row(py)[px] = pixel({ R / A, G / A, B / A }, A / N); } }); return p;
}
}
