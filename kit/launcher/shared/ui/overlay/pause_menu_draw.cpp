/**
 * @file        ui/overlay/pause_menu_draw.cpp
 *
 * @brief       Draws the pause menu (pause_menu_draw.h).
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */
#include "pause_menu_draw.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace rex::ui::pause_menu {

namespace {

constexpr float kPi = 3.14159265f;

ImU32 ToIm(Color c) {
  return IM_COL32((c >> 24) & 0xFF, (c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF);
}
Color Faded(Color c, float k) {
  return (c & 0xFFFFFF00) | Color(float(c & 0xFF) * std::clamp(k, 0.0f, 1.0f) + 0.5f);
}
float Channel(Color c, int shift) {
  return float((c >> shift) & 0xFF);
}

// The colour at u, v (0..1 across and down) between the four corners', alpha times `alpha`.
ImU32 Blend(const Colors& c, float u, float v, float alpha) {
  u = std::clamp(u, 0.0f, 1.0f);
  v = std::clamp(v, 0.0f, 1.0f);
  auto channel = [&](int shift) {
    const float top = Channel(c.top_left, shift) * (1 - u) + Channel(c.top_right, shift) * u;
    const float bottom =
        Channel(c.bottom_left, shift) * (1 - u) + Channel(c.bottom_right, shift) * u;
    return top * (1 - v) + bottom * v;
  };
  return IM_COL32(int(channel(24) + 0.5f), int(channel(16) + 0.5f), int(channel(8) + 0.5f),
                  int(channel(0) * alpha + 0.5f));
}

float Resolve(const Edge& e, float a0, float a1, float w0, float w1, float scale) {
  const float from = e.window ? w0 : a0, to = e.window ? w1 : a1;
  return from + (to - from) * e.part + e.units * scale;
}
Rect Resolve(const Area& area, const Rect& part, const Rect& window, float scale) {
  Rect r;
  r.x0 = std::round(Resolve(area.left, part.x0, part.x1, window.x0, window.x1, scale));
  r.x1 = std::round(Resolve(area.right, part.x0, part.x1, window.x0, window.x1, scale));
  r.y0 = std::round(Resolve(area.top, part.y0, part.y1, window.y0, window.y1, scale));
  r.y1 = std::round(Resolve(area.bottom, part.y0, part.y1, window.y0, window.y1, scale));
  return r;
}

ImDrawFlags RoundFlags(uint8_t corners) {
  if (corners == 0) {
    return ImDrawFlags_RoundCornersNone;
  }
  return (corners & kTopLeft ? ImDrawFlags_RoundCornersTopLeft : 0) |
         (corners & kTopRight ? ImDrawFlags_RoundCornersTopRight : 0) |
         (corners & kBottomRight ? ImDrawFlags_RoundCornersBottomRight : 0) |
         (corners & kBottomLeft ? ImDrawFlags_RoundCornersBottomLeft : 0);
}

// A strip mesh: `lines` rows of `count` points each, neighbours joined, with an alpha per point.
struct Strip {
  Strip(ImDrawList* list, int count, int lines, bool closed)
      : list_(list), count_(count), base_(list->_VtxCurrentIdx) {
    const int pieces = closed ? count : count - 1;
    list->PrimReserve(pieces * (lines - 1) * 6, count * lines);
    for (int l = 0; l + 1 < lines; ++l) {
      for (int i = 0; i < pieces; ++i) {
        const int j = (i + 1) % count;
        const unsigned a = base_ + unsigned(l * count + i), b = base_ + unsigned(l * count + j);
        const unsigned c = a + unsigned(count), d = b + unsigned(count);
        for (unsigned v : {a, b, d, a, d, c}) {
          list->PrimWriteIdx(ImDrawIdx(v));
        }
      }
    }
  }
  void Point(float x, float y, float alpha) {
    list_->PrimWriteVtx(ImVec2(x, y), ImGui::GetIO().Fonts->TexUvWhitePixel,
                        IM_COL32(255, 255, 255, int(std::clamp(alpha, 0.0f, 1.0f) * 255 + 0.5f)));
  }
  ImDrawList* list_;
  int count_;
  unsigned base_;
};

// The outline of `r` moved outwards by `out` (negative: inwards), always the same number of points.
void RoundedOutline(const Rect& r, float radius, uint8_t corners, float out, int steps,
                    std::vector<ImVec2>& points) {
  points.clear();
  const Rect o{r.x0 - out, r.y0 - out, r.x1 + out, r.y1 + out};
  static constexpr float kStart[4] = {kPi, kPi * 1.5f, 0.0f, kPi * 0.5f};
  static constexpr uint8_t kBits[4] = {kTopLeft, kTopRight, kBottomRight, kBottomLeft};
  for (int c = 0; c < 4; ++c) {
    const float base = corners & kBits[c] ? radius : 0.0f;
    const float limit = std::max(0.0f, std::min(o.width(), o.height()) * 0.5f);
    const float k = std::clamp(base + out, 0.0f, limit);
    const float x = c == 0 || c == 3 ? o.x0 + k : o.x1 - k;
    const float y = c < 2 ? o.y0 + k : o.y1 - k;
    for (int i = 0; i <= steps; ++i) {
      const float a = kStart[c] + kPi * 0.5f * float(i) / float(steps);
      points.push_back(ImVec2(x + std::cos(a) * k, y + std::sin(a) * k));
    }
  }
}

void DrawGlow(ImDrawList* list, const Rect& r, float radius, uint8_t corners, float size) {
  const int rings = std::clamp(int(std::abs(size) / 3.0f), 5, 12);
  constexpr int kSteps = 6;
  std::vector<ImVec2> points;
  Strip strip(list, 4 * (kSteps + 1), rings + 1, true);
  for (int ring = 0; ring <= rings; ++ring) {
    const float t = float(ring) / float(rings);
    RoundedOutline(r, radius, corners, size * t, kSteps, points);
    for (const ImVec2& p : points) {
      strip.Point(p.x, p.y, (1.0f - t) * (1.0f - t));
    }
  }
}

void DrawRadial(ImDrawList* list, const Rect& r) {
  constexpr int kRings = 10, kAround = 48;
  Strip strip(list, kAround, kRings + 1, true);
  for (int ring = 0; ring <= kRings; ++ring) {
    const float t = float(ring) / kRings;
    const float a = (1.0f - t * t) * (1.0f - t * t);
    for (int i = 0; i < kAround; ++i) {
      const float angle = 2.0f * kPi * float(i) / kAround;
      strip.Point(r.middle_x() + std::cos(angle) * r.width() * 0.5f * t,
                  r.middle_y() + std::sin(angle) * r.height() * 0.5f * t, a);
    }
  }
}

// A band along `line`: at each offset across (in half widths plus pixels) an alpha.
struct BandLine {
  float part;    // of the half width
  float pixels;  // more
  float alpha;
};
void DrawBand(ImDrawList* list, const std::vector<ImVec2>& line, const std::vector<float>& half,
              const std::vector<float>& alpha, bool closed,
              std::initializer_list<BandLine> across) {
  const int count = int(line.size());
  if (count < 2) {
    return;
  }
  std::vector<ImVec2> normals(line.size());
  for (int i = 0; i < count; ++i) {
    const ImVec2 a = line[size_t(i > 0 ? i - 1 : closed ? count - 1 : 0)];
    const ImVec2 b = line[size_t(i + 1 < count ? i + 1 : closed ? 0 : count - 1)];
    const ImVec2 p = line[size_t(i)];
    auto normal = [](ImVec2 from, ImVec2 to) {
      const float dx = to.x - from.x, dy = to.y - from.y;
      const float len = std::sqrt(dx * dx + dy * dy);
      return len > 0.0001f ? ImVec2(dy / len, -dx / len) : ImVec2(0, 0);
    };
    const ImVec2 n0 = normal(a, p), n1 = normal(p, b);
    ImVec2 n(n0.x + n1.x, n0.y + n1.y);
    const float len = std::sqrt(n.x * n.x + n.y * n.y);
    if (len > 0.0001f) {
      n = ImVec2(n.x / len, n.y / len);
      // Corners keep the band's width, up to twice as far out.
      const float along = std::max({n.x * n0.x + n.y * n0.y, n.x * n1.x + n.y * n1.y, 0.5f});
      n = ImVec2(n.x / along, n.y / along);
    }
    normals[size_t(i)] = n;
  }
  Strip strip(list, count, int(across.size()), closed);
  for (const BandLine& b : across) {
    for (int i = 0; i < count; ++i) {
      const float d = half[size_t(i)] * b.part + b.pixels;
      strip.Point(line[size_t(i)].x + normals[size_t(i)].x * d,
                  line[size_t(i)].y + normals[size_t(i)].y * d, b.alpha * alpha[size_t(i)]);
    }
  }
}

void DrawStroke(ImDrawList* list, const Shape& s, const std::vector<ImVec2>& points, float scale) {
  std::vector<ImVec2> line;
  if (s.smooth && points.size() > 2) {
    // Catmull-Rom through the points.
    const int count = int(points.size());
    auto at = [&](int i) {
      return points[size_t(s.closed ? (i + count) % count : std::clamp(i, 0, count - 1))];
    };
    const int pieces = s.closed ? count : count - 1;
    constexpr int kSteps = 10;
    for (int i = 0; i < pieces; ++i) {
      const ImVec2 a = at(i - 1), b = at(i), c = at(i + 1), d = at(i + 2);
      for (int k = 0; k < kSteps; ++k) {
        const float t = float(k) / kSteps, t2 = t * t, t3 = t2 * t;
        auto mix = [&](float p0, float p1, float p2, float p3) {
          return 0.5f * (2 * p1 + (p2 - p0) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t2 +
                         (3 * p1 - p0 - 3 * p2 + p3) * t3);
        };
        line.push_back(ImVec2(mix(a.x, b.x, c.x, d.x), mix(a.y, b.y, c.y, d.y)));
      }
    }
    if (!s.closed) {
      line.push_back(points.back());
    }
  } else {
    // Pieces short enough for the taper to look round.
    for (size_t i = 0; i < points.size(); ++i) {
      line.push_back(points[i]);
      for (int k = 1; s.taper > 0.0f && i + 1 < points.size() && k < 8; ++k) {
        const float t = float(k) / 8.0f;
        line.push_back(ImVec2(points[i].x + (points[i + 1].x - points[i].x) * t,
                              points[i].y + (points[i + 1].y - points[i].y) * t));
      }
    }
  }
  float length = 0.0f;
  std::vector<float> along(line.size(), 0.0f);
  for (size_t i = 1; i < line.size(); ++i) {
    length += std::hypot(line[i].x - line[i - 1].x, line[i].y - line[i - 1].y);
    along[i] = length;
  }
  std::vector<float> half(line.size()), alpha(line.size());
  for (size_t i = 0; i < line.size(); ++i) {
    const float t = length > 0.0f ? along[i] / length * 2.0f - 1.0f : 0.0f;
    half[i] = std::max(1.0f, s.width * scale) * 0.5f * (1.0f - s.taper * t * t);
    // The light goes out with the line instead of ending in a straight cut.
    alpha[i] = 1.0f - s.taper * std::pow(std::abs(t), 6.0f);
  }
  if (s.glow > 0.0f) {
    const float g = s.glow * scale;
    DrawBand(list, line, half, alpha, s.closed,
             {{-1, -g, 0.0f},
              {-1, -g * 0.5f, 0.12f},
              {0, 0, 0.45f},
              {1, g * 0.5f, 0.12f},
              {1, g, 0.0f}});
  }
  DrawBand(list, line, half, alpha, s.closed,
           {{-1, -0.5f, 0.0f}, {-1, 0.5f, 1.0f}, {1, -0.5f, 1.0f}, {1, 0.5f, 0.0f}});
}

bool InPolygon(const std::vector<ImVec2>& points, float x, float y) {
  bool inside = false;
  for (size_t i = 0, j = points.size() - 1; i < points.size(); j = i++) {
    const ImVec2 &a = points[i], &b = points[j];
    if ((a.y > y) != (b.y > y) && x < (b.x - a.x) * (y - a.y) / (b.y - a.y) + a.x) {
      inside = !inside;
    }
  }
  return inside;
}

void FillPolygon(ImDrawList* list, std::vector<ImVec2>& points) {
  if (points.size() < 3) {
    return;
  }
  // ImGui wants them clockwise (y down), or the soft edge falls inside.
  float area = 0.0f;
  for (size_t i = 0, j = points.size() - 1; i < points.size(); j = i++) {
    area += points[j].x * points[i].y - points[i].x * points[j].y;
  }
  if (area < 0.0f) {
    std::reverse(points.begin(), points.end());
  }
  list->AddConcavePolyFilled(points.data(), int(points.size()), IM_COL32_WHITE);
}

void DrawSpecks(ImDrawList* list, const Shape& s, const std::vector<ImVec2>& inside, float scale) {
  if (inside.size() < 3) {
    return;
  }
  Rect r{inside[0].x, inside[0].y, inside[0].x, inside[0].y};
  for (const ImVec2& p : inside) {
    r = {std::min(r.x0, p.x), std::min(r.y0, p.y), std::max(r.x1, p.x), std::max(r.y1, p.y)};
  }
  uint32_t state = s.seed * 747796405u + 2891336453u;
  auto random = [&] {
    state = state * 1664525u + 1013904223u;
    return float(state >> 8) / 16777216.0f;
  };
  for (int i = 0; i < s.count; ++i) {
    const float x = r.x0 + random() * r.width(), y = r.y0 + random() * r.height();
    const float size = s.size * scale * (0.25f + 0.75f * random() * random());
    const float turn = random() * kPi, flat = 0.35f + 0.5f * random(),
                alpha = 0.35f + 0.65f * random();
    ImVec2 chip[5];
    for (int k = 0; k < 5; ++k) {
      const float a = 2.0f * kPi * (float(k) + 0.6f * random()) / 5.0f;
      const float cx = std::cos(a) * size * 0.5f, cy = std::sin(a) * size * 0.5f * flat;
      chip[k] = ImVec2(x + cx * std::cos(turn) - cy * std::sin(turn),
                       y + cx * std::sin(turn) + cy * std::cos(turn));
    }
    if (InPolygon(inside, x, y)) {
      list->AddConvexPolyFilled(chip, 5, IM_COL32(255, 255, 255, int(alpha * 255)));
    }
  }
}

thread_local std::vector<PictureRef> pictures_here;

// A piece of a picture on whole pixels, in white. `a0`, `a1`: how solid it is left and right.
void Quad(ImDrawList* list, const PictureRef& p, float x0, float y0, float x1, float y1, float u0,
          float v0, float u1, float v1, float a0 = 1.0f, float a1 = 1.0f) {
  if (x1 <= x0 || y1 <= y0) {
    return;
  }
  const int first = list->VtxBuffer.Size;
  list->AddImage(p.id, ImVec2(x0, y0), ImVec2(x1, y1), ImVec2(u0 / p.width, v0 / p.height),
                 ImVec2(u1 / p.width, v1 / p.height));
  if (a0 < 1.0f || a1 < 1.0f) {
    for (int i = first; i < list->VtxBuffer.Size; ++i) {
      ImDrawVert& v = list->VtxBuffer[i];
      v.col = IM_COL32(255, 255, 255, int((v.pos.x <= x0 ? a0 : a1) * 255.0f + 0.5f));
    }
  }
}

void DrawPicture(ImDrawList* list, const Shape& s, const Rect& r, float scale) {
  if (s.picture < 0 || size_t(s.picture) >= pictures_here.size() || r.width() < 1.0f ||
      r.height() < 1.0f) {
    return;
  }
  const PictureRef& p = pictures_here[size_t(s.picture)];
  if (s.crop) {
    const float k = r.height() / (s.from_y1 - s.from_y0);
    const float middle = (s.from_x0 + s.from_x1) * 0.5f, half = r.width() * 0.5f / k;
    const float fade = std::min(std::round(s.fade * scale), std::floor(half));
    const float u0 = middle - half, u1 = middle + half, ul = u0 + fade / k, ur = u1 - fade / k;
    Quad(list, p, r.x0, r.y0, r.x0 + fade, r.y1, u0, s.from_y0, ul, s.from_y1, 0.0f, 1.0f);
    Quad(list, p, r.x0 + fade, r.y0, r.x1 - fade, r.y1, ul, s.from_y0, ur, s.from_y1);
    Quad(list, p, r.x1 - fade, r.y0, r.x1, r.y1, ur, s.from_y0, u1, s.from_y1, 1.0f, 0.0f);
    return;
  }
  // Nine pieces; those without a size are left out by Quad.
  const float height = s.from_y1 - s.from_y0;
  float k = s.grain > 0.0f ? s.grain * scale : r.height() / height;
  k = std::min({k, r.width() / std::max(1.0f, s.keep_left + s.keep_right),
                r.height() / std::max(1.0f, s.keep_top + s.keep_bottom)});
  const float x[4] = {r.x0, r.x0 + std::round(s.keep_left * k), r.x1 - std::round(s.keep_right * k),
                      r.x1};
  const float y[4] = {r.y0, r.y0 + std::round(s.keep_top * k), r.y1 - std::round(s.keep_bottom * k),
                      r.y1};
  const float u[4] = {s.from_x0, s.from_x0 + s.keep_left, s.from_x1 - s.keep_right, s.from_x1};
  const float v[4] = {s.from_y0, s.from_y0 + s.keep_top, s.from_y1 - s.keep_bottom, s.from_y1};
  for (int j = 0; j < 3; ++j) {
    for (int i = 0; i < 3; ++i) {
      Quad(list, p, x[i], y[j], x[i + 1], y[j + 1], u[i], v[j], u[i + 1], v[j + 1]);
    }
  }
}

void RectFill(ImDrawList* list, float x0, float y0, float x1, float y1) {
  if (x1 > x0 && y1 > y0) {
    list->AddRectFilled(ImVec2(x0, y0), ImVec2(x1, y1), IM_COL32_WHITE);
  }
}

}  // namespace

void SetPictures(std::vector<PictureRef> pictures) {
  pictures_here = std::move(pictures);
}

void DrawShapes(ImDrawList* list, const Shapes& shapes, const Rect& part, const Rect& window,
                float scale) {
  std::vector<ImVec2> points;
  for (const Shape& s : shapes) {
    const Rect r = Resolve(s.area, part, window, scale);
    const int first = list->VtxBuffer.Size;
    const float line = std::max(1.0f, std::round(s.width * scale));
    const float radius =
        std::min(s.radius * scale, std::max(0.0f, std::min(r.width(), r.height()) * 0.5f));
    points.clear();
    for (const Point& p : s.points) {
      points.push_back(ImVec2(Resolve(p.x, part.x0, part.x1, window.x0, window.x1, scale),
                              Resolve(p.y, part.y0, part.y1, window.y0, window.y1, scale)));
    }
    switch (s.kind) {
      case Shape::Kind::kFill:
        if (r.x1 > r.x0 && r.y1 > r.y0) {
          list->AddRectFilled(ImVec2(r.x0, r.y0), ImVec2(r.x1, r.y1), IM_COL32_WHITE, radius,
                              RoundFlags(s.corners));
        }
        break;
      case Shape::Kind::kOutline:
        if (radius > 0.0f && s.corners) {
          const float half = line * 0.5f;
          list->PathRect(ImVec2(r.x0 + half, r.y0 + half), ImVec2(r.x1 - half, r.y1 - half),
                         std::max(0.0f, radius - half), RoundFlags(s.corners));
          list->PathStroke(IM_COL32_WHITE, ImDrawFlags_Closed, line);
        } else {
          RectFill(list, r.x0, r.y0, r.x1, r.y0 + line);
          RectFill(list, r.x0, r.y1 - line, r.x1, r.y1);
          RectFill(list, r.x0, r.y0 + line, r.x0 + line, r.y1 - line);
          RectFill(list, r.x1 - line, r.y0 + line, r.x1, r.y1 - line);
        }
        break;
      case Shape::Kind::kGlow:
        DrawGlow(list, r, radius, s.corners, s.size * scale);
        break;
      case Shape::Kind::kRadial:
        DrawRadial(list, r);
        break;
      case Shape::Kind::kLines:
        // At most 600 lines whatever the style says.
        for (int i = 0; s.step_x > 0.0f && i < 600; ++i) {
          const float x = std::round(r.x0 + float(i) * s.step_x * scale);
          if (x >= r.x1) {
            break;
          }
          RectFill(list, x, r.y0, std::min(x + line, r.x1), r.y1);
        }
        for (int i = 0; s.step_y > 0.0f && i < 600; ++i) {
          const float y = std::round(r.y0 + float(i) * s.step_y * scale);
          if (y >= r.y1) {
            break;
          }
          RectFill(list, r.x0, y, r.x1, std::min(y + line, r.y1));
        }
        break;
      case Shape::Kind::kBrackets: {
        const float length = std::round(s.size * scale);
        for (int c = 0; c < 4; ++c) {
          const bool right = (c & 1) != 0, low = (c & 2) != 0;
          const float x0 = right ? r.x1 - length : r.x0, y0 = low ? r.y1 - length : r.y0;
          RectFill(list, x0, low ? r.y1 - line : r.y0, x0 + length, low ? r.y1 : r.y0 + line);
          RectFill(list, right ? r.x1 - line : r.x0, low ? y0 : y0 + line,
                   right ? r.x1 : r.x0 + line, low ? r.y1 - line : y0 + length);
        }
        break;
      }
      case Shape::Kind::kPolygon:
        FillPolygon(list, points);
        break;
      case Shape::Kind::kStroke:
        DrawStroke(list, s, points, scale);
        break;
      case Shape::Kind::kSpecks:
        DrawSpecks(list, s, points, scale);
        break;
      case Shape::Kind::kPicture:
        DrawPicture(list, s, r, scale);
        break;
    }
    // Drawn in white: now the colours, keeping what the drawing made of the alpha.
    const float w = std::max(1.0f, r.width()), h = std::max(1.0f, r.height());
    for (int i = first; i < list->VtxBuffer.Size; ++i) {
      ImDrawVert& v = list->VtxBuffer[i];
      v.col = Blend(s.colors, (v.pos.x - r.x0) / w, (v.pos.y - r.y0) / h,
                    float(v.col >> IM_COL32_A_SHIFT) / 255.0f);
    }
  }
}

// ---------------------------------------------------------------------------------------------
// Text.

FontSizes MakeFontSizes(const overlay_text::Font& font, const PauseMenuStyle& style, float scale) {
  FontSizes out;
  out.scale = scale;
  // How high a capital is for the font's line.
  overlay_text::Font sample;
  const bool bitmap = !font.atlas.empty();
  if (!bitmap && !overlay_text::RasterizeFont(font, 100.0f, sample)) {
    return out;
  }
  float cap = 0.0f;
  {
    const overlay_text::Font& f = bitmap ? font : sample;
    for (const auto& g : f.glyphs) {
      if (g.codepoint != 'H') {
        continue;
      }
      // Bitmap fonts' boxes are often the whole line: count the rows with ink.
      int first = -1, last = -1;
      for (int row = 0; row < g.height; ++row) {
        const uint8_t* p = f.atlas.data() + size_t(g.y + row) * f.atlas_width + g.x;
        if (std::any_of(p, p + g.width, [](uint8_t v) { return v >= 128; })) {
          first = first < 0 ? row : first;
          last = row;
        }
      }
      cap = float(last - first + 1) / f.pixel_size;
    }
  }
  if (cap <= 0.05f) {
    cap = 0.6f;
  }
  // The sizes, those closer than 4% together.
  std::vector<float> sizes;
  for (const TextLook* look :
       {&style.title, &style.row, &style.row_focused, &style.row_open, &style.panel_title,
        &style.tab, &style.tab_open, &style.setting, &style.setting_focused, &style.value,
        &style.value_focused, &style.restart, &style.restart_focused, &style.box_title,
        &style.box_text, &style.button, &style.button_focused, &style.footer, &style.help}) {
    sizes.push_back(look->size * scale);
  }
  sizes.push_back(style.help.size * scale * 0.9f);  // the settings page's help line
  std::sort(sizes.begin(), sizes.end(), std::greater<>());
  float previous = 1e9f;
  for (const float size : sizes) {
    if (size > previous * 0.96f) {
      continue;
    }
    previous = size;
    const float pixel_size = size / cap;
    overlay_text::Font sized;
    if (bitmap) {
      const float k = pixel_size / font.pixel_size;
      if (k > 1.15f) {
        const int factor = std::clamp(int(std::ceil(k)), 2, 4);
        sized = overlay_text::EnlargeBitmapFont(font, factor);
        if (k < float(factor) * 0.97f) {
          sized = overlay_text::ShrinkBitmapFont(sized, k / float(factor));
        }
      } else if (k < 0.97f) {
        sized = overlay_text::ShrinkBitmapFont(font, k);
      } else {
        sized = font;
      }
    } else if (!overlay_text::RasterizeFont(font, pixel_size, sized, true)) {
      continue;
    }
    out.fonts.push_back(std::move(sized));
  }
  std::reverse(out.fonts.begin(), out.fonts.end());
  return out;
}

Painter::PlainMetrics Painter::Measure(ImFont* font) {
  PlainMetrics m;
  m.font = font;
  if (font) {
    constexpr float kSize = 64.0f;
    if (ImFontBaked* baked = font->GetFontBaked(kSize)) {
      if (const ImFontGlyph* h = baked->FindGlyph('H'); h && h->Y1 > h->Y0) {
        m.cap_top = h->Y0 / kSize;
        m.cap_height = (h->Y1 - h->Y0) / kSize;
      }
    }
  }
  return m;
}

void Painter::SetPlainFonts(ImFont* normal, ImFont* strong) {
  if (normal != normal_.font || strong != strong_.font) {
    normal_ = Measure(normal);
    strong_ = Measure(strong);
  }
}

void Painter::SetGameFont(FontSizes sizes) {
  pending_ = std::move(sizes);
  if (pending_.fonts.empty()) {
    sets_.clear();
  }
}

void Painter::Prepare(ImmediateDrawer* drawer) {
  if (pending_.fonts.empty() || !drawer) {
    return;
  }
  sets_.clear();
  for (const auto& font : pending_.fonts) {
    if (auto set = overlay_text::MakeGlyphSet(drawer, font)) {
      sets_.push_back(std::move(set));
    }
  }
  pending_ = {};
}

void Painter::Release() {
  sets_.clear();
  pending_ = {};
}

Painter::Placed Painter::FontFor(float size, Face face) const {
  Placed out;
  const PlainMetrics& plain = face == Face::kHelp ? normal_ : strong_;
  const float plain_px = std::max(6.0f, std::round(size / plain.cap_height));
  out.font.plain = plain.font;
  if (face == Face::kPrompt || sets_.empty()) {
    out.font.size = plain_px;
    out.cap_top = plain_px * plain.cap_top;
    return out;
  }
  // The smallest set that isn't drawn enlarged.
  const overlay_text::GlyphSet* set = sets_.back().get();
  for (const auto& s : sets_) {
    if (s->cap_bottom - s->cap_top >= size * 0.94f) {
      set = s.get();
      break;
    }
  }
  float k = size / (set->cap_bottom - set->cap_top);
  if (k > 0.94f && k < 1.06f) {
    k = 1.0f;
    out.font.whole_pixels = true;
  }
  out.font.set = set;
  out.font.size = set->pixel_size * k;
  out.cap_top = set->cap_top * k;
  out.font.plain_scale = plain_px / out.font.size;
  out.font.plain_shift = set->cap_bottom * k - plain_px * (plain.cap_top + plain.cap_height);
  return out;
}

float Painter::Width(std::string_view text, float size, Face face) const {
  return FontFor(size, face).font.Width(text);
}

void Painter::Text(ImDrawList* list, float x, float y, std::string_view text, float size, Face face,
                   const TextLook& look, float scale) const {
  if (text.empty()) {
    return;
  }
  const Placed p = FontFor(size, face);
  y -= p.cap_top;
  if ((look.glow & 0xFF) && look.glow_size > 0.0f) {
    // Copies in two circles round the letters, together about as strong as the colour asked for.
    const float reach = look.glow_size * scale;
    const ImU32 inner = ToIm(Faded(look.glow, 0.16f)), outer = ToIm(Faded(look.glow, 0.07f));
    for (int i = 0; i < 8; ++i) {
      const float a = kPi * 0.25f * float(i);
      p.font.Draw(list, x + std::cos(a) * reach, y + std::sin(a) * reach, outer, text);
      p.font.Draw(list, x + std::cos(a + 0.4f) * reach * 0.5f,
                  y + std::sin(a + 0.4f) * reach * 0.5f, inner, text);
    }
  }
  if (look.shadow & 0xFF) {
    auto away = [&](float v) {
      return v == 0.0f ? 0.0f : std::copysign(std::max(1.0f, std::round(std::abs(v) * scale)), v);
    };
    p.font.Draw(list, x + away(look.shadow_x), y + away(look.shadow_y), ToIm(look.shadow), text);
  }
  p.font.Draw(list, x, y, ToIm(look.color), text);
}

void Painter::Line(ImDrawList* list, const Rect& in, const FittedLine& line, const TextLook& look,
                   Align align, float scale) const {
  float x = in.x0;
  if (align == Align::kCenter) {
    x = in.middle_x() - line.width * 0.5f;
  } else if (align == Align::kRight) {
    x = in.x1 - line.width;
  }
  Text(list, x, in.middle_y() - line.size * 0.5f, line.text, line.size, Face::kText, look, scale);
}

void Painter::Row(ImDrawList* list, const RowBox& row, const TextLook& label, const TextLook& value,
                  const TextLook& tag, const Accents& accents, bool is_key, bool changed, int index,
                  int count, Align align, float scale) const {
  Line(list, row.label, row.label_text, label, align, scale);
  if (!row.tag_text.text.empty()) {
    Line(list, row.label, row.tag_text, tag, Align::kRight, scale);
  }
  if (!row.has_value) {
    return;
  }
  Line(list, row.value, row.value_text, value, Align::kCenter, scale);
  const float middle = row.box.middle_y();
  if (changed) {
    // Chosen but not applied yet: a dot before the value.
    const float r = std::max(2.0f, 3.5f * scale);
    const float x = row.value.middle_x() - row.value_text.width * 0.5f - r * 2.6f;
    list->AddCircleFilled(ImVec2(std::max(x, row.value.x0 + r), middle), r, ToIm(accents.mark));
  }
  if (is_key || count < 2) {
    return;
  }
  const Color arrow = accents.arrow;
  const float h = std::round(8.0f * scale), w = std::round(9.0f * scale);
  const float lx = row.left.middle_x(), rx = row.right.middle_x();
  list->AddTriangleFilled(ImVec2(lx - w * 0.5f, middle), ImVec2(lx + w * 0.5f, middle - h),
                          ImVec2(lx + w * 0.5f, middle + h),
                          ToIm(index > 0 ? arrow : Faded(arrow, 0.3f)));
  list->AddTriangleFilled(ImVec2(rx + w * 0.5f, middle), ImVec2(rx - w * 0.5f, middle + h),
                          ImVec2(rx - w * 0.5f, middle - h),
                          ToIm(index + 1 < count ? arrow : Faded(arrow, 0.3f)));
  // Where the choice is among all: a thin line with a brighter piece.
  const float line = std::max(2.0f, std::round(3.0f * scale));
  const float y0 = std::round(row.box.y1 - 7.0f * scale - line);
  const float x0 = row.value.x0 + 6.0f * scale, x1 = row.value.x1 - 6.0f * scale;
  const float piece = std::max((x1 - x0) / float(count), 10.0f * scale);
  const float at = x0 + (x1 - x0 - piece) * float(index) / float(count - 1);
  list->AddRectFilled(ImVec2(x0, y0), ImVec2(x1, y0 + line), ToIm(accents.track));
  list->AddRectFilled(ImVec2(std::round(at), y0), ImVec2(std::round(at + piece), y0 + line),
                      ToIm(accents.mark));
}

void Painter::Glyph(ImDrawList* list, const PromptGlyph& glyph, const Rect& box,
                    const PauseMenuStyle& style, float text_size) const {
  using Shape = PromptGlyph::Shape;
  const float x = box.middle_x(), y = box.middle_y();
  const float h = box.height();
  const float edge = std::max(1.0f, std::round(h * 0.045f));
  const ImVec2 p0(box.x0, box.y0), p1(box.x1, box.y1);
  auto text = [&](Color color, float cap, float shift) {
    TextLook look;
    look.color = color;
    const float width = Width(glyph.text, cap, Face::kPrompt);
    Text(list, x - width * 0.5f, y - cap * 0.5f + shift, glyph.text, cap, Face::kPrompt, look,
         1.0f);
  };
  const Color own = style.pad_colors && glyph.color ? glyph.color : style.pad_text;
  switch (glyph.shape) {
    case Shape::kKey:
    case Shape::kKeyLeft:
    case Shape::kKeyRight: {
      // A cap seen from above: its side shows as a thicker lower edge.
      const float lip = std::max(2.0f, std::round(h * 0.10f)), radius = h * 0.16f;
      list->AddRectFilled(p0, p1, ToIm(style.key_edge), radius);
      list->AddRectFilled(ImVec2(p0.x + edge, p0.y + edge), ImVec2(p1.x - edge, p1.y - lip),
                          ToIm(style.key_fill), radius * 0.8f);
      const float up = -(lip - edge) * 0.5f;
      if (glyph.shape == Shape::kKey) {
        text(style.key_text, text_size * 0.78f, up);
      } else {
        const float a = h * 0.17f, dir = glyph.shape == Shape::kKeyLeft ? -1.0f : 1.0f;
        ImVec2 q[3] = {ImVec2(x + dir * a, y + up), ImVec2(x - dir * a * 0.8f, y + up + a * dir),
                       ImVec2(x - dir * a * 0.8f, y + up - a * dir)};
        list->AddTriangleFilled(q[0], q[1], q[2], ToIm(style.key_text));
      }
      return;
    }
    case Shape::kBumper: {
      const float inset = std::round(h * 0.12f);
      const ImVec2 b0(p0.x, p0.y + inset), b1(p1.x, p1.y - inset);
      list->AddRectFilled(b0, b1, ToIm(style.pad_fill), h * 0.26f);
      list->AddRect(b0, b1, ToIm(style.pad_edge), h * 0.26f, 0, edge);
      text(style.pad_text, text_size * 0.72f, 0.0f);
      return;
    }
    case Shape::kDpad: {
      const float arm = h * 0.17f, reach = h * 0.48f;
      const ImU32 fill = ToIm(style.pad_fill), rim = ToIm(style.pad_edge);
      const ImVec2 cross[12] = {{x - arm, y - reach}, {x + arm, y - reach}, {x + arm, y - arm},
                                {x + reach, y - arm}, {x + reach, y + arm}, {x + arm, y + arm},
                                {x + arm, y + reach}, {x - arm, y + reach}, {x - arm, y + arm},
                                {x - reach, y + arm}, {x - reach, y - arm}, {x - arm, y - arm}};
      list->AddConcavePolyFilled(cross, 12, fill);
      list->AddPolyline(cross, 12, rim, ImDrawFlags_Closed, edge);
      const float a = h * 0.10f;
      for (const float dir : {-1.0f, 1.0f}) {
        const float cx = x + dir * (arm + (reach - arm) * 0.52f);
        list->AddTriangleFilled(ImVec2(cx + dir * a, y), ImVec2(cx - dir * a * 0.7f, y + a * dir),
                                ImVec2(cx - dir * a * 0.7f, y - a * dir), ToIm(style.pad_text));
      }
      return;
    }
    default:
      break;
  }
  const float r = h * 0.5f;
  list->AddCircleFilled(ImVec2(x, y), r, ToIm(style.pad_fill), 32);
  list->AddCircle(ImVec2(x, y), r - edge * 0.5f, ToIm(style.pad_edge), 32, edge);
  const float line = std::max(1.5f, h * 0.08f), a = h * 0.21f;
  const ImU32 color = ToIm(own);
  if (glyph.shape == Shape::kDisc) {
    text(own, text_size * 0.95f, 0.0f);
  } else if (glyph.shape == Shape::kCross) {
    list->AddLine(ImVec2(x - a, y - a), ImVec2(x + a, y + a), color, line);
    list->AddLine(ImVec2(x - a, y + a), ImVec2(x + a, y - a), color, line);
  } else if (glyph.shape == Shape::kCircle) {
    list->AddCircle(ImVec2(x, y), a * 1.15f, color, 28, line);
  } else if (glyph.shape == Shape::kSquare) {
    list->AddRect(ImVec2(x - a, y - a), ImVec2(x + a, y + a), color, 0.0f, 0, line);
  } else if (glyph.shape == Shape::kTriangle) {
    list->AddTriangle(ImVec2(x, y - a * 1.3f), ImVec2(x + a * 1.2f, y + a * 0.8f), ImVec2(x - a * 1.2f, y + a * 0.8f), color, line);
  }
}

// ---------------------------------------------------------------------------------------------

void Painter::Draw(ImDrawList* list, const State& state, float presence) const {
  if (presence <= 0.0f || !state.visible()) {
    return;
  }
  const PauseMenuStyle& style = state.style();
  const Layout& l = state.layout();
  const float s = l.scale;
  const int first = list->VtxBuffer.Size;
  // The menu slides; the scrim and what reaches the window's edges doesn't.
  const float slide = std::round(-(1.0f - presence) * style.layout.slide * s);
  auto shapes = [&](const Shapes& what, const Rect& part) {
    DrawShapes(list, what, part, l.window, s);
  };

  shapes(style.scrim, l.window);
  shapes(style.back, l.content);
  const int sliding = list->VtxBuffer.Size;
  shapes(style.column, l.column);
  if (style.layout.title_in_panel) {
    shapes(l.settings ? style.settings_panel : style.help_panel, l.panel);
  }
  shapes(style.title_part, l.title);
  Rect title = l.title;
  title.x0 += style.layout.title_x * s;
  Line(list, title, l.title_text, style.title, Align::kLeft, s);

  // The rows, the focused one last: its glow lies over its neighbours.
  const auto& rows = state.rows();
  // A row's value looks like its label: the rows' ground can be another one than the settings'.
  const Accents lit{style.arrow_focused, style.track_focused, style.mark_focused};
  const Accents quiet{Faded(style.row.color, 0.65f), Faded(style.row.color, 0.22f),
                      Faded(style.row.color, 0.75f)};
  TextLook value_look = style.row;
  value_look.size = style.value.size;
  auto draw_row = [&](size_t i, bool focused) {
    const RowBox& box = l.rows[i];
    if (!box.visible) {
      return;
    }
    const bool open = i == state.focused_row() && state.in_settings() && !focused;
    shapes(open ? style.row_open_part : focused ? style.row_focused_part : style.row_part, box.box);
    Row(list, box,
        open      ? style.row_open
        : focused ? style.row_focused
                  : style.row,
        focused || open ? style.value_focused : value_look, style.restart, focused || open ? lit : quiet, false,
        false, rows[i].index, int(rows[i].choices.size()), style.layout.row_align, s);
  };
  for (const bool lit : {false, true}) {
    for (size_t i = 0; i < l.rows.size() && i < rows.size(); ++i) {
      if (state.row_lit(i) == lit && (lit || i != state.focused_row() || !state.in_settings())) {
        draw_row(i, lit);
      }
    }
    if (!lit && state.in_settings() && !state.row_lit(state.focused_row()) &&
        state.focused_row() < std::min(l.rows.size(), rows.size())) {
      draw_row(state.focused_row(), false);  // the open one: its light lies over its neighbours
    }
  }
  auto scroll_bar = [&](const Rect& track, const Rect& thumb) {
    if (track.width() > 0.0f) {
      const float r = track.width() * 0.5f;
      list->AddRectFilled(ImVec2(track.x0, track.y0), ImVec2(track.x1, track.y1),
                          ToIm(style.scroll_track), r);
      list->AddRectFilled(ImVec2(thumb.x0, thumb.y0), ImVec2(thumb.x1, thumb.y1),
                          ToIm(style.scroll_thumb), r);
    }
  };
  scroll_bar(l.rows_track, l.rows_thumb);

  // A text's lines from its first capitals down.
  auto paragraph = [&](const Rect& in, const FittedText& text, const TextLook& look, Align align) {
    float y = in.y0;
    for (const std::string& line : text.lines) {
      const float width = Width(line, text.size, Face::kHelp);
      const float x = align == Align::kCenter ? in.middle_x() - width * 0.5f : in.x0;
      Text(list, x, y, line, text.size, Face::kHelp, look, s);
      y += text.size * kLineStep;
    }
  };

  if (l.settings) {
    if (!style.layout.title_in_panel) {
      shapes(style.settings_panel, l.panel);
    }
    shapes(style.tabs_part, l.tabs_bar);
    for (size_t i = 0; i < l.tabs.size(); ++i) {
      const bool open = i == state.tab();
      shapes(open ? style.tab_open_part : style.tab_part, l.tabs[i]);
      Line(list, l.tabs[i], l.tab_texts[i], open || state.tab_lit(i) ? style.tab_open : style.tab,
           Align::kCenter, s);
    }
    const auto& page = state.pages()[state.tab()].rows;
    auto draw_setting = [&](size_t i, bool focused) {
      const RowBox& box = l.settings_rows[i];
      if (!box.visible) {
        return;
      }
      shapes(focused ? style.setting_focused_part : style.setting_part, box.box);
      TextLook label = focused ? style.setting_focused : style.setting;
      TextLook value = focused ? style.value_focused : style.value;
      const bool grey = !page[i].grey.empty();
      if (grey) {
        label.color = Faded(label.color, 0.35f);
        value.color = Faded(value.color, 0.35f);
        label.glow = value.glow = 0;
      }
      Row(list, box, label, value,
          focused ? style.restart_focused : style.restart,
          focused ? lit : Accents{style.arrow, style.track, style.mark}, page[i].is_key,
          state.Changed(page[i]), page[i].index, grey ? 1 : int(page[i].choices.size()),
          Align::kLeft, s);
    };
    for (const bool lit : {false, true}) {
      for (size_t i = 0; i < l.settings_rows.size() && i < page.size(); ++i) {
        if (state.setting_lit(i) == lit) {
          draw_setting(i, lit);
        }
      }
    }
    scroll_bar(l.list_track, l.list_thumb);
    shapes(style.settings_help, l.settings_help);
    paragraph(l.help, l.help_text, style.help, Align::kLeft);
  } else if (l.panel.width() > 0.0f) {
    if (!style.layout.title_in_panel) {
      shapes(style.help_panel, l.panel);
    }
    Line(list, l.help_title, l.help_title_text, style.panel_title, Align::kLeft, s);
    paragraph(l.help, l.help_text, style.help, Align::kLeft);
  }

  if (l.box_up) {
    shapes(style.box_scrim, l.window);
    shapes(style.box, l.box);
    Line(list, l.box_title, l.box_title_text, style.box_title, Align::kCenter, s);
    paragraph(l.box_text_area, l.box_text, style.box_text, Align::kCenter);
    for (int i = 0; i < 2; ++i) {
      const bool focused = state.button_lit(i);
      const Rect& r = l.buttons[size_t(i)];
      shapes(focused ? style.button_focused_part : style.button_part, r);
      const TextLook& look = focused ? style.button_focused : style.button;
      Line(list, r, FitLine(*this, state.button_text(i), look.size * s, r.width() - 24.0f * s),
           look, Align::kCenter, s);
    }
  }

  // The prompts, over the question's scrim: they are for it.
  shapes(style.footer_part, l.footer);
  for (const auto& prompt : l.prompts) {
    for (size_t i = 0; i < prompt.glyphs.size(); ++i) {
      Glyph(list, prompt.glyphs[i], prompt.glyph_boxes[i], style, l.footer_text_size);
    }
    Text(list, prompt.text_x, l.footer.middle_y() - l.footer_text_size * 0.5f, prompt.prompt.text,
         l.footer_text_size, Face::kText, style.footer, s);
  }

  if (presence < 1.0f) {
    for (int i = first; i < list->VtxBuffer.Size; ++i) {
      ImDrawVert& v = list->VtxBuffer[i];
      const float alpha = float(v.col >> IM_COL32_A_SHIFT) * presence;
      v.col = (v.col & ~IM_COL32_A_MASK) | (ImU32(alpha + 0.5f) << IM_COL32_A_SHIFT);
      // Bands drawn to the window's edge stay there.
      if (i >= sliding && v.pos.x > l.window.x0 + 0.5f && v.pos.x < l.window.x1 - 0.5f) {
        v.pos.x += slide;
      }
    }
  }
}

}  // namespace rex::ui::pause_menu
