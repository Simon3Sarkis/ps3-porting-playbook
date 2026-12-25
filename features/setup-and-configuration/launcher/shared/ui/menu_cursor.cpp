/**
 * @file        ui/menu_cursor.cpp
 * @brief       See rex/ui/menu_cursor.h
 */

#include <rex/ui/menu_cursor.h>

#include <algorithm>
#include <cmath>
#include <limits>

namespace rex::ui {

namespace {

// Signed distance from a point to a polygon's edge, negative inside (even-odd, so any winding works).
float PolygonDistance(const std::vector<std::array<float, 2>>& points, float x, float y) {
  float nearest = std::numeric_limits<float>::max();
  bool inside = false;
  for (size_t i = 0, j = points.size() - 1; i < points.size(); j = i++) {
    const float ax = points[j][0], ay = points[j][1];
    const float bx = points[i][0], by = points[i][1];
    const float ex = bx - ax, ey = by - ay;
    const float px = x - ax, py = y - ay;
    const float length_squared = ex * ex + ey * ey;
    const float t =
        length_squared > 0.0f ? std::clamp((px * ex + py * ey) / length_squared, 0.0f, 1.0f) : 0.0f;
    const float dx = px - ex * t, dy = py - ey * t;
    nearest = std::min(nearest, dx * dx + dy * dy);
    if ((ay > y) != (by > y) && x < (bx - ax) * (y - ay) / (by - ay) + ax) {
      inside = !inside;
    }
  }
  const float distance = std::sqrt(nearest);
  return inside ? -distance : distance;
}

}  // namespace

float MenuCursorHeight(uint32_t picture_height, double user_scale) {
  // 1080 -> 45 px, 1440 -> 60, 2160 -> 91.
  const double height = double(picture_height) * 0.042 * std::clamp(user_scale, 0.5, 3.0);
  return float(std::clamp(height, 20.0, 160.0));
}

MenuCursorImage RenderMenuCursor(const std::vector<MenuCursorLayer>& layers, float height_px) {
  MenuCursorImage image;
  if (layers.empty() || !(height_px > 0.0f)) {
    return image;
  }
  float x0 = 0.0f, y0 = 0.0f, x1 = 0.0f, y1 = 0.0f;
  for (const MenuCursorLayer& layer : layers) {
    const float reach = std::max(layer.grow, 0.0f) + layer.fade;
    for (const auto& point : layer.points) {
      x0 = std::min(x0, point[0] + layer.offset_x - reach);
      y0 = std::min(y0, point[1] + layer.offset_y - reach);
      x1 = std::max(x1, point[0] + layer.offset_x + reach);
      y1 = std::max(y1, point[1] + layer.offset_y + reach);
    }
  }
  // One spare pixel around for the soft edge; the tip lands on a pixel's corner.
  image.hot_x = int(std::ceil(-x0 * height_px)) + 1;
  image.hot_y = int(std::ceil(-y0 * height_px)) + 1;
  image.width = image.hot_x + int(std::ceil(x1 * height_px)) + 1;
  image.height = image.hot_y + int(std::ceil(y1 * height_px)) + 1;
  std::vector<float> pixels(size_t(image.width) * size_t(image.height) * 4, 0.0f);  // premultiplied

  for (const MenuCursorLayer& layer : layers) {
    if (layer.points.size() < 3) {
      continue;
    }
    float top = std::numeric_limits<float>::max(), bottom = std::numeric_limits<float>::lowest();
    for (const auto& point : layer.points) {
      top = std::min(top, point[1]);
      bottom = std::max(bottom, point[1]);
    }
    for (int row = 0; row < image.height; ++row) {
      const float y = (float(row - image.hot_y) + 0.5f) / height_px - layer.offset_y;
      const float mix = bottom > top ? std::clamp((y - top) / (bottom - top), 0.0f, 1.0f) : 0.0f;
      const auto channel = [mix](uint8_t a, uint8_t b) {
        return (float(a) + (float(b) - float(a)) * mix) / 255.0f;
      };
      const float red = channel(layer.top.r, layer.bottom.r);
      const float green = channel(layer.top.g, layer.bottom.g);
      const float blue = channel(layer.top.b, layer.bottom.b);
      const float opacity = channel(layer.top.a, layer.bottom.a);
      for (int column = 0; column < image.width; ++column) {
        const float x = (float(column - image.hot_x) + 0.5f) / height_px - layer.offset_x;
        const float distance = PolygonDistance(layer.points, x, y) - layer.grow;
        float coverage;
        if (layer.fade > 0.0f) {
          const float falloff = std::clamp(1.0f - distance / layer.fade, 0.0f, 1.0f);
          coverage = falloff * falloff;
        } else {
          coverage = std::clamp(0.5f - distance * height_px, 0.0f, 1.0f);
        }
        const float alpha = coverage * opacity;
        if (alpha <= 0.0f) {
          continue;
        }
        float* pixel = &pixels[(size_t(row) * size_t(image.width) + size_t(column)) * 4];
        pixel[0] = red * alpha + pixel[0] * (1.0f - alpha);
        pixel[1] = green * alpha + pixel[1] * (1.0f - alpha);
        pixel[2] = blue * alpha + pixel[2] * (1.0f - alpha);
        pixel[3] = alpha + pixel[3] * (1.0f - alpha);
      }
    }
  }

  image.rgba.resize(pixels.size());
  for (size_t i = 0; i < pixels.size(); i += 4) {
    const float alpha = pixels[i + 3];
    for (size_t c = 0; c < 3; ++c) {
      const float value = alpha > 0.0f ? pixels[i + c] / alpha : 0.0f;
      image.rgba[i + c] = uint8_t(std::lround(std::clamp(value, 0.0f, 1.0f) * 255.0f));
    }
    image.rgba[i + 3] = uint8_t(std::lround(std::clamp(alpha, 0.0f, 1.0f) * 255.0f));
  }
  return image;
}

}  // namespace rex::ui
