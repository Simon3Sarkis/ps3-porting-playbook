#include "raster.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <functional>
#include <mutex>
#include <thread>
#include <immintrin.h>
#include <windows.h>
#ifdef _WIN32
#include <wincodec.h>
#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")
#endif
namespace tmx::ui {
static u32 mul(u32 c, u32 a) {                                        // all four bytes times a / 255
    u32 x = (c & 0xFF00FF) * a + 0x800080, y = (c >> 8 & 0xFF00FF) * a + 0x800080; x += x >> 8 & 0xFF00FF; y += y >> 8 & 0xFF00FF; return (x >> 8 & 0xFF00FF) | (y & 0xFF00FF00);
}
static u32 over(u32 s, u32 d) { u32 a = 255 - (s >> 24); return a == 0 ? s : s + mul(d, a); }
static u32 premultiplied(ImU32 c) { u32 a = c >> 24, r = c & 255, g = c >> 8 & 255, b = c >> 16 & 255; return mul(b | g << 8 | r << 16 | 0xFF000000, a); }
static u32 times(u32 t, u32 c) {                                      // texel times colour, both premultiplied
    if (c == 0xFFFFFFFF) return t; auto m = [&](int s) { u32 v = (t >> s & 255) * (c >> s & 255) + 128; return (v + (v >> 8)) >> 8; }; return m(0) | m(8) << 8 | m(16) << 16 | m(24) << 24;
}
static u32 mix(u32 a, u32 b, u32 f) {                                 // f of 256 towards b
    u32 x = ((a & 0xFF00FF) * (256 - f) + (b & 0xFF00FF) * f) >> 8 & 0xFF00FF, y = ((a >> 8 & 0xFF00FF) * (256 - f) + (b >> 8 & 0xFF00FF) * f) & 0xFF00FF00; return x | y;
}
static u32 sample(const Picture& t, float u, float v) {               // bilinear, edges held
    float x = u * t.width - 0.5f, y = v * t.height - 0.5f; int ix = (int)std::floor(x), iy = (int)std::floor(y); u32 fx = (u32)((x - ix) * 256), fy = (u32)((y - iy) * 256);
    int x0 = std::clamp(ix, 0, t.width - 1), x1 = std::clamp(ix + 1, 0, t.width - 1); const u32 *a = t.row(std::clamp(iy, 0, t.height - 1)), *b = t.row(std::clamp(iy + 1, 0, t.height - 1));
    return mix(mix(a[x0], a[x1], fx), mix(b[x0], b[x1], fx), fy);
}
// ---- a few helpers wait for big pictures
struct Crew {
    std::mutex m; std::condition_variable go, end; const std::function<void(int)>* job = nullptr; int next = 0, count = 0, busy = 0; u64 turn = 0; bool quit = false; std::vector<std::thread> all;
    Crew() { int n = std::clamp((int)std::thread::hardware_concurrency() / 2 - 1, 0, 5); for (int i = 0; i < n; i++) all.emplace_back([this] { work(); }); }
    ~Crew() { { std::lock_guard l(m); quit = true; } go.notify_all(); for (auto& t : all) t.join(); }
    void take(std::unique_lock<std::mutex>& l) { while (next < count) { int i = next++; busy++; l.unlock(); (*job)(i); l.lock(); if (!--busy && next >= count) end.notify_all(); } }
    void work() { std::unique_lock l(m); u64 seen = 0; for (;;) { go.wait(l, [&] { return quit || turn != seen; }); if (quit) return; seen = turn; take(l); } }
    void run(int n, const std::function<void(int)>& f) { std::unique_lock l(m); job = &f; next = 0; count = n; turn++; l.unlock(); go.notify_all(); l.lock(); take(l); end.wait(l, [&] { return !busy; }); job = nullptr; }
};
static void run(int n, const std::function<void(int)>& f) { if (n < 2) { f(0); return; } static std::mutex one; std::lock_guard l(one); static Crew crew; crew.run(n, f); }
void rows(int h, const std::function<void(int)>& f) { int n = std::clamp(h / 24, 1, 32); run(n, [&](int i) { for (int y = h * i / n; y < h * (i + 1) / n; y++) f(y); }); }
// ---- shapes. An axis-parallel rectangle (nearly everything: letters, boxes, pictures) takes the short way
static void rectangle(Picture& p, const Box& clip, const Picture* t, const ImDrawVert& a, const ImDrawVert& c) {
    auto first = [](float v) { return (int)std::ceil(v - 0.5f); }; int x0 = std::max(clip.x0, first(a.pos.x)), x1 = std::min(clip.x1, first(c.pos.x)), y0 = std::max(clip.y0, first(a.pos.y)), y1 = std::min(clip.y1, first(c.pos.y)); if (x0 >= x1 || y0 >= y1) return;
    u32 col = premultiplied(a.col); float w = c.pos.x - a.pos.x, h = c.pos.y - a.pos.y, du = (c.uv.x - a.uv.x) / w, dv = (c.uv.y - a.uv.y) / h; if (!(col >> 24)) return;
    if (!t || (du == 0 && dv == 0)) {
        u32 s = t ? times(sample(*t, a.uv.x, a.uv.y), col) : col; if (!(s >> 24)) return;
        for (int y = y0; y < y1; y++) {
            u32* d = p.row(y); int x = x0; if (s >> 24 == 255) { std::fill(d + x0, d + x1, s); continue; }
            __m128i sv = _mm_set1_epi32((int)s), ia = _mm_set1_epi16((short)(255 - (s >> 24))), z = _mm_setzero_si128(), r = _mm_set1_epi16(128);
            for (; x + 4 <= x1; x += 4) { __m128i v = _mm_loadu_si128((__m128i*)(d + x)), l = _mm_add_epi16(_mm_mullo_epi16(_mm_unpacklo_epi8(v, z), ia), r), u = _mm_add_epi16(_mm_mullo_epi16(_mm_unpackhi_epi8(v, z), ia), r); l = _mm_srli_epi16(_mm_add_epi16(l, _mm_srli_epi16(l, 8)), 8); u = _mm_srli_epi16(_mm_add_epi16(u, _mm_srli_epi16(u, 8)), 8); _mm_storeu_si128((__m128i*)(d + x), _mm_add_epi8(_mm_packus_epi16(l, u), sv)); }
            for (; x < x1; x++) d[x] = over(s, d[x]);
        } return;
    }
    float u0 = a.uv.x + (x0 + 0.5f - a.pos.x) * du, v0 = a.uv.y + (y0 + 0.5f - a.pos.y) * dv; float tx = u0 * t->width - 0.5f, ty = v0 * t->height - 0.5f;
    if (std::abs(du * t->width - 1) < 1e-4f && std::abs(dv * t->height - 1) < 1e-4f && std::abs(tx - std::round(tx)) < 0.02f && std::abs(ty - std::round(ty)) < 0.02f) {      // pixel for pixel
        int sx = (int)std::round(tx) - x0, sy = (int)std::round(ty) - y0;
        for (int y = y0; y < y1; y++) { const u32* s = t->row(std::clamp(y + sy, 0, t->height - 1)); u32* d = p.row(y); for (int x = x0; x < x1; x++) { u32 v = s[std::clamp(x + sx, 0, t->width - 1)]; if (v >> 24) d[x] = over(times(v, col), d[x]); } } return;
    }
    for (int y = y0; y < y1; y++) { float v = v0 + (y - y0) * dv; u32* d = p.row(y); for (int x = x0; x < x1; x++) { u32 s = sample(*t, u0 + (x - x0) * du, v); if (s >> 24) d[x] = over(times(s, col), d[x]); } }
}
static void triangle(Picture& p, const Box& clip, const Picture* t, const ImDrawVert& a, const ImDrawVert& b, const ImDrawVert& c) {     // 1/256 pixel like a graphics card; the top-left rule keeps shared edges from being drawn twice
    const ImDrawVert* v[3] = { &a, &b, &c }; s64 x[3], y[3]; for (int i = 0; i < 3; i++) { x[i] = std::llround((double)v[i]->pos.x * 256); y[i] = std::llround((double)v[i]->pos.y * 256); }
    s64 area = (x[1] - x[0]) * (y[2] - y[0]) - (y[1] - y[0]) * (x[2] - x[0]); if (!area) return; if (area < 0) { std::swap(x[1], x[2]); std::swap(y[1], y[2]); std::swap(v[1], v[2]); area = -area; }
    int px0 = std::max(clip.x0, (int)((std::min({ x[0], x[1], x[2] }) - 128) >> 8)), px1 = std::min(clip.x1, (int)((std::max({ x[0], x[1], x[2] }) + 128) >> 8) + 1), py0 = std::max(clip.y0, (int)((std::min({ y[0], y[1], y[2] }) - 128) >> 8)), py1 = std::min(clip.y1, (int)((std::max({ y[0], y[1], y[2] }) + 128) >> 8) + 1); if (px0 >= px1 || py0 >= py1) return;
    s64 dx[3], dy[3], bias[3]; for (int i = 0; i < 3; i++) { int m = (i + 1) % 3, n = (i + 2) % 3; dx[i] = x[n] - x[m]; dy[i] = y[n] - y[m]; bias[i] = dy[i] < 0 || (!dy[i] && dx[i] > 0) ? 0 : -1; }
    float inv = 1.0f / (float)area, k[3][4]; for (int i = 0; i < 3; i++) for (int j = 0; j < 4; j++) k[i][j] = (float)(v[i]->col >> (j * 8) & 255);
    bool flat = a.col == b.col && b.col == c.col, plain = !t || (a.uv.x == b.uv.x && b.uv.x == c.uv.x && a.uv.y == b.uv.y && b.uv.y == c.uv.y); u32 whole = premultiplied(a.col), tex = t && plain ? sample(*t, a.uv.x, a.uv.y) : 0xFFFFFFFF; if (flat && plain) whole = times(tex, whole);
    for (int py = py0; py < py1; py++) {
        s64 e[3]; int l = px0, r = px1; bool none = false;                                              // the span of this row, solved from the three edges
        for (int i = 0; i < 3; i++) {
            int m = (i + 1) % 3; e[i] = dx[i] * ((s64)py * 256 + 128 - y[m]) - dy[i] * ((s64)px0 * 256 + 128 - x[m]); s64 s = dy[i] * 256, e0 = e[i] + bias[i];      // inside where e0 - s * n >= 0
            if (!s) { if (e0 < 0) none = true; } else if (s > 0) { if (e0 < 0) none = true; else r = std::min<s64>(r, px0 + e0 / s + 1); } else if (e0 < 0) l = (int)std::max<s64>(l, std::min<s64>(px1, px0 + (-e0 + -s - 1) / -s));
        }
        if (none || l >= r) continue; u32* d = p.row(py); if (flat && plain) { if (whole >> 24 == 255) std::fill(d + l, d + r, whole); else if (whole >> 24) for (int q = l; q < r; q++) d[q] = over(whole, d[q]); continue; }
        for (int q = l; q < r; q++) {
            float w0 = (float)(e[0] - dy[0] * 256 * (q - px0)) * inv, w1 = (float)(e[1] - dy[1] * 256 * (q - px0)) * inv, w2 = 1 - w0 - w1; u32 s = whole;
            if (!flat) { u32 z[4]; for (int j = 0; j < 4; j++) z[j] = (u32)std::clamp(k[0][j] * w0 + k[1][j] * w1 + k[2][j] * w2 + 0.5f, 0.0f, 255.0f); s = premultiplied(z[0] | z[1] << 8 | z[2] << 16 | z[3] << 24); }
            if (!plain) s = times(sample(*t, v[0]->uv.x * w0 + v[1]->uv.x * w1 + v[2]->uv.x * w2, v[0]->uv.y * w0 + v[1]->uv.y * w1 + v[2]->uv.y * w2), s); else if (!flat) s = times(tex, s); if (s >> 24) d[q] = over(s, d[q]);
        }
    }
}
static bool corners(const ImDrawVert& a, const ImDrawVert& b, const ImDrawVert& c, const ImDrawVert& d) {        // a top left, b top right, c bottom right, d bottom left, one colour
    return a.pos.y == b.pos.y && b.pos.x == c.pos.x && c.pos.y == d.pos.y && d.pos.x == a.pos.x && a.pos.x < c.pos.x && a.pos.y < c.pos.y && a.uv.y == b.uv.y && b.uv.x == c.uv.x && c.uv.y == d.uv.y && d.uv.x == a.uv.x && a.col == b.col && a.col == c.col && a.col == d.col;
}
Box used(const ImDrawData* data, int w, int h) {
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f; for (const ImDrawList* l : data->CmdLists) for (const ImDrawCmd& c : l->CmdBuffer) for (u32 i = 0; i < c.ElemCount; i++) { const ImVec2 p = l->VtxBuffer.Data[c.VtxOffset + l->IdxBuffer.Data[c.IdxOffset + i]].pos; x0 = std::min(x0, std::max(p.x, c.ClipRect.x)); y0 = std::min(y0, std::max(p.y, c.ClipRect.y)); x1 = std::max(x1, std::min(p.x, c.ClipRect.z)); y1 = std::max(y1, std::min(p.y, c.ClipRect.w)); }
    return { std::max(0, (int)std::floor(x0)), std::max(0, (int)std::floor(y0)), std::min(w, (int)std::ceil(x1) + 1), std::min(h, (int)std::ceil(y1) + 1) };
}
void draw(const ImDrawData* data, Picture& onto) {
    int bands = (size_t)onto.width * onto.height > 300000 ? std::clamp(onto.height / 90, 1, 24) : 1;
    run(bands, [&](int band) {
        int from = onto.height * band / bands, to = onto.height * (band + 1) / bands;
        for (const ImDrawList* l : data->CmdLists) for (const ImDrawCmd& c : l->CmdBuffer) {
            Box clip{ std::max(0, (int)c.ClipRect.x), std::max(from, (int)c.ClipRect.y), std::min(onto.width, (int)std::ceil(c.ClipRect.z)), std::min(to, (int)std::ceil(c.ClipRect.w)) }; if (clip.empty()) continue;
            auto* tex = static_cast<const Texture*>(reinterpret_cast<const rex::ui::ImmediateTexture*>(c.GetTexID())); const Picture* t = tex ? &tex->pic : nullptr; const ImDrawIdx* i = l->IdxBuffer.Data + c.IdxOffset; const ImDrawVert* v = l->VtxBuffer.Data + c.VtxOffset;
            for (u32 n = 0; n + 2 < c.ElemCount;) {
                if (n + 5 < c.ElemCount && i[n] == i[n + 3] && i[n + 2] == i[n + 4] && corners(v[i[n]], v[i[n + 1]], v[i[n + 2]], v[i[n + 5]])) { if (v[i[n]].pos.y < clip.y1 && v[i[n + 2]].pos.y > clip.y0) rectangle(onto, clip, t, v[i[n]], v[i[n + 2]]); n += 6; continue; }
                const ImDrawVert &a = v[i[n]], &b = v[i[n + 1]], &d = v[i[n + 2]]; if (std::min({ a.pos.y, b.pos.y, d.pos.y }) < clip.y1 && std::max({ a.pos.y, b.pos.y, d.pos.y }) > clip.y0) triangle(onto, clip, t, a, b, d); n += 3;
            }
        }
    });
}
std::unique_ptr<rex::ui::ImmediateTexture> Drawer::CreateTexture(uint32_t w, uint32_t h, rex::ui::ImmediateTextureFilter, bool, const uint8_t* s) {
    Picture p((int)w, (int)h); for (size_t i = 0; i < p.px.size(); i++) p.px[i] = premultiplied((u32)s[i * 4] | s[i * 4 + 1] << 8 | s[i * 4 + 2] << 16 | (u32)s[i * 4 + 3] << 24); return std::make_unique<Texture>(std::move(p));
}
static void drop(ImTextureData* t) { delete static_cast<Texture*>(t->BackendUserData); t->BackendUserData = nullptr; t->SetTexID(ImTextureID_Invalid); t->SetStatus(ImTextureStatus_Destroyed); }
void serve_textures(ImDrawData* data) {
    if (data->Textures) for (ImTextureData* t : *data->Textures) {
        if (t->Status == ImTextureStatus_WantDestroy) { drop(t); continue; } if (t->Status != ImTextureStatus_WantCreate && t->Status != ImTextureStatus_WantUpdates) continue;
        auto* own = static_cast<Texture*>(t->BackendUserData); if (!own || t->Status == ImTextureStatus_WantCreate) { delete own; own = new Texture(Picture(t->Width, t->Height)); t->BackendUserData = own; }
        const u8* s = (const u8*)t->GetPixels(); bool four = t->Format == ImTextureFormat_RGBA32; auto part = [&](int x0, int y0, int w, int h) { for (int y = y0; y < y0 + h; y++) for (int x = x0; x < x0 + w; x++) { size_t i = (size_t)y * t->Width + x; own->pic.px[i] = four ? premultiplied(((const u32*)s)[i]) : s[i] * 0x01010101u; } };
        if (t->Status == ImTextureStatus_WantCreate) part(0, 0, t->Width, t->Height); else for (ImTextureRect& r : t->Updates) part(r.x, r.y, r.w, r.h); t->SetTexID(own->id()); t->SetStatus(ImTextureStatus_OK);
    }
}
void drop_textures() { for (ImTextureData* t : ImGui::GetPlatformIO().Textures) if (t->BackendUserData) drop(t); }
#ifdef _WIN32
// ---- files, through Windows' own picture codecs
template <class T> struct Com { T* p = nullptr; ~Com() { if (p) p->Release(); } T** operator&() { return &p; } T* operator->() { return p; } operator T*() { return p; } };
static IWICImagingFactory* factory() { static IWICImagingFactory* f = [] { CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED); IWICImagingFactory* p = nullptr; CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&p)); return p; }(); return f; }
bool save_png(const std::wstring& path, const Picture& p, bool alpha) {
    auto* f = factory(); Com<IWICStream> s; Com<IWICBitmapEncoder> e; Com<IWICBitmapFrameEncode> fr; Com<IWICBitmap> b; Com<IWICFormatConverter> c; Picture q = p; if (!alpha) for (u32& v : q.px) v |= 0xFF000000; if (!f || q.px.empty()) return false;
    GUID format = alpha ? GUID_WICPixelFormat32bppBGRA : GUID_WICPixelFormat24bppBGR, wanted = format; bool ok = SUCCEEDED(f->CreateBitmapFromMemory(q.width, q.height, alpha ? GUID_WICPixelFormat32bppPBGRA : GUID_WICPixelFormat32bppBGR, q.width * 4, (UINT)q.px.size() * 4, (BYTE*)q.px.data(), &b)) && SUCCEEDED(f->CreateStream(&s)) && SUCCEEDED(s->InitializeFromFilename(path.c_str(), GENERIC_WRITE)) && SUCCEEDED(f->CreateEncoder(GUID_ContainerFormatPng, nullptr, &e)) && SUCCEEDED(e->Initialize(s, WICBitmapEncoderNoCache))
        && SUCCEEDED(e->CreateNewFrame(&fr, nullptr)) && SUCCEEDED(fr->Initialize(nullptr)) && SUCCEEDED(fr->SetSize(q.width, q.height)) && SUCCEEDED(fr->SetPixelFormat(&format)) && format == wanted && SUCCEEDED(f->CreateFormatConverter(&c)) && SUCCEEDED(c->Initialize(b, format, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)) && SUCCEEDED(fr->WriteSource(c, nullptr)) && SUCCEEDED(fr->Commit()) && SUCCEEDED(e->Commit()); return ok;
}
bool load_picture(const std::wstring& path, Picture& out) {
    auto* f = factory(); Com<IWICBitmapDecoder> d; Com<IWICBitmapFrameDecode> fr; Com<IWICFormatConverter> c; UINT w = 0, h = 0; if (!f || FAILED(f->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &d)) || FAILED(d->GetFrame(0, &fr)) || FAILED(f->CreateFormatConverter(&c)) || FAILED(c->Initialize(fr, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)) || FAILED(c->GetSize(&w, &h)) || !w || !h || w > 16384 || h > 16384) return false;
    out = Picture((int)w, (int)h); return SUCCEEDED(c->CopyPixels(nullptr, w * 4, (UINT)out.px.size() * 4, (BYTE*)out.px.data()));
}
#else
#include "../../runtime/linux/pictures.inl"
#endif
Picture scaled(const Picture& s, int w, int h) {                      // each new pixel is the mean of what it covers, with soft borders; bigger ones are interpolated
    Picture o(w, h); if (!s.width || !s.height) return o; auto axis = [](int from, int to) { std::vector<std::vector<std::pair<int, float>>> r(to); float k = (float)from / to, reach = std::max(1.0f, k); for (int i = 0; i < to; i++) { float m = (i + 0.5f) * k - 0.5f, sum = 0; for (int j = (int)std::ceil(m - reach); j <= (int)std::floor(m + reach); j++) { float f = 1 - std::abs(j - m) / reach; if (f <= 0) continue; r[i].push_back({ std::clamp(j, 0, from - 1), f }); sum += f; } for (auto& [a, b] : r[i]) b /= sum; } return r; };
    auto ax = axis(s.width, w), ay = axis(s.height, h); std::vector<float> m((size_t)w * s.height * 4); for (int y = 0; y < s.height; y++) for (int x = 0; x < w; x++) for (auto& [j, f] : ax[x]) for (int c = 0; c < 4; c++) m[((size_t)y * w + x) * 4 + c] += f * (s.row(y)[j] >> (c * 8) & 255);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { float v[4]{}; for (auto& [j, f] : ay[y]) for (int c = 0; c < 4; c++) v[c] += f * m[((size_t)j * w + x) * 4 + c]; u32 q = 0; for (int c = 0; c < 4; c++) q |= (u32)std::clamp(v[c] + 0.5f, 0.0f, 255.0f) << (c * 8); o.row(y)[x] = q; } return o;
}
}
namespace rex::ui { void ImmediateDrawer::Begin(UIDrawContext&, float, float) {} void ImmediateDrawer::End() {} }
