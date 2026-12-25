// Twisted Metal's look, painted by formulas: burnt sheet metal, rust, torn bars of red paint, a scratched frame. Nothing here comes from the game's files.
#pragma once
#include "raster.h"
namespace tmx::ui {
enum class Art { backdrop, panel, bar_red, bar_dark, field, head };   // head: the big strip behind the title
const Texture& art(Art kind, int width, int height, float scale, u32 seed = 1);      // painted once per size, then kept
void art_forget();                                                    // the window has another size
Picture paint(Art kind, int width, int height, float scale, u32 seed);
Picture icon_picture(int size);                                       // the port's own icon: a burning, bolted T in a torn red ring
float noise(float x, float y, u32 seed); float cloud(float x, float y, u32 seed, int octaves);        // 0 to 1
}
