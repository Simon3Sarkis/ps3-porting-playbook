// The slowest places of the game, kept while somebody plays: slow_places.txt in the player's folder (slow_list.h has the rules). TMX_SLOW_PLACES: 0 off, else the name of another file
#pragma once
#include "rt.h"
#include "slow_list.h"
#include <atomic>
namespace tmx::rt {
inline std::atomic<u64> slow_noted{ 0 };                              // measure.cpp: a death, a loading picture, a picture saved: the next seconds do not count
inline void (*slow_places_end)() = nullptr;                           // core.cpp, finish(): writes what is new, within a third of a second
bool slow_places_on();
void slow_places_picture(const slow::Counters& c);                    // gcm.cpp, once a picture, on the thread that shows it. Writes nothing: a thread of its own does. It asks the game ten times a second
}
