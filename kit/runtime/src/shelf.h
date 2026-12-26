// The shelf: vertices and indices out of graphics memory that stay the same from picture to picture are copied to the card once and then only pointed at. It lies behind the ring of room() in the same buffer,
// so that a draw can take one part from here and another part from the ring. Something on the shelf is good as long as nobody wrote into its pages (surfaces.cpp knows: still()).
// Off unless TMX_SHELF=1: it saves about 0.4 ms of 5 to 9 a picture, and it relies on the game writing vertices before it releases the commands that draw them (released() in gcm.cpp). Without it every draw copies its vertices, as before.
// The mirror (mirror.h) took its place on the Steam Deck: this game's vertices lie mostly in main memory. Only one of the two may be on.
#pragma once
#include "gpu.h"
namespace tmx::rt::gpu {
constexpr u64 kShelf = 96 << 20;
// surfaces.cpp
Room shelf_memory();                                                  // where it lies in the ring's buffer; buffer null: there is none, everything goes over the ring
u64 memory_clock(); bool still(u32 offset, u32 bytes, u64 since);     // LOCAL memory: was it left alone since then? false too when memory cannot tell
void still_forget();                                                  // which places still() was asked about: they are looked at whenever new commands come (memory_doubt), so old ones should go now and then
// shelf.cpp
bool shelf_begin();                                                   // before a draw: is there a shelf, with room for this draw? May send commands
bool shelf_find(Geometry::Ready&);                                    // indices that were read before (Geometry::find)
void shelf_draw(const State&, Geometry&);                             // after geometry(): puts there what can go there. Pieces: `shelf`; indices: `ready`
struct ShelfStats { u64 there, waits, waits_bytes, written, no_room, put, put_bytes, main, main_bytes, indices_there, indices_not, emptied; }; extern ShelfStats shelf_stats;      // pieces of vertices since the start: found on it; kept off it for a while (and bytes); in pages that were just written; without room; put on it; in main memory, so never on it
void shelf_flip();                                                    // a picture is over
void shelf_stop();
}
