// PC SETTINGS and EXIT GAME for the game's own menus: changes the player's own copy of the movie ui.gfx while the game loads it. Nothing of the movie is in this file: the new page is put together
// from parts of the game's sound page, the two new lines are copies of the lines above them.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
namespace tmx::rt::menus {
constexpr char kPage[] = "pcOptions";                                 // the new page, "row0" to "row8", "act0" to "act8" (a line with one text), "bar0" to "bar8", "Hint", "shade" (dark, behind the hint of a question), "arrowUp", "arrowDown", "Title", "legend"
constexpr char kPlaces[] = "tmxPlaces";                               // a function of ours for every page of the movie: where its buttons are (menu_spots.h reads the answer)
constexpr int kRows = 9;
// Where the new page's parts are, in the movie's units (1280 x 720), for the pointer
constexpr float kRowTop = 150, kRowPitch = 44, kRowLeft = 230, kRowRight = 1000, kValueLeft = 588, kValueMiddle = 752, kActBefore = 246;      // kActBefore: from the beginning of the text of an "act" to its origin
constexpr float kOptionsTop = 411, kMainTop = 442;                    // upper edges of the first lines of OPTIONS and of the main menu (their distances: 40 and 37.85)
std::vector<uint8_t> movie(const std::vector<uint8_t>& file, std::string* why);     // empty: it is not a movie with these pages (why: what is missing)
}
