#include "game_file.h"
#include "stage.h"
#include "art.h"
#include "options.h"
#include "pointer.h"
#include "resources.h"
#include "skin.h"
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <rex/ui/fonts_inter.h>
#include <windows.h>
namespace tmx::ui {
static const std::string capitals = [] { std::string t = game_file().title; for (char& c : t) if (c >= 'a' && c <= 'z') c -= 32; return t; }();
struct StagePainter::Impl { ImGuiContext* c = nullptr; ImFont *plain = nullptr, *strong = nullptr, *big = nullptr; std::string title; Picture pic, back; std::unique_ptr<Texture> sign, bar, field; std::shared_ptr<const rex::ui::setup::Skin> skin; int sign_size = 0, bar_w = 0; };
StagePainter::StagePainter() : in(new Impl) {}
StagePainter::~StagePainter() { if (in->c) { ImGuiContext* before = ImGui::GetCurrentContext(); ImGui::SetCurrentContext(in->c); drop_textures(); ImGui::DestroyContext(in->c); if (before != in->c) ImGui::SetCurrentContext(before); } delete in; }
const Picture& StagePainter::paint(const Scene& s, int w, int h) {
    auto& i = *in; w = std::max(w, 64); h = std::max(h, 64); const float k = std::max(0.4f, std::min(w / 1280.0f, h / 720.0f)); auto z = [&](float x) { return std::round(x * k); }; bool work = !s.title.empty(); if (i.pic.width != w || i.pic.height != h) { i.pic = Picture(w, h, 0xFF000000); i.back = {}; } int size = (int)z(work ? 132 : 168); if (i.sign_size != size) { i.sign = std::make_unique<Texture>(icon_picture(size)); i.sign_size = size; }
    if (!work) {                                                      // as quick as possible: this is what a player sees at every start
        std::fill(i.pic.px.begin(), i.pic.px.end(), 0xFF000000); int x0 = (w - size) / 2, y0 = (h - size) / 2; for (int y = std::max(0, -y0); y < size && y0 + y < h; y++) for (int x = std::max(0, -x0); x < size && x0 + x < w; x++) { u32 c = i.sign->pic.row(y)[x]; if (c >> 24) i.pic.row(y0 + y)[x0 + x] = c | 0xFF000000; } return i.pic;
    }
    const auto skin = skin_now(); if (skin != i.skin) i.skin = skin, i.back = {}, i.bar_w = 0; const auto of_skin = [&](rex::ui::setup::Skin::Part part, int x, int t, float top, float bottom) { Picture p(x, t); if (auto v = skin->paint(part, x, t, k, top, bottom); v.size() == p.px.size()) p.px = std::move(v); return p; };      // the game's own look: its ground, with the part for the contents in the middle
    if (skin && i.back.width != w) i.back = of_skin(rex::ui::setup::Skin::kGround, w, h, h * 0.5f / k - 250, h * 0.5f / k + 240);
    if (i.back.width != w) { int q = std::max(1, h / 540); i.back = q == 1 ? ui::paint(Art::backdrop, w, h, k, 1) : scaled(ui::paint(Art::backdrop, w / q, h / q, k / q, 1), w, h); }      // the smoke is soft, so a big window gets it from a smaller picture
    i.pic = i.back; if (!i.c) {
        ImGuiContext* before = ImGui::GetCurrentContext(); i.c = ImGui::CreateContext(); ImGui::SetCurrentContext(i.c); auto& io = ImGui::GetIO(); io.IniFilename = io.LogFilename = nullptr; io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures | ImGuiBackendFlags_RendererHasVtxOffset; ImFontConfig f; f.OversampleH = 2; i.plain = io.Fonts->AddFontFromMemoryCompressedBase85TTF(rex::ui::GetInterRegularCompressedBase85(), 19, &f); i.strong = io.Fonts->AddFontFromMemoryCompressedBase85TTF(rex::ui::GetInterBoldCompressedBase85(), 19, &f);
        i.title = resource(ID_FONT_TITLE); if (!i.title.empty()) { ImFontConfig d; d.FontDataOwnedByAtlas = false; d.OversampleH = 2; i.big = io.Fonts->AddFontFromMemoryTTF(i.title.data(), (int)i.title.size(), 26, &d); } if (!i.big) i.big = i.strong; if (before) ImGui::SetCurrentContext(before);
    }
    ImGuiContext* before = ImGui::GetCurrentContext(); ImGui::SetCurrentContext(i.c); auto& io = ImGui::GetIO(); io.DisplaySize = { (float)w, (float)h }; io.DeltaTime = 0.05f; ImGui::NewFrame(); ImDrawList* d = ImGui::GetBackgroundDrawList(); const float cx = std::round(w * 0.5f); float y = std::round(h * 0.5f - z(210)); const auto of = [&](uint32_t own, ImU32 plain) { return skin ? IM_COL32(own >> 16 & 255, own >> 8 & 255, own & 255, 255) : plain; }; const ImU32 kLight = of(skin ? skin->text : 0, 0xFFF0F7FC), kText = of(skin ? skin->text2 : 0, 0xFFD6E0E8), kDim = of(skin ? skin->head2 : 0, 0xFF8C97A3), kBad = of(skin ? skin->error : 0, 0xFF5773FF);
    auto picture = [&](const Texture& t, float x, float top) { d->AddImage(t.id(), { x, top }, { x + t.width, top + t.height }); }; auto width = [&](ImFont* f, float px, const std::string& t) { return f->CalcTextSizeA(px, FLT_MAX, 0, t.c_str()).x; };
    auto line = [&](ImFont* f, float px, ImU32 c, const std::string& t, float room) { float most = std::min((float)w - z(40), room), top = y; size_t a = 0; while (a < t.size()) { size_t b = a, last = a; while (b < t.size()) { size_t e = t.find_first_of(" \n", b); if (e == t.npos) e = t.size(); if (last > a && width(f, px, t.substr(a, e - a)) > most) break; last = e; if (e == t.size() || t[e] == '\n') break; b = e + 1; } if (last == a) last = t.size(); std::string l = t.substr(a, last - a); while (l.size() > 4 && width(f, px, l) > most) l.resize(l.size() - 1); d->AddText(f, px, { std::round(cx - width(f, px, l) / 2), y }, c, l.c_str()); y += std::round(px * 1.35f); a = last + 1; } return y - top; };
    picture(*i.sign, std::round(cx - size / 2.0f), y); y += size + z(14); line(i.big, z(58), kLight, capitals.c_str(), 1e9f); y += z(10); line(i.strong, z(24), kLight, s.title, z(900)); y += z(16);
    if (!s.error.empty()) line(i.plain, z(20), kBad, s.error, z(860));
    else {
        std::string t = s.step; if (!s.detail.empty()) t += ": " + s.detail; line(i.plain, z(20), kText, t, z(860)); y += z(6); if (s.done >= 0) {
            int bw = (int)std::min(z(720), (float)w - z(60)), bh = (int)z(26); if (i.bar_w != bw) { i.bar = std::make_unique<Texture>(skin ? of_skin(rex::ui::setup::Skin::kBar, bw, bh, 0, 0) : ui::paint(Art::bar_red, bw, bh, k, 6)); i.field = std::make_unique<Texture>(skin ? of_skin(rex::ui::setup::Skin::kTrack, bw, bh, 0, 0) : ui::paint(Art::bar_dark, bw, bh, k, 6)); i.bar_w = bw; } float x = std::round(cx - bw / 2.0f), part = (float)std::clamp(s.done, 0.0, 1.0) * bw; picture(*i.field, x, y); d->PushClipRect({ x, y }, { x + part, y + bh }); picture(*i.bar, x, y); d->PopClipRect(); y += bh + z(10);
            char p[16]; snprintf(p, sizeof p, "%d%%", (int)(std::clamp(s.done, 0.0, 1.0) * 100)); line(i.plain, z(20), kText, s.left >= 0 ? std::string(p) + "   " + time_left(s.left) : std::string(p), 1e9f); }
    }
    if (!s.hint.empty()) { y = h - z(54); line(i.plain, z(18), kDim, s.hint, 1e9f); } ImGui::Render(); ImDrawData* data = ImGui::GetDrawData(); serve_textures(data); draw(data, i.pic); if (before) ImGui::SetCurrentContext(before); return i.pic;
}
std::string time_left(int s) { if (s < 0) return {}; if (s < 10) return "a few seconds left"; if (s < 55) return "about " + std::to_string((s + 9) / 10 * 10) + " seconds left"; int m = (s + 30) / 60; return m <= 1 ? "about a minute left" : "about " + std::to_string(m) + " minutes left"; }
int LeftClock::look(double t, double done) { if (!marks.empty() && done < marks.back().second) marks.clear(); marks.push_back({ t, done }); while (marks.size() > 2 && t - marks.front().first > 30) marks.erase(marks.begin()); double dt = t - marks.front().first, dd = done - marks.front().second; return dt < 3 || dd <= 0 ? -1 : (int)std::min(36000.0, (1 - done) * dt / dd + 0.5); }
}
