// See skip.h
#include "skip.h"
#include <algorithm>
namespace tmx::rt::skip {
bool Skipper::step(double t, uint64_t what, How how, bool held, double least) {
    if (what == is && !done && t >= last && t - last > AWAY && t - last < 30) full = 0, last = t;      // a hitch, or a pause: held anew from here on, but the button need not be let go for it
    if (what != is || t - last > AWAY || t < last) { is = what; began = last = t; touched = -99; let_go = asked = done = false; full = 0; if (how == How::HOLD) first = films++ == 0; }      // a button that is still down from before does not count
    const double dt = std::min(t - last, 0.1); last = t; now = how; if (done) return false; if (!held) let_go = true; const bool pressed = held && let_go; if (pressed) touched = t;      // dt: a picture that took long holds no button
    if (how == How::PRESS) asked |= pressed; else { full = std::clamp(full + (pressed ? dt : -3 * dt) / HOLD, 0.0, 1.0); asked = full > 1 - 1e-9; }      // let go: it runs back quickly
    return done = asked && t - began >= least;
}
Sign Skipper::sign(double t) const {
    if (now == How::NOTHING || done || t - last > AWAY) return {}; const double age = t - began; if (now == How::PRESS) return age >= SIGN_AFTER || asked ? Sign{ now, 0 } : Sign{};
    return full > 0 || t - touched < SIGN_STAYS || (first && age >= SIGN_AFTER && age < SIGN_AFTER + SIGN_STAYS) ? Sign{ now, (int)(full * STEPS) } : Sign{};      // by itself only over the first film, later when somebody presses something
}
}
