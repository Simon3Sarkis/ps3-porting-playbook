#include "skin.h"
#include "options.h"
#include "resources.h"
#include "pointer.h"
#include "../overlay/style.h"
#include "../overlay/world.h"
#include "../shared/ui/overlay/pause_menu_draw.h"
#include <mutex>
#ifdef TMX_LOOK_PICTURES
#include "../overlay/look_pictures.h"
#endif
namespace tmx::ui {
using rex::ui::setup::Skin; static std::mutex m; static std::shared_ptr<const Skin> now;
std::shared_ptr<const Skin> skin_now() { std::lock_guard l(m); return now; }
#ifndef TMX_LOOK_SETUP
void skin_from(const fs::path&, const fs::path&, const fs::path&) {}
#else
namespace {
struct Canvas {                                                       // the window's thread only
    World world; std::vector<std::unique_ptr<Texture>> pictures; bool there;
    explicit Canvas(std::vector<Picture> p) : there(!p.empty()) { for (auto& x : p) pictures.push_back(std::make_unique<Texture>(std::move(x))); }
    ~Canvas() { ImGui::SetCurrentContext(world.c); }
    std::vector<uint32_t> paint(Skin::Part part, int w, int h, float scale, float top, float bottom, float reach) {
        using namespace rex::ui::pause_menu; std::vector<PictureRef> r; for (auto& t : pictures) r.push_back({ t->id(), (float)t->width, (float)t->height }); SetPictures(std::move(r));
        const SetupLook look = make_setup_look(there, w / scale, h / scale); world.pic = Picture(); world.begin(w, h); auto* list = ImGui::GetBackgroundDrawList(); const Rect all{ 0, 0, (float)w, (float)h }, in{ reach * scale, reach * scale, w - reach * scale, h - reach * scale };
        switch (part) {
        case Skin::kGround: DrawShapes(list, look.ground, all, all, scale); DrawShapes(list, look.screen, { look.margin * scale, top * scale, w - look.margin * scale, bottom * scale }, all, scale); break;
        case Skin::kTrack: DrawShapes(list, look.track, all, all, scale); break; case Skin::kBar: DrawShapes(list, look.bar, all, all, scale); break;
        case Skin::kButton: DrawShapes(list, look.button, in, all, scale); break; case Skin::kButtonLit: case Skin::kMain: case Skin::kMainLit: DrawShapes(list, look.button_lit, in, all, scale); if (part == Skin::kMainLit) DrawShapes(list, look.shine, in, all, scale); break;
        case Skin::kButtonDown: case Skin::kMainDown: DrawShapes(list, look.button_lit, in, all, scale); DrawShapes(list, look.pressed, in, all, scale); break;
        case Skin::kMainOff: DrawShapes(list, look.button, in, all, scale); DrawShapes(list, look.pressed, in, all, scale); break;
        }
        world.finish(0); SetPictures({}); return std::move(world.pic.px);
    }
};
}
void skin_from(const fs::path& home, const fs::path& user, const fs::path& disc) {
    std::vector<Picture> pictures; std::string font;
#ifdef TMX_LOOK_PICTURES
    static std::mutex reading; std::lock_guard one(reading);
    if (!_wgetenv(L"TMX_LOOK_DRAWN")) { look::FromGame g = look::from_game(home, user, disc); for (auto& i : g.images) { Picture p; p.width = i.width; p.height = i.height; p.px = std::move(i.px); pictures.push_back(std::move(p)); } font = std::move(g.font); }
#endif
    const bool there = !pictures.empty(); static bool had; { std::lock_guard l(m); if (now && there == had) return; }      // the same as before
    if (font.empty()) font = resource(ID_FONT_TITLE); const SetupLook k = make_setup_look(there, 700, 700); auto s = std::make_shared<Skin>();
    s->reach = k.reach; s->width = k.width; s->margin = k.margin; s->above = k.above; s->below = k.below; s->font.assign(font.begin(), font.end()); s->font_size = k.font_size; s->capitals = k.capitals; s->text = k.text; s->text2 = k.text2; s->off = k.off; s->head = k.head; s->head2 = k.head2; s->link = k.link; s->line = k.line; s->button = k.on_button; s->main = k.on_main; s->success = k.success; s->caution = k.caution; s->error = k.error;
    auto keep = std::make_shared<std::vector<Picture>>(std::move(pictures)); auto canvas = std::make_shared<std::unique_ptr<Canvas>>(); const float reach = k.reach;      // the canvas is made by the thread that paints
    s->paint = [=](Skin::Part part, int w, int h, float scale, float top, float bottom) {
        ImGuiContext* before = ImGui::GetCurrentContext(); if (!*canvas) *canvas = std::make_unique<Canvas>(std::move(*keep)); auto px = (*canvas)->paint(part, w, h, scale, top, bottom, part == Skin::kGround || part == Skin::kTrack || part == Skin::kBar ? 0.0f : reach); ImGui::SetCurrentContext(before); return px; };      // who asks may be in the middle of a frame of its own
    std::lock_guard l(m); now = std::move(s); had = there;
}
#endif
}
