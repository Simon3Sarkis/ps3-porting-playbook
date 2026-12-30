// What a speed run writes down about itself, so that tools/speed.py can say whether its numbers count: TMX_MEASURE=FILE
#pragma once
#include <string>
namespace tmx::rt {
void measure_picture();                                               // gcm.cpp, once a picture, when it goes to the screen
void measure_note(const char* text);                                  // any thread: what spoils a speed run or tells where it is: "died", "loading", "picture taken", "level NAME". For the list of the slowest places (slow_places.h) every note means: the next seconds do not count. Without TMX_MEASURE nothing else happens
std::string settings_told();                                          // settings.cpp: a line for each setting, "o VARIABLE=VALUE" as a new player has it
}
