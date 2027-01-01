// The player's options: one table (options.cpp) that the launcher's pages, the pause menu's PC settings and the settings file are all made from.
#pragma once
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
namespace tmx::ui {
struct Value { std::string label, value, tip; std::string unavailable; std::vector<std::pair<std::string, std::string>> with = {}; };     // `unavailable`: why this PC cannot have it (shown grey), else empty. `with`: rows (key, value) that this choice sets too, for a set of buttons
struct Option {
    std::string key, page, label, help, part, name, otherwise;        // part and name: where it is in user/settings.ini; otherwise: the value without an entry
    bool ready, live;                                                 // ready: the game reads it. False: hidden from players. live: a change works while the game runs, else at its next start
    std::vector<Value> values; bool is_key = false;                   // is_key: the value is a list of keys, "W, Up"
    double from = 0, to = 0;                                          // from < to: a number. Every one between them counts, with one place behind the point at most, and can be typed; the values are then only some of them
};
std::vector<Option>& options();                                       // the table; the display's own values are filled in by options_for_display
void options_for_display(bool any = false);                             // lists of monitors and window sizes of this PC; any: every size instead, for files that are passed on
inline const char* first_rate = nullptr;                              // a game's own options.cpp may set these. first_rate: the picture rate that the first start chooses, for a game whose speed is not proven at every rate yet; nullptr: what suits the PC
inline bool menus_have_settings = true;                              // false: the game's own menus have no page with our settings yet, and the setup does not send anybody there
inline std::string (*older)(const std::string& text) = nullptr;           // set by the port: settings.ini as an older version of it left it, put right; empty: nothing to do. Asked by pc::start(), which writes the file again before it reads it (in the runtime: game.settings_before)
extern bool show_unready;                                             // for our own tests only (--all-options): shows what the game cannot do yet
struct Ini {                                                          // keeps every line, comment and unknown entry of the player's file
    std::vector<std::string> lines; bool joined = false; /* parse: a part stood there twice */ void parse(const std::string& text); std::string text() const; const std::string* find(std::string_view part, std::string_view name, std::string& out) const; void set(std::string_view part, std::string_view name, const std::string& value);
};
class Settings {                                                      // what the shared launcher's SettingsModel is: rows with choices, changed by index, applied and saved
public:
    explicit Settings(std::wstring file); static Ini read(const std::string& text); /* rows of older versions become those of now */ bool load(); bool save(); std::wstring file; Ini ini;
    struct Row { const Option* option; std::vector<Value> values; int index; }; std::vector<Row> rows() const;     // only what players may see
    std::string value(const Option&) const; void choose(std::string_view key, int index); void choose_value(std::string_view key, const std::string& value); void restore_defaults();
    void hold(bool); bool pending() const; void apply(); void revert(); std::function<void(const Option&, const std::string&)> applied;    // hold: changes wait for apply() (pause menu)
    static std::string default_text();
private:
    std::map<std::string, std::string> waiting; bool holding = false;
};
bool read_file(const std::wstring&, std::string&); bool write_file(const std::wstring&, const std::string&);        // write: by way of a second file, so that a crash never leaves half a file
std::string narrow(std::wstring_view); std::wstring widen(std::string_view);
const std::vector<std::string>& pad_names();                          // the buttons of a controller in the rows of page "Buttons", as the input layer calls them (runtime/src/input_options.cpp)
std::string key_from_vk(int vk); int vk_from_key(std::string name);   // the names of user/settings.ini
}
