// "Download DLSS (59 MB)": brings the files of one maker (upscale_files.h) from the maker's own project on GitHub into the player's folder. Nothing else in this program goes to the internet, and nothing goes there unless the player asks:
// ask() fetches the maker's licence, a text; accept() the rest, after the player has seen it. Any thread; the work is done on one of its own.
#pragma once
#include "upscale_files.h"
namespace tmx::rt::gpu::upscale {
enum class Fetch { NOTHING, ASKING, LICENCE, RUNNING, DONE, STOPPED, FAILED };      // LICENCE: the text is there and waits for the player's word. DONE: all files are there and right; they count from the next start on
struct Fetching { Maker maker = OFF; Fetch state = Fetch::NOTHING; uint64_t done = 0, all = 0; const char* trouble = nullptr; };      // trouble: a word: "net" (no way to the maker), "wrong" (what came is not that file), "disk" (cannot be written)
bool ask(Maker); bool accept(); void stop_fetching();                  // false: something else is on its way, or there is nothing to fetch. stop: nothing half stays behind
Fetching fetching(); std::string licence();                            // the maker's licence as it came, UTF-8
bool fetched(Maker);                                                   // its files came while the program ran: a restart brings them in
enum class Here { NOT, READY, NEW, GOING }; Here here(Maker);          // READY: there since the start. NEW: they came since. GOING: they are taken away at the next start
bool take_away(Maker); bool keep_it(Maker);                            // the player does not want a maker's files any more; or does, before the next start came
}
