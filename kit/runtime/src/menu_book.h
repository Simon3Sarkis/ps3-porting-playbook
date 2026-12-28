// What PC SETTINGS and EXIT GAME say and do, without how they look: pages, lines, focus, questions, keys to be set. The game's menus (game_menus.cpp) and the test show it. The lines themselves
// come from the port's one table of settings (launcher/src/options.cpp through pc_settings.h), so a setting that the port cannot do yet has no line.
#pragma once
#include <functional>
#include <map>
#include <string>
#include <vector>
namespace tmx::rt::menus {
struct Line { std::string label, value; int percent = -1; bool chooses = false, fixed = false, quiet = false; };        // percent: shown as a bar. chooses: left and right do something. fixed: dark, nothing can be chosen: this PC cannot, or another setting has taken it over (the hint says why). quiet: a little darker: a trophy that is still open
struct View { std::string title, hint; std::vector<Line> lines; int focus = 0; bool defaults = false, asks = false, apply = false, away = false; };      // apply: there are changes that nobody has kept yet, Press::APPLY does something. away: the menus show nothing of this page, a window of its own does (Outside::away)
struct Shown {                                                        // which lines a page shows that has fewer places than lines: the focus is among them, and as long as there are changes the last place belongs to the last line, APPLY
    int first = 0, places = 0, lines = 0; bool last = false;
    void fit(const View& v, int room) { lines = (int)v.lines.size(); places = lines < room ? lines : room; last = v.apply && lines > room; const int free = places - last, all = lines - last; if (!(last && v.focus == lines - 1)) { if (first < v.focus - free + 1) first = v.focus - free + 1; if (first > v.focus) first = v.focus; } if (first > all - free) first = all - free; if (first < 0) first = 0; }
    int line(int place) const { return last && place == places - 1 ? lines - 1 : first + place; } int place(int line) const { return last && line == lines - 1 ? places - 1 : line - first; }
    bool above() const { return first > 0; } bool below() const { return first + places < lines; }
};
enum class Press : unsigned char { UP, DOWN, LEFT, RIGHT, OK, BACK, DEFAULTS, APPLY };
enum class Did : unsigned char { NOTHING, MOVED, CHANGED, OPENED, WENT_BACK, LEFT };      // for the sound and the animation: OPENED and WENT_BACK show another page, LEFT closes the menu
struct MoreLine { std::string id, label, value; bool fixed = false; std::string hint; bool quiet = false; }; struct More { std::string title; std::vector<MoreLine> lines; bool asks = false; int focus = 0; bool away = false; };       // away: see View. a page that somebody else makes (menu_extras.cpp). label and title in English, value and hint as they are shown
struct Outside {                                                      // what is not a setting. Empty ones have no line or do nothing
    std::function<void()> quit, restart, setup_again, shaders_again; std::function<void()> add_update, renew; std::string version;       // the setup for the update of the game; "1.00" is the game as it came on the disc
    std::function<void(bool)> capture; std::function<int()> captured; std::function<std::string(int)> key_name;       // captured: 0 = nothing yet, CANCELLED = a controller said back
    std::function<std::string(const std::string&)> key_label; std::function<std::string()> pad_cancels;       // what stands on a key ("Key 186" is Ö or ;). The buttons of the controller that end the waiting for a key, "B or Menu"; empty: there is no controller
    std::function<void(bool)> capture_pad; std::function<std::string(const std::string&, bool)> pad_label;       // as capture, for a row of the controller's buttons: captured() gives any button of a controller then, and only Esc takes the question back. What a button is called on the player's controller: "cross" (the name of a row, true) or "Pad bottom" (false)
    std::function<void(bool)> teach; std::function<std::string(bool& over)> teaching;      // a controller is taught (input.h): begin, or let it be; what to say to the player now, over: it has ended and that is how
    std::function<std::string(const std::string&)> now;               // of a row by its key: what there really is now, "Now drawn at 3840 x 2160."; empty: nothing to add
    std::function<std::vector<MoreLine>(const std::string& key)> more_after; std::function<std::vector<MoreLine>()> more_on_system; std::function<More(const std::string& page, bool match)> more; std::function<std::string(const std::string& id)> more_ok; std::function<unsigned()> more_news; std::function<std::vector<MoreLine>()> more_on_top; std::function<void(const std::string& id, double now)> more_at;       // more_after: lines behind a row of the table. more_on_system: lines for SYSTEM; the page behind one; what choosing a line does: "" nothing here, "<" a page back, "=" the game restarts, "?" the same with a question, "!" the game closes for a new version of the port (renew), with a question; else this page opens; grows when a page has changed. more_on_top: lines at the end of the list of pages. more_at: every picture while the menu is in front: the line of such a page that is chosen, empty: another page is open
    std::function<void(const std::string& page, bool on)> away; std::function<Did(const std::string& page, Press)> away_press;       // a page that draws itself elsewhere: it is there now, or gone; what a press does to it (WENT_BACK: it ends)
    std::string exit_line, exit_lost;                                 // a last line on the list of pages that leaves the game ("EXIT TO DESKTOP"), for a game whose own menu cannot; empty: none. exit_lost: the question instead of "This match is lost", in English
    int text_lines = 2; bool capitals = false, several_programs = false;                        // how much room there is below the lines, for a text that is divided into pages (a maker's licence): so many lines of 88 small letters; capitals: the menu writes everything in capitals, which are wider. several_programs: the way from this menu into the game ends the program (handover.h), and a download with it
    std::string check_file;                                           // remembers the picture settings before a change that only the next start uses, so that a bad one can go back by itself then
};
constexpr int CANCELLED = -1, MOST_KEYS = 4;
std::string brief(const std::string& value, size_t most = 28);        // a value that is too long for its place (in letters): without its brackets, then cut. The * stays
class Book {
public:
    explicit Book(Outside o);
    void open(bool in_match); void open_exit(bool in_match); void open_more(const std::string& page, bool in_match);          // at the list of pages; at the question whether to leave
    bool open_check();                                                // at the start of the game: false: nothing to ask
    Did press(Press p); bool on_number() const; Did point(int line); bool tick(double now);     // point: the pointer is on a line. tick: true = the view has changed (seconds of a question, a key was pressed; depth() 0: the question at the start has ended)
    const View& view() const { return seen; } bool capturing() const { return waiting || learning; } int depth() const { return (int)stack.size(); }
    Did leave_all();                                                  // somebody wants the whole menu gone (Start in the pause menu, a click on another of its tabs): LEFT = go on, OPENED = the question for the changes is there, and LEFT comes from a press when it was answered. Press::BACK takes the wish back
    void let_go();                                                    // nobody waits for a key or a controller any more
    bool leaving() const { return !stack.empty() && stack.back().what == SAVE && then == LEAVE; }
    static constexpr int SECONDS = 15, WAITING = 10;
private:
    enum What { TOP, PAGE, EXIT, KEEP, CHECK, ALL_DEFAULTS, SURE, RESTARTS, SAVE, MORE }; struct Place { What what; std::string page; int focus = 0; };
    enum Kind { OPEN, SETTING, KEY, QUIT, RESTART, SETUP, UPDATE, SHADERS, DEFAULTS_ALL, PAGE_DEFAULTS, RENEW, YES, NO, BACK_LINE, APPLY, TEACH, MORE_LINE }; enum Then { STAY, STEP_BACK, LEAVE, END, GO_ON }; struct Item { Kind kind; std::string key; };      // Then: what comes after the question for the changes: the page stays, one page back, out of the menu, the end of the program, what a line began (asked)
    void build(); Did change(int by); Did go(What w, const std::string& page = {}); Did back(); Did answer(bool yes); Did leave_for(Kind k); Did more_line(const std::string& id); void note(const std::string& key); std::map<std::string, std::string> old_picture() const; std::string shown_keys(const std::vector<std::string>& v) const; std::string pad_keys(const std::vector<std::string>& v) const; void end_waiting(); Did ask_save(Then t); Did begin(Kind k); void back_out();
    Outside out; std::vector<Place> stack; std::vector<Item> items; View seen; bool match = false, waiting = false, typing = false, add = false, learning = false; Kind asked = RESTART; std::string refused, typed, typed_row; double until = 0, clock = 0, waiting_until = 0; int left = 0; Then then = STAY; unsigned seen_changes = 0;       // seen_changes: pc::changes() when the page was made: others change settings too
    std::map<std::string, std::string> before, at_start; std::string more_page, more_first, tongue, told_now, answered, more_hint; unsigned more_seen = 0; std::string away_now; void away_is(const std::string& page); std::string real(const std::string& key) const; static std::string for_restart();       // answered: the changes that Later was said to
};
}
