// Dear ImGui without a graphics card: the fonts, one frame into a picture, and the window it is shown in (sharp at every Windows scaling, also when it moves to another monitor).
#pragma once
#include "launcher_dialog.h"
#include "pointer.h"
#include <windows.h>
namespace tmx::ui {
class Screen {
public:
    Fonts fonts; Picture picture; PadState pad; Screen(); ~Screen(); Screen(const Screen&) = delete;
    void frame(int width, int height, float seconds, const std::function<void()>& page);      // one ImGui frame over the whole picture
    bool message(HWND, UINT, WPARAM, LPARAM);                         // a window message for ImGui; true: something changed on the page
    void feed(const PadState&);                                       // a controller, in ImGui's words
private:
    ImGuiContext* context; PadState fed;
};
class Pads { public: int added = -1;                                  // controllers known through gamecontrollerdb.txt, -1: the file is not there
    bool letters = false;      // a Switch controller by what is printed on its buttons (Launcher::by_label)
    Pads(); ~Pads(); bool look(PadState&); void shake(); private: struct Impl; std::unique_ptr<Impl> in; };       // real controllers through SDL; look: true = something changed
struct WindowOptions { bool shown = true; int width = 1280, height = 800; };
struct PretendedScreen { int dpi = 0, width = 0, height = 0; }; extern PretendedScreen pretended;       // for tests: another scaling and another room without the taskbar than the real screen's
POINT smallest_window(UINT dpi, const RECT& room);                    // of the whole window, frame included; never more than the room there is on the screen
// Shows the page until `done` is true or the window is closed; false = closed by the player (then `closing` was called)
bool show_window(Screen&, Launcher&, const std::function<bool()>& done, const std::function<void()>& closing, WindowOptions = {});
HWND launcher_window();                                               // while it is open; for file dialogs
}
