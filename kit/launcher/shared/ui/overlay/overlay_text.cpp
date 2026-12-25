/**
 * @file        ui/overlay/overlay_text.cpp
 *
 * @brief       Text in the game's own font for overlays (overlay_text.h).
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */
#include "overlay_text.h"

#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <cstdlib>
#include <utility>
#include <vector>

#include <fmt/format.h>

#include <rex/logging.h>

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#pragma clang diagnostic ignored "-Wmissing-field-initializers"
#pragma clang diagnostic ignored "-Wsign-compare"
#endif
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include <imstb_truetype.h>
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

namespace rex::ui {

namespace perf_overlay {

Hooks& GetHooks() {
  static Hooks hooks;
  return hooks;
}

void SetTheme(const Theme& theme) {
  Hooks& hooks = GetHooks();
  std::lock_guard lock(hooks.mutex);
  hooks.theme = theme;
}
Theme GetTheme() {
  Hooks& hooks = GetHooks();
  std::lock_guard lock(hooks.mutex);
  return hooks.theme;
}
void SetFontCallback(FontCallback callback) {
  Hooks& hooks = GetHooks();
  std::lock_guard lock(hooks.mutex);
  hooks.font_callback = std::move(callback);
  ++hooks.font_generation;
}
void SetHudAreasCallback(HudAreasCallback callback) {
  Hooks& hooks = GetHooks();
  std::lock_guard lock(hooks.mutex);
  hooks.hud_callback = callback ? std::make_shared<HudAreasCallback>(std::move(callback)) : nullptr;
}

namespace {

std::shared_ptr<Font> AskForFont(const FontCallback& callback, bool& ok) {
  auto f = std::make_shared<Font>();
  try {
    ok = callback(*f);
  } catch (...) {
    ok = false;
  }
  const bool bitmap = !f->atlas.empty() && f->atlas_width > 0 && f->atlas_height > 0 &&
                      f->atlas.size() >= size_t(f->atlas_width) * f->atlas_height &&
                      f->pixel_size > 0.0f && !f->glyphs.empty();
  const bool outlines = !f->outlines.empty() && f->ascent + f->descent > 0.0f;
  ok = ok && (bitmap || outlines || !f->ttf.empty());
  if (!ok) {
    return nullptr;
  }
  REXLOG_INFO("Overlays: the game's font {} ({})", f->name,
              bitmap     ? fmt::format("{} glyphs, {} px", f->glyphs.size(), f->pixel_size)
              : outlines ? fmt::format("{} outlines", f->outlines.size())
                         : fmt::format("TrueType, {} bytes", f->ttf.size()));
  return f;
}

}  // namespace

bool LoadGameFont() {
  // One thread asks at a time (the performance overlay and the pause menu each have one).
  static std::mutex load_mutex;
  static uint64_t tried_generation = 0;
  static int attempts = 0;
  static std::chrono::steady_clock::time_point next_try{};
  std::unique_lock load_lock(load_mutex, std::try_to_lock);
  if (!load_lock.owns_lock()) {
    return false;
  }
  Hooks& hooks = GetHooks();
  FontCallback callback;
  uint64_t generation;
  {
    std::lock_guard lock(hooks.mutex);
    if (hooks.font_loaded_generation == hooks.font_generation) {
      return true;
    }
    generation = hooks.font_generation;
    callback = hooks.font_callback;
  }
  if (generation != tried_generation) {
    tried_generation = generation;
    attempts = 0;
    next_try = {};
  }
  const auto now = std::chrono::steady_clock::now();
  if (now < next_try) {
    return false;
  }
  std::shared_ptr<Font> font;
  if (callback) {
    bool ok = false;
    font = AskForFont(callback, ok);
    if (!ok) {
      if (++attempts < 12) {
        // The game's files may not be there yet (the overlay can show before the game starts).
        next_try = now + std::chrono::seconds(5);
        return false;
      }
      REXLOG_INFO("Overlays: the game's font isn't available, plain font");
    }
  }
  std::lock_guard lock(hooks.mutex);
  if (hooks.font_generation != generation) {
    return false;
  }
  hooks.font = std::move(font);
  hooks.font_loaded_generation = generation;
  return true;
}

}  // namespace perf_overlay

namespace overlay_text {

std::unique_ptr<GlyphSet> MakeGlyphSet(ImmediateDrawer* drawer, const Font& font) {
  if (!drawer || font.atlas.empty()) {
    return nullptr;
  }
  std::vector<uint8_t> rgba(size_t(font.atlas_width) * font.atlas_height * 4);
  for (size_t i = 0, n = size_t(font.atlas_width) * font.atlas_height; i < n; ++i) {
    rgba[i * 4 + 0] = rgba[i * 4 + 1] = rgba[i * 4 + 2] = 255;
    rgba[i * 4 + 3] = font.atlas[i];
  }
  auto set = std::make_unique<GlyphSet>();
  set->texture = drawer->CreateTexture(uint32_t(font.atlas_width), uint32_t(font.atlas_height),
                                       ImmediateTextureFilter::kLinear, false, rgba.data());
  if (!set->texture) {
    return nullptr;
  }
  set->width = float(font.atlas_width);
  set->height = float(font.atlas_height);
  set->pixel_size = font.pixel_size;
  for (const Font::Glyph& g : font.glyphs) {
    set->glyphs[g.codepoint] = g;
  }
  // The capitals' height, measured on the H (bitmap fonts' rectangles are often the whole line).
  set->cap_top = font.pixel_size * 0.2f;
  set->cap_bottom = font.pixel_size * 0.8f;
  if (auto it = set->glyphs.find('H'); it != set->glyphs.end()) {
    const Font::Glyph& g = it->second;
    int first = -1, last = -1;
    for (int row = 0; row < g.height; ++row) {
      const uint8_t* p = font.atlas.data() + size_t(g.y + row) * font.atlas_width + g.x;
      if (std::any_of(p, p + g.width, [](uint8_t v) { return v >= 128; })) {
        first = first < 0 ? row : first;
        last = row;
      }
    }
    if (last > first) {
      set->cap_top = g.offset_y + float(first);
      set->cap_bottom = g.offset_y + float(last + 1);
    }
  }
  return set;
}

namespace {

// The characters overlays write, drawn from a TrueType font at `pixel_size`.
bool RasterizeTrueType(const std::vector<uint8_t>& ttf, float pixel_size, bool latin, Font& out) {
  stbtt_fontinfo info;
  const int offset = stbtt_GetFontOffsetForIndex(ttf.data(), 0);
  if (offset < 0 || !stbtt_InitFont(&info, ttf.data(), offset)) {
    return false;
  }
  const float scale = stbtt_ScaleForPixelHeight(&info, pixel_size);
  int ascent, descent, line_gap;
  stbtt_GetFontVMetrics(&info, &ascent, &descent, &line_gap);
  std::vector<uint32_t> codepoints;
  for (uint32_t c = 32; c < 127; ++c) {
    codepoints.push_back(c);
  }
  codepoints.push_back(0xB0);  // degree sign
  for (uint32_t c = 0xC0; latin && c <= 0xFF; ++c) {
    codepoints.push_back(c);
  }
  const int width = 512;
  int x = 1, y = 1, row = 0;
  out.atlas_width = width;
  out.atlas_height = 0;
  struct Pending {
    int glyph;
    Font::Glyph g;
  };
  std::vector<Pending> pending;
  for (uint32_t c : codepoints) {
    const int glyph = stbtt_FindGlyphIndex(&info, int(c));
    if (!glyph && c != ' ') {
      continue;
    }
    int advance, lsb, x0, y0, x1, y1;
    stbtt_GetGlyphHMetrics(&info, glyph, &advance, &lsb);
    stbtt_GetGlyphBitmapBox(&info, glyph, scale, scale, &x0, &y0, &x1, &y1);
    Font::Glyph g;
    g.codepoint = c;
    g.width = x1 - x0;
    g.height = y1 - y0;
    if (x + g.width + 1 > width) {
      x = 1;
      y += row + 1;
      row = 0;
    }
    g.x = x;
    g.y = y;
    g.offset_x = float(x0);
    g.offset_y = float(ascent) * scale + float(y0);
    g.advance = float(advance) * scale;
    x += g.width + 1;
    row = std::max(row, g.height);
    pending.push_back({glyph, g});
  }
  out.atlas_height = y + row + 1;
  out.atlas.assign(size_t(out.atlas_width) * out.atlas_height, 0);
  for (const Pending& p : pending) {
    if (p.g.width > 0 && p.g.height > 0) {
      stbtt_MakeGlyphBitmap(&info, out.atlas.data() + size_t(p.g.y) * width + p.g.x, p.g.width,
                            p.g.height, width, scale, scale, p.glyph);
    }
    out.glyphs.push_back(p.g);
  }
  out.pixel_size = float(ascent - descent) * scale;
  return !out.glyphs.empty();
}

// Outlines (font units, y down, baseline 0) drawn at `pixel_size` (the line: ascent + descent):
// curves split into lines, each pixel row sampled on 5 lines, spans covered exactly across.
bool RasterizeOutlines(const Font& font, float pixel_size, Font& out) {
  const float scale = pixel_size / (font.ascent + font.descent);
  const float top = font.ascent * scale;  // baseline below the line's top
  constexpr int kRows = 5;
  const int width = 512;
  int x = 1, y = 1, row = 0;
  struct Edge {
    float x0, y0, x1, y1;
  };
  struct Placed {
    std::vector<Edge> edges;
    int bx, by;  // the glyph's pixel box's top left, relative to pen and line top
  };
  std::vector<Placed> placed;
  out.atlas_width = width;
  for (const Font::Outline& o : font.outlines) {
    Placed p;
    float minx = FLT_MAX, miny = FLT_MAX, maxx = -FLT_MAX, maxy = -FLT_MAX;
    for (const auto& contour : o.contours) {
      if (contour.size() < 2) {
        continue;
      }
      // Points in pixels; a control point makes a curve from the point before to the one after.
      auto px = [&](const Font::OutlinePoint& q) { return ImVec2(q.x * scale, q.y * scale + top); };
      ImVec2 start = px(contour[0]), pen = start;
      auto line_to = [&](ImVec2 to) {
        p.edges.push_back({pen.x, pen.y, to.x, to.y});
        pen = to;
      };
      for (size_t i = 1; i < contour.size(); ++i) {
        if (contour[i].control && i + 1 < contour.size()) {
          const ImVec2 c = px(contour[i]), a = px(contour[i + 1]);
          const float len = std::abs(c.x - pen.x) + std::abs(c.y - pen.y) + std::abs(a.x - c.x) +
                            std::abs(a.y - c.y);
          const int steps = std::clamp(int(len / 2.0f), 2, 16);
          const ImVec2 from = pen;
          for (int k = 1; k <= steps; ++k) {
            const float t = float(k) / steps, u = 1.0f - t;
            line_to(ImVec2(u * u * from.x + 2 * u * t * c.x + t * t * a.x,
                           u * u * from.y + 2 * u * t * c.y + t * t * a.y));
          }
          ++i;
        } else {
          line_to(px(contour[i]));
        }
      }
      line_to(start);
    }
    for (const Edge& e : p.edges) {
      minx = std::min({minx, e.x0, e.x1});
      maxx = std::max({maxx, e.x0, e.x1});
      miny = std::min({miny, e.y0, e.y1});
      maxy = std::max({maxy, e.y0, e.y1});
    }
    Font::Glyph g;
    g.codepoint = o.codepoint;
    g.advance = o.advance * scale;
    if (!p.edges.empty()) {
      p.bx = int(std::floor(minx));
      p.by = int(std::floor(miny));
      g.width = int(std::ceil(maxx)) - p.bx;
      g.height = int(std::ceil(maxy)) - p.by;
      g.offset_x = float(p.bx);
      g.offset_y = float(p.by);
      if (x + g.width + 1 > width) {
        x = 1;
        y += row + 1;
        row = 0;
      }
      g.x = x;
      g.y = y;
      x += g.width + 1;
      row = std::max(row, g.height);
    }
    out.glyphs.push_back(g);
    placed.push_back(std::move(p));
  }
  out.atlas_height = y + row + 1;
  out.atlas.assign(size_t(out.atlas_width) * out.atlas_height, 0);
  std::vector<float> coverage;
  std::vector<std::pair<float, int>> crossings;
  for (size_t gi = 0; gi < out.glyphs.size(); ++gi) {
    const Font::Glyph& g = out.glyphs[gi];
    const Placed& p = placed[gi];
    if (g.width <= 0 || g.height <= 0) {
      continue;
    }
    for (int r = 0; r < g.height; ++r) {
      coverage.assign(size_t(g.width) + 1, 0.0f);
      for (int sub = 0; sub < kRows; ++sub) {
        const float sy = float(p.by + r) + (sub + 0.5f) / kRows;
        crossings.clear();
        for (const Edge& e : p.edges) {
          if ((e.y0 <= sy) == (e.y1 <= sy)) {
            continue;
          }
          const float t = (sy - e.y0) / (e.y1 - e.y0);
          crossings.emplace_back(e.x0 + t * (e.x1 - e.x0) - float(p.bx), e.y1 > e.y0 ? 1 : -1);
        }
        std::sort(crossings.begin(), crossings.end());
        int winding = 0;
        for (size_t c = 0; c + 1 < crossings.size(); ++c) {
          winding += crossings[c].second;
          const bool inside = font.even_odd ? ((c + 1) & 1) != 0 : winding != 0;
          if (!inside) {
            continue;
          }
          const float a = std::clamp(crossings[c].first, 0.0f, float(g.width));
          const float b = std::clamp(crossings[c + 1].first, 0.0f, float(g.width));
          for (int px = int(a); px < g.width && float(px) < b; ++px) {
            coverage[px] += (std::min(b, float(px + 1)) - std::max(a, float(px))) / kRows;
          }
        }
      }
      uint8_t* dst = out.atlas.data() + size_t(g.y + r) * width + g.x;
      for (int c = 0; c < g.width; ++c) {
        dst[c] = uint8_t(std::clamp(coverage[c], 0.0f, 1.0f) * 255.0f + 0.5f);
      }
    }
  }
  out.pixel_size = pixel_size;
  return !out.glyphs.empty();
}

}  // namespace

bool RasterizeFont(const Font& font, float pixel_size, Font& out, bool latin) {
  if (!font.outlines.empty()) {
    return RasterizeOutlines(font, pixel_size, out);
  }
  return !font.ttf.empty() && RasterizeTrueType(font.ttf, pixel_size, latin, out);
}

Font EnlargeBitmapFont(const Font& font, int factor) {
  Font out;
  out.name = font.name;
  out.atlas_width = font.atlas_width * factor;
  out.atlas_height = font.atlas_height * factor;
  out.pixel_size = font.pixel_size * float(factor);
  out.atlas.resize(size_t(out.atlas_width) * out.atlas_height);
  out.glyphs = font.glyphs;
  for (Font::Glyph& g : out.glyphs) {
    g.x *= factor;
    g.y *= factor;
    g.width *= factor;
    g.height *= factor;
    g.offset_x *= float(factor);
    g.offset_y *= float(factor);
    g.advance *= float(factor);
  }
  // Catmull-Rom weights of the 4 pixels round a sample, per step inside a pixel.
  std::vector<std::array<float, 4>> weights(size_t(std::max(1, factor)));
  std::vector<int> firsts(weights.size());
  for (int i = 0; i < factor; ++i) {
    const float at = (float(i) + 0.5f) / float(factor) - 0.5f;
    const float base = std::floor(at), t = at - base;
    firsts[size_t(i)] = int(base) - 1;
    weights[size_t(i)] = {((-0.5f * t + 1.0f) * t - 0.5f) * t, (1.5f * t - 2.5f) * t * t + 1.0f,
                          ((-1.5f * t + 2.0f) * t + 0.5f) * t, (0.5f * t - 0.5f) * t * t};
  }
  // Across, then down; then the edge's ramp, now `factor` pixels wide, made steeper again.
  std::vector<float> across(size_t(out.atlas_width) * font.atlas_height);
  for (int y = 0; y < font.atlas_height; ++y) {
    const uint8_t* src = font.atlas.data() + size_t(y) * font.atlas_width;
    for (int x = 0; x < out.atlas_width; ++x) {
      const size_t step = size_t(x % factor);
      float v = 0.0f;
      for (int k = 0; k < 4; ++k) {
        const int sx = std::clamp(x / factor + firsts[step] + k, 0, font.atlas_width - 1);
        v += weights[step][size_t(k)] * float(src[sx]);
      }
      across[size_t(y) * out.atlas_width + x] = v / 255.0f;
    }
  }
  const float steep = 1.0f + 0.5f * float(factor - 1);
  for (int y = 0; y < out.atlas_height; ++y) {
    const size_t step = size_t(y % factor);
    for (int x = 0; x < out.atlas_width; ++x) {
      float v = 0.0f;
      for (int k = 0; k < 4; ++k) {
        const int sy = std::clamp(y / factor + firsts[step] + k, 0, font.atlas_height - 1);
        v += weights[step][size_t(k)] * across[size_t(sy) * out.atlas_width + x];
      }
      v = std::clamp((v - 0.5f) * steep + 0.5f, 0.0f, 1.0f);
      out.atlas[size_t(y) * out.atlas_width + x] = uint8_t(v * 255.0f + 0.5f);
    }
  }
  return out;
}

Font ShrinkBitmapFont(const Font& font, float scale) {
  Font out;
  out.name = font.name;
  out.pixel_size = font.pixel_size * scale;
  out.glyphs = font.glyphs;
  // Placed first: each glyph's box grows to whole pixels of the new size.
  const int width = std::max(256, int(std::ceil(float(font.atlas_width) * scale)));
  int x = 1, y = 1, row = 0;
  for (Font::Glyph& g : out.glyphs) {
    const float x0 = g.offset_x * scale, y0 = g.offset_y * scale;
    const float x1 = x0 + float(g.width) * scale, y1 = y0 + float(g.height) * scale;
    g.advance *= scale;
    if (g.width <= 0 || g.height <= 0) {
      continue;
    }
    g.offset_x = std::floor(x0);
    g.offset_y = std::floor(y0);
    g.width = std::min(int(std::ceil(x1) - g.offset_x), width - 2);
    g.height = int(std::ceil(y1) - g.offset_y);
    if (x + g.width + 1 > width) {
      x = 1;
      y += row + 1;
      row = 0;
    }
    g.x = x;
    g.y = y;
    x += g.width + 1;
    row = std::max(row, g.height);
  }
  out.atlas_width = width;
  out.atlas_height = y + row + 1;
  out.atlas.assign(size_t(width) * out.atlas_height, 0);
  // How much of the old pixels [first, first + count) the new pixel from `from` covers, in `parts`.
  auto cover = [&](float from, int limit, int& first, std::vector<float>& parts) {
    const float to = from + 1.0f / scale;
    first = std::max(0, int(std::floor(from)));
    parts.clear();
    for (int i = first; i < limit && float(i) < to; ++i) {
      parts.push_back((std::min(to, float(i + 1)) - std::max(from, float(i))) * scale);
    }
  };
  std::vector<float> across, down;
  for (size_t i = 0; i < out.glyphs.size(); ++i) {
    const Font::Glyph& g = out.glyphs[i];
    const Font::Glyph& from = font.glyphs[i];
    if (g.width <= 0 || g.height <= 0) {
      continue;
    }
    for (int py = 0; py < g.height; ++py) {
      int first_y = 0;
      cover((g.offset_y + float(py)) / scale - from.offset_y, from.height, first_y, down);
      for (int px = 0; px < g.width; ++px) {
        int first_x = 0;
        cover((g.offset_x + float(px)) / scale - from.offset_x, from.width, first_x, across);
        float v = 0.0f;
        for (size_t b = 0; b < down.size(); ++b) {
          const uint8_t* src = font.atlas.data() +
                               size_t(from.y + first_y + int(b)) * font.atlas_width + from.x +
                               first_x;
          for (size_t a = 0; a < across.size(); ++a) {
            v += down[b] * across[a] * float(src[a]);
          }
        }
        out.atlas[size_t(g.y + py) * width + g.x + px] = uint8_t(std::min(255.0f, v + 0.5f));
      }
    }
  }
  return out;
}

TextFont::Degree TextFont::DegreeMetrics() const {
  float top = size * 0.2f, height = size * 0.7f;
  if (set) {
    if (auto it = set->glyphs.find('0'); it != set->glyphs.end() && it->second.height > 0) {
      const float k = size / set->pixel_size;
      top = it->second.offset_y * k;
      height = it->second.height * k;
    }
  }
  const float diameter = std::max(3.0f, height * 0.34f);
  const float stroke = std::max(1.0f, diameter * 0.22f);
  return {top, diameter, stroke, diameter + std::max(1.0f, size * 0.06f)};
}

namespace {

// The end of the run of characters from byte `i` that the game's font lacks (the plain font draws a
// run in one go: its letters keep their own spacing).
size_t PlainRunEnd(const GlyphSet* set, std::string_view text, size_t i) {
  while (i < text.size()) {
    size_t next = i;
    const uint32_t cp = NextCodepoint(text, next);
    if (cp == 0xB0 || (set && set->glyphs.contains(cp))) {
      break;
    }
    i = next;
  }
  return i;
}

}  // namespace

float TextFont::Width(std::string_view text) const {
  float w = 0.0f;
  for (size_t i = 0; i < text.size();) {
    const size_t start = i;
    const uint32_t cp = NextCodepoint(text, i);
    if (cp == 0xB0) {
      w += DegreeMetrics().advance;
      continue;
    }
    if (set) {
      if (auto it = set->glyphs.find(cp); it != set->glyphs.end()) {
        w += it->second.advance * size / set->pixel_size;
        continue;
      }
    }
    i = PlainRunEnd(set, text, i);
    if (plain) {
      w += plain
               ->CalcTextSizeA(size * plain_scale, FLT_MAX, 0.0f, text.data() + start,
                               text.data() + i)
               .x;
    }
  }
  return w;
}

void TextFont::Draw(ImDrawList* list, float x, float y, ImU32 color, std::string_view text) const {
  x = std::round(x);
  y = std::round(y);
  for (size_t i = 0; i < text.size();) {
    const size_t start = i;
    const uint32_t cp = NextCodepoint(text, i);
    if (cp == 0xB0) {
      const Degree d = DegreeMetrics();
      const float r = d.diameter * 0.5f;
      list->AddCircle(ImVec2(x + r, y + d.top + r), r - d.stroke * 0.5f, color, 0, d.stroke);
      x += d.advance;
      continue;
    }
    if (set) {
      if (auto it = set->glyphs.find(cp); it != set->glyphs.end()) {
        const Font::Glyph& g = it->second;
        const float k = size / set->pixel_size;
        if (g.width > 0 && g.height > 0) {
          ImVec2 p0(x + g.offset_x * k, y + g.offset_y * k);
          if (whole_pixels) {
            p0 = ImVec2(std::round(p0.x), std::round(p0.y));
          }
          const ImVec2 p1(p0.x + g.width * k, p0.y + g.height * k);
          list->AddImage(reinterpret_cast<ImTextureID>(set->texture.get()), p0, p1,
                         ImVec2(g.x / set->width, g.y / set->height),
                         ImVec2((g.x + g.width) / set->width, (g.y + g.height) / set->height),
                         color);
        }
        x += g.advance * k;
        continue;
      }
    }
    i = PlainRunEnd(set, text, i);
    if (plain) {
      const char *begin = text.data() + start, *end = text.data() + i;
      list->AddText(plain, size * plain_scale, ImVec2(x, y + plain_shift), color, begin, end);
      x += plain->CalcTextSizeA(size * plain_scale, FLT_MAX, 0.0f, begin, end).x;
    }
  }
}

}  // namespace overlay_text
}  // namespace rex::ui
