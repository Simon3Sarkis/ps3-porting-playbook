// Who leads: the mouse or a controller. The device used last does. While the mouse leads the pointer is shown and stays; the first use of a controller takes it away, moving the mouse brings it back. In play the keys that drive take it away too.
// A resting mouse is not quite still (its sensor, a table that shakes), so only a real way counts: the distance from where it was a moment ago, not the sum of all small steps. No game and no Windows in it: for every port, and for the test.
#pragma once
#include <cmath>
namespace tmx::input {
class Leader {
public:
    bool mouse_leads() const { return mouse; }
    bool moved(float dx, float dy, double t) { if (t - since > MOMENT) { x = y = 0; since = t; } x += dx; y += dy; return way(x, y, t, COUNTS); }       // steps of the mouse itself. true: this was a real movement
    bool at(float px, float py, double t) { if (!placed || t - at_since > MOMENT) { ax = px; ay = py; at_since = t; placed = true; } if (!way(px - ax, py - ay, t, PIXELS)) return false; ax = px; ay = py; at_since = t; return true; }      // the pointer's place in the window, for devices that tell no steps
    void clicked(double) { mouse = true; }
    void pad(double t) { mouse = false; pad_at = t; x = y = 0; since = t; placed = false; }      // a button went down, a stick or trigger was pushed far. What drifts, is held or is only tilted never comes here (input_devices.cpp)
    void drives(double t) { mouse = false; x = y = 0; since = t; placed = false; }              // a key of the keyboard, in play
    static constexpr double MOMENT = 0.4, FRESH = 0.5; static constexpr float COUNTS = 16, PIXELS = 6, MORE = 4;       // a controller used within FRESH: the mouse needs MORE of the way, so a knock at the table does not take over in the middle of a press
private:
    bool way(float dx, float dy, double t, float need) { if (std::hypot(dx, dy) < need * (t - pad_at < FRESH ? MORE : 1)) return false; mouse = true; x = y = 0; since = t; return true; }
    bool mouse = false, placed = false; float x = 0, y = 0, ax = 0, ay = 0; double since = -99, at_since = -99, pad_at = -99;
};
}
