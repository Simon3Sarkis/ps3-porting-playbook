// The change from one program of the game to another: see handover.cpp
#pragma once
#include <string>
#include <vector>
#include "rt.h"
namespace tmx::rt {
constexpr int HANDED_OVER = 0x4E455854;                               // the exit code of a child that wants another program to go on
int supervise(const std::string& folder);                             // -1: this process plays (the game has one program, or this is a child). Else it has watched over the game until its end: the exit code. folder: where the block may be written
std::vector<u8> handed_over();                                        // what the program before has left for this one; empty for the first. Once
[[noreturn]] void hand_over(const std::string& path, const void* data, u32 size);      // path: as the console knows the program (game.txt: start)
}
