// One Dear ImGui world that is drawn by the processor: its own fonts and one picture. The performance overlay (overlay.cpp) and the Configuration program (config/config.cpp) have one each.
#pragma once
#include "../src/raster.h"
#include <algorithm>
#include <string>
#include <rex/ui/fonts_inter.h>
namespace tmx::ui {
struct World {
    ImGuiContext* c; ImFont *plain, *strong; Drawer drawer; Picture pic; Box dirty; std::string letters;
    explicit World(const std::string& ttf = {}) { c = ImGui::CreateContext(); ImGui::SetCurrentContext(c); auto& io = ImGui::GetIO(); io.IniFilename = nullptr; io.LogFilename = nullptr; io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures | ImGuiBackendFlags_RendererHasVtxOffset; ImFontConfig f; f.OversampleH = 2; letters = ttf;
        const auto add = [&](const char* inter) {                     // the game's own letters when there are some (look_pictures.h), and what they do not have from ours
            ImFontConfig own, rest = f; own.FontDataOwnedByAtlas = false; own.OversampleH = 2; ImFont* mine = letters.empty() ? nullptr : io.Fonts->AddFontFromMemoryTTF(letters.data(), (int)letters.size(), 19, &own); rest.MergeMode = mine != nullptr;
            ImFont* o = io.Fonts->AddFontFromMemoryCompressedBase85TTF(inter, 19, &rest); return mine ? mine : o; };
        plain = add(rex::ui::GetInterRegularCompressedBase85()); strong = add(rex::ui::GetInterBoldCompressedBase85());
    }
    ~World() { ImGui::SetCurrentContext(c); drop_textures(); ImGui::DestroyContext(c); }      // whoever holds textures of it gives them back first
    void begin(int w, int h) { ImGui::SetCurrentContext(c); auto& io = ImGui::GetIO(); io.DisplaySize = { (float)w, (float)h }; io.DeltaTime = 0.016f; ImGui::NewFrame(); }
    Box finish(u32 ground = 0) {                                      // the slow part: needs nobody's data any more. ground: what lies under it
        auto& io = ImGui::GetIO(); int w = (int)io.DisplaySize.x, h = (int)io.DisplaySize.y; ImGui::Render(); ImDrawData* d = ImGui::GetDrawData(); serve_textures(d); if (pic.width != w || pic.height != h) { pic = Picture(w, h, ground); dirty = {}; } for (int y = dirty.y0; y < dirty.y1; y++) std::fill(pic.row(y) + dirty.x0, pic.row(y) + dirty.x1, ground); dirty = used(d, w, h); draw(d, pic); return dirty;
    }
};
}
