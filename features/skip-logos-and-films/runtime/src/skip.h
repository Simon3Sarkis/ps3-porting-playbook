// Skipping what plays by itself: one press ends a logo, a film only goes when a button is held for a second, so that nobody does it by accident. These are the rules, without a word of the game in them.
// Who knows the game tells what plays, once a picture (skip_game.cpp); player.cpp draws the sign. NOTES: what another game has to bring is one call of step() for each picture of a logo or film, and the way to end it.
#pragma once
#include <cstdint>
namespace tmx::rt::skip {
enum class How : uint8_t { NOTHING, PRESS, HOLD };
struct Sign { How how = How::NOTHING; int filled = 0; bool operator==(const Sign&) const = default; };      // filled: 0 to STEPS, how much of the time is held already
constexpr int STEPS = 40;
class Skipper {
public:
    static constexpr double HOLD = 1.0, SIGN_AFTER = 1.0, SIGN_STAYS = 4.0, AWAY = 0.5;      // seconds: held so long; the sign comes by itself after a moment; a film shows it so long; nothing was told for so long: it is over
    // t: seconds. what: a number of its own for each logo and film. held: one of the buttons is down. least: so long it is shown in any case (warnings, legal notices). True, once: end it now
    bool step(double t, uint64_t what, How how, bool held, double least = 0);
    Sign sign(double t) const;                                         // what is to be seen now
private:
    uint64_t is = 0; double began = 0, last = -99, touched = -99, full = 0; bool let_go = false, asked = false, done = false, first = false; int films = 0; How now = How::NOTHING;
};
// ---- what knows the game: skip_game.cpp
void start();                                                          // once, before the game begins
Sign sign();                                                           // any thread
}
