/**
 * @file        ui/overlay/overlay_text.h
 *
 * @brief       Text in the game's own font for overlays drawn over the game (the performance
 *              overlay, the pause menu): the per-game hooks of perf_overlay.h, the font read once
 *              from the player's files, its glyphs drawn into a texture at the size needed, and
 *              the plain UI font for letters the game's font lacks.
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */
#pragma once

#include <chrono>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>

#include <imgui.h>

#include <rex/ui/immediate_drawer.h>
#include <rex/ui/overlay/perf_overlay.h>

#include "text_utf8.h"

namespace rex::ui {

namespace perf_overlay {

// What the game set through perf_overlay.h, and its font once a thread has asked for it.
struct Hooks {
  std::mutex mutex;
  Theme theme;
  FontCallback font_callback;
  std::shared_ptr<HudAreasCallback> hud_callback;
  // The font, once LoadGameFont has asked the callback (nullptr = plain).
  uint64_t font_generation = 1;
  uint64_t font_loaded_generation = 0;
  std::shared_ptr<const Font> font;
};
Hooks& GetHooks();

// Asks the game for its font, once per callback (the result is kept for every overlay). Reads
// files: call it on a thread of the overlay's own. False while there is no answer yet: the game's
// files may not be there yet, so it tries again every 5 s, 12 times, when called again.
bool LoadGameFont();

}  // namespace perf_overlay

namespace overlay_text {

using perf_overlay::Font;

struct GlyphSet {
  std::unique_ptr<ImmediateTexture> texture;
  float width = 0.0f, height = 0.0f;
  float pixel_size = 0.0f;
  // The capitals' top and bottom (the baseline), from the line's top, at pixel_size.
  float cap_top = 0.0f, cap_bottom = 0.0f;
  std::unordered_map<uint32_t, Font::Glyph> glyphs;
};

// Needs `font`'s atlas (a bitmap font, or RasterizeFont's result). Nullptr if the texture can't be
// made.
std::unique_ptr<GlyphSet> MakeGlyphSet(ImmediateDrawer* drawer, const Font& font);

// A TrueType or outline font drawn at `pixel_size` (its line) into `out`'s atlas: ASCII and the
// degree sign; with `latin`, a TrueType font's accented Latin-1 letters too.
bool RasterizeFont(const Font& font, float pixel_size, Font& out, bool latin = false);

// A bitmap font drawn `factor` times bigger with its edges kept sharp, for screens far larger than
// it was made for.
Font EnlargeBitmapFont(const Font& font, int factor);
// A bitmap font drawn smaller (`scale` below 1): every pixel is the average of the ones it covers,
// so small text stays clean where the drawing's bilinear filter would skip pixels.
Font ShrinkBitmapFont(const Font& font, float scale);

struct TextFont {
  const GlyphSet* set = nullptr;  // nullptr: plain font only
  ImFont* plain = nullptr;
  float size = 16.0f;
  // The plain font's size against `size` and how far down its letters go, so that single letters
  // from it sit on the game font's line (the performance overlay leaves them as they are).
  float plain_scale = 1.0f;
  float plain_shift = 0.0f;
  // Every letter starts on a whole pixel: sharper, for sets drawn at exactly `size`.
  bool whole_pixels = false;

  // The degree sign is drawn as a ring sized from the digits (game fonts often have none, or a
  // small one with a wide advance): its top at the digits' top, its diameter a third of their
  // height, close to the digit before it and the "C" after it.
  struct Degree {
    float top, diameter, stroke, advance;
  };
  Degree DegreeMetrics() const;
  float Width(std::string_view text) const;
  // `y` is the line's top.
  void Draw(ImDrawList* list, float x, float y, ImU32 color, std::string_view text) const;
};

}  // namespace overlay_text
}  // namespace rex::ui
