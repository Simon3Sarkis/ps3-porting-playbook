// What the game got from its players, kept and played again (tape.cpp)
#pragma once
#include "rt.h"
namespace tmx::rt {
void tape_file(const char* path);                                      // files.cpp: a file of the game was opened
void tape_port(u32 port, u16* b);                                      // pads.cpp: the 24 values of a controller, before the game gets them
void tape_mouse(u32 port, float& right, float& down);                  // pads.cpp
u64 tape_clock();                                                      // services.cpp: the console's clock, or that of the day when the tape was made
}
