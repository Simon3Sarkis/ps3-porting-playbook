// The menu of the Configuration program (config/) by itself: the checks of our other ports, and the drawing to the pixel.  menu_test
#include "pause/host.h"
#include <cstdio>
#include <rex/ui/fonts_inter.h>
using namespace tmx; using namespace tmx::ui;
Host::Host() { ImGui::CreateContext(); auto& io = ImGui::GetIO(); io.IniFilename = nullptr; io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures; ImFontConfig c; c.OversampleH = c.OversampleV = 1; normal = io.Fonts->AddFontFromMemoryCompressedBase85TTF(rex::ui::GetInterRegularCompressedBase85(), 18, &c); strong = io.Fonts->AddFontFromMemoryCompressedBase85TTF(rex::ui::GetInterBoldCompressedBase85(), 18, &c); }
Host::~Host() { drop_textures(); ImGui::DestroyContext(); }
int Host::Frame(rex::ui::pause_menu::State& s, rex::ui::pause_menu::Painter& p, int w, int h, double now, Picture* onto) {
    auto& io = ImGui::GetIO(); io.DisplaySize = { (float)w, (float)h }; io.DeltaTime = 1 / 60.0f; ImGui::NewFrame(); p.SetPlainFonts(normal, strong); p.Prepare(&drawer); s.UpdateLayout((float)w, (float)h, p); auto* l = ImGui::GetBackgroundDrawList(); p.Draw(l, s, s.Presence(now)); int n = l->VtxBuffer.Size; ImGui::Render(); serve_textures(ImGui::GetDrawData()); if (onto) draw(ImGui::GetDrawData(), *onto); return n;
}
static int checks, failed; static void check(bool ok, const char* what, int line) { checks++; if (!ok) { failed++; printf("FAILED line %d: %s\n", line, what); } }
#define CHECK(x) check(bool(x), #x, __LINE__)
// The drawing itself: edges to the pixel, mixing of colours, the clip rectangle, a slanted edge's area
static void drawing(Host& host) {
    auto& io = ImGui::GetIO(); io.DisplaySize = { 100, 60 }; io.DeltaTime = 1 / 60.0f; ImGui::NewFrame(); auto* l = ImGui::GetBackgroundDrawList(); l->Flags = 0; l->AddRectFilled({ 10, 10 }, { 20, 15 }, IM_COL32(255, 0, 0, 255)); l->AddRectFilled({ 30, 10 }, { 40, 15 }, IM_COL32(255, 255, 255, 128)); l->PushClipRect({ 50, 10 }, { 55, 15 }); l->AddRectFilled({ 40, 0 }, { 80, 40 }, IM_COL32(0, 255, 0, 255)); l->PopClipRect(); l->AddTriangleFilled({ 60, 10 }, { 90, 10 }, { 60, 40 }, IM_COL32(0, 0, 255, 255)); ImGui::Render(); serve_textures(ImGui::GetDrawData()); Picture p(100, 60, 0xFF000000); draw(ImGui::GetDrawData(), p);
    int red = 0, half = 0, green = 0, blue = 0, other = 0; for (u32 c : p.px) { c &= 0xFFFFFF; if (c == 0xFF0000) red++; else if (c == 0x0000FF) blue++; else if (c == 0x00FF00) green++; else if (std::abs((int)(c & 255) - 128) < 2 && (c & 255) == (c >> 8 & 255) && (c & 255) == (c >> 16)) half++; else if (c) other++; }
    CHECK(red == 50 && half == 50 && green == 25); CHECK(std::abs(blue + other / 2 - 450) < 20); CHECK((p.row(10)[10] & 0xFFFFFF) == 0xFF0000 && !(p.row(10)[9] & 0xFFFFFF) && !(p.row(9)[10] & 0xFFFFFF) && (p.row(14)[19] & 0xFFFFFF) == 0xFF0000 && !(p.row(15)[19] & 0xFFFFFF) && !(p.row(14)[20] & 0xFFFFFF)); (void)host;
}
int main() { Host h; failed += RunChecks(h); drawing(h); printf("%d checks of the drawing, %d failures in all\n", checks, failed); return failed != 0; }
