// What the port draws over the running game: the menu with the PC settings (F1, or the PS / Guide / Home button) and the performance overlay (F2). The same parts as in our other ports,
// drawn by the processor on a thread of its own; the game only gets finished pixels, and while nothing is shown the thread sleeps and nothing costs anything.
// It knows nothing of the game: everything goes through Host. How it is connected to the runtime: connect.cpp.
#pragma once
#include "../src/options.h"
#include "../src/raster.h"
#include <windows.h>
#include <rex/ui/overlay/pause_menu.h>
namespace tmx::ui { enum class Family { keys, playstation, xbox, nintendo }; }
namespace tmx::ui::overlay {
struct View { const u32* pixels = nullptr; u32 width = 0, height = 0; s32 x = 0, y = 0; u64 number = 0; };      // field by field runtime/src/window.h's gpu::Cover: the first row is not shown, its first pixel lies over the whole window
struct Host {                                                         // everything may be left empty; all of it is called on the overlay's thread
    std::wstring settings_file;                                       // user/settings.ini
    std::function<bool(rex::ui::PauseMenuPad&)> pads;                 // what is held on any controller, false: none there. Only asked while the menu is open
    std::function<Family(bool& by_label)> family;                     // the device used last, for the button pictures; by_label: a Switch controller confirms with A
    std::function<void()> before_open;                                // before the menu reads the settings file
    std::function<void(bool open)> opened;                            // true: take the controllers from the game and tell it that the console's menu is open; false: give them back
    std::function<bool()> covered;                                    // a question of the console's system is in front: the menu stays away and takes no input
    std::function<void(const Option&, const std::string&)> changed;   // a setting was changed and is saved already; for those that work at once (Option::live)
    std::function<void()> quit;                                       // the player wants to go to the desktop
    std::function<double()> refresh;                                  // of the display, Hz
};
void start(Host); void stop();
void open(); void close(); void toggle(); bool is_open();             // from any thread
void performance(int); int performance();                             // 0 off, 1 basic, 2 advanced
void picture_shown();                                                 // the graphics thread, once for every picture of the game that is shown (for the frame rate)
bool message(HWND, UINT, WPARAM, LPARAM, LRESULT&);                   // the window's thread, before anybody else sees the message; true: it is dealt with
bool cover(u32 width, u32 height, View&);                             // the graphics thread, before every picture; false: nothing lies over it
bool over(const View& theirs, View& both);                            // ours below, theirs (the console's messages) above, in one; for when both want to be seen
rex::ui::PauseMenuPad pad_from_bits(u32 held);                        // pads_held() of runtime/src/pads.h
// for tests
Picture render(rex::ui::PauseMenuSettings*, int width, int height, const std::function<void(int step)>& = {});
std::unique_ptr<rex::ui::PauseMenuSettings> make_settings(Settings&); std::vector<rex::ui::PauseMenuRow> make_rows(std::function<void()> resume, std::function<void()> quit);
}
