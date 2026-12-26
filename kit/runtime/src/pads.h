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
void pads_let_go();                                                   // a press has been an answer to us: the game gets nothing until everything has been let go. Who has the controllers (pads_take) keeps them
bool pads_busy();                                                      // the system has the controllers, or something that was pressed then is still held: a game that runs meanwhile may pause, as when the console's own menu opens
void pads_take(bool on);                                              // the console's system has the controllers (a dialog is open): the game gets nothing, and afterwards nothing until everything has been let go
bool pads_mouse(u32 port, float& right, float& down);                 // for a game that turns its view itself (IN_AIM in input.h): the way of the mouse since the last call; true = it moved
u32 pads_held(bool keys = false);                                     // what is held on any controller or by TMX_PRESS, a bit per PadInput; for the dialogs. keys: also the keys and mouse buttons of the menus
void pads_send(PadInput i);                                            // one short press for the game, as if a controller had it: for a click that stands for a direction. Any thread
void pads_guard(u32 mask); u32 pads_guarded();                          // for the next 0.3 s these buttons (a bit per PadInput, the first 16) do not reach the game; which of them were pressed since the last question
void pads_tap(PadInput i, u32 port);                                  // the port itself presses a button for that player, also while the game gets nothing else: 0.12 s down, then up (pause_self.cpp)
extern void (*pads_photo)();                                          // the key or button for the photo mode was pressed: from the thread that asks for the controllers, must come back at once
void pads_quiet(bool close = true);                                   // motors off, triggers loose, for good; for the end of the program. false: the controllers can still be read afterwards
}
