// What the log says about a lost graphics card (lost.h), without a card: the right commands are named, the finished ones are not, and memory that went back lately is
#include "lost.h"
#include <cstdarg>
#include <cstdio>
#include <string>
static std::string said; namespace tmx::rt { void log(const char* f, ...) { char t[900]; va_list a; va_start(a, f); vsnprintf(t, sizeof t, f, a); va_end(a); said += std::string(t) + "\n"; } }
static int cases, failed; static void need(const char* what, bool ok) { cases++; if (!ok) { failed++; printf("  %s: wrong\n%s", what, said.c_str()); } } static bool has(const char* t) { return said.find(t) != said.npos; }
static int called; static void VKAPI_PTR draw(VkCommandBuffer, uint32_t, uint32_t, uint32_t, uint32_t) { called++; } static void VKAPI_PTR dispatch(VkCommandBuffer, uint32_t, uint32_t, uint32_t) { called++; }
static PFN_vkCmdDraw draw_ = draw; static PFN_vkCmdDispatch dispatch_ = dispatch;
namespace lost = tmx::rt::lost;
int main() {
    auto one = [] { lost::step(nullptr, "vkCmdDraw", "a.cpp", 11); draw_(nullptr, 3, 1, 0, 0); }; auto other = [] { lost::step(nullptr, "vkCmdDispatch", "b.cpp", 22); dispatch_(nullptr, 1, 1, 1); };
    lost::number = 5; one(); one(); lost::number = 6; other(); lost::number = 7; one(); one(); one();
    lost::tell(nullptr, nullptr, 5, false); need("two submissions are open", has("finished submission 5, 7 is being recorded; 4 commands since then")); need("the open ones by kind", has("submission 6: 1 x vkCmdDispatch, b.cpp:22") && has("submission 7: 3 x vkCmdDraw, a.cpp:11") && !has("submission 5: 2 x")); need("no memory", has("gave no memory back in the last 6 s (0 times")); need("where the card was", has("at work on submissions 6 to 6; 7 never reached it") && !has("the timeline says"));
    said.clear(); lost::given_back(0x40000000, 0x100000); lost::tell(nullptr, nullptr, 7, false); need("nothing is open", has("; 0 commands since then")); need("memory that went back", has("gave back 40000000, 100000 bytes")); need("the last commands are told all the same", has("vkCmdDispatch, b.cpp:22,"));
    said.clear(); lost::tell(nullptr, nullptr, 6, false, ~0ull); need("everything sent had ended", has("everything that was sent had ended; submission 7 never reached the card")); need("the number of a loss", has("the timeline says FFFFFFFFFFFFFFFF"));
    said.clear(); for (int i = 0; i < 20000; i++) { lost::number = 8 + i / 1000; one(); } lost::tell(nullptr, nullptr, 3, false); need("more commands than there is room for", has("8192 commands since then")); need("each command is still called", called == 20006);
    // what the driver says: nothing at first, then an address; and whether it can have been a hang of ours
    static int asked, silent; lost::fault = [](VkDevice, VkDeviceFaultCountsEXT* c, VkDeviceFaultInfoEXT* f) -> VkResult { asked++; if (asked <= silent) return VK_ERROR_UNKNOWN; if (!f) { c->addressInfoCount = 1; c->vendorInfoCount = 0; return VK_SUCCESS; } strcpy(f->description, "a page that is not there"); f->pAddressInfos[0] = { VK_DEVICE_FAULT_ADDRESS_TYPE_READ_INVALID_EXT, 0xABC000, 0x1000 }; return VK_SUCCESS; };
    auto again = [&](int quiet, unsigned long long ago) { static unsigned long long n = 40; said.clear(); asked = 0; silent = quiet; lost::number = n; lost::tick = GetTickCount64() - ago; one(); lost::number = n + 1; lost::tell(nullptr, nullptr, n - 1, true, ~0ull); n += 2; };
    again(3, 20); need("the driver is asked again until it answers", asked == 5 && has("a page that is not there") && has("address ABC000 (to within 1000), kind 1")); need("too short for a hang", has("the oldest of them was begun 0.0") && has("too short for a hang of ours")); again(0, 2500); need("long enough for one", has("begun 2.5") && !has("too short")); again(99, 20); need("a driver that never answers", asked == 11 && has("the driver says nothing (-13, asked 11 times"));
    // the marks of the card: only the commands between the last finished and the first unfinished one are named, a draw with what it was
    static unsigned long long from, to; lost::marks = [](VkQueue, uint32_t* n, VkCheckpointData2NV* d) { *n = 2; if (!d) return; d[0].stage = VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT; d[0].pCheckpointMarker = (void*)(uintptr_t)to; d[1].stage = VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT; d[1].pCheckpointMarker = (void*)(uintptr_t)from; };
    said.clear(); lost::number = 90; one(); from = lost::count; lost::about[0] = 0xABC; lost::about[1] = 0xDEF; lost::about[2] = 0x1230000004560000ull; lost::about[3] = 1ull << 31 | 36ull << 32 | 1 | 16 | 1ull << 9 | 1ull << 13; one(); other(); to = lost::count; lost::about[0] = 0x777; lost::about[3] = 1ull << 31; one(); lost::number = 91; asked = 0; silent = 0; lost::tell(nullptr, nullptr, 89, true, ~0ull);
    need("the draw between the marks", has("programs 0000000000000ABC 0000000000000DEF, colour 12300000 depth 04560000, 36 corners, colours written 1, depth written 1, asks for visible pixels 0") && has("targets bound 11")); need("another command between the marks", has("vkCmdDispatch, b.cpp:22, submission 90")); need("a draw after them is not named", !has("0000000000000777")); need("what was told belongs to one draw only", lost::about[3] == 0);
    printf("%d cases, %d wrong\n", cases, failed); return failed;
}
