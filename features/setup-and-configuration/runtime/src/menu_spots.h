// Where the buttons of a page of the game's own menus stand, as the movie tells it (kPlaces in menu_movie.h), and what lies under the pointer. No game in it, so the test can look at it alone.
// The movie's answer: for each button "left,top,right,bottom,part shown,shown,enabled," and the left and right ends of << (its own, that of its value), of >> (the same) and of its bar (inside it, or beside it), then ";". Then the number that is chosen, "|", and for
// lgd0 to lgd7 of the line of button pictures "left,top,right,bottom,shown,letters,picture;" and for its two pictures without a text "left,top,right,bottom,shown;". What a page does not have is "undefined".
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>
namespace tmx::rt::menus {
struct Box { float left = 0, top = 0, right = 0, bottom = 0; bool there = false; bool has(float x, float y, float more = 0) const { return there && x >= left - more && x <= right + more && y >= top && y <= bottom; } };      // in the movie's units
struct Spot { Box box; float back = 0, on = 0, bar_left = 0, bar_right = 0; bool turns = false, bar = false; };      // there: it is shown and can be chosen. back, on: the middles of << and >>, if it has them now
enum class Does : unsigned char { NOTHING, CHOOSE, BACK, SQUARE, TRIANGLE }; struct Sign { Box box; Does does = Does::NOTHING; };
struct Spots { std::vector<Spot> all; std::vector<Sign> signs; int chosen = -1; };      // the place in `all` is the number the page knows it by
struct Hit { int spot = -1, way = 0; Does sign = Does::NOTHING; };    // way: -1 over <<, 1 over >>
inline Spots spots_of(const std::string& told) {
    auto split = [](const std::string& s, char by) { std::vector<std::string> v; for (size_t a = 0, e; a < s.size() && (e = std::min(s.find(by, a), s.size())) != std::string::npos; a = e + 1) v.push_back(s.substr(a, e - a)); return v; };
    auto number = [](const std::string& s, float& v) { char* e; v = strtof(s.c_str(), &e); return !s.empty() && !*e && v > -10000 && v < 10000; }; auto box = [&](const std::vector<std::string>& w, Box& b) { return w.size() >= 4 && number(w[0], b.left) && number(w[1], b.top) && number(w[2], b.right) && number(w[3], b.bottom) && b.right - b.left > 2 && b.bottom - b.top > 2; };
    Spots r; const size_t bar = std::min(told.find('|'), told.size()); auto buttons = split(told.substr(0, bar), ';'), signs = split(bar < told.size() ? told.substr(bar + 1) : "", ';'); if (!buttons.empty()) { const std::string& last = buttons.back(); if (!last.empty() && last.find_first_not_of("0123456789") == std::string::npos) r.chosen = atoi(last.c_str()); buttons.pop_back(); }
    for (auto& t : buttons) {
        auto w = split(t, ','); Spot s; if (w.size() >= 19) { s.box.there = box(w, s.box); for (size_t i : { 4u, 5u, 6u }) if (w[i] == "false") s.box.there = false; float a, b; auto middle = [&](size_t i, float& to) { for (size_t k : { i, i + 2 }) if (number(w[k], a) && number(w[k + 1], b) && b > a) { to = (a + b) / 2; return true; } return false; };
            const bool l = middle(7, s.back), o = middle(11, s.on); s.turns = l && o && s.on > s.back; for (size_t i : { 15u, 17u }) if (!s.bar) s.bar = number(w[i], s.bar_left) && number(w[i + 1], s.bar_right) && s.bar_right - s.bar_left > 20; } r.all.push_back(s); }
    Box square, triangle; for (size_t i = 8; i < 10 && i < signs.size(); i++) { auto w = split(signs[i], ','); Box b; if (box(w, b) && w.size() > 4 && w[4] == "true") { b.there = true; (i == 8 ? square : triangle) = b; } }
    for (size_t i = 0; i < 8 && i < signs.size(); i++) { auto w = split(signs[i], ','); Sign s; float letters = 0, picture = 0; if (w.size() < 7 || !box(w, s.box) || w[4] == "false" || !number(w[5], letters) || letters < 1) continue; s.box.there = true; if (number(w[6], picture)) s.does = picture == 1 ? Does::CHOOSE : picture == 2 ? Does::BACK : Does::NOTHING;
        else for (auto* p : { &square, &triangle }) if (p->there && std::abs((p->top + p->bottom) / 2 - (s.box.top + s.box.bottom) / 2) < 14 && s.box.left - p->right < 30 && s.box.left > p->left - 10) { s.does = p == &square ? Does::SQUARE : Does::TRIANGLE; s.box.left = std::min(s.box.left, p->left); } s.box.right = std::min(s.box.right, s.box.left + 60 + letters * 14); if (s.does != Does::NOTHING) r.signs.push_back(s); }      // the text's own box is much longer than the text
    return r;
}
inline Hit hit(const Spots& s, float x, float y) {                    // the boxes may lie over each other by some units (light around the text): the one whose middle is nearest
    Hit h; const Sign* sign = nullptr; for (auto& k : s.signs) if (k.box.has(x, y, 6) && (!sign || k.box.left > sign->box.left)) sign = &k; if (sign) { h.sign = sign->does; return h; }
    float best = 1e9f; for (size_t i = 0; i < s.all.size(); i++) { const Spot& p = s.all[i]; if (!p.box.has(x, y)) continue; float d = std::abs(y - (p.box.top + p.box.bottom) / 2) * 4 + std::abs(x - (p.box.left + p.box.right) / 2) / 10; if (d >= best) continue; best = d; h.spot = (int)i;
        h.way = p.turns ? std::abs(x - p.back) < 26 ? -1 : std::abs(x - p.on) < 26 ? 1 : 0 : p.bar && x >= p.bar_left && x <= p.bar_right ? x < (p.bar_left + p.bar_right) / 2 ? -1 : 1 : 0; } return h;
}
}
