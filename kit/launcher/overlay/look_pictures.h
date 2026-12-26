// Pictures and lettering for the look of our windows out of the player's OWN copy of the game: launcher/look/pictures.cpp of a game that wants it (launcher/build.py then says TMX_LOOK_PICTURES). Nothing of the game is in the port:
// where the copy cannot be read the look is drawn by us (look.h), so everything has to work without them.
#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>
namespace tmx::look {
struct Image { int width = 0, height = 0; std::vector<uint32_t> px; };      // blue in the lowest byte, colours already multiplied by alpha
struct FromGame { std::vector<Image> images; std::string font, face; bool there() const { return !images.empty(); } };      // all or nothing. font: a TrueType file in memory, or empty; face: its name for Windows
// home: the folder of the program, user: the folder of settings.ini (what was read once may be kept there), disc: the player's copy when the caller knows it, else empty
FromGame from_game(const std::filesystem::path& home, const std::filesystem::path& user, const std::filesystem::path& disc);
// What the messages over the game are made of (runtime/src/player.cpp): pieces of the pictures whose borders keep their shape while the middle is stretched. keep: left, top, right, bottom in pixels of the picture; grain: how many pixels one of them gets in a window 720 high;
// out: how far it reaches over what it is put round, in the same pixels as keep
struct Frame { int picture, x0, y0, x1, y1, keep[4]; float grain; int out[4]; };
struct Messages { Frame box, button, button_on; uint32_t inside, glow, lit; };      // colours, 0xRRGGBB. inside: behind the box; glow: a soft light in its middle; lit: a shine over the chosen button
const Messages& messages();
}
