// What stands in the game's own window before the game draws: black with the port's sign, or, when something has to be made first, what it is and how far it is.
// Painted by the processor like everything of ours (raster.h), so no graphics driver is needed for it.
#pragma once
#include "raster.h"
namespace tmx::ui {
struct Scene {                                                        // title empty: only the sign
    std::string title, step, detail, hint, error; double done = 0; int left = -1;       // done: 0 to 1, less than 0: no bar; left: seconds, -1: not known; error: in place of the bar
};
class StagePainter { public: StagePainter(); ~StagePainter(); StagePainter(const StagePainter&) = delete; const Picture& paint(const Scene&, int width, int height); private: struct Impl; Impl* in; };      // one thread uses it
std::string time_left(int seconds);                                   // "about 3 minutes left"
struct LeftClock { int look(double seconds, double done); private: std::vector<std::pair<double, double>> marks; };        // from the speed of the last half minute; -1 while there is nothing to say
}
