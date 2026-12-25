/**
 * @file        ui/overlay/text_utf8.h
 *
 * @brief       UTF-8 helpers for texts that overlays draw.
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace rex::ui::overlay_text {

// The next character of `text` from byte `i`, which moves past it.
inline uint32_t NextCodepoint(std::string_view text, size_t& i) {
  const auto c = uint8_t(text[i++]);
  if (c < 0x80) {
    return c;
  }
  int extra = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
  uint32_t cp = c & (0x3F >> extra);
  while (extra-- > 0 && i < text.size()) {
    cp = (cp << 6) | (uint8_t(text[i++]) & 0x3F);
  }
  return cp;
}

// ASCII and accented Latin-1 letters in capitals, with `upper`.
inline std::string Upper(std::string text, bool upper) {
  if (!upper) {
    return text;
  }
  for (size_t i = 0; i < text.size(); ++i) {
    char& c = text[i];
    if (c >= 'a' && c <= 'z') {
      c = char(c - 'a' + 'A');
    } else if (uint8_t(c) == 0xC3 && i + 1 < text.size()) {
      // U+00E0..U+00FE but the division sign: 0x20 below in UTF-8's second byte.
      const uint8_t next = uint8_t(text[++i]);
      if (next >= 0xA0 && next <= 0xBE && next != 0xB7) {
        text[i] = char(next - 0x20);
      }
    }
  }
  return text;
}

}  // namespace rex::ui::overlay_text
