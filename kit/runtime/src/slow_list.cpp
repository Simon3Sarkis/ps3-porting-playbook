// See slow_list.h. The rules:
// - A second counts while somebody plays with the window in front, with 60 draws a picture at least (200 if the game cannot say whether somebody plays). After a pause three seconds do not count, after a new level, a death or a loading picture eight.
// - "Usual" is the middle of all seconds of a level, for each limit and size of the picture by itself, on this PC. It is known after 30 seconds.
// - Slow: under 28.5 pictures a second (what the console shows), unless that is usual here; or, where the limit is usually held, 7 of 100 below it; or else a quarter below the usual. Where the limiter held the pictures longer than the limit, nothing is slow.
// - One long picture in a second that is right otherwise is a stutter: a list of its own, and the second is judged without it.
// - Places of a level nearer than 12 m are one, and the slowest second there is kept. 40 places in all, at first at most 12 of one level; 20 long pictures.
// - A game that does not say where the player is: the seconds of one minute are one stretch. Up to 10 of those and 10 long pictures, with the minutes since the program began.
// - Seconds are compared only with those of the same level, limit, size, upscaler and settings of the picture.
#include "slow_list.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
namespace tmx::slow {
namespace {
constexpr double kConsole = 28.5, kNear = 12, kMost = 240;      // kMost: RATE_MOST, more is never shown
constexpr uint64_t kAfterPause = 3000000, kAfterLevel = 8000000, kAfterChange = 2000000, kFrozen = 3000000;
constexpr size_t kPlaces = 40, kOfOne = 12, kLong = 20, kUnplaced = 10, kKept = 400, kGroups = 64; constexpr uint32_t kRemembered = 600;
const char* const kBy[] = { "the game's thread", "the drawing thread", "the card", "the card or the display" };
const char kHead[] = "slow places 2", kUsual[] = "What is usual", kSlow[] = "Slow places", kStutters[] = "Single long pictures";
std::string plain(const std::string& s, size_t most = 48) { std::string o; for (unsigned char c : s) if (o.size() < most) o += c < 32 || c > 126 || c == '|' || c == ';' || c == '/' || c == '\\' ? ' ' : (char)c; while (!o.empty() && o.back() == ' ') o.pop_back(); return o; }
template <class... A> std::string form(const char* f, A... a) { char b[400]; snprintf(b, sizeof b, f, a...); return b; }
bool near_to(const Spot& a, const Spot& b) { return a.level == b.level && (!a.there || !b.there ? a.there == b.there && a.start == b.start && std::fabs(a.minute - b.minute) < 1 : std::hypot((double)a.x - b.x, (double)a.y - b.y, (double)a.z - b.z) < kNear); }
std::string key(const Second& s) { return s.spot.level + form("|%u|%u|%u|%u|%u|%u|", s.limit, s.size.width, s.size.height, s.size.shown_width, s.size.shown_height, s.settings) + s.size.up; }
std::string size_of(const Second& s) { return form("scene %ux%u, shown %ux%u | ", s.size.width, s.size.height, s.size.shown_width, s.size.shown_height) + (s.size.up.empty() ? "no upscaler" : plain(s.size.up)) + form(" | settings %04X", s.settings); }
std::string by_of(const Second& s, Held h) { return std::string("held back by ") + kBy[h] + (h == DRAWING && !s.size.up.empty() ? ", with " + plain(s.size.up) : ""); }
std::string limit_of(uint32_t n) { return n ? form("limit %u", n) : "no limit"; }
}
// ---- which seconds count
void Meter::begin(const Counters& c) { from = c; n = 0; longest = second = wished = 0; of_long = {}; placed = false; long_by = GAME; }
bool Meter::count(const Counters& c) {
    if (!begun) { begun = true; last = c; looked = 0; calm = c.us + kAfterLevel; begin(c); return true; }
    const Counters b = last; last = c; const uint64_t t = c.us - b.us; if (t > kFrozen) { doubt = stalled = false; calm = c.us + kAfterPause; begin(c); return false; }      // it loads, or stood still: no stutter
    if ((double)t > 1.1e6 / (now.limit ? now.limit : kMost) && (c.held - b.held) * 2 > t) wished += t;      // later than the limit, and most of it the limiter
    n++; if (t >= kStall && on && !doubt) stalled = soon = true;
    if (t > longest) { second = longest; longest = t; of_long = { c.game - b.game, c.held - b.held, c.ticks > b.ticks ? (double)(c.card_wait - b.card_wait) / (double)(c.ticks - b.ticks) * (double)t : 0 }; long_by = of_long.game * 2 >= t ? GAME : of_long.wait > .5 * (double)t ? CARD : DRAWING; } else second = std::max(second, t);
    return true;
}
void Meter::take(const Counters& c, Look& l) {
    l.spot.level = plain(l.spot.level); if (l.spot.there && !(std::isfinite(l.spot.x) && std::isfinite(l.spot.y) && std::isfinite(l.spot.z) && std::fabs(l.spot.x) < 1e6 && std::fabs(l.spot.y) < 1e6 && std::fabs(l.spot.z) < 1e6)) l.spot.there = false; if (!std::isfinite(l.spot.look)) l.spot.look = 0;
    const bool plays = l.plays && l.front && !l.film && !l.paused, jumped = known && l.clock >= 0 && clock >= 0 && (l.clock < clock - .01 || l.clock > clock + 5 + (double)(c.us - clock_at) / 5e5), news = known && (l.noted != noted || jumped);
    // A picture that took long, and the game says that nobody plays: games forget it after a fifth of a second without a view. It was a stutter if somebody plays again at once and nothing else has happened
    const bool late = stalled || doubt;
    if (!plays && !news && l.front && !l.film && !l.paused) { if (stalled) doubt = true, doubt_until = c.us + 400000; if (doubt && c.us < doubt_until) { soon = stalled = false; return; } } soon = stalled = doubt = false;
    on = plays; if (!on) calm = std::max(calm, c.us + kAfterPause); if (news || (known && on && l.spot.level != now.spot.level)) calm = std::max(calm, c.us + kAfterLevel);
    if (known && (l.limit != now.limit || l.size != now.size || l.vsync != now.vsync)) calm = std::max(calm, c.us + kAfterChange);
    if (late) moved = c.us; if (l.clock != clock) moved = c.us; const bool stands = l.clock >= 0 && c.us - moved > 400000;      // the game's own time stands: a film, a menu. Not at the first look that sees the same time again: at 5 pictures a second that happens in play
    clock = l.clock; clock_at = c.us; noted = l.noted; if (!on) l.spot.level = now.spot.level; now = l; known = true; if (c.us < calm || stands) { begin(c); return; }
    if (!placed) spot = l.spot, placed = c.us - from.us >= 500000;      // where the player was in the middle of the second
}
bool Meter::done(const Counters& c, Second& o) {
    const double T = (double)(c.us - from.us) / 1000; const uint32_t k = n; const Counters f = from; const double l = (double)longest / 1000, l2 = (double)second / 1000; const Held by = long_by; const Parts p = of_long; const bool wish = (double)wished > 250 * T;
    double card = (double)(c.card_ns - f.card_ns) / 1e6, game = (double)(c.game - f.game) / 1000, held = (double)(c.held - f.held) / 1000, wait = c.ticks > f.ticks ? T * (double)(c.card_wait - f.card_wait) / (double)(c.ticks - f.ticks) : 0; const uint32_t draws = (uint32_t)((c.draws - f.draws) / std::max(1u, k));
    const bool here = placed; begin(c); if (!on || !here || !k) return false;
    if (draws < (now.plays == 2 ? 200u : 60u)) { calm = c.us + kAfterPause; if (now.plays == 2) on = false; return false; }      // with so few draws it is a page or a level that loads, whatever in_play still says (a game, behind a gun, 9 draws)
    const double rest = k > 1 ? (T - l) / (k - 1) : 0, much = std::max(45., 3 * rest); o = {}; o.stutter = l > much && l2 <= much; if (o.stutter && k < 2) return false;
    double all = T; uint32_t m = k; if (o.stutter) all -= l, m--, game -= (double)p.game / 1000, held -= (double)p.held / 1000, wait -= p.wait / 1000;      // the rest of the second by itself
    o.spot = spot; o.rate = m * 1000 / all; o.longest = l; o.game = std::max(0., game) / m; o.wait = std::clamp(wait, 0., all) / m; o.drawing = std::max(0., all - game - held - wait) / m; o.card = now.card_told ? card / k : -1; o.limited = wish; o.draws = draws; o.limit = now.limit; o.size = now.size;
    const double one = all / m, step = now.limit ? 950. / now.limit : 1e9; const bool drawn = o.drawing > .65 * one || o.drawing >= step, held_by_card = o.wait > .3 * one || o.card > .85 * one || o.card >= step;
    o.by = held_by_card && !(now.vsync && (drawn || o.game > .65 * one)) ? now.vsync ? UNCLEAR : CARD : drawn ? DRAWING : GAME; o.long_by = by == CARD && now.vsync ? UNCLEAR : by; return true;
}
// ---- the places
int List::Group::usual() const { uint32_t sum = 0; for (size_t i = 0; i < of.size(); i++) if ((sum += of[i]) * 2 > counted) return (int)i; return 0; }
const List::Group* List::group(const Second& s) const { auto i = groups.find(key(s)); return i == groups.end() ? nullptr : &i->second; }
double List::usual(const Place& p) const { const Group* g = group(p.s); return g && g->known() ? g->usual() : p.usual; }      // 0: not known yet
double List::score(const Place& p) const { const double u = usual(p); return p.s.rate / (u > 0 ? u : p.s.limit ? p.s.limit : 60) * std::min(1., p.s.rate / kConsole); }
bool List::slow(const Place& p) const {
    const double f = p.s.rate, u = usual(p), limit = p.s.limit; if (f < kConsole && (u <= 0 || u >= kConsole || f < .9 * u)) return true;
    if (u <= 0) return false; return limit && u >= .97 * limit ? f < .93 * limit : f < .75 * u;
}
uint32_t List::slow_seconds(const Place& p) const { uint32_t n = p.slow; for (auto& s : p.early) { Place q; q.s = s; n += slow(q); } return n; }
void List::add(const Second& given) {
    Second s = given; if (!s.spot.there) s.spot.start = starts;
    played++;
    if (!s.limited) {                                                 // what the limiter alone made slower than the limit is not usual either
        const std::string k = key(s); if (!groups.count(k) && groups.size() >= kGroups) groups.erase(std::min_element(groups.begin(), groups.end(), [](auto& a, auto& b) { return a.second.seconds < b.second.seconds; }));
        Group& g = groups[k]; if (!g.seconds) g.like = s; g.seconds++; g.counted++; g.of[(size_t)std::clamp(s.rate + .5, 0., 250.)]++;
    }
    if (s.stutter) { auto i = std::find_if(stutters.begin(), stutters.end(), [&](auto& p) { return near_to(p.s.spot, s.spot); }); if (i == stutters.end()) stutters.push_back({ s, 0, 1, 1 }); else { i->seconds++; if (s.longest > i->s.longest) i->s = s; }
        if (stutters.size() > 100) stutters.erase(std::min_element(stutters.begin(), stutters.end(), [](auto& a, auto& b) { return a.s.longest < b.s.longest; })); }
    if (s.limited) return; auto& v = places[s.spot.level]; Place now{ s, 0, 0, 1 }; now.usual = usual(now); const bool early = now.usual <= 0; const uint32_t one = !early && slow(now); if (early) now.early.push_back(s); auto i = v.end(); double best = 1e9;
    for (auto k = v.begin(); k != v.end(); ++k) if (near_to(k->s.spot, s.spot)) if (const double d = s.spot.there ? std::hypot((double)k->s.spot.x - s.spot.x, (double)k->s.spot.y - s.spot.y, (double)k->s.spot.z - s.spot.z) : std::fabs(k->s.spot.minute - s.spot.minute); d < best) best = d, i = k;
    if (i == v.end()) { now.slow = one; v.push_back(now); if (v.size() > kKept) v.erase(std::max_element(v.begin(), v.end(), [&](auto& a, auto& b) { return score(a) < score(b); })); return; }
    i->seconds++; i->slow += one; if (early && i->early.size() < 100) i->early.push_back(s); if (score(now) < score(*i)) { now.seconds = i->seconds; now.slow = i->slow; now.early = std::move(i->early); *i = std::move(now); }
}
std::vector<List::Judged> List::chosen() const {
    std::vector<Judged> all, v; for (auto& [_, l] : places) for (auto& p : l) if (slow(p)) all.push_back({ score(p), &p, usual(p) }); std::stable_sort(all.begin(), all.end(), [](auto& a, auto& b) { return a.score < b.score; });
    std::vector<Judged> later; std::map<std::string, size_t> of; size_t unplaced = 0; for (auto& j : all) { auto near_one = [&](auto& o) { return near_to(o.p->s.spot, j.p->s.spot); }; if (std::any_of(v.begin(), v.end(), near_one) || std::any_of(later.begin(), later.end(), near_one)) continue; if (!j.p->s.spot.there && unplaced++ >= kUnplaced) continue; if (v.size() < kPlaces && of[j.p->s.spot.level]++ < kOfOne) v.push_back(j); else later.push_back(j); }
    for (auto& j : later) if (v.size() < kPlaces) v.push_back(j); std::stable_sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.score < b.score; }); return v;
}
std::vector<const List::Place*> List::long_ones() const { std::vector<const Place*> v; for (auto& p : stutters) v.push_back(&p); std::stable_sort(v.begin(), v.end(), [](auto a, auto b) { return a->s.longest > b->s.longest; }); size_t unplaced = 0; std::erase_if(v, [&](auto* p) { return !p->s.spot.there && unplaced++ >= kUnplaced; }); if (v.size() > kLong) v.resize(kLong); return v; }
size_t List::slow_ones() const { return chosen().size(); }
// ---- the text, and back
static std::string where_of(const Spot& s) { return "level " + (s.level.empty() ? "?" : s.level) + (s.there ? form(" | at %.1f %.1f %.1f | looks %.0f", s.x, s.y, s.z, s.look) : form(" | place not known, minute %.1f of start %u", s.minute, s.start)); }
static std::string rest_of(const Second& s) { return form(" | %u draws | ", s.draws) + size_of(s) + " | " + limit_of(s.limit); }
std::string List::text() const {
    std::string t = "The slowest places of " + plain(title, 80) + " on this PC\nThe game keeps this list by itself while it is played. It stays on this PC and is a part of \"Save a report\"; nothing is sent by itself.\n";
    t += std::string(kHead) + "; version " + plain(version, 40) + "; card " + plain(card, 80) + "\n" + form("played %u s in %u start%s\n", played, starts, starts == 1 ? "" : "s");
    t += "\n" + std::string(kUsual) + " (pictures a second, the middle of all seconds):\n"; for (auto& [_, g] : groups) t += "level " + (g.like.spot.level.empty() ? "?" : g.like.spot.level) + " | " + limit_of(g.like.limit) + " | " + size_of(g.like) + form(" | usual %d | %u s\n", g.usual(), g.seconds);
    const auto v = chosen(); t += "\n" + std::string(kSlow) + ", the slowest first" + (v.empty() ? ": none yet\n" : ":\n"); size_t n = 0;
    for (auto& j : v) { const Second& s = j.p->s; const uint32_t k = std::max(1u, slow_seconds(*j.p)); t += form("%zu. ", ++n) + where_of(s.spot) + form(" | %.1f a second, usual %s | longest %.0f ms | ", s.rate, j.usual > 0 ? form("%.0f", j.usual).c_str() : "?", s.longest) + by_of(s, s.by) + form(" | game %.1f, drawing %.1f, waits for the card %.1f, card ", s.game, s.drawing, s.wait) + (s.card < 0 ? "not measured" : form("%.1f ms", s.card)) + rest_of(s) + form(" | slow in %u of %u s\n", k, std::max(k, j.p->seconds)); }
    const auto w = long_ones(); n = 0; t += "\n" + std::string(kStutters) + " (stutters), the longest first" + (w.empty() ? ": none yet\n" : ":\n"); for (auto* p : w) t += form("%zu. ", ++n) + where_of(p->s.spot) + form(" | %.0f ms | ", p->s.longest) + by_of(p->s, p->s.long_by) + rest_of(p->s) + form(" | %u time%s\n", p->seconds, p->seconds == 1 ? "" : "s"); return t;
}
static std::vector<std::string> cut(const std::string& l) { std::vector<std::string> v; for (size_t a = 0;;) { const size_t b = l.find(" | ", a); v.push_back(l.substr(a, b == l.npos ? b : b - a)); if (b == l.npos) return v; a = b + 3; } }
static bool level_in(const std::string& s, std::string& level) { if (s.rfind("level ", 0)) return false; level = plain(s.substr(6)); if (level == "?") level.clear(); return true; }
static bool limit_in(const std::string& s, uint32_t& n) { n = 0; return s == "no limit" || (sscanf(s.c_str(), "limit %u", &n) == 1 && n && n <= 1000); }
static bool size_in(const std::vector<std::string>& v, size_t i, Second& o) {
    Size& s = o.size; if (sscanf(v[i].c_str(), "scene %ux%u, shown %ux%u", &s.width, &s.height, &s.shown_width, &s.shown_height) != 4 || std::max({ s.width, s.height, s.shown_width, s.shown_height }) > 32768 || sscanf(v[i + 2].c_str(), "settings %x", &o.settings) != 1 || o.settings > 0xFFFF) return false; s.up = v[i + 1] == "no upscaler" ? "" : plain(v[i + 1]); return true;
}
static bool by_in(std::string s, Held& h) { if (const size_t w = s.find(", with "); w != s.npos) s.resize(w); for (uint32_t i = 0; i < 4; i++) if (s == std::string("held back by ") + kBy[i]) { h = (Held)i; return true; } return false; }
static bool where_in(const std::vector<std::string>& v, Spot& s, size_t& at) {
    if (v.size() < 2 || !level_in(v[0].substr(std::min(v[0].size(), v[0].find(". ") + 2)), s.level)) return false; at = 2; if (!v[1].rfind("place not known", 0)) return sscanf(v[1].c_str(), "place not known, minute %lf of start %u", &s.minute, &s.start) == 2 && std::isfinite(s.minute); at = 3;
    return v.size() > 3 && sscanf(v[1].c_str(), "at %f %f %f", &s.x, &s.y, &s.z) == 3 && sscanf(v[2].c_str(), "looks %f", &s.look) == 1 && (s.there = std::isfinite(s.x) && std::isfinite(s.y) && std::isfinite(s.z) && std::isfinite(s.look) && std::fabs(s.x) < 1e6 && std::fabs(s.y) < 1e6 && std::fabs(s.z) < 1e6);
}
bool List::read(const std::string& all) {
    const std::string head = std::string(kHead) + "; version " + plain(version, 40) + "; card " + plain(card, 80); int part = -1; List r; const auto good = [](double x, double most) { return std::isfinite(x) && x >= 0 && x <= most; };
    for (size_t a = 0; a < all.size() && a < 400000;) {               // a line that is damaged is left out, the others count
        const size_t b = std::min(all.find('\n', a), all.size()); std::string l = all.substr(a, b - a); a = b + 1; while (!l.empty() && l.back() == '\r') l.pop_back(); if (l == head) { part = 0; continue; } if (part < 0) continue;
        if (!l.rfind(kUsual, 0)) { part = 1; continue; } if (!l.rfind(kSlow, 0)) { part = 2; continue; } if (!l.rfind(kStutters, 0)) { part = 3; continue; } uint32_t x, y; if (!part) { if (sscanf(l.c_str(), "played %u s in %u", &x, &y) == 2 && x < 1u << 30 && y < 1u << 30) r.played = x, r.starts = y + 1; continue; }
        const auto v = cut(l); Second s; size_t i; int u;
        if (part == 1) { if (v.size() != 7 || !level_in(v[0], s.spot.level) || !limit_in(v[1], s.limit) || !size_in(v, 2, s) || sscanf(v[5].c_str(), "usual %d", &u) != 1 || sscanf(v[6].c_str(), "%u s", &x) != 1 || u < 0 || u > 250 || !x || x > 1u << 30 || r.groups.size() >= kGroups) continue;
            Group& g = r.groups[key(s)]; g.like = s; g.seconds = x; g.counted = std::min(x, kRemembered); std::fill(g.of.begin(), g.of.end(), 0); g.of[(size_t)u] = g.counted; continue; }
        if (!where_in(v, s.spot, i)) continue; Place p;
        if (part == 2) { double f, usual = 0, longest; if (v.size() != i + 10 || v[i].find(" a second, usual ") == std::string::npos || sscanf(v[i].c_str(), "%lf a second, usual %lf", &f, &usual) < 1 || sscanf(v[i + 1].c_str(), "longest %lf", &longest) != 1 || !by_in(v[i + 2], s.by) || (u = sscanf(v[i + 3].c_str(), "game %lf, drawing %lf, waits for the card %lf, card %lf", &s.game, &s.drawing, &s.wait, &s.card)) < 3 || sscanf(v[i + 4].c_str(), "%u draws", &s.draws) != 1 || !size_in(v, i + 5, s) || !limit_in(v[i + 8], s.limit) || sscanf(v[i + 9].c_str(), "slow in %u of %u", &x, &y) != 2) continue;
            if (!good(f, 1000) || f <= 0 || !good(usual, 1000) || !good(longest, 1e5) || !good(s.game, 1e5) || !good(s.drawing, 1e5) || !good(s.wait, 1e5) || (u == 4 && !good(s.card, 1e5))) continue; if (u < 4) s.card = -1; s.rate = f; s.longest = longest; p = { s, usual, x, y }; auto& w = r.places[s.spot.level]; if (w.size() < kKept) w.push_back(p); }
        if (part == 3) { if (v.size() != i + 8 || sscanf(v[i].c_str(), "%lf ms", &s.longest) != 1 || !good(s.longest, 1e5) || !by_in(v[i + 1], s.long_by) || sscanf(v[i + 2].c_str(), "%u draws", &s.draws) != 1 || !size_in(v, i + 3, s) || !limit_in(v[i + 6], s.limit) || sscanf(v[i + 7].c_str(), "%u time", &x) != 1 || r.stutters.size() >= 100) continue; s.stutter = true; r.stutters.push_back({ s, 0, x, x }); }
    }
    if (part < 0) return false; r.title = title; r.version = version; r.card = card; *this = std::move(r); return true;
}
}
