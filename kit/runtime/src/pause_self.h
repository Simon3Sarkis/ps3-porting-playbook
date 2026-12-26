// The game pauses by itself: its window has lost the front, or the player's controller is gone. Used by launcher/overlay/connect.cpp (the window) and by whoever looks after the controllers.
// Only in a match with one player on this PC: not in films, while loading, in the menus outside, or with friends in split screen. Then the game's own pause menu is opened, as if the player had pressed Start, the sound fades out and the
// game stands still at its next picture for as long as any reason is there. When the last reason has gone it goes on, in its pause menu: nothing runs behind the player's back, and no time is missing or too much.
// A reason that comes while the game loads or shows a film stays: the game pauses when it comes into play and the reason is still there.
#pragma once
#include "rt.h"
namespace tmx::rt {
enum PauseWhy : u32 { PAUSE_BACKGROUND = 1, PAUSE_CONTROLLER = 2 };
void pause_self(PauseWhy why, bool on);                               // any thread, comes back at once
void pause_background(bool allowed);                                  // the setting [game] pause_background; PAUSE_CONTROLLER does not ask for it
bool pause_holds();                                                   // the game is to stand still now (window_hooks.held)
extern std::atomic<bool> sound_paused;                                // audio.cpp: silent for now
struct PauseHost { bool (*in_play)(); bool (*paused)(); void (*start)(); };      // what it asks the game: exactly one player here drives, the match runs; the game's own pause is on; Start is pressed for that player
extern PauseHost pause_host;                                          // tests put their own there
}
