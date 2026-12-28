// How surfaces.cpp behaves when the card is lost, without a card: every function of Vulkan that is called here is a fake, all others are null.
// The driver tells a loss in three ways: an error of the call, a timeline with the highest number there is (as a success), a wait that ends well for that reason. Each case in a process of its own, because a loss is told once:
//   gone_test CASE        1 to 8; 9: the end of the program, where the emptied device is left alone (a driver crashed while it destroyed it)
#include "surfaces.cpp"
#include <cstdarg>
#include <string>
using namespace tmx::rt::gpu; static std::string said, stopped; struct Stopped {};
namespace tmx::rt { void log(const char* f, ...) { char t[900]; va_list a; va_start(a, f); vsnprintf(t, sizeof t, f, a); va_end(a); said += std::string(t) + "\n"; } [[noreturn]] void stop(const char* f, ...) { char t[900]; va_list a; va_start(a, f); vsnprintf(t, sizeof t, f, a); va_end(a); stopped = t; throw Stopped{}; } }
static int wrong; static void need(const char* what, bool ok) { if (!ok) { wrong++; printf("WRONG: %s\n", what); } } static bool has(const char* t) { return said.find(t) != said.npos; }
static uint64_t card; static u32 freed, emptied, sent; static VkResult get = VK_SUCCESS, waited = VK_SUCCESS, taken_ = VK_SUCCESS; static uint64_t after_send, after_wait;      // card: what the timeline says; after_...: from that call on, 0: no change
static VkResult VKAPI_PTR f_value(VkDevice, VkSemaphore, uint64_t* v) { if (get == VK_SUCCESS) *v = card; return get; }
static VkResult VKAPI_PTR f_wait(VkDevice, const VkSemaphoreWaitInfo* w, uint64_t) { if (after_wait) card = after_wait; else if (waited == VK_SUCCESS && card < *w->pValues) card = *w->pValues; return waited; }
static VkResult VKAPI_PTR f_send(VkQueue, uint32_t, const VkSubmitInfo2*, VkFence) { if (after_send) card = after_send; sent += taken_ == VK_SUCCESS; return taken_; }
static VkResult VKAPI_PTR f_end(VkCommandBuffer) { return VK_SUCCESS; } static VkResult VKAPI_PTR f_begin(VkCommandBuffer, const VkCommandBufferBeginInfo*) { return VK_SUCCESS; } static VkResult VKAPI_PTR f_empty(VkDevice, VkCommandPool, VkCommandPoolResetFlags) { emptied++; return VK_SUCCESS; }
static void VKAPI_PTR f_free(VkDevice, VkBuffer, const VkAllocationCallbacks*) { freed++; } static void VKAPI_PTR f_dispatch(VkCommandBuffer, uint32_t, uint32_t, uint32_t) {}
static void work() { vkCmdDispatch(cb(), 1, 1, 1); Dead d{}; d.buffer = (VkBuffer)(uintptr_t)(next + 100); later(d); }      // a command and something that may go when it is done
static u32 idled, unpooled, destroyed; static bool in_order = true; static void VKAPI_PTR f_destroy(VkDevice, const VkAllocationCallbacks*) { destroyed++; } static VkResult VKAPI_PTR f_idle(VkDevice) { idled++; return VK_SUCCESS; } static void VKAPI_PTR f_unpool(VkDevice, VkCommandPool, const VkAllocationCallbacks*) { unpooled++; in_order &= idled && !destroyed; } static u64 VKAPI_PTR f_nothing() { return 0; }
template <class F> static bool stops(F f) { try { f(); } catch (Stopped&) { return true; } return false; }
int main(int n, char** a) {
    vkGetSemaphoreCounterValue = f_value; vkWaitSemaphores = f_wait; vkQueueSubmit2 = f_send; vkEndCommandBuffer = f_end; vkBeginCommandBuffer = f_begin; vkResetCommandPool = f_empty; vkDestroyBuffer = f_free; vkCmdDispatch = f_dispatch; vkGetPhysicalDeviceMemoryProperties2 = [](VkPhysicalDevice, VkPhysicalDeviceMemoryProperties2* q) { q->memoryProperties = {}; };
    device.device = (VkDevice)1; device.queue = (VkQueue)1; timeline = (VkSemaphore)1; for (Slot& s : slots) s = { (VkCommandPool)1, (VkCommandBuffer)1, 0 }; open_slot(); int which = n > 1 ? atoi(a[1]) : 0; constexpr uint64_t kGone = ~0ull;
    for (int i = 0; i < 4; i++) { work(); submit(); } card = 2; need("two of four have ended", last_done() == 2 && !freed); bury(); need("what they used is freed, the rest is not", freed == 2 && dead.size() == 2);
    work(); auto nothing_freed = [&] { need("nothing is freed because of the loss", freed == 2); need("the last one that really ended", done == 2 && has("the card has finished submission 2,")); }; auto lost_word = [&] { need("why it stopped", stopped == "Vulkan: the work on the graphics card failed (-4)"); need("the number that was never sent", has("the timeline says FFFFFFFFFFFFFFFF")); };
    switch (which) {
    case 1: need("no loss: goes on", !stops([] { submit(); card = 5; last_done(); bury(); wait_done(5); }) && freed == 5 && said.empty()); break;      // 5 is the last one sent
    case 2: card = kGone; need("a question to the timeline", stops([] { last_done(); }));  nothing_freed(); lost_word(); need("where the card was", has("at work on submissions 3 to 4; 5 never reached it") && has("submission 3: 1 x vkCmdDispatch") && has("submission 4: 1 x vkCmdDispatch") && !has("submission 2: 1 x")); break;
    case 3: after_send = kGone; need("found right after sending", stops([] { submit(); })); need("it was sent", sent == 5); nothing_freed(); lost_word(); need("where the card was", has("at work on submissions 3 to 5; 6 never reached it")); break;
    case 4: after_wait = kGone; need("a wait that ends well", stops([] { wait_done(4); })); nothing_freed(); lost_word(); break;
    case 5: taken_ = VK_ERROR_DEVICE_LOST; after_send = kGone; need("sending fails", stops([] { submit(); })); nothing_freed(); need("why it stopped", stopped == "Vulkan: sending commands failed (-4)"); need("the refused one never reached the card", has("at work on submissions 3 to 4; 5 never reached it")); break;
    case 6: card = 5; need("one more than was sent", stops([] { last_done(); })); nothing_freed(); break;      // 5 is only being recorded
    case 7: waited = VK_TIMEOUT; card = 3; need("no answer", stops([] { wait_done(4); })); need("a wait that takes too long is no loss", stopped == "the graphics chip did not finish its work in 10 s" && has("the card has finished submission 3,") && has("at work on submissions 4 to 4; 5 never reached it") && !has("the timeline says")); break;
    case 8: {                                                         // all sixteen lists of commands are in use, the next one has to be waited for and will never be done: it must not be emptied
        while (next < 17) { submit(); work(); } u32 before = emptied; after_wait = kGone; need("a list of commands comes round", stops([] { for (int i = 0; i < 3; i++) { submit(); work(); } })); nothing_freed(); lost_word(); need("it is not emptied while the card may still read it", emptied - before <= 2); break; }
    case 9: {
#define X(n) if (!n) n = (PFN_##n)f_nothing;
        TMX_VK_DEVICE(X)
#undef X
        vkDestroyDevice = f_destroy; vkDeviceWaitIdle = f_idle; vkDestroyCommandPool = f_unpool; const u32 pools_ = (u32)std::size(slots); device_stop(true); need("the end: the card is idle first, then everything is given back", idled && in_order && unpooled == pools_ && freed == 5 && dead.empty()); need("the end: the device is left to Windows", !destroyed);
        idled = unpooled = 0; slots[0].pool = (VkCommandPool)1; device_stop(); need("a stop with a new start behind it: the device goes too", idled && in_order && unpooled == pools_ && destroyed == 1 && !device.device); break; }
    default: need("a case from 1 to 9", false);
    }
    printf("case %d: %s\n", which, wrong ? "wrong" : "right"); if (wrong) printf("%s\n%s", stopped.c_str(), said.c_str()); fflush(stdout); TerminateProcess(GetCurrentProcess(), wrong); return wrong;
}
