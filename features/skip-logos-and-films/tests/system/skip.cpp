// Skipping (skip.h): 60 looks a second at a made-up button. What the game does with it is seen in the game itself
#include "test.h"
#include "skip.h"
using namespace tmx::rt::skip;
namespace { struct Play { Skipper s; double t = 10; int ends = 0; double ended = 0; void go(double seconds, u64 what, How how, bool held, double least = 0, double fps = 60) { for (int n = (int)(seconds * fps + 0.5); n > 0; n--) { t += 1 / fps; if (s.step(t, what, how, held, least)) ends++, ended = t; } } bool seen() { return s.sign(t).how != How::NOTHING; } int full() { return s.sign(t).filled; } }; }
static void t_skip(Ppu&) {
    { Play p; p.go(0.9, 1, How::PRESS, false); CHECK(!p.seen()); p.go(0.2, 1, How::PRESS, false); CHECK(p.seen()); const double a = p.t; p.go(0.1, 1, How::PRESS, true); CHECK(p.ends == 1 && p.ended - a < 0.02 && !p.seen()); p.go(1, 1, How::PRESS, false); p.go(0.1, 1, How::PRESS, true); CHECK(p.ends == 1);      // one press, at once, and only once
      p.go(1, 2, How::PRESS, true); CHECK(p.ends == 1); p.go(0.05, 2, How::PRESS, false); p.go(0.05, 2, How::PRESS, true); CHECK(p.ends == 2); }      // the button that skipped the one before must be let go first
    { Play p; p.go(0.3, 1, How::PRESS, false, 2); p.go(0.1, 1, How::PRESS, true, 2); CHECK(!p.ends && p.seen()); p.go(1.5, 1, How::PRESS, false, 2); CHECK(!p.ends); p.go(0.2, 1, How::PRESS, false, 2); CHECK(p.ends == 1); }      // a warning stays its time, and the press is not forgotten
    { Play p; p.go(0.5, 7, How::HOLD, false); CHECK(!p.seen()); p.go(1, 7, How::HOLD, false); CHECK(p.seen() && !p.full()); p.go(5, 7, How::HOLD, false); CHECK(!p.seen()); p.go(0.1, 7, How::HOLD, true); CHECK(p.seen() && p.full() > 0 && !p.ends); p.go(0.2, 7, How::HOLD, false); CHECK(!p.full() && p.seen()); p.go(4.5, 7, How::HOLD, false); CHECK(!p.seen());      // a tap only shows the sign
      const double a = p.t; p.go(0.95, 7, How::HOLD, true); CHECK(!p.ends && p.full() >= STEPS * 9 / 10); p.go(0.1, 7, How::HOLD, true); CHECK(p.ends == 1 && p.ended - a > 0.95 && p.ended - a < 1.05); p.go(3, 7, How::HOLD, true); CHECK(p.ends == 1 && !p.seen());
      p.go(3, 8, How::HOLD, true); CHECK(p.ends == 1 && !p.seen()); p.go(0.1, 8, How::HOLD, false); p.go(2, 8, How::HOLD, false); CHECK(!p.seen()); p.go(1.1, 8, How::HOLD, true); CHECK(p.ends == 2); }      // the next film: the same button has to be let go; the sign comes only when asked
    { Play p; for (int i = 0; i < 40; i++) p.go(0.1, 7, How::HOLD, i % 2 == 0); CHECK(!p.ends); }      // drumming on it does nothing
    { Play p; p.go(0.2, 7, How::HOLD, false); p.t += 0.4; p.go(0.1, 7, How::HOLD, true); CHECK(!p.ends && p.full() <= STEPS * 3 / 10); }      // a freeze holds no button
    { Play p; p.go(0.2, 7, How::HOLD, false); p.go(0.5, 7, How::HOLD, true); p.t += 2; CHECK(!p.seen()); p.go(0.7, 7, How::HOLD, true); CHECK(!p.ends); p.go(0.4, 7, How::HOLD, true); CHECK(p.ends == 1); p.t += 2; p.go(0.2, 7, How::HOLD, false); p.go(1.1, 7, How::HOLD, true); CHECK(p.ends == 2); }      // away for a moment (a hitch, a pause): held anew, without letting go. The same film again, later: skipped again
    for (double fps : { 30., 144., 240. }) { Play p; p.go(0.2, 7, How::HOLD, false, 0, fps); const double a = p.t; p.go(1.2, 7, How::HOLD, true, 0, fps); CHECK(p.ends == 1 && fabs(p.ended - a - 1) < 0.05); }      // the same time at every picture rate
}
static Test t1("skip", t_skip);
