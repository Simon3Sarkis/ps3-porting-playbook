// What the log says when the graphics card is lost (VK_ERROR_DEVICE_LOST, or no answer for 10 s): the last commands and which of them the card had not finished, memory that the game gave back shortly before, and what the driver knows
// (VK_EXT_device_fault). Costs a few nanoseconds a command. TMX_MARKS=1 also puts a mark behind every command (VK_NV_device_diagnostic_checkpoints): then the driver names the very command where the card stood. It goes through the recorder like the commands themselves (relay.cpp). For the hunt only, it costs time.
// TMX_TEST_MARKS=1 is the same; slot.py sets it for every run that does not measure alone, so that a loss in any test run names its command.
#pragma once
#include "vk.h"
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <vector>
namespace tmx::rt { void log(const char* format, ...); }
namespace tmx::rt::lost {
struct Step { const char *what, *file; unsigned line; unsigned long long time, number, about[4]; }; struct Given { unsigned at, size; unsigned long long time; };
inline constexpr unsigned kSteps = 8192, kGiven = 64; inline Step steps[kSteps]; inline unsigned long long count, number = 1, tick;          // the renderer's thread only. number: of the submission that is being recorded; tick: the time when that began
inline unsigned long long about[4];      // of a draw that follows (rsx.cpp): vertex program, fragment program, places of the first colour and of the depth, and bits: see say()
inline Given given[kGiven]; inline std::atomic<unsigned> given_count{ 0 };                                                              // any thread
inline PFN_vkCmdSetCheckpointNV mark; inline PFN_vkGetQueueCheckpointData2NV marks; inline PFN_vkGetDeviceFaultInfoEXT fault;
inline void step(VkCommandBuffer b, const char* what, const char* file, unsigned line) { steps[count % kSteps] = { what, file, line, tick, number, { about[0], about[1], about[2], about[3] } }; about[0] = about[1] = about[2] = about[3] = 0; if (mark) mark(b, (const void*)(uintptr_t)(count + 1)); count++; }
inline void given_back(unsigned at, unsigned size) { given[given_count++ % kGiven] = { at, size, GetTickCount64() }; }
inline void say(const Step& s, unsigned long long now) { log("graphics: lost:     %s, %s:%u, %.3f s ago, submission %llu", s.what, s.file, s.line, (double)(now - s.time) / 1000, s.number); }
inline void say_about(const Step& s, unsigned long long k) {          // one of the commands between the last finished and the first unfinished mark
    const unsigned long long x = s.about[3]; if (!x) { log("graphics: lost:     %llu %s, %s:%u, submission %llu", k, s.what, s.file, s.line, s.number); return; }
    log("graphics: lost:     %llu draw, submission %llu: programs %016llX %016llX, colour %08X depth %08X, %u corners, colours written %X, depth written %u, asks for visible pixels %u, on a condition %u, pipeline exact %u, new pipeline bound %u, targets bound %X", k, s.number, s.about[0], s.about[1], (unsigned)(s.about[2] >> 32), (unsigned)s.about[2], (unsigned)(x >> 32), (unsigned)(x & 0xF), (unsigned)(x >> 4 & 1), (unsigned)(x >> 5 & 1), (unsigned)(x >> 6 & 1), (unsigned)(x >> 7 & 1), (unsigned)(x >> 8 & 1), (unsigned)(x >> 9 & 0x1F));
}
// really: the device is lost (only then the driver may be asked). done: the last submission that the card is known to have finished. says: the timeline's number, far beyond everything sent when the device is lost
inline void tell(VkDevice device, VkQueue queue, unsigned long long done, bool really, unsigned long long says = 0) {
    unsigned long long now = GetTickCount64(), first = count > kSteps ? count - kSteps : 0, open = count; while (open > first && steps[(open - 1) % kSteps].number > done) open--;
    log("graphics: lost: the card has finished submission %llu, %llu is being recorded; %llu commands since then", done, number, count - open);
    if (done + 1 >= number) log("graphics: lost:   everything that was sent had ended; submission %llu never reached the card", number); else log("graphics: lost:   the card was at work on submissions %llu to %llu; %llu never reached it", done + 1, number - 1, number);
    if (open < count) if (const unsigned long long age = now - steps[open % kSteps].time; true) log("graphics: lost:   the oldest of them was begun %.3f s ago%s", (double)age / 1000, really && age < 1500 ? ": too short for a hang of ours that Windows ends after 2 s. Either this work made a fault at once, or the card was reset because of another program" : "");
    if (says >= number) log("graphics: lost:   the timeline says %llX, a number that was never sent: that is how a loss looks", says);
    struct Sum { const Step* s; unsigned n; }; std::vector<Sum> sums; for (unsigned long long i = open; i < count; i++) { const Step& s = steps[i % kSteps]; bool there = false; for (Sum& x : sums) if (x.s->line == s.line && !strcmp(x.s->file, s.file) && x.s->number == s.number) { x.n++; there = true; break; } if (!there && sums.size() < 200) sums.push_back({ &s, 1 }); }
    log("graphics: lost:   not finished, by submission (%u kinds):", (unsigned)sums.size()); for (size_t i = 0; i < sums.size() && i < 40; i++) log("graphics: lost:     submission %llu: %u x %s, %s:%u", sums[i].s->number, sums[i].n, sums[i].s->what, sums[i].s->file, sums[i].s->line);
    log("graphics: lost:   the last commands:"); for (unsigned long long i = count > first + 24 ? count - 24 : first; i < count; i++) say(steps[i % kSteps], now);
    unsigned n = given_count, told = 0; for (unsigned i = n > kGiven ? n - kGiven : 0; i < n; i++) if (const Given& x = given[i % kGiven]; now - x.time < 6000) { log("graphics: lost:   the game gave back %08X, %X bytes, %.3f s ago", x.at, x.size, (double)(now - x.time) / 1000); told++; }
    if (!told) log("graphics: lost:   the game gave no memory back in the last 6 s (%u times since the start)", n);
    if (!really) return;
    if (marks) { unsigned long long started = 0, ended = 0; unsigned m = 0; marks(queue, &m, nullptr); std::vector<VkCheckpointData2NV> d(m); for (auto& x : d) x = { VK_STRUCTURE_TYPE_CHECKPOINT_DATA_2_NV, nullptr, 0, nullptr }; marks(queue, &m, d.data()); for (unsigned i = 0; i < m; i++) { unsigned long long k = (uintptr_t)d[i].pCheckpointMarker; (d[i].stage & VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT ? ended : started) = k; log("graphics: lost:   the card %s mark %llu of %llu:", d[i].stage & VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT ? "finished" : "began", k, count); if (k && k <= count && k > first) say(steps[(k - 1) % kSteps], now); }  if (started > ended && started <= count && ended >= first && started - ended <= 200) { log("graphics: lost:   one of these made the fault (begun, not finished):"); for (unsigned long long k = ended + 1; k <= started; k++) say_about(steps[(k - 1) % kSteps], k); } }
    if (!fault) { log("graphics: lost:   the driver cannot say more (no VK_EXT_device_fault)"); return; }
    VkDeviceFaultCountsEXT c{ VK_STRUCTURE_TYPE_DEVICE_FAULT_COUNTS_EXT, nullptr, 0, 0, 0 }; VkResult r = fault(device, &c, nullptr); int tries = 0; for (; r < 0 && tries < 10; tries++) { Sleep(50); c = { VK_STRUCTURE_TYPE_DEVICE_FAULT_COUNTS_EXT, nullptr, 0, 0, 0 }; r = fault(device, &c, nullptr); }      // the driver may still be collecting it
    if (r < 0) { log("graphics: lost:   the driver says nothing (%d, asked %d times in half a second)", (int)r, tries + 1); return; } if (!c.addressInfoCount && !c.vendorInfoCount) log("graphics: lost:   the driver knows of no address and no code of its own"); c.vendorBinarySize = 0; std::vector<VkDeviceFaultAddressInfoEXT> a(c.addressInfoCount); std::vector<VkDeviceFaultVendorInfoEXT> v(c.vendorInfoCount);
    VkDeviceFaultInfoEXT f{}; f.sType = VK_STRUCTURE_TYPE_DEVICE_FAULT_INFO_EXT; f.pAddressInfos = a.data(); f.pVendorInfos = v.data(); if (r = fault(device, &c, &f); r < 0) { log("graphics: lost:   the driver takes it back (%d)", (int)r); return; } log("graphics: lost:   the driver says: %.255s", f.description);
    for (unsigned i = 0; i < c.addressInfoCount && i < 16; i++) log("graphics: lost:     address %llX (to within %llX), kind %d (1: read, 2: write, 3: execution, 4 to 6: where the program stood)", (unsigned long long)a[i].reportedAddress, (unsigned long long)a[i].addressPrecision, (int)a[i].addressType);
    for (unsigned i = 0; i < c.vendorInfoCount && i < 16; i++) log("graphics: lost:     %.255s: code %llX, data %llX", v[i].description, (unsigned long long)v[i].vendorFaultCode, (unsigned long long)v[i].vendorFaultData);
}
// Before the device is made: which extensions of these the card has (extensions, features), and after it: their functions
struct Wish { VkPhysicalDeviceFaultFeaturesEXT fault{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FAULT_FEATURES_EXT, nullptr, VK_TRUE, VK_FALSE }; bool has_fault = false, has_marks = false; };
inline void wish(Wish& w, VkPhysicalDevice p, std::vector<const char*>& names, void*& chain) {
    unsigned m = 0; vkEnumerateDeviceExtensionProperties(p, nullptr, &m, nullptr); std::vector<VkExtensionProperties> e(m); vkEnumerateDeviceExtensionProperties(p, nullptr, &m, e.data()); auto on = [](const char* name) { const char* t = getenv(name); return t && atoi(t); }; const bool want = on("TMX_MARKS") || on("TMX_TEST_MARKS");
    for (auto& x : e) { w.has_fault |= !strcmp(x.extensionName, VK_EXT_DEVICE_FAULT_EXTENSION_NAME); w.has_marks |= want && !strcmp(x.extensionName, VK_NV_DEVICE_DIAGNOSTIC_CHECKPOINTS_EXTENSION_NAME); }
    if (w.has_fault) { names.push_back(VK_EXT_DEVICE_FAULT_EXTENSION_NAME); w.fault.pNext = chain; chain = &w.fault; } if (w.has_marks) names.push_back(VK_NV_DEVICE_DIAGNOSTIC_CHECKPOINTS_EXTENSION_NAME);
}
inline void begin(VkDevice d, const Wish& w) {
    number = 1; fault = w.has_fault ? (PFN_vkGetDeviceFaultInfoEXT)vkGetDeviceProcAddr(d, "vkGetDeviceFaultInfoEXT") : nullptr; mark = w.has_marks ? (PFN_vkCmdSetCheckpointNV)vkGetDeviceProcAddr(d, "vkCmdSetCheckpointNV") : nullptr; marks = w.has_marks ? (PFN_vkGetQueueCheckpointData2NV)vkGetDeviceProcAddr(d, "vkGetQueueCheckpointData2NV") : nullptr; if (!marks) mark = nullptr; if (mark) log("graphics: every command leaves a mark on the card");
}
}
// Every command that makes the card work leaves its name and place. The names stand for the function pointers of vk.h again inside of their own macros
#define TMX_STEP(f, b, ...) (::tmx::rt::lost::step(b, #f, __FILE_NAME__, __LINE__), f(b, __VA_ARGS__))
#define vkCmdDraw(...) TMX_STEP(vkCmdDraw, __VA_ARGS__)
#define vkCmdDrawIndexed(...) TMX_STEP(vkCmdDrawIndexed, __VA_ARGS__)
#define vkCmdDispatch(...) TMX_STEP(vkCmdDispatch, __VA_ARGS__)
#define vkCmdDispatchIndirect(...) TMX_STEP(vkCmdDispatchIndirect, __VA_ARGS__)
#define vkCmdCopyImage(...) TMX_STEP(vkCmdCopyImage, __VA_ARGS__)
#define vkCmdCopyBuffer(...) TMX_STEP(vkCmdCopyBuffer, __VA_ARGS__)
#define vkCmdCopyImageToBuffer(...) TMX_STEP(vkCmdCopyImageToBuffer, __VA_ARGS__)
#define vkCmdCopyBufferToImage(...) TMX_STEP(vkCmdCopyBufferToImage, __VA_ARGS__)
#define vkCmdBlitImage(...) TMX_STEP(vkCmdBlitImage, __VA_ARGS__)
#define vkCmdClearColorImage(...) TMX_STEP(vkCmdClearColorImage, __VA_ARGS__)
#define vkCmdClearAttachments(...) TMX_STEP(vkCmdClearAttachments, __VA_ARGS__)
#define vkCmdFillBuffer(...) TMX_STEP(vkCmdFillBuffer, __VA_ARGS__)
#define vkCmdCopyQueryPoolResults(...) TMX_STEP(vkCmdCopyQueryPoolResults, __VA_ARGS__)
#define vkCmdBeginRendering(...) TMX_STEP(vkCmdBeginRendering, __VA_ARGS__)
