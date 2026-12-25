/**
 * @file        rex/ui/overlay/perf_overlay.h
 *
 * @brief       The performance overlay's per-game hooks: its look (theme), the game's own font
 *              and the screen areas the game's HUD uses, so the overlay matches the game and
 *              never sits on its HUD.
 *
 * The overlay itself is FpsOverlayDialog (fps_overlay.h), shown by the `show_fps_counter` and
 * `show_fps_counter_detail` settings (the "Performance overlay" row of SettingsModel: Off, Basic =
 * frame rate, Advanced = frame rate, frame time and its graph, CPU, GPU, RAM, VRAM, temperatures
 * and power). A game sets its hooks once, early (before or after the overlay is shown):
 *
 *   rex::ui::perf_overlay::Theme theme;          // the game's HUD colours and box
 *   theme.box = 0xFFFFFFE6; theme.border = 0x000000FF; theme.text = 0x000000FF;
 *   rex::ui::perf_overlay::SetTheme(theme);
 *   rex::ui::perf_overlay::SetFontCallback([](rex::ui::perf_overlay::Font& font) {
 *     return ReadMyGameFont(font);               // from the player's files; false = plain font
 *   });
 *   rex::ui::perf_overlay::SetHudAreasCallback(
 *       [](const rex::ui::perf_overlay::Screen& screen, std::vector<rex::ui::perf_overlay::Rect>& areas) {
 *         if (InPlay()) areas.push_back(screen.Picture(0.02f, 0.80f, 0.30f, 0.97f));  // health
 *       });
 */

#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace rex::ui::perf_overlay {

// Colours are 0xRRGGBBAA.
struct Theme {
  uint32_t box = 0x000000A0;          // the box behind the text
  uint32_t border = 0x00000000;       // its border (alpha 0 = none)
  uint32_t text = 0xFFFFFFFF;         // values
  uint32_t label = 0xFFFFFFB0;        // names ("CPU", "ms", "GB")
  uint32_t graph_line = 0xFFFFFFFF;   // frame-time graph
  uint32_t graph_fill = 0xFFFFFF30;   // under the graph line
  uint32_t graph_target = 0xFFFFFF60; // the line at the target frame time
  uint32_t graph_spike = 0xFF5040FF;  // frames over twice the target time
  // Sizes in pixels of a 1080-line output (scaled with the output's height).
  float text_size = 22.0f;            // Basic and the first Advanced line
  float small_text_size = 16.0f;      // the other Advanced lines
  float border_width = 2.0f;
  float corner_radius = 0.0f;
  float padding_x = 10.0f;
  float padding_y = 6.0f;
  float line_gap = 2.0f;
  float margin = 16.0f;               // from the screen's edge and from HUD areas
  float graph_width = 200.0f;
  float graph_height = 40.0f;
  bool uppercase = false;             // labels in capitals (for HUDs that only use capitals)
  // Corner tried first: 0 top right, 1 top left, 2 bottom right, 3 bottom left. The others are
  // tried after it, in that order, when HUD areas cover it.
  int corner = 0;
};

// The game's font for the overlay, read from the player's files (never shipped). One of:
// - `ttf`: a TrueType / OpenType file's bytes;
// - `outlines`: the glyphs' contours (lines and quadratic curves, as Scaleform and Flash fonts
//   store them) in font units, y growing down, baseline at 0; `ascent` + `descent` (font units,
//   both positive) is the line. The overlay draws them at the sizes it needs (ASCII and the
//   degree sign are enough);
// - a bitmap font: `atlas` (width x height, 8-bit coverage, one byte a pixel, rows top to
//   bottom) and its glyphs, all in atlas pixels; `pixel_size` is the size it was drawn at (its
//   line height without spacing). The overlay scales it to the theme's text sizes.
struct Font {
  std::string name;  // for the log
  std::vector<uint8_t> ttf;

  struct OutlinePoint {
    float x = 0.0f, y = 0.0f;
    bool control = false;  // the control point of a quadratic curve to the next point
  };
  struct Outline {
    uint32_t codepoint = 0;
    float advance = 0.0f;
    std::vector<std::vector<OutlinePoint>> contours;  // each closed (back to its first point)
  };
  std::vector<Outline> outlines;
  float ascent = 0.0f;
  float descent = 0.0f;
  bool even_odd = true;  // fill rule: even-odd (Flash, Scaleform), else non-zero

  int atlas_width = 0;
  int atlas_height = 0;
  std::vector<uint8_t> atlas;
  struct Glyph {
    uint32_t codepoint = 0;
    int x = 0, y = 0, width = 0, height = 0;  // its rectangle in the atlas
    float offset_x = 0.0f;  // from the pen position to the rectangle's left
    float offset_y = 0.0f;  // from the line's top to the rectangle's top
    float advance = 0.0f;   // pen movement
  };
  std::vector<Glyph> glyphs;
  float pixel_size = 0.0f;
};
// Fills `font` and returns true, or returns false for the plain font. Runs once, on the
// overlay's sampling thread (not the render thread), the first time the overlay is shown.
using FontCallback = std::function<bool(Font& font)>;

// Rectangles in output pixels (the window's drawable area, top left 0, 0).
struct Rect {
  float x0 = 0.0f, y0 = 0.0f, x1 = 0.0f, y1 = 0.0f;
};
struct Screen {
  float output_width = 0.0f;
  float output_height = 0.0f;
  // Where the game's picture is on the output (letterboxed or pillarboxed when the shapes
  // differ); the whole output until the first frame.
  Rect picture;
  // A rectangle of the game's picture, in its own 0..1 units (0, 0 its top left), in output
  // pixels.
  Rect Picture(float x0, float y0, float x1, float y1) const {
    const float w = picture.x1 - picture.x0, h = picture.y1 - picture.y0;
    return {picture.x0 + x0 * w, picture.y0 + y0 * h, picture.x0 + x1 * w, picture.y0 + y1 * h};
  }
};
// Adds the areas the game's HUD uses on the current screen (play, menus, cutscenes), at this
// output size. Runs on the UI thread every frame the overlay is drawn: keep it cheap (read a
// few values the game's hooks set, no guest calls).
using HudAreasCallback = std::function<void(const Screen& screen, std::vector<Rect>& areas)>;

void SetTheme(const Theme& theme);
Theme GetTheme();
void SetFontCallback(FontCallback callback);
void SetHudAreasCallback(HudAreasCallback callback);

}  // namespace rex::ui::perf_overlay
