// What PC SETTINGS and EXIT GAME say and do, without how they look: pages, lines, focus, questions, keys to be set. The game's menus (game_menus.cpp) and the test show it. The lines themselves
// come from the port's one table of settings (launcher/src/options.cpp through pc_settings.h), so a setting that the port cannot do yet has no line.
#pragma once
#include <functional>
#include <map>
#include <string>
#include <vector>
namespace tmx::rt::menus {
struct Line { std::string label, value; int percent = -1; bool chooses = false, fixed = false; };        // percent: shown as a bar. chooses: left and right do something. fixed: greyed, nothing can be chosen on this PC
struct View { std::string title, hint; std::vector<Line> lines; int focus = 0; bool defaults = false, asks = false; };
enum class Press : unsigned char { UP, DOWN, LEFT, RIGHT, OK, BACK, DEFAULTS };
enum class Did : unsigned char { NOTHING, MOVED, CHANGED, OPENED, WENT_BACK, LEFT };      // for the sound and the animation: OPENED and WENT_BACK show another page, LEFT closes the menu
struct Outside {                                                      // what is not a setting. Empty ones have no line or do nothing
    std::function<void()> quit, restart, setup_again, shaders_again; std::function<void(bool)> capture; std::function<int()> captured; std::function<std::string(int)> key_name;       // captured: 0 = nothing yet, CANCELLED = a controller said back
    std::function<std::string(const std::string&)> key_label; std::function<std::string()> pad_cancels;       // what stands on a key ("Key 186" is Ö or ;). The buttons of the controller that end the waiting for a key, "B or Menu"; empty: there is no controller
    std::function<void()> save; std::function<int()> saved;           // asked a moment after a change: write the file now; how it went: 0 = not known yet, 1 = well, -1 = it cannot be written
    std::string check_file;                                           // remembers the picture settings before a change that only the next start uses, so that a bad one can go back by itself then
};
constexpr int CANCELLED = -1, MOST_KEYS = 4;
std::string brief(const std::string& value, size_t most = 28);        // a value that is too long for its place (in letters): without its brackets, then cut. The * stays
class Book {
public:
    explicit Book(Outside o);
    void open(bool in_match); void open_exit(bool in_match);          // at the list of pages; at the question whether to leave
    bool open_check();                                                // at the start of the game: false: nothing to ask
    Did press(Press p); Did point(int line); bool tick(double now);     // point: the pointer is on a line. tick: true = the view has changed (seconds of a question, a key was pressed; depth() 0: the question at the start has ended)
    const View& view() const { return seen; } bool capturing() const { return waiting; } int depth() const { return (int)stack.size(); }
    static constexpr int SECONDS = 15, WAITING = 10;
private:
    enum What { TOP, PAGE, EXIT, KEEP, CHECK, ALL_DEFAULTS, SURE }; struct Place { What what; std::string page; int focus = 0; };
    enum Kind { OPEN, SETTING, KEY, QUIT, RESTART, SETUP, SHADERS, DEFAULTS_ALL, PAGE_DEFAULTS, YES, NO, BACK_LINE }; struct Item { Kind kind; std::string key; };
    void build(); Did change(int by); Did go(What w, const std::string& page = {}); Did back(); Did answer(bool yes); Did leave_for(Kind k); void note(const std::string& key); std::map<std::string, std::string> old_picture() const; std::string shown_keys(const std::vector<std::string>& v) const; void end_waiting(); bool look_after_saving(double now);
    Outside out; std::vector<Place> stack; std::vector<Item> items; View seen; bool match = false, waiting = false, add = false; Kind asked = RESTART; std::string refused; double until = 0, clock = 0, waiting_until = 0, save_at = 0; int left = 0, saving = 0;       // saving: 1 = something was changed, 2 = the answer is still to come
    std::map<std::string, std::string> before, at_start;
};
}
