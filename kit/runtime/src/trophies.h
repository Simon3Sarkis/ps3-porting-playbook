// The console's trophies for those who show them: the message over the game (player.cpp) and the page TROPHIES (trophies_page.cpp). Names, texts and pictures come from the player's own copy (TROPHY.TRP) every time; none of them is in the port.
// General: what one game knows about its own trophies stands at the end.
#pragma once
#include "png_read.h"
#include <functional>
#include <memory>
#include <string>
#include <vector>
namespace tmx::rt::trophies {
struct Card { std::string head, name, detail; uint32_t colour = 0; Png picture; bool narrow = false; };       // what the message shows. narrow: beside the pause menu, which leaves less room. colour: 0xRRGGBB of the cup
struct One { uint32_t number = 0; char grade = 'B'; bool secret = false; std::string name, detail; uint64_t when = 0; std::string event; uint32_t told = 0; std::string told_as; };       // told, told_as: an own list without events, whose place at the launcher is called "Game's Own": number (never 0, that is the platinum there) and sentence for the launcher, if they are not our own. in the player's language. when: seconds since 1970, 0 = not earned; secret: nothing about it may be shown yet, name and detail are empty then
struct All { std::string title; std::vector<One> list; int earned = 0; bool public_list = true; };      // public_list: own lists, false = the names are not in English now: the launcher's page is one for all players, so only what is earned is told
bool all(All& out);                                                   // false: the game has not opened its trophies yet
unsigned news();                                                      // grows with every change
Png picture(uint32_t number);                                         // reads it from the player's copy (some milliseconds: not on the game's threads); empty: there is none
// A game whose console had no trophies: the port may bring a list of its own (names in our words, no pictures, each with an event for the launcher). file: the folder for the state, "OWN00001_00". Without a call there is no page, no message and no pipe
void own_list(const std::string& file, All list);
bool give_earlier(const std::vector<uint32_t>& numbers);      /* several that were earned earlier, quiet and written once */ bool give(uint32_t number, bool quiet = false);      // quiet: it was earned earlier (it stands in a saved game), so no message, and the launcher is told so                                           // the port has seen that it is earned (own lists, and tests). false: it was there already
uint32_t colour_of(char grade); const char* cup(char grade);          // "Gold trophy", English, for tr()
// ---- what one game knows about its own trophies: it sets these in its `start`. All may be missing
namespace game {
struct Part { float right = 1, top = 0, wide = 1; };                  // where the first player's part of the picture ends and begins, in parts of the window: the message belongs there in split screen
inline bool (*servers)(uint32_t number) = nullptr;                    // can only be earned in games over Sony's network, which are gone
inline Part (*part)() = nullptr;
inline bool (*counted)(uint32_t number, int& have, int& of) = nullptr;      // what the game itself has counted so far. false: it does not count this one
inline bool needs_servers(uint32_t n) { return servers && servers(n); } inline const char *word = nullptr, *page = "TROPHIES"; inline bool grades = true;      // for a game with a list of its own: what one of them is called ("Skill point") instead of "Gold trophy", what the page is called, and whether bronze, silver and gold are said
inline Part first_view() { return part ? part() : Part{}; } inline bool progress(uint32_t n, int& have, int& of) { return counted && counted(n, have, of); }
std::string state_title();                                            // the first line of the file with the state (trophies.cpp)
}
}
