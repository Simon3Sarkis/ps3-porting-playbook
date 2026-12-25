// The mirror: parts of the console's memory out of which vertices are drawn lie on the card once more, with everything in its place, and draws point there instead of copying their vertices into the ring every time. In a big fight that
// is 35 MB a picture, nearly all of it the same as in the picture before. Every page of 4 KB is there or not; it is no longer there as soon as anybody wrote into it (memory can tell: Memory::written), and it is copied again only when the card is done
// with the old one. What is written again and again stays out for longer and longer and goes over the ring as before.
// It relies on the game writing vertices before it releases the commands that draw them (released() in gcm.cpp); the console's chip, which reads them later than we do, relies on that too.
// It takes the place of the shelf (shelf.h) behind the ring. On in the version for the Steam Deck, off on Windows, where asking for written memory slows the game's threads; TMX_MIRROR=1 or 0 says otherwise.
#pragma once
#include "gpu.h"
namespace tmx::rt::gpu {
bool mirror_wanted();
void mirror_draw(const State&, Geometry&);                            // after geometry(): sets `shelf` of the pieces that are there now. Not for draws so large that they may get a buffer of their own instead of a part of the ring
void mirror_flip(); void mirror_stop();                               // a picture is over; the ring's buffer goes away
void mirror_written(Space, u64 from, u64 to);                         // surfaces.cpp tells what was written
void mirror_moved();                                                  // any thread: main memory was mapped anew, so other things lie at the same offsets
struct MirrorStats { u64 found, copied, left, places, checked, wrong; }; extern MirrorStats mirror_stats;      // pieces that were there, pages copied, pieces left to the ring, places (1 MB) in use, pieces compared with memory (TMX_MIRROR_CHECK) and those with other bytes
// surfaces.cpp
void mirror_look();                                                   // before a draw: takes note of what was written, if new commands came into sight
bool mirror_watch(Space, u32 offset, u32 bytes);                      // from now on writing into these pages is noticed. false: memory cannot tell
bool mirror_interest(Space, u32 block); bool mirror_has(Space, u32 page);      // for surfaces.cpp: does a page of these 64 KB lie in the mirror? does this page of 4 KB?
void mirror_list_old();                                               // the answers of mirror_interest have changed
}
