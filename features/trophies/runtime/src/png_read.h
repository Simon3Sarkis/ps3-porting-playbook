// Reads a PNG picture out of memory: 8 bits a colour, not interlaced (what consoles have for trophies, icons and saves). Nothing of Windows, nothing of a game.
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>
namespace tmx {
struct Png { uint32_t width = 0, height = 0; std::vector<uint32_t> px; };                    // blue in the lowest byte, alpha in the highest, colours not multiplied by it
bool png_read(const uint8_t* data, size_t size, Png& out);            // false: it is not one, it is damaged, or of a kind that is not known
Png png_scaled(const Png& p, uint32_t width, uint32_t height);        // smaller: the middle of what each point covers. Colours come out multiplied by alpha
}
