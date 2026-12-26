/**
 * @file        rex/ui/overlay/pause_menu_style.h
 *
 * @brief       The look of the pause menu (pause_menu.h) as data: sizes, text colours and, for each
 *              part of the menu, a list of shapes drawn one over the other. A game describes its
 *              menu with these and never touches the component. No game art is involved.
 *
 * Units: 1 unit is a pixel of a 1080-line window; everything scales with the window's height.
 * Colours are 0xRRGGBBAA.
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */
#pragma once

#include <cstdint>
#include <utility>
#include <vector>

namespace rex::ui::pause_menu {

using Color = uint32_t;

// A colour per corner; the ones between are blended.
struct Colors {
  Color top_left = 0, top_right = 0, bottom_right = 0, bottom_left = 0;
};
inline Colors Flat(Color c) {
  return {c, c, c, c};
}
inline Colors Down(Color top, Color bottom) {
  return {top, top, bottom, bottom};
}
inline Colors Across(Color left, Color right) {
  return {left, right, right, left};
}

// A position along one side of the part being drawn: `part` of its size (0 left / top, 1 right /
// bottom) plus `units`. With `window` the whole window is measured instead of the part: bands that
// run to the window's edges on wide screens.
struct Edge {
  float part = 0.0f;
  float units = 0.0f;
  bool window = false;
};
inline Edge Near(float units) {
  return {0.0f, units, false};
}
inline Edge Far(float units) {
  return {1.0f, units, false};
}
inline Edge At(float part, float units = 0.0f) {
  return {part, units, false};
}
inline Edge WindowNear(float units = 0.0f) {
  return {0.0f, units, true};
}
inline Edge WindowFar(float units = 0.0f) {
  return {1.0f, units, true};
}

struct Area {
  Edge left = Near(0), top = Near(0), right = Far(0), bottom = Far(0);
};
// The part's rectangle, `units` smaller (negative: larger) on every side.
inline Area Inset(float units) {
  return {Near(units), Near(units), Far(-units), Far(-units)};
}

struct Point {
  Edge x, y;
};

// Corners a radius applies to.
enum Corners : uint8_t {
  kTopLeft = 1,
  kTopRight = 2,
  kBottomRight = 4,
  kBottomLeft = 8,
  kAllCorners = 15,
  kRightCorners = kTopRight | kBottomRight,
  kLeftCorners = kTopLeft | kBottomLeft,
  kTopCorners = kTopLeft | kTopRight,
};

struct Shape {
  enum class Kind : uint8_t {
    kFill,      // the area, with rounded corners when `radius` is set
    kOutline,   // a line inside the area's edge, `width` thick
    kGlow,      // a soft light (or shadow) round the area, `size` wide; negative = inwards
    kRadial,    // an ellipse filling the area that fades from its middle out
    kLines,     // thin lines across the area every `step_x` / `step_y` units (0 = none that way)
    kBrackets,  // the four corners' angles, `size` long, `width` thick
    kPolygon,   // `points`, filled; may be concave
    kStroke,    // a line through `points`, `width` thick at its middle; see `taper`, `smooth`
    kSpecks,  // `count` small irregular chips strewn inside the polygon `points`, up to `size` big
    kPicture,  // a piece of one of the Painter's pictures; nothing when it has none (SetPictures)
  };
  Kind kind = Kind::kFill;
  Area area;
  Colors colors;
  float radius = 0.0f;
  uint8_t corners = kAllCorners;
  float width = 1.0f;
  float size = 0.0f;
  float step_x = 0.0f, step_y = 0.0f;
  std::vector<Point> points;
  bool closed = false;  // kStroke: back to the first point
  bool smooth = false;  // kStroke: a curve through the points instead of straight pieces
  float taper = 0.0f;   // kStroke: how thin its ends get (1 = to nothing)
  float glow = 0.0f;    // kStroke: a soft light this wide on both sides
  int count = 0;        // kSpecks
  uint32_t seed = 1;    // kSpecks: another number, another pattern
  // kPicture. Its number, and the piece in its own pixels.
  int picture = 0;
  float from_x0 = 0.0f, from_y0 = 0.0f, from_x1 = 0.0f, from_y1 = 0.0f;
  // Borders of the piece that keep their shape while the middle is stretched, in its pixels, and how
  // many units one of these pixels gets (0: as many as the piece's height needs).
  float keep_left = 0.0f, keep_top = 0.0f, keep_right = 0.0f, keep_bottom = 0.0f;
  float grain = 0.0f;
  bool crop = false;        // not stretched: as high as the area, its middle in the area's middle
  float fade = 0.0f;        // cropped: units over which it comes in at its left and right edge
};
using Shapes = std::vector<Shape>;

inline Shape Fill(Area area, Colors colors, float radius = 0.0f, uint8_t corners = kAllCorners) {
  Shape s;
  s.kind = Shape::Kind::kFill;
  s.area = area;
  s.colors = colors;
  s.radius = radius;
  s.corners = corners;
  return s;
}
inline Shape Outline(Area area, Colors colors, float width, float radius = 0.0f,
                     uint8_t corners = kAllCorners) {
  Shape s = Fill(area, colors, radius, corners);
  s.kind = Shape::Kind::kOutline;
  s.width = width;
  return s;
}
inline Shape Glow(Area area, Colors colors, float size, float radius = 0.0f,
                  uint8_t corners = kAllCorners) {
  Shape s = Fill(area, colors, radius, corners);
  s.kind = Shape::Kind::kGlow;
  s.size = size;
  return s;
}
inline Shape Radial(Area area, Color color) {
  Shape s = Fill(area, Flat(color));
  s.kind = Shape::Kind::kRadial;
  return s;
}
inline Shape Lines(Area area, Colors colors, float width, float step_x, float step_y) {
  Shape s = Fill(area, colors);
  s.kind = Shape::Kind::kLines;
  s.width = width;
  s.step_x = step_x;
  s.step_y = step_y;
  return s;
}
inline Shape Brackets(Area area, Colors colors, float width, float length) {
  Shape s = Fill(area, colors);
  s.kind = Shape::Kind::kBrackets;
  s.width = width;
  s.size = length;
  return s;
}
inline Shape Polygon(std::vector<Point> points, Colors colors) {
  Shape s;
  s.kind = Shape::Kind::kPolygon;
  s.points = std::move(points);
  s.colors = colors;
  return s;
}
inline Shape Stroke(std::vector<Point> points, Colors colors, float width, float taper = 0.0f,
                    bool smooth = false, float glow = 0.0f) {
  Shape s;
  s.kind = Shape::Kind::kStroke;
  s.points = std::move(points);
  s.colors = colors;
  s.width = width;
  s.taper = taper;
  s.smooth = smooth;
  s.glow = glow;
  return s;
}
inline Shape Specks(std::vector<Point> inside, Colors colors, int count, float size,
                    uint32_t seed) {
  Shape s;
  s.kind = Shape::Kind::kSpecks;
  s.points = std::move(inside);
  s.colors = colors;
  s.count = count;
  s.size = size;
  s.seed = seed;
  return s;
}

// A piece of a picture, stretched over the area.
struct Piece {
  float x0 = 0.0f, y0 = 0.0f, x1 = 0.0f, y1 = 0.0f;
};
inline Shape Pictured(int picture, Piece piece, Area area, Color tint = 0xFFFFFFFF) {
  Shape s = Fill(area, Flat(tint));
  s.kind = Shape::Kind::kPicture;
  s.picture = picture;
  s.from_x0 = piece.x0;
  s.from_y0 = piece.y0;
  s.from_x1 = piece.x1;
  s.from_y1 = piece.y1;
  return s;
}
// The same with borders that keep their shape: frames, buttons.
inline Shape Framed(int picture, Piece piece, Piece keep, float grain, Area area,
                    Color tint = 0xFFFFFFFF) {
  Shape s = Pictured(picture, piece, area, tint);
  s.keep_left = keep.x0;
  s.keep_top = keep.y0;
  s.keep_right = keep.x1;
  s.keep_bottom = keep.y1;
  s.grain = grain;
  return s;
}
// The same, not stretched but cut off left and right.
inline Shape Cropped(int picture, Piece piece, float fade, Area area,
                     Color tint = 0xFFFFFFFF) {
  Shape s = Pictured(picture, piece, area, tint);
  s.crop = true;
  s.fade = fade;
  return s;
}

// How one kind of text looks. `size` is the height of a capital letter in units, so the game's font
// and the plain one come out equally big.
struct TextLook {
  float size = 22.0f;
  Color color = 0xFFFFFFFF;
  Color shadow = 0;  // one copy behind the text, moved by shadow_x, shadow_y
  float shadow_x = 0.0f, shadow_y = 0.0f;
  Color glow = 0;  // a soft light round the letters, glow_size wide
  float glow_size = 0.0f;
};

enum class Align : uint8_t { kLeft, kCenter, kRight };

struct PauseMenuStyle {
  // Where things are, in units. The content is the window's middle, at most 16:9 wide.
  struct Layout {
    float margin = 96.0f;  // the content's left and right edge to the menu
    float title_top = 96.0f;
    float title_height = 72.0f;
    float title_x = 0.0f;  // from the column's left edge
    // The title stands over the page, inside its panel, which is always there in its full size and
    // drawn first.
    bool title_in_panel = false;
    // The title ends with the column instead of running over the panel's side: for a panel that
    // starts beside the title.
    bool title_in_column = false;
    float column_width = 540.0f;
    float rows_top = 208.0f;
    float row_height = 58.0f;
    float row_gap = 8.0f;
    float row_padding = 24.0f;   // the text's distance to the row's ends
    float focused_shift = 0.0f;  // the focused row moves right by this much
    Align row_align = Align::kLeft;
    float panel_gap = 56.0f;  // column to panel
    float panel_top = 208.0f;
    float panel_width = 1100.0f;  // at most
    float panel_right = 0.0f;     // it ends this much before the content does
    float panel_padding = 32.0f;
    float tab_height = 52.0f;
    float tab_gap = 8.0f;
    float setting_height = 54.0f;
    float setting_gap = 6.0f;
    float setting_padding = 20.0f;
    float value_part = 0.44f;    // of a settings row, for its value
    float help_height = 112.0f;  // the settings page's help line(s)
    float footer_height = 64.0f;
    float footer_bottom = 40.0f;  // from the window's bottom
    Align footer_align = Align::kLeft;
    float box_width = 720.0f;  // the confirm box
    float box_padding = 40.0f;
    float button_width = 220.0f;
    float button_height = 58.0f;
    float slide = 28.0f;  // the menu comes in from this far to the left
  };
  Layout layout;

  bool uppercase = false;  // all text but the help lines in capitals
  bool uppercase_help = false;

  // Text.
  TextLook title{44.0f};
  TextLook row{24.0f}, row_focused{24.0f}, row_open{24.0f};  // open: its page has the focus
  TextLook panel_title{28.0f};
  TextLook help{20.0f};
  TextLook tab{18.0f}, tab_open{18.0f};
  TextLook setting{21.0f}, setting_focused{21.0f};
  TextLook value{20.0f}, value_focused{20.0f};
  TextLook restart{13.0f}, restart_focused{13.0f};  // "Restart needed" on a settings row
  TextLook box_title{30.0f}, box_text{20.0f};
  TextLook button{22.0f}, button_focused{22.0f};
  TextLook footer{18.0f};

  // The menu's parts, back to front. `scrim` covers the window; `back` is behind everything else
  // and covers the content's area, for frames round the whole menu.
  Shapes scrim, back;
  Shapes title_part;  // the title's rectangle: content wide
  Shapes column;      // behind the rows
  Shapes row_part, row_focused_part, row_open_part;
  Shapes help_panel;      // the focused row's help
  Shapes settings_panel;  // the PC settings page
  Shapes tabs_part;       // behind all tabs
  Shapes tab_part, tab_open_part;
  Shapes setting_part, setting_focused_part;
  Shapes settings_help;   // behind the page's help line
  Shapes box_scrim, box;  // over the menu while a question is up; the question
  Shapes button_part, button_focused_part;
  Shapes footer_part;  // the footer's rectangle: content wide

  // The arrows either side of a value, and the thin line under it that shows where the choice is.
  Color arrow = 0xFFFFFF80, arrow_focused = 0xFFFFFFFF;
  Color track = 0xFFFFFF30, track_focused = 0xFFFFFF50;
  Color mark = 0xFFFFFF90, mark_focused = 0xFFFFFFFF;

  Color scroll_track = 0xFFFFFF20, scroll_thumb = 0xFFFFFFA0;
  float scroll_width = 6.0f;

  // Button prompts, drawn from code: keys as caps, pad buttons as discs.
  Color key_fill = 0xF0F0F0FF, key_edge = 0x808080FF, key_text = 0x202020FF;
  Color pad_fill = 0x202224FF, pad_edge = 0xFFFFFF50, pad_text = 0xFFFFFFFF;
  // The letters and symbols in the maker's colours (green A, blue cross); off: all in pad_text.
  bool pad_colors = true;
};

}  // namespace rex::ui::pause_menu

namespace rex::ui {
using PauseMenuStyle = pause_menu::PauseMenuStyle;
}  // namespace rex::ui
