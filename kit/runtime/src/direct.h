// The console's memory as the graphics card sees it: pieces of the host's memory that the card reads and writes itself (VK_EXT_external_memory_host), so that no processor copies pictures.
// Where the driver cannot do that, `direct` gives nothing and everything goes over buffers as before. Only with TMX_DIRECT=1: a card was lost in a run with it, and nobody knows yet why.
#pragma once
#include "gpu.h"
#include <atomic>
namespace tmx::rt { extern std::atomic<unsigned> memory_given_back; }         // counts how often a piece of the game's memory went back to Windows (core.cpp): the next owner of the same addresses has other pages
namespace tmx::rt::gpu {
struct Direct { VkBuffer buffer; u64 at; };                           // buffer: null = not possible here
bool direct_wanted();                                                 // before the device is made: should the extension be on, when it is there?
void direct_start(bool there); void direct_stop();                    // with the device; stop: when the card is idle
Direct direct(Memory&, Space, u32 offset, u32 bytes);                 // this piece as (part of) a buffer
void direct_check();                                                  // between draws: has the game given memory back since? Then all pieces are imported anew
void direct_failed(const char* why);                                  // nothing any more until the next start; says so in the log
}
