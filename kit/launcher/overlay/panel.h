// A small window at the side of the running picture, in the look of style.h: title, tabs, lines with values, a hint, what the buttons do. And marks over the whole picture: another shape of it, lines in thirds, a point, a short message, a flash.
// It only draws, on the overlay's thread (overlay.cpp); what the lines are and what a button does belongs to whoever calls it. It lies over the window like the performance display, so it is in no picture of the scene. It knows nothing of the game.
#pragma once
#include <string>
#include <utility>
#include <vector>
#include <windows.h>
namespace tmx::ui { struct World; }
namespace tmx::ui::overlay {
struct PanelLine { std::string label, value; float bar = -1; bool chooses = false, grey = false; };        // bar: 0 to 1, below 0 there is none. chooses: left and right do something. grey: dark, not to be chosen
struct Panel {
    std::string title; std::vector<std::string> tabs; int tab = 0; std::vector<PanelLine> lines; int focus = 0; std::string hint;
    std::vector<std::pair<std::string, std::string>> buttons;         // a button's or key's name ("Cross", "A", "F1", "Left stick") and what it does. The word of a button without text belongs to the next one
    bool keys = false;                                                // the names are those of keys: A is the key, not the button of a controller
    int corner = 0;                                                   // 0 below on the left, 1 below on the right, 2 on the right in the middle, 3 on the left in the middle
    float wide = 0.604f, field = 0;                                   // wide: as a part of the window's height. field: height of an empty black rectangle between title and lines as a part of the panel's width, 0: none
    bool hidden = false;                                              // only the marks
    bool more = false;                                                // the caller has more lines below these: a sign for it on a whole page
    bool screen = false;                                              // not a small window: a whole page of the game's own menu, with its pictures and letters. Only for a look that brings it (LOOK_SCREEN) and when panel_look() has them; else the small window
    // over the whole picture. area: where the picture lies in the window, as parts of it; shape: width / height of the part that counts, what is outside of it is darkened (0: all of it); at: a point of the picture, below 0 there is none
    struct Marks { float area[4] = { 0, 0, 1, 1 }, shape = 0, at[2] = { -1, -1 }, flash = 0; bool thirds = false; std::string note; } marks;
};
struct PanelImage { int width = 0, height = 0; std::vector<unsigned> px; };      // blue in the lowest byte, multiplied by alpha
void panel_look(std::vector<PanelImage> images, std::string letters);    // the pictures of the game's menu, in the order of its look, and its letters (a TrueType file), out of the player's copy: once, any thread
bool panel_has_screen();                                              // Panel::screen will be a whole page
void panel(const Panel*);                                             // any thread, seen from the next picture on; nullptr: gone
bool panel_field(RECT& pixels);                                       // where the empty rectangle lies in the window; false: there is none
enum PanelPart : int { PANEL_NOTHING = -1, PANEL_TAB = 100, PANEL_BUTTON = 200, PANEL_ITSELF = 300 };
int panel_at(int x, int y, int& part, float* share = nullptr);        // what lies under this point of the window: the number of a line; PANEL_TAB + n, PANEL_BUTTON + n; PANEL_ITSELF: the panel, but nothing to choose; PANEL_NOTHING: beside it. part: -1 the left arrow, 1 the right one, 2 on the bar (share: how far along, 0 to 1), 0 the line itself
// ---- for overlay.cpp only
unsigned panel_news();                                                // grows with every panel()
bool panel_there(); void panel_draw(World&, float w, float h);        // into the frame that is open; the fonts are made by the first call
void panel_let_go();                                                  // before the World goes
extern void (*panel_wake)();                                          // the thread that draws
}
