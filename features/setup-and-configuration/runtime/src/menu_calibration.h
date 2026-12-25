// "HDR calibration": a small window below on the left while the game's picture stays to be seen, for the brightness of the display, of the scene, of the menus, and for the look of the light above white. Knows no word of the game.
// The page that opens it hands it every press (Outside::away); launcher/overlay/panel.h draws it, shaders/hdr_show.frag paints the test pattern into it in real nits. Its values are rows of the one table: they change at once, and the page's APPLY keeps them.
#pragma once
#include "menu_book.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
namespace tmx::rt::menus {
void calibration_into(Outside& o);                                    // once at the start: the line under the row HDR, why HDR and the colours are dark, and which rows only this window shows
bool calibration_message(UINT m, LPARAM b);                           // the window's messages, before the menus see them; true: the pointer is on this window
void calibration_frame(bool shown);                                   // from every picture of a menu of ours, on the game's thread. shown: its page is this window (View::away). Without it for a second the window goes, whatever ended the menu; with it, it comes back. And an "on" that the display has refused goes back before anybody keeps it
void calibration_covered(bool on);                                    // another window of ours (photo mode) has the picture for itself now, at once; false: it has gone
void calibration_draw();                                              // again, for another language or another controller; from any thread
}
