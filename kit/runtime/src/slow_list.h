// The slowest places of a game: what counts, what is slow, which places are one, and the text. Nothing of the game, the card or the PC is asked here, so tests/slow/slow_test.py can try it alone. slow_places.cpp asks and writes
#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>
namespace tmx::slow {
enum Held : uint32_t { GAME, DRAWING, CARD, UNCLEAR };      // UNCLEAR: the card or the display, with vertical sync nobody can tell them apart here
                        // what a picture waited for
struct Spot { std::string level; bool there = false; float x = 0, y = 0, z = 0, look = 0; double minute = 0; uint32_t start = 0; };      // metres, degrees; there: the four numbers are known. Else minutes since the program began, and which start it was
struct Size { uint32_t width = 0, height = 0, shown_width = 0, shown_height = 0; std::string up; bool operator==(const Size&) const = default; };      // the scene, the picture made of it, and by which upscaler and step: empty is none
struct Look {                                                         // asked about ten times a second, and a flag that changed says from when on it counts again
    int plays = 0;                                                    // 0 no, 1 yes, 2 the game cannot tell: then only pictures with many draws count
    bool front = true, film = false, paused = false, vsync = false, card_told = true; double clock = -1; uint64_t noted = 0; uint32_t limit = 0; Size size; Spot spot;      // card_told: the card's time is measured. clock: the game's own, -1 it has none; noted: changes with every "loading", "died", "picture taken"
};
struct Counters { uint64_t us = 0, held = 0, game = 0, ticks = 0, card_wait = 0, card_ns = 0, draws = 0; };      // sums since the start. held: microseconds in the limiter or for the display; game: for the game's commands and labels; card_wait: ticks of the processor's clock that the drawing thread waited for the card
struct Second {
    Spot spot; double rate = 0;                                       // pictures a second, without the one long picture if there was one
    double longest = 0, game = 0, drawing = 0, wait = 0, card = -1;    // ms: the longest picture; of one picture on average: waiting for the game, the drawing thread without its waits, its waits for the card, work of the card (-1: not measured)
    bool limited = false, stutter = false; Held by = GAME, long_by = GAME; uint32_t draws = 0, limit = 0, settings = 0; Size size;      // settings: a number that is another one when the player has changed the picture's settings. limited: the limiter held pictures longer than the limit asks for (a wish for fewer pictures), so it says nothing
};
class Meter {                                                         // on the thread that shows the pictures
public:
    template <class Ask> bool picture(const Counters& c, Ask ask, Second& out) {      // true: a second in play is over, here it is
        if (!count(c)) return false; if (soon || c.us - looked >= (doubt ? 15000u : 100000u)) { looked = c.us; Look l; ask(l); take(c, l); } return !doubt && c.us - from.us - (longest >= kStall ? longest : 0) >= 1000000 && done(c, out);
    }
    bool playing() const { return on; }
private:
    bool count(const Counters&); void take(const Counters&, Look&); void begin(const Counters&); bool done(const Counters&, Second&);
    static constexpr uint64_t kStall = 150000;                         // from here on a game may forget that somebody plays, because no view was made for so long
    struct Parts { uint64_t game = 0, held = 0; double wait = 0; };    // of the longest picture, microseconds
    Counters from, last; Parts of_long; uint64_t doubt_until = 0; bool soon = false, stalled = false, doubt = false; uint64_t looked = 0, calm = 0, longest = 0, second = 0, wished = 0, noted = 0, clock_at = 0, moved = 0; uint32_t n = 0; double clock = -1; bool on = false, begun = false, known = false, placed = false; Held long_by = GAME; Look now; Spot spot;
};
class List {                                                          // on a thread of its own
public:
    std::string title, version, card;                                 // whose it is: another version of the port or another card begins anew
    void add(const Second&);
    bool read(const std::string& text);                               // false: of another version or card, or no such file: nothing was taken
    std::string text() const;
    size_t slow_ones() const;                                         // how many places the text names
private:
    struct Group { Second like; uint32_t seconds = 0, counted = 0; std::vector<uint32_t> of = std::vector<uint32_t>(251); int usual() const; bool known() const { return seconds >= 30; } };
    struct Place { Second s; double usual = 0; uint32_t slow = 0, seconds = 0; std::vector<Second> early; };      // early: seconds from before it was known what is usual
    struct Judged { double score; const Place* p; double usual; };
    const Group* group(const Second&) const; double usual(const Place&) const; double score(const Place&) const; bool slow(const Place&) const; uint32_t slow_seconds(const Place&) const; std::vector<Judged> chosen() const; std::vector<const Place*> long_ones() const;
    std::map<std::string, Group> groups; std::map<std::string, std::vector<Place>> places; std::vector<Place> stutters; uint32_t played = 0, starts = 1;
};
}
