/**
 * @file        ui/overlay/pause_menu_draw.h
 *
 * @brief       Draws the pause menu (pause_menu_state.h) into an ImGui draw list: the style's
 *              shapes, the texts and the button prompts. Needs an ImGui frame but no window, so
 *              tests/pause_menu can render it to a picture.
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */
#pragma once

#include <memory>
#include <string_view>
#include <vector>

#include <imgui.h>

#include "overlay_text.h"
#include "pause_menu_state.h"

namespace rex::ui::pause_menu {

// The game's font drawn at each size the style uses, for one scale.
struct FontSizes {
  float scale = 0.0f;
  std::vector<overlay_text::Font> fonts;  // from small to big
};
// Any thread; takes a few milliseconds.
FontSizes MakeFontSizes(const overlay_text::Font& font, const PauseMenuStyle& style, float scale);

class Painter : public TextMeasure {
 public:
  // The plain font's normal and heavier weight.
  void SetPlainFonts(ImFont* normal, ImFont* strong);
  // The game's font; empty for none. The textures are made by the next Prepare.
  void SetGameFont(FontSizes sizes);
  bool has_game_font() const { return !sets_.empty() || !pending_.fonts.empty(); }
  // Makes the textures. Call it (UI thread) before laying out.
  void Prepare(ImmediateDrawer* drawer);
  // Drops the textures, before the drawer goes.
  void Release();

  float Width(std::string_view text, float size, Face face) const override;

  // The whole menu as laid out by State::UpdateLayout. `presence`: State::Presence.
  void Draw(ImDrawList* list, const State& state, float presence) const;

 private:
  struct Placed {
    overlay_text::TextFont font;
    float cap_top = 0.0f;  // from the line's top to the capitals' top
  };
  // A value's arrows, the line under it and the piece of it that shows the choice.
  struct Accents {
    Color arrow, track, mark;
  };
  struct PlainMetrics {
    ImFont* font = nullptr;
    float cap_top = 0.2f, cap_height = 0.7f;  // of the font size
  };
  static PlainMetrics Measure(ImFont* font);
  Placed FontFor(float size, Face face) const;
  // `y` is the capitals' top.
  void Text(ImDrawList* list, float x, float y, std::string_view text, float size, Face face,
            const TextLook& look, float scale) const;
  void Line(ImDrawList* list, const Rect& in, const FittedLine& line, const TextLook& look,
            Align align, float scale) const;
  void Row(ImDrawList* list, const RowBox& row, const TextLook& label, const TextLook& value,
           const TextLook& tag, const Accents& accents, bool is_key, bool changed, int index,
           int count, Align align, float scale) const;
  void Glyph(ImDrawList* list, const PromptGlyph& glyph, const Rect& box,
             const PauseMenuStyle& style, float text_size) const;

  FontSizes pending_;
  std::vector<std::unique_ptr<overlay_text::GlyphSet>> sets_;
  PlainMetrics normal_, strong_;
};

// The pictures that shapes of the kind kPicture name by number, of whoever draws on this thread. Size in
// pixels. They stay the caller's.
struct PictureRef {
  ImTextureID id{};
  float width = 0.0f, height = 0.0f;
};
void SetPictures(std::vector<PictureRef> pictures);

// One style part; exposed for the tests.
void DrawShapes(ImDrawList* list, const Shapes& shapes, const Rect& part, const Rect& window,
                float scale);

}  // namespace rex::ui::pause_menu
