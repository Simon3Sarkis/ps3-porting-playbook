// The relay: a second thread that talks to the graphics driver. The reader of the console's commands calls Vulkan's functions as ever (the pointers of vk.h); those that write into a command buffer or send one only leave a packet in a queue here,
// and the thread "recorder" makes the real calls in the same order. So the reader has a third less to do; both together do a little more than one alone.
// Waiting for a submission that the recorder has not sent yet is right: Vulkan's timelines allow it. What has to know the queue's state (showing a picture, waiting for the card to be idle) lets the recorder finish first.
// TMX_RELAY=1 or 0; without it by the number of the processor's cores.
#pragma once
#include "vk.h"
namespace tmx::rt::gpu {
void relay_start(VkDevice);                                           // after vk_load_device: changes the pointers, if wanted
extern void (*recorder_begins)();                                      // called by the new thread
void relay_do(void (*what)(void* data), const void* data, unsigned bytes);      // done by the recorder in its turn, or at once without one: for what records with functions of its own. Only the driver's own functions may be used there
PFN_vkCmdBlitImage relay_blit();                                        // the driver's own, for relay_do
void relay_halt();                                                    // after a lost card: the recorder makes no more calls, and this comes back when it is outside of the driver (or after half a second)
bool relay_present(VkQueue, VkSwapchainKHR, VkSemaphore ready, unsigned image);   // TMX_RELAY_SHOW=1: the recorder shows the picture too, in its turn. false: it does not, show it yourself. Until relay_presented has been asked nobody else may touch the chain
bool relay_presented(VkResult& r);                                    // waits until the last one is shown; false: none was given
void relay_stop();                                                    // before vkDestroyDevice: the recorder finishes and ends, the pointers are the driver's again
struct RelayStats { unsigned long long packets, bytes, sleeps, full, drains; }; extern RelayStats relay_stats;
}
