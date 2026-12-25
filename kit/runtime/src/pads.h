// What the controllers share with the settings and the renderer: the console's names of the buttons, and the Windows functions behind them (the test puts its own there). Devices and keys are in input.h.
#pragma once
#include "rt.h"
namespace tmx::rt {
enum PadInput : u8 {                                                  // the first 16 are the bits of the console's two button words, first word below
    PAD_SELECT, PAD_L3, PAD_R3, PAD_START, PAD_UP, PAD_RIGHT, PAD_DOWN, PAD_LEFT, PAD_L2, PAD_R2, PAD_L1, PAD_R1, PAD_TRIANGLE, PAD_CIRCLE, PAD_CROSS, PAD_SQUARE,
    PAD_LEFT_X_MINUS, PAD_LEFT_X_PLUS, PAD_LEFT_Y_MINUS, PAD_LEFT_Y_PLUS, PAD_RIGHT_X_MINUS, PAD_RIGHT_X_PLUS, PAD_RIGHT_Y_MINUS, PAD_RIGHT_Y_PLUS,   // sticks; Y minus is up
};
struct PadHost { SHORT(WINAPI* key)(int); bool (*in_front)(); };
extern PadHost pad_host;                                              // key: for those who draw over the game; in_front: whether the game has the keyboard, the mouse and the controllers
const char* pad_input_name(PadInput i); int pad_input_named(const std::string& name);      // "cross", "lx-"; -1 = not known. Also the names in settings.ini and TMX_PRESS
void pads_take(bool on);                                              // the console's system has the controllers (a dialog is open): the game gets nothing, and afterwards nothing until everything has been let go
bool pads_mouse(u32 port, float& right, float& down);                 // for a game that turns its view itself (IN_AIM in input.h): the way of the mouse since the last call; true = it moved
u32 pads_held();                                                      // what is held on any controller or by TMX_PRESS, a bit per PadInput; for the dialogs. Keys are not in it
void pads_quiet();                                                    // stops all rumble at once; for the end of the program
}
