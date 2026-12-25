// Host memory imported into Vulkan (direct.h). Pieces are imported when they are first asked for, a few megabytes at a time, and stay.
// The game hardly ever moves its memory; when it gives some back, everything is imported anew (memory_given_back), and surfaces.cpp compares a few bytes after every picture that the card has written.
#include "direct.h"
#pragma clang diagnostic ignored "-Wmissing-field-initializers"          // Vulkan's structures begin with their type, the rest is zero
#include <algorithm>
#include <cstdlib>
namespace tmx::rt { void log(const char* format, ...); std::atomic<unsigned> memory_given_back{ 0 }; }
namespace tmx::rt::gpu {
struct Import { u8* from; u64 size; VkBuffer buffer; VkDeviceMemory memory; };
static std::vector<Import> imports; static bool on; static u64 grain; static u32 seen; static PFN_vkGetMemoryHostPointerPropertiesEXT host_properties; static constexpr size_t kMost = 256;
bool direct_wanted() { const char* x = getenv("TMX_DIRECT"); return x && atoi(x) != 0; }
void direct_start(bool there) {
    on = false; if (!there) { if (direct_wanted()) log("graphics: the card cannot read the game's memory itself (VK_EXT_external_memory_host): pictures are copied by the processor"); return; }
    VkPhysicalDeviceExternalMemoryHostPropertiesEXT h{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_MEMORY_HOST_PROPERTIES_EXT }; VkPhysicalDeviceProperties2 p{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2 }; p.pNext = &h; vkGetPhysicalDeviceProperties2(device.physical, &p);
    grain = std::max<u64>(h.minImportedHostPointerAlignment, 4096); host_properties = (PFN_vkGetMemoryHostPointerPropertiesEXT)vkGetDeviceProcAddr(device.device, "vkGetMemoryHostPointerPropertiesEXT"); on = host_properties && grain <= 0x100000;
}
void direct_stop() { for (Import& i : imports) { vkDestroyBuffer(device.device, i.buffer, nullptr); vkFreeMemory(device.device, i.memory, nullptr); } imports.clear(); on = false; }
void direct_check() { u32 now = memory_given_back.load(); if (now == seen) return; seen = now; if (imports.empty()) return; wait_done(submit()); bool was = on; direct_stop(); on = was; statistics.imports_dropped++; }
void direct_failed(const char* why) { if (on) log("graphics: the card does not reach the game's memory itself any more (%s): pictures are copied by the processor", why); on = false; }
static bool import(u8* from, u64 size) {
    if (imports.size() >= kMost) { direct_failed("too many pieces"); return false; }
    constexpr auto kKind = VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT; Import i{ from, size, VK_NULL_HANDLE, VK_NULL_HANDLE }; VkMemoryHostPointerPropertiesEXT h{ VK_STRUCTURE_TYPE_MEMORY_HOST_POINTER_PROPERTIES_EXT };
    if (host_properties(device.device, kKind, from, &h) != VK_SUCCESS || !h.memoryTypeBits) { direct_failed("the driver does not take it"); return false; }
    VkExternalMemoryBufferCreateInfo e{ VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_BUFFER_CREATE_INFO }; e.handleTypes = kKind; VkBufferCreateInfo c{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO }; c.pNext = &e; c.size = size; c.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT; if (vkCreateBuffer(device.device, &c, nullptr, &i.buffer) != VK_SUCCESS) { direct_failed("no buffer"); return false; }
    VkMemoryRequirements r; vkGetBufferMemoryRequirements(device.device, i.buffer, &r); VkPhysicalDeviceMemoryProperties kinds; vkGetPhysicalDeviceMemoryProperties(device.physical, &kinds); int kind = -1; constexpr VkMemoryPropertyFlags need = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    for (VkMemoryPropertyFlags like : { (VkMemoryPropertyFlags)VK_MEMORY_PROPERTY_HOST_CACHED_BIT, (VkMemoryPropertyFlags)0 }) for (u32 k = 0; k < kinds.memoryTypeCount && kind < 0; k++) if ((h.memoryTypeBits & r.memoryTypeBits) >> k & 1 && (kinds.memoryTypes[k].propertyFlags & (need | like)) == (need | like)) kind = (int)k;
    VkImportMemoryHostPointerInfoEXT p{ VK_STRUCTURE_TYPE_IMPORT_MEMORY_HOST_POINTER_INFO_EXT }; p.handleType = kKind; p.pHostPointer = from; VkMemoryAllocateInfo a{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO }; a.pNext = &p; a.allocationSize = size; a.memoryTypeIndex = (u32)kind;
    if (kind < 0 || r.size > size || vkAllocateMemory(device.device, &a, nullptr, &i.memory) != VK_SUCCESS) { vkDestroyBuffer(device.device, i.buffer, nullptr); direct_failed("it cannot be imported"); return false; }
    if (vkBindBufferMemory(device.device, i.buffer, i.memory, 0) != VK_SUCCESS) { vkDestroyBuffer(device.device, i.buffer, nullptr); vkFreeMemory(device.device, i.memory, nullptr); direct_failed("no place for the buffer"); return false; } imports.push_back(i); return true;
}
Direct direct(Memory& m, Space s, u32 offset, u32 bytes) {
    if (!on || !bytes) return {}; u8* p = m.at(s, offset, bytes); if (!p) return {}; for (const Import& i : imports) if (p >= i.from && p + bytes <= i.from + i.size) return { i.buffer, (u64)(p - i.from) };
    for (u64 g : { (u64)0x400000, (u64)0x100000, grain }) {           // as much around it as lies in one piece
        u64 a = offset / g * g, b = ((u64)offset + bytes + g - 1) / g * g; if (b - a > 0x40000000 || b > 0x20000000) continue; u8* q = m.at(s, (u32)a, (u32)(b - a)); if (!q || q + (offset - a) != p || (u64)q % grain) continue;
        return import(q, b - a) ? Direct{ imports.back().buffer, (u64)(p - q) } : Direct{};
    }
    return {};
}
}
