// Draws Dear ImGui's triangles with the processor, into memory. The launcher, the pause menu, the performance overlay and all test pictures use this one way, so
// nothing here needs a graphics driver, a certain card or a device that can get lost, and a picture made by a test is what the player sees.
#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include <imgui.h>
#include <rex/ui/immediate_drawer.h>
namespace tmx { using u8 = uint8_t; using u16 = uint16_t; using u32 = uint32_t; using u64 = unsigned long long; using s32 = int32_t; using s64 = long long; }
namespace tmx::ui {
struct Picture {                                                      // blue in the lowest byte, colours already multiplied by alpha: what Windows and gpu::Cover want
    int width = 0, height = 0; std::vector<u32> px; Picture() = default; Picture(int w, int h, u32 fill = 0) : width(w), height(h), px((size_t)w * h, fill) {}
    u32* row(int y) { return px.data() + (size_t)y * width; } const u32* row(int y) const { return px.data() + (size_t)y * width; }
};
struct Texture : rex::ui::ImmediateTexture {                          // same pixels as Picture
    Picture pic; Texture(Picture p) : ImmediateTexture((u32)p.width, (u32)p.height), pic(std::move(p)) {}
    ImTextureID id() const { return reinterpret_cast<ImTextureID>(static_cast<const rex::ui::ImmediateTexture*>(this)); }
};
struct Drawer : rex::ui::ImmediateDrawer {                            // for the shared overlay sources
    std::unique_ptr<rex::ui::ImmediateTexture> CreateTexture(uint32_t w, uint32_t h, rex::ui::ImmediateTextureFilter, bool, const uint8_t* rgba) override;
    void BeginDrawBatch(const rex::ui::ImmediateDrawBatch&) override {} void Draw(const rex::ui::ImmediateDraw&) override {} void EndDrawBatch() override {}
};
void serve_textures(ImDrawData*);                                     // answers ImGui's requests (its font pictures); before draw()
void drop_textures();                                                 // before ImGui::DestroyContext
struct Box { int x0 = 0, y0 = 0, x1 = 0, y1 = 0; bool empty() const { return x1 <= x0 || y1 <= y0; } };
Box used(const ImDrawData*, int width, int height);                   // the part of the picture these triangles can touch
void draw(const ImDrawData*, Picture& onto);                          // lays them over what is there; big pictures are shared among a few threads
bool save_png(const std::wstring& path, const Picture&, bool alpha = false); bool load_picture(const std::wstring& path, Picture& out);      // any format Windows can read
void rows(int height, const std::function<void(int y)>&);                // a few threads share the rows of a picture that is computed
Picture scaled(const Picture&, int width, int height);                // sharp and smooth, for icons and pictures from the game
}
