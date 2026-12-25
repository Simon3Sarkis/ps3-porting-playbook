// fx_bench: two versions of the effect passes in one program, on recorded pictures, in turns, so that both see the same clock of the card.
//   fx_bench [--rounds N] [--scale X] [--wide] [--check] [--speed K] [--far K] [--edges N] [--no distance|motion|occlusion|glow|lens].. [--strict] [--only before|after] [--save FOLDER] FILE.fx..      (pack.py makes them)
// Prints for each picture: ms of every pass before and after (middle of all rounds), and how many values of the finished picture differ and by how much
#include "side.h"
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#include <time.h>
#include <glob.h>
#endif
typedef uint8_t u8; typedef uint32_t u32;
// Made-up cards for the side "after": FX_REFUSE=N the driver refuses the N-th pipeline it asks for, FX_GROUPS=N groups of at most N. Its picture must then be the old way's
static int refuse, asked; static PFN_vkCreateComputePipelines real_pipelines; static PFN_vkGetPhysicalDeviceProperties real_properties;
static VkResult VKAPI_PTR some_pipelines(VkDevice d, VkPipelineCache c, uint32_t n, const VkComputePipelineCreateInfo* i, const VkAllocationCallbacks* a, VkPipeline* p) { if (++asked == refuse) { *p = VK_NULL_HANDLE; return VK_ERROR_UNKNOWN; } return real_pipelines(d, c, n, i, a, p); }
static void VKAPI_PTR small_groups(VkPhysicalDevice d, VkPhysicalDeviceProperties* p) { real_properties(d, p); p->limits.maxComputeWorkGroupInvocations = (u32)atoi(getenv("FX_GROUPS")); }
#define X(n) PFN_##n n;
PFN_vkGetInstanceProcAddr vkGetInstanceProcAddr; TMX_VK_GLOBAL(X) TMX_VK_INSTANCE(X) TMX_VK_DEVICE(X)
#undef X
namespace tmx::rt { void log(const char* f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); printf("\n"); } }
#ifndef _WIN32
extern "C++" { ULONGLONG GetTickCount64() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000ull + t.tv_nsec / 1000000; } }
#endif
// the usual end of a program lets NVIDIA's driver tidy up, and there it can hang for ever (seen twice with the validation layer; the other tests end like this too)
static void leave(int c) { fflush(stdout);
#ifdef _WIN32
    TerminateProcess(GetCurrentProcess(), (UINT)c);
#endif
    _Exit(c); }
static void die(const char* t, int c) { printf("STOP %s %d\n", t, c); leave(c == VK_ERROR_DEVICE_LOST ? 9 : 3); }
#define OK(x) do { VkResult r_ = (x); if (r_) die(#x, r_); } while (0)
static VkInstance instance; static VkPhysicalDevice physical; static VkDevice device; static VkQueue queue; static VkPhysicalDeviceMemoryProperties memory; static VkCommandPool pool; static VkCommandBuffer cb; static VkFence fence; static int messages;
struct Buffer { VkBuffer b; u8* p; }; struct Picture { VkImage i; VkDeviceMemory m; VkImageView v, n; };
static u32 kind(u32 bits, VkMemoryPropertyFlags want) { for (u32 i = 0; i < memory.memoryTypeCount; i++) if (bits >> i & 1 && (memory.memoryTypes[i].propertyFlags & want) == want) return i; return ~0u; }
static Buffer buffer(VkDeviceSize n, VkMemoryPropertyFlags extra) { Buffer r; VkBufferCreateInfo c{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO }; c.size = n; c.usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT; OK(vkCreateBuffer(device, &c, nullptr, &r.b)); VkMemoryRequirements q; vkGetBufferMemoryRequirements(device, r.b, &q); VkMemoryAllocateInfo a{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO }; a.allocationSize = q.size; const VkMemoryPropertyFlags see = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT; a.memoryTypeIndex = kind(q.memoryTypeBits, see | extra); if (a.memoryTypeIndex == ~0u) a.memoryTypeIndex = kind(q.memoryTypeBits, see); VkDeviceMemory m; OK(vkAllocateMemory(device, &a, nullptr, &m)); OK(vkBindBufferMemory(device, r.b, m, 0)); OK(vkMapMemory(device, m, 0, n, 0, (void**)&r.p)); return r; }
static Buffer ring, up, down; static VkDeviceSize ring_at; constexpr VkDeviceSize kRing = 4 << 20, kBig = 256u << 20;
bool fx_upload(VkDeviceSize n, VkDeviceSize a, VkBuffer& b, VkDeviceSize& at, unsigned char*& p) { ring_at = (ring_at + a - 1) / a * a; if (ring_at + n > kRing) ring_at = 0; b = ring.b; at = ring_at; p = ring.p + ring_at; ring_at += n; return true; }
static VkBool32 VKAPI_PTR say(VkDebugUtilsMessageSeverityFlagBitsEXT, VkDebugUtilsMessageTypeFlagsEXT, const VkDebugUtilsMessengerCallbackDataEXT* d, void*) { if (messages++ < 8) printf("VALIDATION %.700s\n", d->pMessage); return VK_FALSE; }
static void open(bool check) {
#ifdef _WIN32
    HMODULE m = LoadLibraryA("vulkan-1.dll"); if (!m) die("no Vulkan", 1); vkGetInstanceProcAddr = (PFN_vkGetInstanceProcAddr)(void*)GetProcAddress(m, "vkGetInstanceProcAddr");
#else
    void* m = dlopen("libvulkan.so.1", RTLD_NOW); if (!m) die("no Vulkan", 1); vkGetInstanceProcAddr = (PFN_vkGetInstanceProcAddr)dlsym(m, "vkGetInstanceProcAddr");
#endif
#define X(n) n = (PFN_##n)vkGetInstanceProcAddr(nullptr, #n);
    TMX_VK_GLOBAL(X)
#undef X
    VkApplicationInfo app{ VK_STRUCTURE_TYPE_APPLICATION_INFO }; app.apiVersion = VK_API_VERSION_1_3; const char *layer = "VK_LAYER_KHRONOS_validation", *debug = VK_EXT_DEBUG_UTILS_EXTENSION_NAME; VkDebugUtilsMessengerCreateInfoEXT mi{ VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT }; mi.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT; mi.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT; mi.pfnUserCallback = say;
    VkInstanceCreateInfo i{ VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO }; i.pApplicationInfo = &app; if (check) { i.pNext = &mi; i.enabledLayerCount = 1; i.ppEnabledLayerNames = &layer; i.enabledExtensionCount = 1; i.ppEnabledExtensionNames = &debug; } OK(vkCreateInstance(&i, nullptr, &instance));
#define X(n) n = (PFN_##n)vkGetInstanceProcAddr(instance, #n);
    TMX_VK_INSTANCE(X)
#undef X
    if (check) { VkDebugUtilsMessengerEXT x; OK(vkCreateDebugUtilsMessengerEXT(instance, &mi, nullptr, &x)); }
    VkPhysicalDevice all[8]; u32 n = 8; vkEnumeratePhysicalDevices(instance, &n, all); VkPhysicalDeviceProperties p{}; for (u32 k = 0; k < n; k++) { vkGetPhysicalDeviceProperties(all[k], &p);
#ifdef _WIN32
        if (p.vendorID == 0x10DE) { physical = all[k]; break; }        // never the PC's integrated card
#else
        if (p.deviceType != VK_PHYSICAL_DEVICE_TYPE_CPU || getenv("FX_CPU")) { physical = all[k]; break; }
#endif
    } if (!physical) die("no such card", 1); printf("card: %s\n", p.deviceName); vkGetPhysicalDeviceMemoryProperties(physical, &memory);
    float one = 1; VkDeviceQueueCreateInfo q{ VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO }; q.queueCount = 1; q.pQueuePriorities = &one; VkPhysicalDeviceVulkan13Features f13{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES }; f13.synchronization2 = f13.maintenance4 = VK_TRUE;
    VkPhysicalDeviceFeatures f{}; f.shaderStorageImageWriteWithoutFormat = VK_TRUE; VkDeviceCreateInfo d{ VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO }; d.pNext = &f13; d.queueCreateInfoCount = 1; d.pQueueCreateInfos = &q; d.pEnabledFeatures = &f; const char* push = VK_KHR_PUSH_DESCRIPTOR_EXTENSION_NAME; d.enabledExtensionCount = 1; d.ppEnabledExtensionNames = &push; OK(vkCreateDevice(physical, &d, nullptr, &device));
#define X(n) n = (PFN_##n)vkGetDeviceProcAddr(device, #n);
    TMX_VK_DEVICE(X)
#undef X
    vkGetDeviceQueue(device, 0, 0, &queue); VkCommandPoolCreateInfo c{ VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO }; c.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT; OK(vkCreateCommandPool(device, &c, nullptr, &pool)); VkCommandBufferAllocateInfo a{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO }; a.commandPool = pool; a.commandBufferCount = 1; OK(vkAllocateCommandBuffers(device, &a, &cb)); VkFenceCreateInfo fc{ VK_STRUCTURE_TYPE_FENCE_CREATE_INFO }; if (!getenv("FX_NULL")) OK(vkCreateFence(device, &fc, nullptr, &fence));
    if (getenv("FX_NULL")) { printf("device made\n"); return; } ring = buffer(kRing, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT); up = buffer(kBig, 0); down = buffer(kBig, VK_MEMORY_PROPERTY_HOST_CACHED_BIT);
}
static void begin() { VkCommandBufferBeginInfo b{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO }; b.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT; OK(vkBeginCommandBuffer(cb, &b)); }
static void end() { OK(vkEndCommandBuffer(cb)); VkCommandBufferSubmitInfo c{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO }; c.commandBuffer = cb; VkSubmitInfo2 s{ VK_STRUCTURE_TYPE_SUBMIT_INFO_2 }; s.commandBufferInfoCount = 1; s.pCommandBufferInfos = &c; OK(vkQueueSubmit2(queue, 1, &s, fence)); OK(vkWaitForFences(device, 1, &fence, VK_TRUE, 20'000'000'000ull)); OK(vkResetFences(device, 1, &fence)); }
static void turn(VkImage i, VkImageAspectFlags a, VkImageLayout from, VkImageLayout to) { VkImageMemoryBarrier2 b{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2 }; b.srcStageMask = b.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT; b.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT; b.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT; b.oldLayout = from; b.newLayout = to; b.image = i; b.subresourceRange = { a, 0, 1, 0, 1 }; VkDependencyInfo d{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO }; d.imageMemoryBarrierCount = 1; d.pImageMemoryBarriers = &b; vkCmdPipelineBarrier2(cb, &d); }
static Picture given[4]; static VkFormat deep;
static void drop() { for (Picture& p : given) { if (p.n) vkDestroyImageView(device, p.n, nullptr); if (p.v) vkDestroyImageView(device, p.v, nullptr); if (p.i) vkDestroyImage(device, p.i, nullptr); if (p.m) vkFreeMemory(device, p.m, nullptr); p = {}; } }
static Picture image(VkFormat f, u32 w, u32 h, bool depth) {
    Picture r{}; VkImageCreateInfo c{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO }; c.imageType = VK_IMAGE_TYPE_2D; c.format = f; c.extent = { w, h, 1 }; c.mipLevels = c.arrayLayers = 1; c.samples = VK_SAMPLE_COUNT_1_BIT; c.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT; OK(vkCreateImage(device, &c, nullptr, &r.i)); VkMemoryRequirements q; vkGetImageMemoryRequirements(device, r.i, &q); VkMemoryAllocateInfo a{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO }; a.allocationSize = q.size; a.memoryTypeIndex = kind(q.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT); OK(vkAllocateMemory(device, &a, nullptr, &r.m)); OK(vkBindImageMemory(device, r.i, r.m, 0));
    VkImageViewCreateInfo v{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO }; v.image = r.i; v.viewType = VK_IMAGE_VIEW_TYPE_2D; v.format = f; v.subresourceRange = { (VkImageAspectFlags)(depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT), 0, 1, 0, 1 }; OK(vkCreateImageView(device, &v, nullptr, &r.v)); if (depth) { v.subresourceRange.aspectMask = VK_IMAGE_ASPECT_STENCIL_BIT; OK(vkCreateImageView(device, &v, nullptr, &r.n)); } return r;
}
// ---- recorded pictures
struct Entry { u32 w, h, size; std::vector<u8> d; }; static std::map<std::string, Entry> E; static u8* g;
static bool load(const char* n) {
    E.clear(); FILE* f = fopen(n, "rb"); u32 h[2]; if (!f || fread(h, 4, 2, f) != 2 || h[0] != 0x53584D54) return false; for (u32 i = 0; i < h[1]; i++) { char name[25]{}; u32 q[4]; if (fread(name, 1, 24, f) != 24 || fread(q, 4, 4, f) != 4) return false; Entry& x = E[name]; x.w = q[0]; x.h = q[1]; x.size = q[2]; x.d.resize(q[3]); if (fread(x.d.data(), 1, q[3], f) != q[3]) return false; } fclose(f);
    if (!g) g = (u8*)calloc(0x2000000, 1); else memset(g, 0, 0x2000000); for (auto& [k, x] : E) if (k.size() == 8 && !x.w) { u32 a = (u32)strtoul(k.c_str(), nullptr, 16); if (a > 0x10000 && a + x.d.size() <= 0x2000000) memcpy(g + a, x.d.data(), x.d.size()); } if (E.count("lens strength")) memcpy(g + 0x00F5A400, E["lens strength"].d.data(), 4); return E.count("14 colour") && E.count("14 depth");
}
static float half_to(u32 h) { u32 e = h >> 10 & 31, m = h & 0x3FF; float x = e == 0 ? std::ldexp((float)m, -24) : std::ldexp((float)(m | 0x400), (int)e - 25); return h & 0x8000 ? -x : x; }
// put: texel of the record (big-endian) -> texel of the card, enlarged in whole blocks; wider pictures go on with their edge
template <class F> static void fill(VkImage i, VkImageAspectFlags whole, VkImageAspectFlags a, const Entry& e, u32 w, u32 h, u32 bytes, bool first, F put) {
    u32 full = (u32)std::lround((double)w * e.h / h); int off = ((int)full - (int)e.w) / 2; for (u32 y = 0; y < h; y++) for (u32 x = 0; x < w; x++) { int X = std::clamp((int)((x + .5) * full / w) - off, 0, (int)e.w - 1), Y = std::clamp((int)((y + .5) * e.h / h), 0, (int)e.h - 1); put(up.p + ((size_t)y * w + x) * bytes, &e.d[((size_t)Y * e.w + X) * e.size]); }
    begin(); if (first) turn(i, whole, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL); VkBufferImageCopy c{}; c.imageSubresource = { a, 0, 0, 1 }; c.imageExtent = { w, h, 1 }; vkCmdCopyBufferToImage(cb, up.b, i, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c); end();
}
static fx::Given inputs(u32 w, u32 h) {
    drop(); auto light = [](u8* o, const u8* p) { o[0] = p[3]; o[1] = p[2]; o[2] = p[1]; o[3] = p[0]; }; auto done = [](VkImage i, VkImageAspectFlags a) { begin(); turn(i, a, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL); end(); }; const VkImageAspectFlags C = VK_IMAGE_ASPECT_COLOR_BIT, D = VK_IMAGE_ASPECT_DEPTH_BIT, N = VK_IMAGE_ASPECT_STENCIL_BIT;
    given[0] = image(VK_FORMAT_B8G8R8A8_UNORM, w, h, false); fill(given[0].i, C, C, E["14 colour"], w, h, 4, true, light); done(given[0].i, C); given[1] = image(VK_FORMAT_B8G8R8A8_UNORM, w, h, false); fill(given[1].i, C, C, E["14 sun"], w, h, 4, true, light); done(given[1].i, C);
    if (!deep) { VkFormatProperties p; vkGetPhysicalDeviceFormatProperties(physical, VK_FORMAT_D24_UNORM_S8_UINT, &p); deep = p.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT ? VK_FORMAT_D24_UNORM_S8_UINT : VK_FORMAT_D32_SFLOAT_S8_UINT; } const bool whole = deep == VK_FORMAT_D24_UNORM_S8_UINT;
    given[2] = image(deep, w, h, true); fill(given[2].i, D | N, D, E["14 depth"], w, h, 4, true, [&](u8* o, const u8* p) { u32 x = p[0] << 16 | p[1] << 8 | p[2]; if (whole) memcpy(o, &x, 4); else { float z = (float)(x / 16777215.0); memcpy(o, &z, 4); } }); fill(given[2].i, D | N, N, E["14 depth"], w, h, 1, false, [](u8* o, const u8* p) { *o = p[3]; }); done(given[2].i, D | N);
    given[3] = image(VK_FORMAT_R16G16B16A16_SFLOAT, (w + 1) / 2, (h + 1) / 2, false); fill(given[3].i, C, C, E["14 smoke"], (w + 1) / 2, (h + 1) / 2, 8, true, [](u8* o, const u8* p) { for (int k = 0; k < 4; k++) o[2 * k] = p[2 * k + 1], o[2 * k + 1] = p[2 * k]; }); done(given[3].i, C); return { { given[0].v, given[1].v, given[2].v, given[2].n, given[3].v } };
}
static std::vector<u8> fetch(VkImage i, u32 w, u32 h) { begin(); VkMemoryBarrier2 m{ VK_STRUCTURE_TYPE_MEMORY_BARRIER_2 }; m.srcStageMask = m.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT; m.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT; m.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT; VkDependencyInfo d{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO }; d.memoryBarrierCount = 1; d.pMemoryBarriers = &m; vkCmdPipelineBarrier2(cb, &d); VkBufferImageCopy c{}; c.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }; c.imageExtent = { w, h, 1 }; vkCmdCopyImageToBuffer(cb, i, VK_IMAGE_LAYOUT_GENERAL, down.b, 1, &c); end(); return { down.p, down.p + (size_t)w * h * 4 }; }
static int clock_now() {
#ifndef _WIN32
    static std::string file; if (file.empty()) { glob_t gl; if (!glob("/sys/class/drm/card*/device/hwmon/hwmon*/freq1_input", 0, nullptr, &gl) && gl.gl_pathc) file = gl.gl_pathv[0]; else file = "-"; } if (FILE* f = fopen(file.c_str(), "r")) { long long x = 0; int n = fscanf(f, "%lld", &x); fclose(f); if (n == 1) return (int)(x / 1000000); }
#endif
    return 0;
}
static void bmp(const std::string& name, const std::vector<u8>& p, u32 w, u32 h) { u32 row = (w * 3 + 3) & ~3u; std::vector<u8> d(54 + (size_t)row * h); u32 x[13] = { (u32)d.size(), 0, 54, 40, w, (u32)-(int)h, 1 | 24 << 16, 0, row * h, 2835, 2835, 0, 0 }; d[0] = 'B'; d[1] = 'M'; memcpy(&d[2], x, 52); for (u32 j = 0; j < h; j++) for (u32 i = 0; i < w; i++) for (int k = 0; k < 3; k++) d[54 + (size_t)j * row + i * 3 + k] = p[((size_t)j * w + i) * 4 + 2 - k]; if (FILE* f = fopen(name.c_str(), "wb")) { fwrite(d.data(), 1, d.size(), f); fclose(f); } }
static unsigned long long worst_count; static int worst;
static void compare(const char* what, const std::vector<u8>& a, const std::vector<u8>& b, u32 w) { unsigned long long n[4] = {}, px = 0; int most = 0; size_t at = 0; for (size_t i = 0; i < a.size(); i += 4) { int m = 0; for (int k = 0; k < 3; k++) { int e = std::abs(a[i + k] - b[i + k]); m = std::max(m, e); n[std::min(e, 3)]++; } if (m) px++; if (m > most) most = m, at = i / 4; } worst = std::max(worst, most); worst_count += px; printf("  %-12s %llu of %zu pixels differ; values off by 1: %llu, by 2: %llu, by more: %llu; largest %d at %zu,%zu\n", what, px, a.size() / 4, n[1], n[2], n[3], most, at % w, at / w); }
// only compiles these files with the passes' layout, with FX_NULL also without a card (RADV_FORCE_FAMILY): for the driver's numbers of a shader
static int compile(int n, char** f) {
    VkDescriptorSetLayoutBinding b[14]{}; for (u32 i = 0; i < 14; i++) b[i] = { i, i < 8 ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : i < 12 ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : i == 12 ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER : VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr }; VkDescriptorSetLayoutCreateInfo l{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO }; l.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR; l.bindingCount = 14; l.pBindings = b; VkDescriptorSetLayout sl; OK(vkCreateDescriptorSetLayout(device, &l, nullptr, &sl));
    VkPushConstantRange r{ VK_SHADER_STAGE_COMPUTE_BIT, 0, 32 }; VkPipelineLayoutCreateInfo pl{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO }; pl.setLayoutCount = 1; pl.pSetLayouts = &sl; pl.pushConstantRangeCount = 1; pl.pPushConstantRanges = &r; VkPipelineLayout lay; OK(vkCreatePipelineLayout(device, &pl, nullptr, &lay));
    for (int i = 0; i < n; i++) { FILE* q = fopen(f[i], "rb"); if (!q) continue; std::vector<u32> w(1 << 18); size_t z = fread(w.data(), 4, w.size(), q); fclose(q); const char* name = strrchr(f[i], '/') ? strrchr(f[i], '/') + 1 : f[i]; printf("==== %s\n", name); fflush(stdout); VkShaderModuleCreateInfo m{ VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO }; m.codeSize = z * 4; m.pCode = w.data(); VkShaderModule s; OK(vkCreateShaderModule(device, &m, nullptr, &s)); VkComputePipelineCreateInfo c{ VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO }; c.stage = { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_COMPUTE_BIT, s, "main", nullptr }; c.layout = lay; VkPipeline p; OK(vkCreateComputePipelines(device, {}, 1, &c, nullptr, &p)); fflush(stderr); } return 0;
}
int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0); int rounds = 40; double scale = 1; bool wide = false, check = false; std::string only, save; fx::Knobs k; std::vector<const char*> files;
    for (int i = 1; i < argc; i++) { std::string a = argv[i]; auto next = [&] { return i + 1 < argc ? argv[++i] : (char*)""; }; if (a == "--rounds") rounds = atoi(next()); else if (a == "--scale") scale = atof(next()); else if (a == "--wide") wide = true; else if (a == "--check") check = true; else if (a == "--speed") k.speed = (float)atof(next()); else if (a == "--far") k.reach = (float)atof(next()); else if (a == "--edges") k.edges = atoi(next()); else if (a == "--strict") k.strict = true; else if (a == "--only") only = next(); else if (a == "--save") save = next(); else if (a == "--no") { std::string x = next(); (x == "distance" ? k.distance : x == "motion" ? k.motion : x == "occlusion" ? k.occlusion : x == "glow" ? k.glow : k.lens) = false; } else files.push_back(argv[i]); }
    if (getenv("FX_NULL")) { open(false); compile(argc - 1, argv + 1); _Exit(0); } open(check); const fx::Side* side[2] = { &fx::before, &fx::after }; bool on[2] = { only != "after", only != "before" }; for (int s = 0; s < 2; s++) if (on[s]) { if (s == 1 && getenv("FX_REFUSE")) { refuse = atoi(getenv("FX_REFUSE")); real_pipelines = vkCreateComputePipelines; vkCreateComputePipelines = some_pipelines; } if (s == 1 && getenv("FX_GROUPS")) { real_properties = vkGetPhysicalDeviceProperties; vkGetPhysicalDeviceProperties = small_groups; } if (!side[s]->start(physical, device)) die("start", 1); } std::map<std::string, double> total[2]; std::vector<std::string> order; int pictures = 0;
    for (const char* file : files) {
        if (!load(file)) { printf("cannot read %s\n", file); return 2; } u32 w0 = E["14 colour"].w, h = (u32)std::lround(704 * scale), w = (u32)std::lround((wide ? 1680 : w0) * scale); OK(vkDeviceWaitIdle(device)); for (int s = 0; s < 2; s++) if (on[s] && !side[s]->size(g, w, h)) die("size", 1); fx::Given in = inputs(w, h); std::map<std::string, std::vector<double>> t[2]; std::vector<double> sum[2]; long long mhz = 0;
        for (int r = -8; r < rounds; r++) { begin(); for (int s = 0; s < 2; s++) { int q = r & 1 ? 1 - s : s; if (on[q]) side[q]->frame(cb, g, in, k); } end(); if (r < 0) continue; mhz += clock_now(); for (int s = 0; s < 2; s++) if (on[s]) { double all = 0; for (auto& x : side[s]->times()) { t[s][x.name].push_back(x.ms); all += x.ms; if (std::find(order.begin(), order.end(), x.name) == order.end()) order.push_back(x.name); } sum[s].push_back(all); } }
        auto mid = [](std::vector<double> v) { if (v.empty()) return 0.0; std::sort(v.begin(), v.end()); return v[v.size() / 2]; }; const char* name = strrchr(file, '/') ? strrchr(file, '/') + 1 : file; printf("%s %ux%u, %d rounds, %lld MHz: before %.3f ms, after %.3f ms", name, w, h, rounds, mhz / std::max(rounds, 1), mid(sum[0]), mid(sum[1])); if (on[0] && on[1]) printf(" = %+.1f %%", (mid(sum[1]) / mid(sum[0]) - 1) * 100); printf("\n"); pictures++;
        for (int s = 0; s < 2; s++) { total[s]["all"] += mid(sum[s]); for (auto& [n, v] : t[s]) total[s][n] += mid(v); }
        std::vector<u8> p[2], q[2]; u32 W = 0, H = 0; for (int s = 0; s < 2; s++) if (on[s]) { VkImage i = side[s]->shown(W, H); p[s] = fetch(i, W, H); { u32 a, b; VkImage u = side[s]->unsmoothed(a, b); if (a == W && b == H) q[s] = fetch(u, W, H); } if (!save.empty()) bmp(save + "/" + name + (s ? ".after.bmp" : ".before.bmp"), p[s], W, H); }
        if (on[0] && on[1]) { if (!q[0].empty() && k.edges) compare("final colours", q[0], q[1], W); compare("shown", p[0], p[1], W); float a[64], b[64]; if (side[0]->sums(a) && side[1]->sums(b)) { double d = 0; for (int i = 0; i < 64; i++) d = std::max(d, (double)std::abs(a[i] - b[i])); printf("  brightness of the 64 tiles: largest difference %.7f\n", d); } else printf("  no brightness\n"); }
    }
    if (pictures) { printf("mean of %d pictures\n", pictures); order.push_back("all"); for (auto& n : order) { double a = total[0].count(n) ? total[0][n] / pictures : 0, b = total[1].count(n) ? total[1][n] / pictures : 0; printf("  %-24s %7.3f %7.3f\n", n.c_str(), a, b); } printf("pixels that differ in all: %llu, largest difference %d, validation messages %d\n", worst_count, worst, messages); }
    vkDeviceWaitIdle(device); for (int s = 0; s < 2; s++) if (on[s]) side[s]->stop(); drop(); leave(messages != 0);
}
