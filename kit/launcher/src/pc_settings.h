// The one way to the player's settings for everything inside the running game: the pages in the game's own menus, the menu over the game (F1) and the overlay use the same
// table (options.cpp) and the same copy of user/settings.ini. All functions may be called from any thread, also before start() (then the defaults are seen and nothing is saved).
#pragma once
#include <functional>
#include <string>
#include <string_view>
#include <vector>
namespace tmx::ui { struct Option; }
namespace tmx::pc {
struct Choice { std::string label, value, tip, unavailable; };        // unavailable: why this PC cannot have it (show it grey, set() refuses it); else empty
struct Row {
    std::string key, page, label, help; std::vector<Choice> choices; int index = 0;       // index: what is chosen now; for a key row 0 and one choice with the keys, "W, Up arrow"
    int original = 0;                                                 // index of the value that defaults() would choose on this PC, -1: not in the list
    bool live = false;                                                // true: a change works at once. False: at the next start of the game (say so beside the row)
    bool is_key = false;                                              // a key row: set_keys instead of set
    const std::string& text() const { static const std::string none; return index >= 0 && index < (int)choices.size() ? choices[(size_t)index].label : none; }
};
std::vector<std::string> pages();                                     // in the order to show them; only pages that have rows: "Display", "Graphics", "Effects", "Performance", "Audio", "Controls", "Keys"
std::vector<Row> rows(std::string_view page = {});                    // of one page, or all of them. A snapshot: ask again after a change
bool row(std::string_view key, Row& out);                             // false: there is no such row (or players may not see it yet)
std::string value(std::string_view key);                              // as it stands in the file, "1280x704"; empty: no such row
// Changing. Each one works at once where Row::live is true, and is saved right away (in the background, a moment later, so that turning through a list writes once)
bool set(std::string_view key, int index); bool set_value(std::string_view key, const std::string& value);       // false: no such row or choice, or not possible on this PC
bool set_keys(std::string_view key, const std::string& names);        // "W, Up arrow"; the names come from key_name(). Takes the keys away from no other row: see key_used_by
void defaults(std::string_view page = {});                            // one page, or everything
bool save();                                                          // now, not in the background; false: the file cannot be written. Never needed before the end of the program: finish() does it
bool restart_needed();                                                // something was changed that only the next start of the game reads (and that differs from what this start has read)
bool restart_needed(std::string_view key);                            // the same for one row
// Keys
std::string key_name(int vk); std::vector<std::string> key_used_by(const std::string& name, std::string_view except = {});       // name of a Windows key code for set_keys, "" when it cannot be used; labels of the rows of page Keys that use it
// What is not a setting. Each returns at once; the program closes as with the window's X (saves are finished first)
void quit();                                                          // to the desktop
void restart();                                                       // closes and starts the game again
void setup_again();                                                   // closes and opens the setup window with everything chosen as it is: other disc copy, repair, compile again
bool can_set_up();                                                    // false under RecompLauncher, which has the setup itself: then no menu offers setup_again
// ---- for the port itself, not for menus
bool started(); void start(const std::wstring& file); void finish();                  // finish: writes what is waiting
void on_change(std::function<void(const std::string& part, const std::string& name, const std::string& value)>);       // told of every changed row that is live, on the thread that changed it. Add as many as wanted
struct Pc { int width = 0, height = 0, graphics_memory = 0; }; Pc this_pc(); std::string suits(const ui::Option&, const Pc&);       // the main display in pixels, the graphics card's own memory in MB; the value of the first start and of defaults() on such a PC
enum class Leave { quit, restart, setup }; void on_leave(std::function<void(Leave)>);
}
