// What a speed run writes down about itself, so that tools/speed.py can say whether its numbers count: TMX_MEASURE=FILE
#pragma once
#include <string>
namespace tmx::rt {
void measure_picture();                                               // gcm.cpp, once a picture, when it goes to the screen
void measure_note(const char* text);                                  // any thread: what spoils a speed run or tells where it is: "died", "loading", "picture taken", "level NAME". Without TMX_MEASURE nothing happens
std::string settings_told();                                          // settings.cpp: a line for each setting, "o VARIABLE=VALUE" as a new player has it
}
