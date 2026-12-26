// The game's window before the game has it, and the game in it. One program: src/app.cpp decides what has to be done, this shows it and starts the game (runtime/src/main.cpp).
#pragma once
#include <functional>
#include <string>
#include <vector>
#include "../shared/ui/native_setup.h"
namespace tmx::one {
void name_window(const wchar_t* name);                                // for others who look for the window of this installation (app.cpp: alone)
void open(bool full, int width, int height);                          // the game's window, at once, black with the port's sign. TMX_HIDDEN_WINDOW: not shown; TMX_WINDOW=0: none
enum class End { done, skipped, closed, failed };                     // closed: the player closed the window or gave up; what was made stays. Work::error says whether something had failed before
struct Work { std::string title; std::vector<rex::ui::setup::Step> steps; bool may_skip = false; std::string error; };      // may_skip: Esc goes on without the rest. error: why, for the log
End work(Work&);                                                      // runs the steps on a thread of its own, with a picture of how far they are. When one fails the player can try again
struct Calls { void (*ends)(int code); bool (*stopped)(const char* why); void (*drawn)(); };       // ends: just before the program is gone, on any thread, once (code 4: there is no stack left). stopped: it cannot go on; true: the player has been told. drawn: the game's first picture is there
void listen(Calls);                                                   // from now on, also before the game begins
[[noreturn]] void failed(const char* why);                            // says it in the log, tells the player and ends the program
[[noreturn]] void play();                                             // never comes back: the runtime ends the program
int engine(int argc, char** argv);                                    // the game alone, as the variables TMX_... say it; also the step that makes the shaders. For tests and for our own children
double since_start();                                                 // seconds since Windows made this process
void log(const std::string&);                                         // into the game's log
}
