// The one way to the player's settings for everything inside the running game: the pages in the game's own menus and the overlay, and for the Configuration program outside it (config/), use the same
// table (options.cpp) and the same copy of user/settings.ini. All functions may be called from any thread, also before start() (then the defaults are seen and nothing is saved).
#pragma once
#include <cstdint>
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
    double from = 0, to = 0;                                          // from < to: a number that can be typed (set_value) or go up and down in small steps (step)
    std::string grey;                                                 // why the whole row cannot be used now (this PC, or another setting has taken it over): show it dark with this reason, set() refuses it. Its value stays. Empty: it can be used
    const std::string& text() const { static const std::string none; return index >= 0 && index < (int)choices.size() ? choices[(size_t)index].label : none; }
};
void dress(std::string key, std::function<void(Row&)> how);           // once at the start, for a row whose choices depend on something else: called whenever the row is shown or changed, any thread, no lock held. It may rename, leave out or close choices; their values must be in the table
std::vector<std::string> pages();                                     // in the order to show them; only pages that have rows: "Display", "Graphics", "Effects", "Performance", "Audio", "Controls", "Keys"
std::vector<Row> rows(std::string_view page = {});                    // of one page, or all of them. A snapshot: ask again after a change
bool row(std::string_view key, Row& out);                             // false: there is no such row (or players may not see it yet)
std::string value(std::string_view key);                              // as it stands in the file, "1280x704"; empty: no such row
// Changing. Each one works at once where Row::live is true. Nothing of it is written before save(): the player is asked first (menu_book.cpp, overlay/connect.cpp)
bool set(std::string_view key, int index); bool set_value(std::string_view key, const std::string& value, bool with = true);       // false: no such row or choice, or not possible on this PC
bool step(std::string_view key, int by, double now);                  // a number: one up or down; more, to round numbers, when it is called many times quickly. now: seconds
bool set_keys(std::string_view key, const std::string& names);        // "W, Up arrow"; the names come from key_name(). Takes the keys away from no other row: see key_used_by
void defaults(std::string_view page = {});                            // one page, or everything
bool unsaved(std::string_view key = {});                              // something (or this row) differs from what was saved last
bool save();                                                          // writes all of it now; false: the file cannot be written, and everything stays unsaved
void revert();                                                        // puts back what was saved last, at once
bool keep(std::string_view key, const std::string& value);            // changes this one row and writes it alone, without a question: for a switch that is no setting on a page (F11). The rest stays unsaved
void grey(std::string key, std::function<std::string()> why);         // once at the start, for a row of the table: asked whenever the row is shown, any thread, no lock held. The reason in English, one sentence; empty: the row can be used
void hide(std::string key, std::function<bool()> when);                // once at the start, for a row of the table that only makes sense with another setting. While it answers true, rows() leaves the row out, so no page has it; row() by its key still answers, and its value stays. Any thread, no lock held
uint32_t changes();                                                   // grows with everything of this, whoever did it: draw again
bool restart_needed();                                                // something was changed that only the next start of the game reads (and that differs from what this start has read)
bool restart_needed(std::string_view key);                            // the same for one row
// Values that only the running game knows, like the sound outputs of this PC: they take the place of the row's own from `keep` on. What is chosen and not among them is shown as `gone`
void set_choices(std::string_view key, size_t keep, std::vector<Choice> more, const Choice& gone);
// Keys
std::string key_name(int vk); std::vector<std::string> key_used_by(const std::string& name, std::string_view except = {});       // name of a Windows key code for set_keys, "" when it cannot be used; labels of the rows of page Keys that use it
// What is not a setting. Each returns at once; the program closes as with the window's X (saves are finished first)
void quit();                                                          // to the desktop
void restart();                                                       // closes and starts the game again
void setup_again();                                                   // closes and opens the setup window with everything chosen as it is: other disc copy, repair, compile again
bool can_set_up();                                                    // false under RecompLauncher, which has the setup itself: then no menu offers setup_again
// ---- for the port itself, not for menus
bool started(); void start(const std::wstring& file); void finish();                  // finish: what is not saved is gone
void on_change(std::function<void(const std::string& part, const std::string& name, const std::string& value)>);       // told of every changed row that is live, on the thread that changed it. Add as many as wanted
struct Pc { int width = 0, height = 0, graphics_memory = 0; std::string graphics; bool built_in() const { return graphics_memory < 1500; } }; Pc this_pc(); std::string key_default(const ui::Option&, const std::function<std::string(const ui::Option&)>& now);      // the value of a key or button without an entry: that of the chosen set of buttons
std::string suits(const ui::Option&, const Pc&);       // the main display in pixels, the graphics card's own memory in MB and its name; built_in: it shares the PC's memory; the value of the first start and of defaults() on such a PC
void add_update(); enum class Leave { quit, restart, setup, update }; void on_leave(std::function<void(Leave)>);
}
