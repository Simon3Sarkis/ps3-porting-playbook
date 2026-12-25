// The launcher's page: the LauncherDialog of our other ports (rexglue-sdk, src/ui/overlay/launcher_overlay.cpp) with the same places, rows, words, keys and
// timing, on the options of this game (options.h) and in Twisted Metal's look (art.h).
#pragma once
#include "options.h"
#include "raster.h"
namespace tmx::ui {
enum class Family { keys, playstation, xbox, nintendo };
struct PadState { bool there = false; Family family = Family::playstation; bool swap = false; std::string names; bool confirm = false, back = false, west = false, north = false, up = false, down = false, left = false, right = false, start = false, l1 = false, r1 = false; float x = 0, y = 0; };     // swap: a Nintendo controller by label
struct Fonts { ImFont *ui = nullptr, *strong = nullptr, *display = nullptr; };
const char* confirm_letter(const PadState&); const char* back_letter(const PadState&);      // what is printed on the button that confirms, and on the one that goes back; "" for PlayStation's shapes and for keys
class Launcher {
public:
    struct Check { bool ok = false, warning = false; std::string message; };
    struct Build { bool can = false, running = false, ok = false; int done = 0, total = 0; std::string message; };      // preparing the shaders ahead
    struct Host {
        std::string title = "Twisted Metal", subtitle, version, game_name, game_path; Check check; bool prepared = false;      // prepared: the game can start. False with a good game: PLAY leads to the setup
        std::function<void(bool folder)> choose; std::function<void()> play, quit, prepare_again; std::function<Build()> build; std::function<void()> build_start; std::function<void(int what)> open;       // open: 0 settings and saved games, 1 the program's folder, 2 the licences
        bool show_at_start = true; std::function<void(bool)> set_show_at_start; std::string about;
    };
    Launcher(Settings& s, Host h) : settings(s), host(std::move(h)) {}
    void draw(const Fonts&, const PadState&);                         // between ImGui::NewFrame and Render
    bool animating() const; bool capturing() const { return capture >= 0; } void key(int vk);       // a key or mouse button while one is waited for
    void open_tab(const std::string& page) { tab_request = page; } std::vector<std::string> tabs() const; const std::string& tab() const { return page; } void close(bool play) { act(play ? 1 : 2); } bool by_label() const;                 // the option "Nintendo buttons": A confirms on a Switch controller
    float height() const { return tall; }        // height: of the page, as it was drawn last
    Host& state() { return host; }
private:
    Settings& settings; Host host; std::string page = "Display", tab_request; int hot = -1, hot_next = -1, rows = 0, current = -1, capture = -1, pending = 0; float tall = 0; double opened = -1, closing = -1, armed_until = -1, capture_since = 0; bool first = true, l1 = true, r1 = true; std::string hot_button, hot_button_next;
    bool combo(const char* id, int& index, const std::vector<Value>& v, float width); void act(int what); std::string beside(int step) const;
};
}
