// A display or a driver that refuses the window's chain with HDR: the player sees SDR in the same picture, nothing is tried again until the display is another one, and what the display is told follows the player's numbers when they are at rest.
// No real HDR chain is ever made here: what asks for one is refused, or gets the same format as SDR, so no display is switched over.
#include "surfaces.cpp"
#include "recording.h"
#include <cstdarg>
namespace tmx::rt { void log(const char* f, ...) { va_list a; va_start(a, f); printf("  "); char t[600]; vsnprintf(t, sizeof t, f, a); printf("%s\n", t); va_end(a); } [[noreturn]] void stop(const char* f, ...) { va_list a; va_start(a, f); printf("STOPPED: "); vprintf(f, a); printf("\n"); fflush(stdout); TerminateProcess(GetCurrentProcess(), 3); for (;;) {} } }
using namespace tmx::rt::gpu; namespace hdr = tmx::rt::hdr; static u32 failed; static RecordedMemory mem;
#define CHECK(x, ...) do { if (!(x)) { failed++; printf("WRONG (%d): ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
static struct { PFN_vkCreateSwapchainKHR make; PFN_vkGetPhysicalDeviceSurfaceFormatsKHR formats; } real; static int refuse_light, refuse_plain; static u32 light, dull, told; static VkHdrMetadataEXT heard; static bool old_twice; static VkSwapchainKHR handed;
static VkResult VKAPI_CALL makes(VkDevice d, const VkSwapchainCreateInfoKHR* i, const VkAllocationCallbacks* a, VkSwapchainKHR* o) {
    VkSwapchainCreateInfoKHR c = *i; if (c.oldSwapchain && c.oldSwapchain == handed) { old_twice = true; c.oldSwapchain = VK_NULL_HANDLE; }      /* the driver never sees that */ const bool l = c.imageColorSpace != VK_COLOR_SPACE_SRGB_NONLINEAR_KHR; (l ? light : dull)++; c.imageColorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
    if (int& n = l ? refuse_light : refuse_plain; n) { n--; handed = i->oldSwapchain; return VK_ERROR_INITIALIZATION_FAILED; } handed = VK_NULL_HANDLE; return real.make(d, &c, a, o);
}
static VkResult VKAPI_CALL formats(VkPhysicalDevice p, VkSurfaceKHR s, u32* n, VkSurfaceFormatKHR* f) {       // as a card with HDR10, whatever this one says about it: only what it has for SDR, and one more
    u32 k = 0; real.formats(p, s, &k, nullptr); std::vector<VkSurfaceFormatKHR> v(k); real.formats(p, s, &k, v.data()); std::erase_if(v, [](auto& x) { return x.colorSpace != VK_COLOR_SPACE_SRGB_NONLINEAR_KHR; }); bool ten = false; for (auto& x : v) ten |= x.format == VK_FORMAT_A2B10G10R10_UNORM_PACK32; if (ten) v.push_back({ VK_FORMAT_A2B10G10R10_UNORM_PACK32, VK_COLOR_SPACE_HDR10_ST2084_EXT });
    if (!f) { *n = (u32)v.size(); return VK_SUCCESS; } *n = std::min(*n, (u32)v.size()); std::copy_n(v.begin(), *n, f); return VK_SUCCESS;
}
static void VKAPI_CALL tells(VkDevice, u32, const VkSwapchainKHR* c, const VkHdrMetadataEXT* m) { told++; heard = *m; CHECK(*c == chain, "told to another chain"); }
static bool begin() { Settings s; s.window_width = 640; s.window_height = 360; s.check = true; if (!device_start(s)) return false; memory = &mem; real = { vkCreateSwapchainKHR, vkGetPhysicalDeviceSurfaceFormatsKHR }; vkCreateSwapchainKHR = makes; vkGetPhysicalDeviceSurfaceFormatsKHR = formats; vkSetHdrMetadataEXT = tells; return true; }
static bool shown() { const u64 n = statistics.presents; show({ LOCAL, 0x100000, 5120, 1280, 720 }); pictures_out(); /* with vertical sync a thread of its own shows, and it is counted when that one is through */ return statistics.presents == n + 1 && chain && !chain_images.empty(); }
static bool shown(int n) { bool all = true; for (int i = 0; i < n; i++) all &= shown(); return all; }
static void other_display() { { std::lock_guard l(hdr::seen.lock); hdr::seen.now.number++; } hdr::display_changes++; }
static bool plain_format() { return chain_images[0].format == VK_FORMAT_B8G8R8A8_UNORM || chain_images[0].format == VK_FORMAT_R8G8B8A8_UNORM; }
int main() {
    setvbuf(stdout, nullptr, _IONBF, 0); State st{}; st.memory = &mem; if (!begin()) { printf("no device\n"); return 2; } { std::lock_guard l(hdr::seen.lock); hdr::seen.now = { true, true, true, 1000, 400, 0, 200, 1 }; }
    CHECK(shown(3) && !light && !hdr::active && plain_format(), "SDR to begin with");
    // refused once
    hdr::wish.on = true; refuse_light = 1; CHECK(shown(), "refused once: the same picture is there in SDR"); CHECK(light == 1 && !hdr::active && plain_format() && hdr::refused_by(hdr::display()), "it is SDR, and known as refused: %u tries", light); CHECK(shown(10) && light == 1, "not tried again: %u", light);
    chain_old = true; CHECK(shown(2) && light == 1 && !hdr::active, "nor with a new chain, for another size: %u", light); hdr::wish.on = false; CHECK(shown(2), "off"); hdr::wish.on = true; CHECK(shown(2) && light == 1, "nor when it is switched off and on: %u", light);
    // another display takes it
    other_display(); CHECK(shown(3) && light == 2 && hdr::active && !hdr::refused_by(hdr::display()), "another display gets HDR: %u tries", light); if (light < 2) printf("this card has no ten bits for a window\n"); CHECK(told == 1 && heard.maxLuminance == 1000 && heard.maxFrameAverageLightLevel == 200, "and is told about it: %u times, %.0f, %.0f", told, heard.maxLuminance, heard.maxFrameAverageLightLevel);
    // the numbers move, then they rest
    for (int i = 1; i <= 90; i++) { hdr::wish.scene = 200.f + (float)((i + 2) / 3); CHECK(shown(), "moving"); Sleep(20); }      /* a step every third picture, as a slider goes */ CHECK(told == 1, "not told while it moves: %u", told); for (int i = 0; i < 30; i++) { shown(); Sleep(20); } CHECK(told == 2 && heard.maxFrameAverageLightLevel == 230 && heard.maxLuminance == 1000, "told once at rest: %u, %.0f", told, heard.maxFrameAverageLightLevel);
    hdr::wish.peak = 650; for (int i = 0; i < 30; i++) { shown(); Sleep(20); } CHECK(told == 3 && heard.maxLuminance == 650 && heard.maxContentLightLevel == 650, "the brightest light too: %u, %.0f", told, heard.maxLuminance); hdr::wish.peak = 700; shown(); Sleep(60); hdr::wish.peak = 650; for (int i = 0; i < 30; i++) { shown(); Sleep(20); } CHECK(told == 3, "there and back is no news: %u", told); hdr::wish.menus = 300; for (int i = 0; i < 30; i++) { shown(); Sleep(20); } CHECK(told == 3, "the menus' brightness is none of it: %u", told);
    // from HDR to a refusal: always
    refuse_light = 1000; other_display(); light = 0; CHECK(shown(20) && light == 1 && !hdr::active && plain_format(), "refused always: %u tries", light); for (int i = 0; i < 25; i++) { hdr::wish.scene = 300; shown(); Sleep(20); } CHECK(told == 3, "SDR is told nothing: %u", told);
    // SDR fails after it as well: nothing can be shown, but nothing stays black, and HDR is not to blame
    other_display(); light = dull = 0; refuse_light = refuse_plain = 1; CHECK(!shown() && light == 1 && dull == 1 && !hdr::active && !chain, "nothing works for one picture"); CHECK(!hdr::refused_by(hdr::display()), "that was not HDR's fault"); CHECK(shown(5) && light == 2 && hdr::active, "the next picture is there, in HDR: %u tries", light);
    other_display(); light = dull = 0; refuse_light = 1000; refuse_plain = 3; int black = 0; while (black < 10 && !shown()) black++; CHECK(black == 3 && !hdr::active && plain_format() && hdr::refused_by(hdr::display()), "SDR comes as soon as it can: %d pictures without", black); light = 0; CHECK(shown(10) && !light, "and stays: %u tries", light);
    // a start with HDR set where it is refused
    device_stop(); hdr::refused = 0; if (!begin()) { printf("no device\n"); return 2; } light = 0; refuse_light = 1000; CHECK(shown(5) && light == 1 && !hdr::active && plain_format(), "a start with HDR kept: SDR from the first picture on, %u tries", light);
    CHECK(!old_twice, "a chain that was handed over is handed over again"); CHECK(!validation_messages, "%u validation messages", validation_messages); printf("%u validation messages, %u wrong\n", validation_messages, failed); fflush(stdout); TerminateProcess(GetCurrentProcess(), failed != 0);
}
