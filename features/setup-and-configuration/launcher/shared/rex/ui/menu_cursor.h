/**
 * @file        ui/menu_cursor.h
 * @brief       A mouse cursor drawn from code in a game's own menu style
 *
 * A port describes its cursor as layered polygons (MenuCursorStyle). The window draws them at a size that
 * follows the picture's height and hands the result to the system as a hardware cursor, so the cursor costs
 * no frame time and moves with the mouse even while a frame is late. No game art is involved.
 */
#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace rex::ui {

struct MenuCursorColor {
  uint8_t r = 255, g = 255, b = 255, a = 255;
};

// One polygon, painted over the layers before it. Units: 1 = the cursor's height, x right, y down; the tip
// (what points) is at 0, 0.
struct MenuCursorLayer {
  std::vector<std::array<float, 2>> points;
  // Moves the edge out (outlines, rounded corners) or, negative, in.
  float grow = 0.0f;
  // 0 = a sharp edge; above 0 the colour fades out over this distance beyond the edge (glows, shadows).
  float fade = 0.0f;
  float offset_x = 0.0f, offset_y = 0.0f;
  // Top to bottom gradient over the polygon's height.
  MenuCursorColor top, bottom;
};

struct MenuCursorStyle {
  std::vector<MenuCursorLayer> normal;
  // While a mouse button is held; empty = the same as normal.
  std::vector<MenuCursorLayer> pressed;
};

struct MenuCursorImage {
  int width = 0, height = 0;
  int hot_x = 0, hot_y = 0;
  std::vector<uint8_t> rgba;  // straight alpha, rows top to bottom
};

// Draws the layers with the cursor `height_px` tall (the image is larger when a glow or outline sticks out).
MenuCursorImage RenderMenuCursor(const std::vector<MenuCursorLayer>& layers, float height_px);

// The height in pixels for a picture this many pixels tall: the same share of the picture at every resolution.
float MenuCursorHeight(uint32_t picture_height, double user_scale);

}  // namespace rex::ui
