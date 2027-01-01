// The performance overlay (F2) that the port draws over the running game, by the processor on a thread of its own; the game only gets finished pixels, and while nothing is shown the thread sleeps and nothing costs anything.
// It knows nothing of the game. How it is connected to the runtime: connect.cpp. The settings are in the game's own menus and in the Configuration program (config/).
#pragma once
#include "../src/raster.h"
#include <windows.h>
#include <functional>
#include <string>
namespace tmx::ui::overlay {
struct View { const u32* pixels = nullptr; u32 width = 0, height = 0; s32 x = 0, y = 0; u64 number = 0; };      // field by field runtime/src/window.h's gpu::Cover: the first row is not shown, its first pixel lies over the whole window
struct Host { std::function<double()> refresh; std::function<std::string()> letters; };      // refresh: of the display, Hz. letters: a TrueType file with the game's own lettering, for the counter, or empty. Both may be left out; called on the overlay's thread
void start(Host); void stop();
void performance(int); int performance();                             // 0 off, 1 basic, 2 advanced, 3 counter: one line without a box, as the game writes its own signs
void sign(const std::string&);                                        // a small word in the upper left corner until it is changed; empty: gone. After start()
void picture_shown();                                                 // the graphics thread, once for every picture of the game that is shown (for the frame rate)
bool message(HWND, UINT, WPARAM, LPARAM, LRESULT&);                   // the window's thread, before anybody else sees the message; true: it is dealt with
bool cover(u32 width, u32 height, View&);                             // the graphics thread, before every picture; false: nothing lies over it
bool over(const View& theirs, View& both);                            // ours below, theirs (the console's messages) above, in one; for when both want to be seen
}
