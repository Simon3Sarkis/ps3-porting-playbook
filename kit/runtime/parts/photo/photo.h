// The photo mode: the game stands still, a free camera, a small panel, colours, depth of field, pictures in files. Knows no game: what one has to do for it stands in struct Game (photo_game.cpp has it for this one).
//   photo.cpp       what the player does and sees: hands, panel, values        photo_eye.h    the camera, only arithmetic
//   photo_card.cpp  the graphics thread: signs away, unsharp by distance, the picture in parts of a pixel, files
#pragma once
#include "photo_eye.h"
#include "colour.h"
#include "photo_hooks.h"
#include <atomic>
#include <functional>
#include <string>
namespace tmx::rt::menus { struct Outside; }
namespace tmx::rt::photo {
struct Hide { bool mine = false, others = false, smoke = false, signs = true; };
struct Game {
    const char* name;                                                 // of the folder and the files
    std::string (*why_not)();                                         // empty: it can begin now. Else the reason, one English sentence for a menu. Any thread
    bool (*still)(); void (*stand)(bool);                             // the game stands in its own pause; it is to go into it, or out of it again (any thread, comes back at once)
    void (*take)(); void (*back)();                                   // before the first picture, once: what has to be taken over in the game; after the last picture: everything as it was
    double speed;                                                     // units a second for a camera of normal speed
    u32 hides;                                                        // what can be hidden: 1 the player, 2 the others, 4 smoke and fire, 8 the signs of the game (they are away unless the player wants them)
    double metre = 10 / 3.;                                           // so many of the game's units are a metre
    bool rays = true;                                                 // step() gets a ray that finds walls and ground. false: there is none, the camera flies through everything and has no row for it
    const char *mine = "MY VEHICLE", *mine_hint = "Your own vehicle.", *others = "OTHER VEHICLES", *others_hint = "All other vehicles.";      // how the rows of what can be hidden are called
};
#ifdef TMX_PHOTO_PRETENDED
extern Game game;                                                     // tests/photo changes what it can do
#else
extern const Game game;                                               // photo_game.cpp
#endif
// ---- any thread
inline void (*covers)(bool on) = nullptr;                              // told before it draws its first panel and after it has taken the last away: another window of ours makes room
void ask(bool on); bool open();                                       // to begin or to end; it is there
std::string why_not(); void into(menus::Outside&);                    // for the menus: the page PHOTO MODE
// ---- the game's thread, once for each picture while open(). `own`: the game's camera
struct Step { const Eye& own; Box box; std::function<bool(P, P, Hit&)> ray; }; Eye step(const Step&); Hide hides(); void shown();      // shown: a picture has gone out (photo_card.cpp)
// ---- between photo.cpp and photo_card.cpp
extern bool (*upside_kept)(int put);                                  // may be set by the game: whether the mouse is reversed in the photo mode, kept from one start of the program to the next. put -1: only asked, 0 or 1: the player has changed it. Without it the mode remembers it until the program ends
struct Order { u32 times = 1; float shape = 0; bool hdr = false; }; void card_order(const Order&); enum class Work : u32 { NONE, TAKING, SAVING, SAVED, FAILED }; struct News { Work work = Work::NONE; float part = 0; std::string file; u32 number = 0; std::string more; }; News card_news(); void card_cancel();      // more: a sentence for the player: why there is no picture, or what else there is to say. card_cancel: the picture that is being taken is given up
struct Wish { bool on = false; bool sharp = false, own = false; float strength = 0, focus = 30, fov = 0.9f; bool point = false; }; void card_wish(const Wish&); float card_distance();      // point: the focus follows the middle of the picture; card_distance: how far away that is, 0: not known, below 0: the sky
extern void (*ends)(int code);      // core.cpp, at the end of the program: waits some seconds for a picture that is still being written
void card_open(bool); void card_smoke(bool); bool card_hdr(); std::wstring folder(); void card_size(u32& w, u32& h);      // card_size: of a picture taken now, times 1. card_hdr: the window shows HDR now
}
