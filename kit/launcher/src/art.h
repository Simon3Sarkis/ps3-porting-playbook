// The look of the setup and the stage: what art.cpp paints. The game has its own art.cpp in launcher/src, which is taken instead of the plain one of the kit.
#pragma once
#include "raster.h"
namespace tmx::ui {
enum class Art { backdrop, panel, bar_red, bar_dark, field, head };   // head: the big strip behind the title
const Texture& art(Art kind, int width, int height, float scale, u32 seed = 1);      // painted once per size, then kept
void art_forget();                                                    // the window has another size
Picture paint(Art kind, int width, int height, float scale, u32 seed);
Picture icon_picture(int size);                                       // the port's own icon
float noise(float x, float y, u32 seed); float cloud(float x, float y, u32 seed, int octaves);        // 0 to 1
}
