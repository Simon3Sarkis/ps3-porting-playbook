// The dialogs of the console's system: messages, questions, progress, text input. This is the only place that shows them and that decides for the player.
// With a window the player sees them (player.cpp) and answers; without one, or with TMX_YES=1, dialogs.cpp answers after a moment, for runs without a player.
#pragma once
#include "rt.h"
#include <functional>

namespace tmx::rt {
namespace trophies { struct Card; }                                   // trophies.h
struct Lock { SRWLOCK& l; explicit Lock(SRWLOCK& x) : l(x) { AcquireSRWLockExclusive(&l); } ~Lock() { ReleaseSRWLockExclusive(&l); } Lock(const Lock&) = delete; };
enum class Buttons { NONE, OK, YES_NO };                              // NONE: stays until it is closed by the program
enum class Answer { NONE, YES, NO, CANCEL };                          // NONE: not answered yet. The OK button counts as YES
struct Dialog {
    std::string text; Buttons buttons = Buttons::NONE; bool cursor_on_no = false, can_cancel = false, error = false, repeats_ok = false;   // repeats_ok: the same question may come again at any time
    std::vector<std::string> bars;                                    // the line above every progress bar
    bool typing = false; std::u16string typed; u32 limit = 0;         // text input: what is in the field, at most `limit` characters
    std::vector<u32> percent;                                         // how far the bars are
    bool destroys = false;                                            // yes loses something for good: nobody's yes is ever made up, not with TMX_YES=1 either. The last one, so that a list of values still fits
};
using Then = std::function<void(Ppu& c, Answer a, const std::u16string& typed)>;

u32 dialog_open(const Dialog& d, Then then = {});                     // `then` runs once inside cellSysutilCheckCallback after the answer; the dialog is gone by then. Not after dialog_close
bool dialog_is_open(u32 id);
Answer dialog_wait(u32 id);                                           // for functions that hold the game up until the player has decided
inline Answer dialog_ask(const Dialog& d) { return dialog_wait(dialog_open(d)); }
void dialog_progress(u32 id, u32 bar, u32 percent);
void dialog_close(u32 id);
void notice(const std::string& text, u32 colour = 0);                 // a small text at the edge of the picture that nobody has to answer: a trophy (0xRRGGBB, the colour of its cup), "saving"
void notice_card(std::shared_ptr<const trophies::Card> card);         // a trophy with its picture, name and text
extern bool (*cards_wait)();                                           // may be set by whoever needs the screen for itself (photo mode): as long as it says true these messages wait, and stand their whole time afterwards
void notice_stays(const std::string& text);                           // one that stays until another one takes its place; "" = away with it

// ---- between dialogs.cpp and player.cpp
extern std::atomic<bool> player_decides;                              // somebody sits in front of the window: no dialog answers itself
extern std::atomic<u32> dialog_changes;                               // counted up with every change of a dialog or notice
extern std::atomic<bool> dialogs_give_up;                             // the program ends: every dialog is cancelled
u32 dialog_in_front(Dialog& d);                                       // the one to show, 0 = none: the oldest that wants an answer, else the newest
void dialog_answer(u32 id, Answer a, const std::u16string& typed = {});
struct Notice { std::string text; u32 colour; u64 until; std::shared_ptr<const trophies::Card> card = {}; }; std::vector<Notice> notices_now();                 // those still to be seen, the oldest first
void player_start(bool window);                                       // player.cpp; before the window opens
bool saves_running();                                                 // saves.cpp: a saved game is being read or written

void at_check_callback(std::function<void(Ppu&)> f);                  // runs f on the thread of the next cellSysutilCheckCallback
void run_system_calls(Ppu& c);                                        // called by cellSysutilCheckCallback (services.cpp)
void system_event(u64 status, u64 param);                             // services.cpp: an event for the callbacks the game has registered
enum : u32 { EVENT_EXIT_GAME = 0x101, EVENT_DRAWING_BEGIN = 0x121, EVENT_DRAWING_END = 0x122 };

extern std::atomic<float> display_gamma;                              // what the game asked for with cellVideoOutSetGamma, 0.8 to 1.2
enum class FileState { READ, NOT_THERE, HELD }; FileState read_file(const std::wstring& name, std::vector<u8>& d);   // saves.cpp
std::u16string text16_at(u32 at, u32 max); std::string narrow16(const std::u16string& s);
}
