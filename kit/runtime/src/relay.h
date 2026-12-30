// The relay: a second thread that talks to the graphics driver. The reader of the console's commands calls Vulkan's functions as ever (the pointers of vk.h); those that write into a command buffer or send one only leave a packet in a queue here,
// and the thread "recorder" makes the real calls in the same order. So the reader has a third less to do; both together do a little more than one alone.
// Waiting for a submission that the recorder has not sent yet is right: Vulkan's timelines allow it. What has to know the queue's state (showing a picture, waiting for the card to be idle) lets the recorder finish first.
// TMX_RELAY=1 or 0; without it by the number of the processor's cores.
#pragma once
#include <atomic>
#include "vk.h"
namespace tmx::rt::gpu {
bool relay_running();
void relay_apart(VkQueue);                                             // a second queue that only shows pictures, by a thread of its own: its calls need not wait for those of the first. null: none
void relay_start(VkDevice);                                           // after vk_load_device: changes the pointers, if wanted
extern void (*recorder_begins)();                                      // called by the new thread
void relay_do(void (*what)(void* data), const void* data, unsigned bytes);      // done by the recorder in its turn, or at once without one: for what records with functions of its own. Only the driver's own functions may be used there
PFN_vkCmdBlitImage relay_blit();                                        // the driver's own, for relay_do
// Vertices out of the game's memory, copied by the recorder in its turn (rsx.cpp). Whoever tells the game that the chip is done with something waits first (gcm.cpp: before each label, and the reader's place is only shown when none is open), because then the game writes there again
void relay_copy(void* to, const void* from, size_t bytes);             // at once without a recorder
bool relay_copies();                                                  // are any of them open?
void relay_copied();                                                  // waits until none is
void relay_halt();                                                    // after a lost card: the recorder makes no more calls, and this comes back when it is outside of the driver (or after half a second)
extern VkResult (*show_by)(PFN_vkQueuePresentKHR real, VkQueue, const VkPresentInfoKHR*);      // tests (show_watch.h): every call that shows a picture goes through it; null: at once
bool relay_present(VkQueue, VkSwapchainKHR, VkSemaphore ready, unsigned image);   // TMX_RELAY_SHOW=1: the recorder shows the picture too, in its turn. false: it does not, show it yourself. Until relay_presented has been asked nobody else may touch the chain
bool relay_presented(VkResult& r);                                    // waits until the last one is shown; false: none was given
void relay_stop();                                                    // before vkDestroyDevice: the recorder finishes and ends, the pointers are the driver's again
struct RelayStats { unsigned long long packets, bytes, sleeps, full, drains, copies, copied_bytes, copy_waits; }; extern RelayStats relay_stats;
}
