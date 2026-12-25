// A controller that nobody knows is taught by its player: one question after the other, press this, press that. What comes out is a line for SDL's list of mappings. This is the part without devices, for the test; input_devices.cpp feeds it.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>
namespace tmx::input {
class Lesson {
public:
    enum Ask : uint8_t { A_BOTTOM, A_RIGHT, A_LEFT, A_TOP, A_L1, A_R1, A_L2, A_R2, A_SELECT, A_START, A_L3, A_R3, A_UP, A_DOWN, A_WEST, A_EAST, A_LX, A_LY, A_RX, A_RY, ASKS };      // the last four: left stick to the right, down; right stick to the right, down
    static constexpr double WAIT = 8;                                 // seconds without an answer: this controller has no such button
    struct State { std::vector<bool> buttons; std::vector<int16_t> axes; std::vector<uint8_t> hats; };       // hats: 1 up, 2 right, 4 down, 8 left
    void begin(const State& now, double t) { rest = now; found.assign(ASKS, ""); ask = A_BOTTOM; since = t; free = false; }
    int asks() const { return ask; } bool over() const { return ask >= ASKS; } void skip(double t) { if (!over()) { ask++; since = t; free = false; } }
    static bool any(const State& rest, const State& now) { Lesson l; l.rest = rest; l.ask = A_BOTTOM; return !l.pressed(now).empty(); }
    bool look(const State& s, double t) {                             // true: the next question
        if (over()) return false; if (t - since > WAIT) { skip(t); return true; } std::string how = pressed(s); if (!free) { free = how.empty(); return false; }      // what answered the last question has to be let go first
        if (how.empty()) return false; for (auto& f : found) if (f == how) return false; found[ask] = how; skip(t); return true; }
    int answers() const { int n = 0; for (auto& f : found) n += !f.empty(); return n; }
    std::string line(const std::string& guid, std::string name) const {
        static const char* const kNames[ASKS] = { "a", "b", "x", "y", "leftshoulder", "rightshoulder", "lefttrigger", "righttrigger", "back", "start", "leftstick", "rightstick", "dpup", "dpdown", "dpleft", "dpright", "leftx", "lefty", "rightx", "righty" };
        for (char& c : name) if (c == ',' || (unsigned char)c < ' ') c = ' '; std::string s = guid + "," + (name.empty() ? "Controller" : name) + ","; for (int i = 0; i < ASKS; i++) if (!found[i].empty()) s += std::string(kNames[i]) + ":" + found[i] + ","; return s + "platform:Windows,"; }
private:
    std::string pressed(const State& s) const {                       // the one thing that differs most from the rest
        const bool stick = ask >= A_LX; if (!stick) { for (size_t i = 0; i < s.buttons.size() && i < rest.buttons.size(); i++) if (s.buttons[i] && !rest.buttons[i]) return "b" + std::to_string(i); for (size_t i = 0; i < s.hats.size(); i++) for (int b : { 1, 2, 4, 8 }) if (s.hats[i] == b && rest.hats[i] != b) return "h" + std::to_string(i) + "." + std::to_string(b); }
        int best = -1, far = 16000; for (size_t i = 0; i < s.axes.size() && i < rest.axes.size(); i++) { int d = std::abs((int)s.axes[i] - rest.axes[i]); if (d > far) { far = d; best = (int)i; } } if (best < 0) return "";
        const int from = rest.axes[(size_t)best], d = s.axes[(size_t)best] - from; const std::string n = "a" + std::to_string(best); if (stick) return d > 0 ? n : n + "~"; if (from < -20000) return n; if (from > 20000) return n + "~"; return (d > 0 ? "+" : "-") + n; }      // a trigger that rests at one end uses the whole axis, everything else half of it
    State rest; std::vector<std::string> found = std::vector<std::string>(ASKS); int ask = ASKS; double since = 0; bool free = false;
};
}
