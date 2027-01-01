// EXTRAS (PC SETTINGS): all levels, all weapons, invincible, endless ammunition, for those who want to play around. What one game offers it says itself: it sets `here` and reads the switches; the rows stand in its options.cpp, page "Extras".
// The rule for all of them: the switch "Extras" counts from the next start, and as long as it is on, nothing of the normal game is touched. The saved game is another one (user/extras, at first a copy of the normal one), and no trophy is given and none told to a launcher.
#pragma once
#include <string>
#include <vector>
namespace tmx::rt::tricks {
enum Which { LEVELS, UNLOCKED, WEAPONS, INVINCIBLE, AMMO, MOST };
inline constinit bool here = false;                                   // the game has them (static start of the port's own part)
inline std::vector<std::string>& files() { static std::vector<std::string> v; return v; }      // what the game itself keeps beside the saved games and belongs to them: whole paths, "/dev_hdd0/game/.../quick.sav", also on /dev_hdd1 (a profile that two programs of a game hand to each other there)
void decide(const std::string& user);                                 // in each program, before the settings are read. The first one of a start looks into settings.ini, the later ones are told (handover): all programs of one start have the same answer, whatever the player changes meanwhile
void start();                                                         // after settings_load, before the first saved game is looked at
bool on(); bool on(Which);                                            // this start is one with extras; this one is wanted now. Any thread
bool set(const std::string& name, const std::string& value);          // [extras] name was changed in the running game
bool moved(const std::string& path);                                  // the console's path, clean: in this start it lies in user/extras
}
