// The console's trophies for those who show them: the message over the game (player.cpp) and the page TROPHIES (trophies_page.cpp). Names, texts and pictures come from the player's own copy (TROPHY.TRP) every time; none of them is in the port.
// General: what one game knows about its own trophies stands in trophies_game.cpp.
#pragma once
#include "png_read.h"
#include <functional>
#include <memory>
#include <string>
#include <vector>
namespace tmx::rt::trophies {
struct Card { std::string head, name, detail; uint32_t colour = 0; Png picture; bool narrow = false; };       // what the message shows. narrow: beside the pause menu, which leaves less room. colour: 0xRRGGBB of the cup
struct One { uint32_t number = 0; char grade = 'B'; bool secret = false; std::string name, detail; uint64_t when = 0; std::string event; };       // in the player's language. when: seconds since 1970, 0 = not earned; secret: nothing about it may be shown yet, name and detail are empty then
struct All { std::string title; std::vector<One> list; int earned = 0; };
bool all(All& out);                                                   // false: the game has not opened its trophies yet
unsigned news();                                                      // grows with every change
Png picture(uint32_t number);                                         // reads it from the player's copy (some milliseconds: not on the game's threads); empty: there is none
// A game whose console had no trophies: the port may bring a list of its own (names in our words, no pictures, each with an event for the launcher). file: the folder for the state, "OWN00001_00". Without a call there is no page, no message and no pipe
void own_list(const std::string& file, All list);
bool give(uint32_t number);                                           // the port has seen that it is earned (own lists, and tests). false: it was there already
uint32_t colour_of(char grade); const char* cup(char grade);          // "Gold trophy", English, for tr()
// ---- trophies_game.cpp: this one game
namespace game {
extern const char* const kStateTitle;                                 // the first line of the file with the state
bool needs_servers(uint32_t number);                                  // can only be earned in games over Sony's network, which this one no longer has
struct Part { float right = 1, top = 0, wide = 1; }; Part first_view();        // where the first player's part of the picture ends and begins, in parts of the window: the message belongs there in split screen
bool progress(uint32_t number, int& have, int& of);                   // what the game itself has counted so far. false: it does not count
}
}
