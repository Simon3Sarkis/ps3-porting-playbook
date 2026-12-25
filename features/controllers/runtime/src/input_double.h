// One controller that is seen twice: programs like DS4Windows show the real controller and a pretended Xbox controller beside it that does the same. The pretended one would take a second player's place.
// The worst mistake here is the other one: to take two people for one controller. So, when in doubt, there are two players:
// - only a pretended Xbox controller beside a real one of another kind is looked at;
// - every press AND every release of both has to agree, the pretended one a few thousandths of a second behind, always about as far; the sticks have to stand alike. EDGES of them in a row, over at least SPREAD seconds;
// - what only one of them does counts against them: three times, and these two are never looked at again until one is unplugged;
// - and it is taken back with the first thing that only one of them does.
// No Windows and no game in it: for every port, and for the test.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <vector>
namespace tmx::input {
class Doubles {
public:
    enum Is : uint8_t { NOBODY, REAL, MAYBE_COPY }; struct News { int copy, real; bool one; };       // one: they are one controller; false: no longer
    static constexpr int MOST = 8, EDGES = 14, STRIKES = 3; static constexpr double EARLY = 0.005, LATE = 0.016, SAME_WAY = 0.010, STALL = 0.05, SLOW = 0.012, SPREAD = 0.5, APART = 0.06; static constexpr int FAR = 10000;
    // EARLY, LATE: how much before and after the real one the pretended one may be seen. Its program looks every 1 to 4 ms and we every 4. SAME_WAY: the largest difference between these delays. STALL: a PC that is busy looks late, then what both did
    // comes with two looks behind each other. SLOW: such a gap between two looks, if they usually come faster. FAR, APART: sticks that stand so differently (of 32767) for so many seconds are two sticks
    void plug(int pad, Is is) { if (pad < 0 || pad >= MOST) return; pads[pad] = {}; pads[pad].is = is; for (int o = 0; o < MOST; o++) pair(pad, o) = pair(o, pad) = {}; }
    void edge(int pad, int button, bool down, double t) {             // a button that every controller has went down or up
        if (pad < 0 || pad >= MOST) return; const bool copy = pads[pad].is == MAYBE_COPY; if (!copy && pads[pad].is != REAL) return;
        for (int o = 0; o < MOST; o++) {
            if (pads[o].is != (copy ? REAL : MAYBE_COPY)) continue; Pair& p = copy ? pair(pad, o) : pair(o, pad); if (p.strikes >= STRIKES) continue; auto& theirs = copy ? p.real : p.copy; bool met = false;
            for (size_t i = 0; i < theirs.size() && !met; i++) if (theirs[i].button == button && theirs[i].down == down) { const double d = copy ? t - theirs[i].at : theirs[i].at - t; const bool stalled = looks - theirs[i].look <= 3 && (slow(t) || stalled_at > theirs[i].look); if (!fits(d, stalled)) continue; met = true; theirs.erase(theirs.begin() + (ptrdiff_t)i); agree(p, d, t); }
            if (!met) (copy ? p.copy : p.real).push_back({ button, down, t, looks }); }
    }
    void sticks(int pad, const int16_t (&a)[4]) { if (pad >= 0 && pad < MOST) std::copy(a, a + 4, pads[pad].axis); }
    std::vector<News> look(double t) {                                // after every look at the controllers
        std::vector<News> news; looks++; const double gap = t - looked; if (slow(t)) stalled_at = looks; usual += (std::min(gap, 0.02) - usual) * 0.05; looked = t; for (int c = 0; c < MOST; c++) if (pads[c].is == MAYBE_COPY) for (int r = 0; r < MOST; r++) if (pads[r].is == REAL) {
            Pair& p = pair(c, r); if (p.strikes >= STRIKES) continue; bool differ = false; auto late = [&](std::vector<Edge>& v, double most) { for (size_t i = 0; i < v.size();) { const bool due = t - v[i].at > most && looks - v[i].look > 1; if (due && stalled_at - v[i].look + 1 <= 4) { v.erase(v.begin() + (ptrdiff_t)i); if (!p.one) p.run = 0; continue; } differ |= due; i++; } }; late(p.real, LATE); late(p.copy, EARLY);      // nobody looked for a while: a short press may have been seen from one only. That says nothing either way
            bool far = false; for (int i = 0; i < 4; i++) far |= std::abs((int)pads[c].axis[i] - pads[r].axis[i]) > FAR; if (!far) p.apart = -1; else if (p.apart < 0) p.apart = t; else if (t - p.apart > APART) { differ = true; p.apart = t; }
            if (differ) { if (p.one) news.push_back({ c, r, false }); p.one = false; p.strikes++; p.run = 0; p.real.clear(); p.copy.clear(); }
            else if (!p.one && p.run >= EDGES && t - p.since >= SPREAD) { bool taken = false; for (int o = 0; o < MOST; o++) taken |= (o != r && pair(c, o).one); if (!taken) { p.one = true; p.strikes = 0; news.push_back({ c, r, true }); } } }
        return news;
    }
    void not_now(int copy, int real) { pair(copy, real) = {}; }      // both have a player in the game: begin again
private:
    struct Edge { int button; bool down; double at; uint32_t look; }; struct Pair { std::vector<Edge> real, copy; int run = 0, strikes = 0; double since = 0, low = 0, high = 0, apart = -1; bool one = false; }; struct Pad { Is is = NOBODY; int16_t axis[4]{}; };
    bool slow(double t) const { return t - looked > SLOW && t - looked > 2 * usual; }
    static bool fits(double d, bool stalled) { return d >= -EARLY && (d <= LATE || (stalled && d <= STALL)); }
    static void agree(Pair& p, double d, double t) { const bool plain = d <= LATE; if (!p.run) { p.since = t; p.low = 1; p.high = -1; } if (plain) { const double low = std::min(p.low, d), high = std::max(p.high, d); if (high - low > SAME_WAY) { if (!p.one) { p.run = 1; p.since = t; p.low = p.high = d; return; } } else p.low = low, p.high = high; } p.run++; }
    Pair& pair(int copy, int real) { return pairs[copy][real]; }
    Pair pairs[MOST][MOST]; Pad pads[MOST]; uint32_t looks = 8, stalled_at = 0; double looked = 0, usual = 0.004;
};
}
