// The window of surfaces.cpp, for those who draw over the game's picture and listen to keys (player.cpp). In tests of the renderer nobody does: the hooks stay empty.
#pragma once
#include "gpu.h"
namespace tmx::rt::gpu {
// A picture laid over the game's, blue in the lowest byte, colours already multiplied by alpha; `number` changes with the pixels. The first row is not shown: its first pixel is laid over the whole window before
// (0: nothing), to darken the game's picture. x and y are where the second row begins.
struct Cover { const u32* pixels = nullptr; u32 width = 0, height = 0; s32 x = 0, y = 0; u64 number = 0; };
struct WindowHooks {
    bool (*message)(HWND, UINT, WPARAM, LPARAM, LRESULT&);            // the window's thread: every message comes here first; true: it is dealt with
    bool (*cover)(u32 width, u32 height, Cover& out);                 // the graphics thread, before every picture and at least about ten times a second while the game shows none. false: nothing lies over the picture
    bool (*may_close)();                                              // the graphics thread, again and again after the player has closed the window; true: the program may end now
    void (*shown)() = nullptr;                                               // the graphics thread, after every new picture of the game (not when the last one is shown again)
    void (*toggled)(bool full) = nullptr;                                    // the window's thread: the player has pressed Alt+Enter (or F11)
    bool (*held)() = nullptr;                                                // true: the game is to stand still behind the menu
};
extern WindowHooks window_hooks; extern std::atomic<u64> game_held;      // grows while the game stands still behind the menu: it is not frozen
bool window_is_full(); void window_change(int full, u32 width, u32 height);        // while it is there, from any thread. full: -1 = as it is; width 0: as it is
// The window may be there before the renderer: window_open makes it, device_start takes it over. Until the first picture (window_drawn) window_paint paints it, on the window's thread. window_asked: the player wants it closed
bool window_open(bool full, u32 width, u32 height); bool window_drawn(); bool window_asked(); extern void (*window_paint)(HWND, HDC, int width, int height);
extern void (*window_closes)();                                       // once closing was asked and the window is hidden, on its thread: gcm.cpp stops the preparation of the shaders
}
