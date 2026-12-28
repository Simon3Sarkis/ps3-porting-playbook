// The achievements channel of RecompLauncher ("Recomp Achievements"): tells the launcher which of the console's own trophies the player has. The launcher shows its message and keeps them.
// Written by us from the public paper (docs/SPEC.md of github.com/elripalda/RecompAchievements, version 1), nothing of its library is in here. Its licence allows a game to talk to the launcher
// with code of its own under any licence. Nothing of a game is in this file, and it uses no other file of the port.
// Without the launcher (no RL_SESSION in the environment) every call does nothing; what is told before start() is kept until then, and a game without any list never calls start(), so there is no thread and no pipe. A thread of its own talks; no call ever waits.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
namespace tmx::channel {
struct Name { uint32_t number; std::string title, detail; int points; };      // one of the console's own trophies. points: 5, 10, 25 or 50
struct Setup { std::string console, version, game; void (*say)(const char* line) = nullptr; std::vector<Name> names = {}; };      // console: "ps3", "x360" ..; game: its name in the launcher's catalogue, empty = not known; say: for the log, on any thread; names: what can be earned, told after each hello, so the launcher and its website know the list from the player's own copy
bool start(const Setup&);                                             // once, at the start of the game. false: the launcher has not started it
void trophy(uint32_t number, bool earlier);                           // the player has it. earlier: had it before this start (kept, but not Ranked). Each number counts once; after a break all of them are told again, and the launcher keeps each once
void event(const std::string& name, bool earlier);                    // the same for a game whose console had no trophies: the port's own list names them ("first_boss")
void save_loaded(); void casual(const char* reason);                  // a saved game was read; from now on nothing can be Ranked (test switches, help of a machine). One short word
bool connected(); bool shows_messages();                              // shows_messages: the launcher has said that it shows a message for each, so the game's own would be a second one
void stop();                                                          // for tests: ends the thread and forgets everything
std::string word_of(const std::string& line, const std::string& key);     // the text behind "key" on the outermost level of one line of JSON; empty: there is none. Never reads outside the line
}
