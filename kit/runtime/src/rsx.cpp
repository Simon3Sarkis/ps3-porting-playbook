// The console's graphics chip: follows the commands of the queue and turns them into Vulkan's. The parts around it are described in gpu.h.
//
// - A register only marks what depends on it as dirty. The work is done at the end of a draw (0x1808 = 0), and only for what changed.
// - Blending, colour masks, polygon mode and depth clamp are part of a pipeline; everything else is one of Vulkan's dynamic states.
// - surfaces.cpp may begin a new command buffer, end a pass or bind a pipeline of its own at any call. state_number() tells: everything is sent again then.
//   before_render_end() tells when a pass ends: an occlusion query ends with it.
// - All memory of one draw comes from one room(): a second call could submit the commands and give the first piece away.
#include "gpu.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <atomic>
#include <thread>
#include "rsx.h"
#include "relay.h"
#include "hdr.h"
#include <chrono>
#include <immintrin.h>
#include "shelf.h"
#include "mirror.h"
#include "upscale.h"
#include "game.h"
#include "upscale.h"
#include "photo_hooks.h"
#include "pipes.h"
#include <condition_variable>
#include <deque>
#include <mutex>
#pragma clang diagnostic ignored "-Wmissing-field-initializers"          // Vulkan's structures begin with their type, the rest is zero

namespace tmx::rt { void log(const char* format, ...); }
namespace tmx::rt::gpu {
ChipStats chip_stats; void (*chip_watch)(u32 what, const Bound&);

// ---- what a register means for the next draw
enum : u16 { KNOWN = 1, TARGETS = 2, VERTEX = 4, FRAGMENT = 16, UNIT = 32, VERTEX_UNIT = 64, ACTS = 128, WIDE = 256, TOLD = 512, AGAIN = 1024, STATE = 2048, VALUE = 4096, LAST = 8192, DIRTY = TARGETS | VERTEX | FRAGMENT | STATE };   // surfaces, vertex program, fragment program (what its text depends on), a texture unit, the pipeline's other parts and dynamic state; ACTS: not only a value; VALUE: of an attribute without an array; LAST: the last word of attribute 0's, which makes a vertex inside a draw
// WIDE: State::set does more with it than to keep it in its register. TOLD: gcm.cpp does something with it too. AGAIN: counts also when it has this value already
static u16 kind_of[0x4000];
static void mark(u32 from, u32 to, u32 bits) { for (u32 m = from; m <= to; m += 4) kind_of[m >> 2] = (u16)(bits | KNOWN); }
static void make_table() {
    memset(kind_of, 0, sizeof kind_of);
    // Needs nothing: what is called here changes nothing in the picture or has no meaning on a PC. A method that is not in this table is logged.
    mark(0x0000, 0x0000, 0); mark(0x0050, 0x0050, 0); mark(0x0060, 0x0064, 0);                           // object, reference (gcm.cpp), semaphore place
    mark(0x0100, 0x0100, 0); mark(0x0110, 0x0110, 0);                                                    // names for debuggers, wait for idle: Vulkan keeps the order
    mark(0x0180, 0x01BC, 0); mark(0x0300, 0x0300, 0); mark(0x03B0, 0x03B0, 0); mark(0x03BC, 0x03BC, 0);  // memory contexts (some again below), dithering, control, smooth lines
    mark(0x0368, 0x0368, FRAGMENT);                                                                      // flat or smooth
    mark(0x02BC, 0x02FC, 0);                                                                       // window clip rectangles: see scissor()
    mark(0x1428, 0x1428, 0); mark(0x1450, 0x1454, 0); mark(0x1710, 0x1718, 0);                           // vertex caches: vertices are copied at every draw
    mark(0x17CC, 0x17CC, ACTS); mark(0x1804, 0x1804, 0); mark(0x1838, 0x1838, 0);                        // counting of passed pixels, zcull statistics, smooth polygons
    mark(0x1D64, 0x1D64, 0); mark(0x1D7C, 0x1D7C, FRAGMENT); mark(0x1D80, 0x1D84, 0); mark(0x1DA4, 0x1DA8, 0); mark(0x1DB4, 0x1DB8, 0); mark(0x1438, 0x1438, 0); mark(0x1EA4, 0x1EAC, 0);   // compression, zcull (also emptying it and its limits), clip identifiers, line stipple
    mark(0x1D98, 0x1D9C, 0); mark(0x1E94, 0x1E94, VERTEX); mark(0x1EC0, 0x1ECC, 0); mark(0x1EF8, 0x1EF8, 0); mark(0x1FC4, 0x1FC4, 0); mark(0x1FE8, 0x1FE8, 0); mark(0x1FEC, 0x1FEC, FRAGMENT); mark(0x1FF8, 0x1FF8, VERTEX);      // which branches of a vertex program are taken
   
    mark(0x1D6C, 0x1D74, ACTS); mark(0x0068, 0x006C, ACTS); mark(0x0104, 0x0104, ACTS);                  // labels and notifications are written by gcm.cpp
    mark(0xE920, 0xE924, 0); mark(0xE940, 0xE95C, 0); mark(0xEB00, 0xEB00, 0);                           // flips and the game's own call: gcm.cpp
    for (u32 m : { 0x2000u, 0x6000u, 0x8000u, 0xA000u, 0xC000u, 0xE000u, 0x4000u }) mark(m, m, 0);       // which object listens
    // The picture
    mark(0x018C, 0x018C, TARGETS); mark(0x0194, 0x0198, TARGETS); mark(0x01B4, 0x01B8, TARGETS); mark(0x0200, 0x0204, TARGETS); mark(0x0208, 0x0208, TARGETS | FRAGMENT); mark(0x020C, 0x021C, TARGETS); mark(0x0220, 0x0220, TARGETS | FRAGMENT);
    mark(0x022C, 0x0230, TARGETS); mark(0x0280, 0x028C, TARGETS); mark(0x02B8, 0x02B8, TARGETS);
    mark(0x0304, 0x0308, FRAGMENT); mark(0x030C, 0x030C, 0); mark(0x0310, 0x0318, 0); mark(0x031C, 0x031C, 0); mark(0x0320, 0x0324, 0); mark(0x0328, 0x0364, 0); mark(0x036C, 0x0378, 0); mark(0x037C, 0x037C, 0);
    mark(0x0380, 0x0388, 0); mark(0x0394, 0x0398, 0); mark(0x03B8, 0x03B8, 0); mark(0x08C0, 0x08C4, 0); mark(0x08CC, 0x08CC, FRAGMENT); mark(0x08D0, 0x08D4, 0); mark(0x08E4, 0x08E4, FRAGMENT);
    mark(0x0900, 0x097C, VERTEX_UNIT | VERTEX); mark(0x0A00, 0x0A3C, 0); mark(0x0A60, 0x0A68, 0); mark(0x0A6C, 0x0A7C, 0); mark(0x0B00, 0x0B3C, FRAGMENT | UNIT); mark(0x0B40, 0x0B7C, FRAGMENT); mark(0x0B80, 0x0BFC, VERTEX);
    mark(0x142C, 0x142C, FRAGMENT | VERTEX); mark(0x1478, 0x1478, VERTEX); mark(0x147C, 0x14FC, FRAGMENT);
    mark(0x1680, 0x16BC, 0); mark(0x1738, 0x173C, 0); mark(0x1740, 0x177C, VERTEX);                       // where vertices are: read by geometry() at every draw
    mark(0x1828, 0x182C, 0); mark(0x1830, 0x1834, 0); mark(0x183C, 0x183C, 0); mark(0x1840, 0x187C, UNIT);
    mark(0x1A00, 0x1BFC, UNIT); mark(0x1D00, 0x1D3C, UNIT);                                              // textures; colour keys
    mark(0x0A80, 0x0AFC, VALUE); mark(0x1500, 0x15FC, VALUE); mark(0x1880, 0x19FC, VALUE); mark(0x1C00, 0x1CFC, VALUE); mark(0x1E40, 0x1E7C, VALUE);      // vertex values without an array: read by geometry()
    for (u32 m : { 0x0A84u, 0x1508u, 0x1884u, 0x1900u, 0x1940u, 0x1984u, 0x1C0Cu, 0x1E40u }) mark(m, m, VALUE | LAST);
    mark(0x1D60, 0x1D60, FRAGMENT | VERTEX); mark(0x1D78, 0x1D78, 0); mark(0x1D88, 0x1D88, FRAGMENT); mark(0x1D8C, 0x1D90, 0); mark(0x1DAC, 0x1DB0, 0);
    mark(0x1E9C, 0x1EA0, VERTEX); mark(0x1EE0, 0x1EE4, 0); mark(0x1EE8, 0x1EE8, FRAGMENT); mark(0x1EFC, 0x1EFC, 0); mark(0x1F00, 0x1F7C, 0); mark(0x1FC0, 0x1FC0, VERTEX); mark(0x1FD8, 0x1FD8, ACTS); mark(0x1FF0, 0x1FF0, 0); mark(0x1FF4, 0x1FF4, VERTEX | FRAGMENT);
    // Acts at once
    mark(0x17C8, 0x17C8, ACTS); mark(0x1800, 0x1800, ACTS); mark(0x1808, 0x1818, ACTS); mark(0x1824, 0x1824, ACTS); mark(0x181C, 0x1820, 0); mark(0x1D94, 0x1D94, ACTS); mark(0x1E98, 0x1E98, ACTS);
    mark(0x2180, 0x2188, 0); mark(0x230C, 0x2324, 0); mark(0x2328, 0x2328, ACTS);                         // NV0039: copies
    mark(0x6180, 0x6188, 0); mark(0x6300, 0x630C, 0); mark(0x8180, 0x8188, 0); mark(0x8300, 0x8304, 0);   // NV3062, NV309E: where 2D transfers go
    mark(0xA180, 0xA19C, 0); mark(0xA2FC, 0xA30C, 0); mark(0xA400, 0xBFFC, ACTS);                         // NV308A: pixels sent through the queue
    mark(0xC180, 0xC19C, 0); mark(0xC2FC, 0xC31C, 0); mark(0xC400, 0xC408, 0); mark(0xC40C, 0xC40C, ACTS);   // NV3089: scaled copies
    static const u32 wide[][2] = { { 0xA80, 0xAFC }, { 0xB80, 0xBFC }, { 0x1500, 0x15FC }, { 0x1880, 0x19FC }, { 0x1E40, 0x1E7C }, { 0x1F00, 0x1F7C } }; for (auto& w : wide) for (u32 m = w[0]; m <= w[1]; m += 4) kind_of[m >> 2] |= WIDE;      // state.cpp
    static const u32 state[][2] = { { 0x200, 0x208 }, { 0x2B8, 0x2FC }, { 0x310, 0x388 }, { 0x3B8, 0x3B8 }, { 0x8C0, 0x8C4 }, { 0xA00, 0xA7C }, { 0x1828, 0x183C }, { 0x1D78, 0x1D7C } }; for (auto& w : state) for (u32 m = w[0]; m <= w[1]; m += 4) kind_of[m >> 2] |= STATE;      // everything pipe_key() and dynamic_state() read, more does no harm
    for (u32 m = 0xB80; m < 0xC00; m += 4) kind_of[m >> 2] |= AGAIN; kind_of[0x8E4 >> 2] |= AGAIN;
    for (u32 m : { 0x50u, 0x68u, 0x6Cu, 0x104u, 0x1800u, 0x1D70u, 0x1D74u, 0xE920u, 0xE924u, 0xEB00u }) kind_of[m >> 2] |= TOLD;        // method() in gcm.cpp
}

// ---- register values in Vulkan's words
static VkStencilOp stencil_op(u32 x) {
    switch (x) { case 0: return VK_STENCIL_OP_ZERO; case 0x1E01: return VK_STENCIL_OP_REPLACE; case 0x1E02: return VK_STENCIL_OP_INCREMENT_AND_CLAMP; case 0x1E03: return VK_STENCIL_OP_DECREMENT_AND_CLAMP; case 0x150A: return VK_STENCIL_OP_INVERT; case 0x8507: return VK_STENCIL_OP_INCREMENT_AND_WRAP; case 0x8508: return VK_STENCIL_OP_DECREMENT_AND_WRAP; }
    return VK_STENCIL_OP_KEEP;
}
static VkCompareOp compare_op(u32 x) { return (VkCompareOp)(x & 7); }     // both count never, less, equal, lequal, greater, notequal, gequal, always
static float half(u32 h) { u32 e = h >> 10 & 31, m = h & 0x3FF; float x = e == 0 ? std::ldexp((float)m, -24) : e == 31 ? (m ? NAN : INFINITY) : std::ldexp((float)(m | 0x400), (int)e - 25); return h & 0x8000 ? -x : x; }
static Space space_of(u32 context) { return context == 0xFEED0001 ? MAIN : LOCAL; }
static bool float_target(u32 format) { return format >= 11 && format <= 13; }
// Colour masks: 0x324 has a byte per component (blue lowest), 0x370 four bits per further target (alpha, red, green, blue from the lowest)
static u32 colour_mask(const State& s, u32 target) {
    u32 x = target ? s(0x370) >> (target * 4) & 15 : 0; bool r = target ? x >> 1 & 1 : s(0x324) >> 16 & 1, gr = target ? x >> 2 & 1 : s(0x324) >> 8 & 1, b = target ? x >> 3 & 1 : s(0x324) & 1, a = target ? x & 1 : s(0x324) >> 24 & 1;
    u32 f = s(0x208) & 31; if (f == 9) { r = b; gr = b = a = false; } else if (f == 10) { r = b; b = a = false; }     // targets with one or two bytes live in red and green
    return (r ? VK_COLOR_COMPONENT_R_BIT : 0) | (gr ? VK_COLOR_COMPONENT_G_BIT : 0) | (b ? VK_COLOR_COMPONENT_B_BIT : 0) | (a ? VK_COLOR_COMPONENT_A_BIT : 0);
}

struct StencilSide { u32 fail, pass, depth_fail, compare, read, write, reference; bool operator==(const StencilSide&) const = default; };
struct Dynamic {                                                      // the state that is sent when it changes
    float viewport[2], from, low; s32 scissor[4]; float line, bias[2], blend[4], bounds[2]; u32 cull, front, topology, restart, depth_test, depth_write, depth_compare, bounds_test, bias_on, stencil_on; StencilSide side[2];
};
struct Unit { TextureInfo info; TextureKind kind; bool on; VkDescriptorImageInfo image; };
struct Report { std::vector<u32> slots; u64 number, value; bool known, ever; float pixels; };   // pixels: host pixels for one of the chip's

struct Chip {
    State* s; VkPhysicalDeviceFeatures can; VkPhysicalDeviceLimits limits;
    // draws
    u32 primitive, dirty = DIRTY; bool indexed; std::vector<Primitive> parts; std::vector<u32> inline_data, inline_indices, single; Geometry geo;      // single: vertices given one by one, the values of all 16 attributes for each
    Bound bound; float scale[2]; bool have_targets, touched, with_depth, depth_alone; struct Range { Space space; u32 begin, end; } range[kTargets + 1]; Unit unit[kTextures + kVertexTextures]; u8 unit_components[kTextures + kVertexTextures]; const FragmentPart* units_for; bool fine = false /* cut_outs_fine counts for this draw */; u32 unit_dirty = ~0u, unit_bound /* image is right */, unit_apart /* does not lie in what is drawn on */; TextureKind kinds[kTextures];
    u32 programs, vertex_from[29]; u64 vertex_now, fragment_now; VertexPart* vs; FragmentPart* fs; PipeKey key; Pipe* pipe; bool restart, was_flat; u32 what;                // pipes.cpp owns them
    // what the command buffer has
    u64 state, sent_number; u32 unsent; bool in_pass, recorded; Dynamic sent; VkPipeline sent_pipe; u32 offsets[2]; VkDescriptorSet set; VkBuffer sent_index_buffer; VkIndexType sent_index_type;
    // descriptor sets, see set_for
    struct Set { u64 hash; VkDescriptorSet set; VkBuffer buffer; u32 used, first; }; std::vector<Set> sets; std::vector<VkDescriptorImageInfo> pictures; u32 set_count, set_used; VkBuffer set_buffer; u64 set_gone; bool new_pictures; struct Pool { VkDescriptorPool pool; u64 number; }; std::vector<Pool> pools; u32 pool;
    VertexBlock vblock; s32 formats[kAttributes]; bool values_old; FragmentBlock fblock, fsent; u32 fsent_constants; bool fblock_ok; VkBuffer fblock_buffer;
    // queries
    VkQueryPool queries; u32 next_slot, ready_chunk = ~0u; s32 active = -1; std::vector<u32> span; u64 span_number; std::unordered_map<u32, Report> reports; enum { ALWAYS, NEVER, ASK } condition; u32 condition_slot; VkBuffer condition_buffer; VkDeviceMemory condition_memory; u64 begun, carried; struct Asked { u32 report, where; }; std::vector<Asked> asked;
    PFN_vkCmdBeginConditionalRenderingEXT begin_condition; PFN_vkCmdEndConditionalRenderingEXT end_condition;
    // transfers
    std::vector<u32> words; struct Region { u32 offset, bytes; }; std::vector<Region> to_cpu; std::vector<u8> scratch;   // to_cpu: main memory the chip wrote since the CPU was last told
    VkImage none_image[2]; VkImageView none_view[4]; VkDeviceMemory none_memory[2]; VkSampler none_sampler, none_compare; bool none_ready;
};
static_assert(kTextures + kVertexTextures <= 32);
static constexpr u32 kSlots = 8192, kChunk = 512;                      // occlusion queries go round; a chunk is reset when it is entered
static Chip* chip;
template <class... T> static void once(bool& said, const char* format, T... x) { if (!said) { said = true; log(format, x...); } }
#define ONCE(...) do { static bool said_; once(said_, __VA_ARGS__); } while (0)

static u32 memory_type(u32 bits, VkMemoryPropertyFlags want) { VkPhysicalDeviceMemoryProperties p; vkGetPhysicalDeviceMemoryProperties(device.physical, &p); for (u32 i = 0; i < p.memoryTypeCount; i++) if (bits >> i & 1 && (p.memoryTypes[i].propertyFlags & want) == want) return i; return 0; }

// Picture for units that are off but read all the same: black, as 2D, cube and 3D
static void make_none(Chip& c) {
    for (u32 k = 0; k < 2; k++) {
        VkImageCreateInfo i{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO }; i.imageType = k ? VK_IMAGE_TYPE_3D : VK_IMAGE_TYPE_2D; i.format = VK_FORMAT_R8G8B8A8_UNORM; i.extent = { 1, 1, 1 }; i.mipLevels = 1; i.arrayLayers = k ? 1 : 6; i.samples = VK_SAMPLE_COUNT_1_BIT; i.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT; if (!k) i.flags = VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT;
        if (vkCreateImage(device.device, &i, nullptr, &c.none_image[k])) { ONCE("rsx: no image for units that are off"); return; } VkMemoryRequirements r; vkGetImageMemoryRequirements(device.device, c.none_image[k], &r); VkMemoryAllocateInfo a{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO }; a.allocationSize = r.size; a.memoryTypeIndex = memory_type(r.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        vkAllocateMemory(device.device, &a, nullptr, &c.none_memory[k]); vkBindImageMemory(device.device, c.none_image[k], c.none_memory[k], 0);
    }
    const VkImageViewType types[] = { VK_IMAGE_VIEW_TYPE_1D, VK_IMAGE_VIEW_TYPE_2D, VK_IMAGE_VIEW_TYPE_3D, VK_IMAGE_VIEW_TYPE_CUBE };
    for (u32 k = 1; k < 4; k++) { VkImageViewCreateInfo v{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO }; v.image = c.none_image[k == 2]; v.viewType = types[k]; v.format = VK_FORMAT_R8G8B8A8_UNORM; v.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, k == 3 ? 6u : 1u }; vkCreateImageView(device.device, &v, nullptr, &c.none_view[k]); }
    VkSamplerCreateInfo s{ VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO }; vkCreateSampler(device.device, &s, nullptr, &c.none_sampler);
}
static void clear_none(Chip& c) {                                     // recorded once, outside a pass
    if (c.none_ready || !c.none_image[1]) return; c.none_ready = true; render_end(); VkCommandBuffer b = commands(); VkClearColorValue black{};
    for (VkImage i : c.none_image) {
        VkImageMemoryBarrier2 m{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2 }; m.dstStageMask = VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT; m.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT; m.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL; m.srcQueueFamilyIndex = m.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED; m.image = i; m.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, VK_REMAINING_ARRAY_LAYERS };
        VkDependencyInfo d{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO }; d.imageMemoryBarrierCount = 1; d.pImageMemoryBarriers = &m; vkCmdPipelineBarrier2(b, &d); vkCmdClearColorImage(b, i, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &m.subresourceRange);
        m.srcStageMask = m.dstStageMask; m.srcAccessMask = m.dstAccessMask; m.oldLayout = m.newLayout; m.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL; m.dstStageMask = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT; m.dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT; vkCmdPipelineBarrier2(b, &d);
    }
}

// ---- pipelines
static VkPrimitiveTopology topology_class(VkPrimitiveTopology t) { return t == VK_PRIMITIVE_TOPOLOGY_POINT_LIST ? t : t == VK_PRIMITIVE_TOPOLOGY_LINE_LIST || t == VK_PRIMITIVE_TOPOLOGY_LINE_STRIP ? VK_PRIMITIVE_TOPOLOGY_LINE_LIST : VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST; }
static void target_key(Chip& c, PipeKey& k) {                         // as render_begin makes the pass out of `bound`
    for (u32 i = 0; i < kTargets; i++) if (c.bound.colour[i]) { k.targets = i + 1; k.formats[i] = c.bound.colour[i]->format; } if (const Image* z = c.bound.depth) { k.depth_format = z->format; k.stencil_format = z->aspects & VK_IMAGE_ASPECT_STENCIL_BIT ? z->format : VK_FORMAT_UNDEFINED; }
}
static u32 polygon_mode(const State& s) { bool front_gone = s(0x183C) & 1 && s(0x1830) == 0x404; u32 m = s(front_gone ? 0x182C : 0x1828); return m == 0x1B01 ? VK_POLYGON_MODE_LINE : m == 0x1B00 ? VK_POLYGON_MODE_POINT : VK_POLYGON_MODE_FILL; }   // Vulkan has one mode for both sides: that of the side that is seen
// A draw on the finished picture while the window has HDR (hdr.h): alpha is multiplied by what the draw leaves of the colours beneath it. Nothing else of the draw changes
static void sign_key(PipeKey& k) {
    if (k.logic) return; if (!(k.mask[0] & 7)) { k.mask[0] = 0; return; } if (!k.blend[0]) { k.blend[0] = 1; k.factors = 1; k.factors2 = 0; k.equations = 0x8006; }
    auto none = [](u32 f) { return f == 0x304 ? 0u : f == 0x305 ? 1u : f == 0x308 ? 0x302u : f; }; k.factors = none(k.factors & 0xFFFF); k.factors2 = none(k.factors2 & 0xFFFF);      // on the console the alpha beneath is 0
    u32 left = k.factors2; switch (left) { case 0x300: left = 0x302; break; case 0x301: left = 0x303; break; case 0x306: left = 1; break; case 0x307: left = 1; break; case 0x8001: left = 0x8003; break; case 0x8002: left = 0x8004; break; default: break; }      // a factor of colours: its like for alpha
    k.mask[0] |= 8; k.factors2 |= left << 16; k.equations = (k.equations & 0xFFFF) | 0x8006u << 16;
}
static void pipe_key(Chip& c, const State& s, PipeKey& k) {
    memset(&k, 0, sizeof k); k.vertex = c.vertex_now; k.fragment = c.fragment_now; target_key(c, k); k.topology = topology_class(c.geo.topology);
    if (k.topology == VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST && c.can.fillModeNonSolid) k.polygon = polygon_mode(s);
    u32 z = s(0x1D78); k.clamp = c.can.depthClamp && (!(z & 1) || z >> 4 & 1);                       // bit 0: cut at the near and far plane, bit 4: clamp
    if (s(0x374) & 1 && c.can.logicOp) k.logic = 16 | (s(0x378) & 15);                              // both count clear, and, and reverse, copy...
    u32 on = (s(0x310) & 1) | (s(0x36C) & 0xE); if (k.logic) on = 0; bool any = false;
    for (u32 i = 0; i < k.targets; i++) if (k.formats[i]) { k.mask[i] = (u8)colour_mask(s, i); k.blend[i] = (on >> i & 1) && k.mask[i]; any |= k.blend[i]; }
    if (any) { k.factors = s(0x314); k.factors2 = s(0x318); k.equations = s(0x320); }
    if (hdr_tracks(c.bound.colour[0])) sign_key(k);
    if (s(0x208) >> 12 & 15 && (s(0x1D7C) & 0x110 || s(0x1D7C) >> 16 != 0xFFFF)) ONCE("rsx: sample masks and alpha to coverage (%X) are not done", s(0x1D7C));   // a target with several samples is an image with that many pixels
}

// ---- dynamic state
static bool has_stencil(const Chip& c) { return c.bound.depth && c.bound.depth->aspects & VK_IMAGE_ASPECT_STENCIL_BIT; }
static void scissor(const Chip& c, const State& s, bool drawing, s32 (&to)[4]) {   // the chip never draws outside its scissor, its viewport rectangle (clears do) and the surface
    s32 x0 = 0, y0 = 0, x1 = (s32)c.bound.width, y1 = (s32)c.bound.height;
    for (u32 m : { 0x200u, 0x8C0u, 0xA00u }) { if (m == 0xA00 && !drawing) break; s32 x = s(m) & 0xFFFF, w = s(m) >> 16, y = s(m + 4) & 0xFFFF, h = s(m + 4) >> 16; x0 = std::max(x0, x); y0 = std::max(y0, y); x1 = std::min(x1, x + w); y1 = std::min(y1, y + h); }
    if (s(0x2BC)) ONCE("rsx: window clip rectangles (0x2BC = %X) are not used", s(0x2BC)); if (s(0x2B8)) ONCE("rsx: a window offset (%X) is not used", s(0x2B8));
    float sx = c.scale[0], sy = c.scale[1]; x1 = std::max(x0, x1); y1 = std::max(y0, y1);
    auto last = [](s32 v, float k, u32 all) { return std::min((s32)std::ceil((float)v * k), std::max(1, (s32)std::ceil((float)all * k - 0.5f))); };      // not behind the last pixel of the image, whose size is rounded (grown in surfaces.cpp): at 829 of 828.2 lines a clear went one line too far
    to[0] = (s32)std::floor(x0 * sx); to[1] = (s32)std::floor(y0 * sy); to[2] = std::max(0, last(x1, sx, c.bound.width) - to[0]); to[3] = std::max(0, last(y1, sy, c.bound.height) - to[1]);
}
static StencilSide stencil_side(const State& s, bool back) { u32 m = back ? 0x34C : 0x32C; return { (u32)stencil_op(s(m + 16)), (u32)stencil_op(s(m + 24)), (u32)stencil_op(s(m + 20)), (u32)compare_op(s(m + 4)), s(m + 12) & 0xFF, s(m) & 0xFF, s(m + 8) & 0xFF }; }
static void dynamic_state(const Chip& c, const State& s, Dynamic& d) {
    memset(&d, 0, sizeof d); float sx = c.scale[0], sy = c.scale[1]; d.viewport[0] = c.bound.width * sx; d.viewport[1] = c.bound.height * sy; if (upscale::ratio_now() > 0) fill_image(c.bound, d.viewport[0], d.viewport[1]); scissor(c, s, true, d.scissor);
    VkPrimitiveTopology t = topology_class(c.geo.topology); bool lines = t == VK_PRIMITIVE_TOPOLOGY_LINE_LIST, points = t == VK_PRIMITIVE_TOPOLOGY_POINT_LIST; u32 mode = lines || points ? 0 : polygon_mode(s); d.topology = c.geo.topology; d.restart = c.geo.restart && (t != c.geo.topology);
    d.line = c.can.wideLines ? std::clamp((s(0x3B8) & 0x1FF) / 8.0f * sy, c.limits.lineWidthRange[0], c.limits.lineWidthRange[1]) : 1;                              // in eighths
    d.front = s(0x1834) == 0x900 ? VK_FRONT_FACE_CLOCKWISE : VK_FRONT_FACE_COUNTER_CLOCKWISE;                                       // both look at the finished picture
    u32 cull = s(0x1830); if (s(0x183C) & 1) d.cull = cull == 0x404 ? VK_CULL_MODE_FRONT_BIT : cull == 0x405 ? VK_CULL_MODE_BACK_BIT : cull == 0x408 ? VK_CULL_MODE_FRONT_AND_BACK : VK_CULL_MODE_NONE;
    if (c.bound.depth) {
        d.depth_test = s(0xA74) & 1; d.depth_write = d.depth_test && s(0xA70) & 1; d.depth_compare = compare_op(s(0xA6C));
        d.bounds_test = c.can.depthBounds && s(0x380) & 1; if (d.bounds_test) { d.bounds[0] = std::clamp(s.f(0x384), 0.0f, 1.0f); d.bounds[1] = std::clamp(s.f(0x388), 0.0f, 1.0f); }
        d.bias_on = !lines && !points && s(mode == VK_POLYGON_MODE_LINE ? 0xA64 : mode == VK_POLYGON_MODE_POINT ? 0xA60 : 0xA68) & 1;
        if (d.bias_on) { d.bias[0] = s.f(0xA7C) * 0.5f; d.bias[1] = s.f(0xA78) * sy; if ((s(0x208) >> 5 & 7) == 1 && c.bound.depth->format != VK_FORMAT_D16_UNORM) d.bias[0] *= 256; }   // the chip counts in halves of the smallest step (envytools, nouveau); slopes shrink when there are more pixels
    }
    if (has_stencil(c) && s(0x328) & 1) { d.stencil_on = 1; d.side[0] = stencil_side(s, false); d.side[1] = s(0x348) & 1 ? stencil_side(s, true) : d.side[0]; }
    u32 x = s(0x31C), f = s(0x208) & 31; if (float_target(f)) { d.blend[0] = half(x & 0xFFFF); d.blend[1] = half(x >> 16); d.blend[2] = half(s(0x37C) & 0xFFFF); d.blend[3] = half(s(0x37C) >> 16); } else { d.blend[0] = (x >> 16 & 255) / 255.f; d.blend[1] = (x >> 8 & 255) / 255.f; d.blend[2] = (x & 255) / 255.f; d.blend[3] = (x >> 24) / 255.f; }
}
static void send_dynamic(Chip& c, VkCommandBuffer b, const Dynamic& d, bool all) {
    const Dynamic& o = c.sent; const StencilSide &f = d.side[0], &k = d.side[1], &of = o.side[0], &ok = o.side[1]; const VkStencilFaceFlags both = VK_STENCIL_FACE_FRONT_AND_BACK;
    if (all || memcmp(d.viewport, o.viewport, sizeof d.viewport) || d.from != o.from || d.low != o.low) { VkViewport v{ d.from, d.low + d.viewport[1], d.viewport[0], -d.viewport[1], 0, 1 }; vkCmdSetViewport(b, 0, 1, &v); }       // y turned: Vulkan counts from the top, clip space from the bottom
    if (all || memcmp(d.scissor, o.scissor, sizeof d.scissor)) { VkRect2D r{ { d.scissor[0], d.scissor[1] }, { (u32)d.scissor[2], (u32)d.scissor[3] } }; vkCmdSetScissor(b, 0, 1, &r); }
    if (all || d.line != o.line) vkCmdSetLineWidth(b, d.line); if (all || d.cull != o.cull) vkCmdSetCullMode(b, d.cull); if (all || d.front != o.front) vkCmdSetFrontFace(b, (VkFrontFace)d.front); if (all || d.topology != o.topology) vkCmdSetPrimitiveTopology(b, (VkPrimitiveTopology)d.topology); if (all || d.restart != o.restart) vkCmdSetPrimitiveRestartEnable(b, d.restart);
    if (all || d.depth_test != o.depth_test) vkCmdSetDepthTestEnable(b, d.depth_test); if (all || d.depth_write != o.depth_write) vkCmdSetDepthWriteEnable(b, d.depth_write); if (all || d.depth_compare != o.depth_compare) vkCmdSetDepthCompareOp(b, (VkCompareOp)d.depth_compare);
    if (all || d.bounds_test != o.bounds_test) vkCmdSetDepthBoundsTestEnable(b, d.bounds_test); if (all || memcmp(d.bounds, o.bounds, sizeof d.bounds)) vkCmdSetDepthBounds(b, d.bounds[0], d.bounds[1]);
    if (all || d.bias_on != o.bias_on) vkCmdSetDepthBiasEnable(b, d.bias_on); if (all || memcmp(d.bias, o.bias, sizeof d.bias)) vkCmdSetDepthBias(b, d.bias[0], 0, d.bias[1]); if (all || memcmp(d.blend, o.blend, sizeof d.blend)) vkCmdSetBlendConstants(b, d.blend);
    if (all || d.stencil_on != o.stencil_on) vkCmdSetStencilTestEnable(b, d.stencil_on);
    if (all || !(f == of && k == ok)) {
        vkCmdSetStencilOp(b, VK_STENCIL_FACE_FRONT_BIT, (VkStencilOp)f.fail, (VkStencilOp)f.pass, (VkStencilOp)f.depth_fail, (VkCompareOp)f.compare); vkCmdSetStencilOp(b, VK_STENCIL_FACE_BACK_BIT, (VkStencilOp)k.fail, (VkStencilOp)k.pass, (VkStencilOp)k.depth_fail, (VkCompareOp)k.compare);
        if (f == k) { vkCmdSetStencilCompareMask(b, both, f.read); vkCmdSetStencilWriteMask(b, both, f.write); vkCmdSetStencilReference(b, both, f.reference); }
        else for (u32 i = 0; i < 2; i++) { VkStencilFaceFlags face = i ? VK_STENCIL_FACE_BACK_BIT : VK_STENCIL_FACE_FRONT_BIT; vkCmdSetStencilCompareMask(b, face, d.side[i].read); vkCmdSetStencilWriteMask(b, face, d.side[i].write); vkCmdSetStencilReference(b, face, d.side[i].reference); }
    }
    c.sent = d;
}

// ---- counted pixels
static void send(Chip& c, std::source_location from = std::source_location::current()) { render_end(from); c.recorded = false; submit(); }
static bool resolve(Chip& c, Report& r, bool wait) {
    if (r.known) return true; if (wait) { if (r.number >= recording_number()) send(c); wait_done(r.number); } else if (!is_done(r.number)) return false;
    u64 sum = 0, x; for (u32 k : r.slots) { x = 0; if (vkGetQueryPoolResults(device.device, c.queries, k, 1, 8, &x, 8, VK_QUERY_RESULT_64_BIT)) return false; sum += x; } r.value = sum; r.known = r.ever = true; return true;
}
static void begin_query(Chip& c, VkCommandBuffer b) { c.active = (s32)c.next_slot; vkCmdBeginQuery(b, c.queries, c.next_slot, c.can.occlusionQueryPrecise ? VK_QUERY_CONTROL_PRECISE_BIT : 0); c.span.push_back(c.next_slot); c.span_number = recording_number(); c.next_slot = (c.next_slot + 1) % kSlots; c.begun++; chip_stats.queries++; }
static void end_query(Chip& c) { if (c.active >= 0) { vkCmdEndQuery(commands(), c.queries, (u32)c.active); c.active = -1; } }
static void room_for_query(Chip& c) {                                 // before the pass begins: a chunk is reset when the first query needs it, which is not allowed inside
    u32 k = c.next_slot / kChunk; if (k == c.ready_chunk) return; for (auto& [o, r] : c.reports) if (!r.known && std::any_of(r.slots.begin(), r.slots.end(), [&](u32 x) { return x / kChunk == k; })) resolve(c, r, true);
    render_end(); vkCmdResetQueryPool(commands(), c.queries, k * kChunk, kChunk); c.ready_chunk = k;
}
// The answers of the chip go into the buffer that conditional drawing looks at. A copy is not allowed inside a pass, so it ends the pass, and a pass costs the card 0.01 ms in 4K: a game that asks about 400 boxes and then draws 400 things had 400 passes more,
// half of the card's time. So everything that was counted and not carried over yet goes along at once, and the next conditions find their answer there. begun: how many counts were begun in all (slot = begun % kSlots), carried: up to which of them the buffer has them.
// Slots of a chunk that was reset (room_for_query) and not used since would never be ready: what lies further back than the ring without one chunk is left out; whoever still needs such an answer was resolved before the reset
static void carry_answers(Chip& c, u32 at) {
    static const bool one = getenv("TMX_ONE_ANSWER") != nullptr;      // test: as before, each by itself
    const u64 age = (c.begun - 1 - at) % kSlots, which = c.begun - 1 - age; if (!one && which < c.carried) return;
    render_end(); VkCommandBuffer b = commands(); u64 from = one ? which : std::max(c.carried, c.begun > kSlots - kChunk ? c.begun - (kSlots - kChunk) : 0), to = one ? which + 1 : c.begun; if (which < from) from = which;
    VkBufferMemoryBarrier2 m{ VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2 }; m.srcQueueFamilyIndex = m.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED; m.buffer = c.condition_buffer; m.size = VK_WHOLE_SIZE; VkDependencyInfo d{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO }; d.bufferMemoryBarrierCount = 1; d.pBufferMemoryBarriers = &m;
    for (u64 k = from; k < to;) { const u32 first = (u32)(k % kSlots), n = (u32)std::min<u64>(to - k, kSlots - first); vkCmdCopyQueryPoolResults(b, c.queries, first, n, c.condition_buffer, first * 4, 4, VK_QUERY_RESULT_WAIT_BIT); k += n; }
    m.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT; m.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT; m.dstStageMask = VK_PIPELINE_STAGE_2_CONDITIONAL_RENDERING_BIT_EXT; m.dstAccessMask = VK_ACCESS_2_CONDITIONAL_RENDERING_READ_BIT_EXT; vkCmdPipelineBarrier2(b, &d);
    if (!one) c.carried = to; c.recorded = true; chip_stats.carried++;
}
static void set_condition(Chip& c, u32 x) {
    c.condition = Chip::ALWAYS; if (x >> 24 != 2) { if (x >> 24 != 1) ONCE("rsx: condition for drawing %X is not known", x); return; }
    auto i = c.reports.find(x & 0xFFFFFF); if (i == c.reports.end()) return; Report& r = i->second;
    if (!resolve(c, r, false)) {
        if (r.slots.empty()) { c.condition = Chip::NEVER; return; }
        if (r.slots.size() == 1 && c.begin_condition) {               // the chip looks for itself: no waiting
            const u32 at = r.slots[0]; step_mark("answers for the card itself"); carry_answers(c, at); c.condition = Chip::ASK; c.condition_slot = at; return;
        }
        chip_stats.waits++; snprintf(pass_why, sizeof pass_why, "condition: %u parts, number %d of %d", (u32)r.slots.size(), (int)(recording_number() - r.number), (int)c.next_slot); if (!resolve(c, r, true)) return;
    }
    c.condition = r.value ? Chip::ALWAYS : Chip::NEVER;
}

static void to_cpu(Chip& c, u32 offset, u32 bytes) {                  // main memory the chip wrote: the CPU or an SPU will read it after the next label. Copies come in strips, so what touches is joined
    u32 end = offset + bytes; for (size_t i = 0; i < c.to_cpu.size();) { auto r = c.to_cpu[i]; if (offset > r.offset + r.bytes || r.offset > end) { i++; continue; } offset = std::min(offset, r.offset); end = std::max(end, r.offset + r.bytes); c.to_cpu.erase(c.to_cpu.begin() + i); i = 0; } c.to_cpu.push_back({ offset, end - offset });
}

// ---- draws
static bool same(const Bound& a, const Bound& b) { return !memcmp(a.colour, b.colour, sizeof a.colour) && a.depth == b.depth && a.width == b.width && a.height == b.height && a.colours == b.colours; }
static void pass_ends() { if (!chip) return; Chip& c = *chip; if (c.active >= 0) { vkCmdEndQuery(commands(), c.queries, (u32)c.active); c.active = -1; } c.in_pass = false; }
static bool fresh(const Chip& c) { return c.state != state_number(); }  // the command buffer knows nothing of ours
static VkCommandBuffer open_pass(Chip& c) { render_begin(c.bound); if (!c.in_pass) { c.in_pass = true; chip_stats.passes++; } return commands(); }
static void leave_pass(Chip& c) { if (chip_watch && c.have_targets && c.touched) chip_watch(2, c.bound); if (c.in_pass) render_end(); }
// A game that draws only depth (a shadow) may leave the colour target at the same place, with every component masked: then the depth is what that memory gets. With a component written it is the colour, and depth is off
static bool depth_alone(const State& s, bool depth, bool colour) { return depth && !colour && s(0x220) == 1 && s(0x210) == s(0x214) && s(0x194) == s(0x198); }
static bool targets(Chip& c, const State& s, bool depth, bool colour, u32 anew = 0) {   // colour: something of the first target can be written. depth: this draw looks at it. Once it is there it stays until the target changes, so that a pass is not cut into pieces
    const bool alone = depth_alone(s, depth, colour); if (!(c.dirty & TARGETS) && (c.with_depth || !depth) && alone == c.depth_alone) return c.have_targets; c.depth_alone = alone; c.with_depth = depth || (c.with_depth && !(c.dirty & TARGETS)); c.dirty &= ~TARGETS;
    Bound n{}; bool ok = bind_targets(s, n, alone ? 16 : 15 | (c.with_depth ? 16 : 0), anew) && (n.depth || n.colour[0] || n.colour[1] || n.colour[2] || n.colour[3]); if (ok && !n.colour[0] && n.colour[1] && s(0x220) == 2) { n.colour[0] = n.colour[1]; n.colour[1] = nullptr; n.colours = 1; }     // only target B: the program's first output goes there
    if (!c.have_targets || !ok || !same(n, c.bound)) { leave_pass(c); c.touched = false; c.unit_bound = 0; } c.bound = n; c.dirty |= STATE; c.unit_apart = 0; c.have_targets = ok; if (const bool l = ok && light_is_side(n.colour[0]); l != light_target) { light_target = l; c.dirty |= FRAGMENT; c.values_old = true; } if (!ok) { ONCE("rsx: no surface to draw on (target %X, format %X)", s(0x220), s(0x208)); return false; }
    render_scale(c.bound, c.scale[0], c.scale[1]); u32 rows = ((s(0x204) >> 16) + (s(0x204) & 0xFFFF)) * (s(0x208) >> 12 & 15 ? 2 : 1), t = s(0x220); static const u32 where[kTargets + 1][3] = { { 0x194, 0x210, 0x20C }, { 0x18C, 0x218, 0x21C }, { 0x1B4, 0x288, 0x280 }, { 0x1B8, 0x28C, 0x284 }, { 0x198, 0x214, 0x22C } };
    for (u32 i = 0; i <= kTargets; i++) { bool on = i == kTargets ? n.depth != nullptr : i == 0 ? t == 1 || t >> 4 : i == 1 ? t == 2 || t >> 4 : t >> 4 && t >> (i - 1) & 1 && (i < 3 || t >> 3 & 1); u32 at = s(where[i][1]); c.range[i] = { space_of(s(where[i][0])), at, on ? at + (s(where[i][2]) & 0xFFFF) * rows : at }; } return true;
}
static void after_drawing(Chip& c, u32 what, const s32 (&area)[4]) { // what: bits 0..3 colour targets, 4 depth and stencil, 5 and of these only the stencil. area: the scissor
    if (!what) return; drawn(c.bound, what, area); for (auto& r : c.range) if (r.space == MAIN && r.end > r.begin) to_cpu(c, r.begin, r.end - r.begin);
    for (u32 m = c.unit_bound & ~c.unit_apart; m; m &= m - 1) { const u32 i = (u32)std::countr_zero(m); const Unit& u = c.unit[i]; bool apart = true; if (u.on) for (auto& r : c.range) if (u.info.space == r.space && u.info.offset < r.end && r.begin < u.info.offset + u.info.bytes) { apart = false; c.unit_bound &= ~(1u << i); } if (apart) c.unit_apart |= 1u << i; }      // it reads what it draws on: the next draw must see what this one did
}
static void changed_outside(Chip& c) { c.dirty |= TARGETS; c.unit_bound = 0; }          // memory or images may have changed: ask surfaces.cpp again about everything
static bool unit_info(Chip& c, const State& s, u32 i) {               // true: its kind changed
    Unit& u = c.unit[i]; bool vertex = i >= kTextures; TextureKind was = u.kind; u.on = texture_info(s, vertex ? i - kTextures : i, vertex, u.info); u.kind = u.on ? u.info.kind : TextureKind{ VK_IMAGE_VIEW_TYPE_2D, false, false, false }; c.unit_bound &= ~(1u << i); c.unit_apart &= ~(1u << i); return !(was == u.kind);
}
static bool vertex_as_before(Chip& c, const State& s) {
    u32 r[29], n = 0; r[n++] = c.programs; for (u32 m : { 0x1EA0u, 0x1478u, 0x1FF4u, 0x1FF8u }) r[n++] = s(m); for (u32 k = 0; k < kAttributes; k++) { u32 f = s(0x1740 + k * 4); r[n++] = (f & 0xFF) | (f >> 16 ? 0x100 : 0); }
    for (u32 t = 0; t < kVertexTextures; t++) { r[n++] = s(0x90C + t * 32) >> 31; r[n++] = s(0x904 + t * 32) & 0x40F4; } if (c.vs && !memcmp(r, c.vertex_from, sizeof r)) return true; memcpy(c.vertex_from, r, sizeof r); return false;
}
// The game may put another program in the place of one that was sent (GameFunctions::vertex_program). Asked again whenever other words were sent, so what it says may change at any time
static void other_program(const State& s) { alignas(16) static u32 to[kProgram][4]; s.other = nullptr; if (game.vertex_program && game.vertex_program(s, to)) s.other = to; }
static bool shaders(Chip& c, const State& s) {
    c.values_old |= c.unit_dirty || c.dirty & (VERTEX | FRAGMENT);
    if (u32 d = c.unit_dirty) { c.unit_dirty = 0; for (u32 i = 0; i < kTextures + kVertexTextures; i++) if (d >> i & 1 && unit_info(c, s, i)) c.dirty |= i < kTextures ? FRAGMENT : VERTEX; }
    if (c.dirty & VERTEX) {
        c.dirty &= ~VERTEX; bool before = vertex_as_before(c, s); if (!before) other_program(s); u64 k = before ? c.vertex_now : vertex_key(s); chip_stats.vertex_keys += !before; if (k != c.vertex_now || !c.vs) { Ticks t{ chip_stats.translating }; c.vs = vertex_part(s, k); c.vertex_now = k; if (c.vs->reads.empty()) vertex_constants(s, c.vs->reads); if (moves_on && !c.vs->place.known) vertex_place(s, c.vs->place); }
    }
    if (c.dirty & FRAGMENT) {
        c.dirty &= ~FRAGMENT; for (u32 i = 0; i < kTextures; i++) { c.kinds[i] = c.unit[i].kind; if (c.unit[i].on && c.kinds[i].compare && c.kinds[i].type == VK_IMAGE_VIEW_TYPE_CUBE) ONCE("rsx: unit %u compares with the depth in a cube, which is not written: if a shader reads it, that light is wrong", i); } std::span<const TextureKind, kTextures> kinds(c.kinds); u64 k = fragment_key(s, kinds); chip_stats.fragment_keys++;
        if (k != c.fragment_now || !c.fs) { Ticks t{ chip_stats.translating }; c.fs = fragment_part(s, kinds, k); c.fragment_now = k; }
    }
    return !c.vs->module.bad && !c.fs->module.bad;
}
static u32 units_used(const Chip& c) { return (c.fs->info.textures & 0xFFFF) | (c.vs->info.textures & 15) << kTextures; }
static void textures(Chip& c, const State& s, u32 used) {
    if (const bool fine = cut_outs_fine.load(std::memory_order_relaxed) && cut_out(s); fine != c.fine) { c.fine = fine; c.unit_bound &= ~0xFFFFu; }      // the same picture is looked up in another way
    auto components = [&](u32 i) { const u32 x = i < kTextures ? c.fs->info.components[i] : 15; return x ? x : 15; };
    if (c.fs != c.units_for) { c.units_for = c.fs; for (u32 m = used & c.unit_bound; m; m &= m - 1) { const u32 i = (u32)std::countr_zero(m); if (components(i) & ~c.unit_components[i]) c.unit_bound &= ~(1u << i); } }      // another program may look at more of a picture
    for (u32 m = used & ~c.unit_bound; m; m &= m - 1) {
        const u32 i = (u32)std::countr_zero(m); Unit& u = c.unit[i]; bool vertex = i >= kTextures; chip_stats.texture_binds++; const VkDescriptorImageInfo was = u.image;
        if (!u.on || !bind_texture(s, vertex ? i - kTextures : i, vertex, u.info, u.image, components(i))) { if (u.on) ONCE("rsx: a texture (%u, format %X at %X) is not there", i, u.info.chip_format, u.info.offset); clear_none(c); u32 v = u.kind.type == VK_IMAGE_VIEW_TYPE_3D ? 2 : u.kind.type == VK_IMAGE_VIEW_TYPE_CUBE ? 3 : 1; u.image = { c.none_sampler, c.none_view[v], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL }; }
        c.unit_bound |= 1u << i; c.unit_components[i] = (u8)components(i); c.new_pictures |= was.imageView != u.image.imageView || was.sampler != u.image.sampler || was.imageLayout != u.image.imageLayout;
    }
}
// The pictures of a draw are a descriptor set that is written once and found again as long as these pictures are used together; the two blocks are only places in the ring (dynamic offsets), and the vertices are looked up in the whole ring.
// So a draw with the same pictures as the last one sends two numbers. When a pool is full, or something was destroyed whose name may come again, all is found anew; a pool is emptied when the card is done with it.
static constexpr u32 kSets = 4096;
static void forget_sets(Chip& c) { c.sets.assign(kSets * 2, {}); c.pictures.clear(); c.set_gone = handles_gone; c.set = VK_NULL_HANDLE; }
static void next_pool(Chip& c) {
    if (!c.pools.empty()) c.pools[c.pool].number = recording_number(); c.set_count = 0; for (u32 i = 0; i < c.pools.size(); i++) if (is_done(c.pools[i].number)) { c.pool = i; vkResetDescriptorPool(device.device, c.pools[i].pool, 0); return; }
    const VkDescriptorPoolSize n[] = { { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, kSets * 2 }, { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, kSets }, { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, kSets * (kTextures + kVertexTextures) } }; VkDescriptorPoolCreateInfo i{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO }; i.maxSets = kSets; i.poolSizeCount = 3; i.pPoolSizes = n;
    Chip::Pool p{}; if (VkResult r = vkCreateDescriptorPool(device.device, &i, nullptr, &p.pool)) log("rsx: no room for descriptors (%d)", r); c.pool = (u32)c.pools.size(); c.pools.push_back(p);
}
static void set_for(Chip& c, u32 used, const Room& r, VkDeviceSize bytes) {
    if (c.set && !c.new_pictures && used == c.set_used && r.buffer == c.set_buffer && c.set_gone == handles_gone) return; if (c.set_gone != handles_gone || c.sets.empty()) forget_sets(c); c.new_pictures = false; c.set_used = used; c.set_buffer = r.buffer;
    u64 h = (u64)r.buffer ^ (u64)used << 32; for (u32 m = used; m; m &= m - 1) { const VkDescriptorImageInfo& x = c.unit[std::countr_zero(m)].image; h = (h ^ (u64)x.imageView) * 0x9E3779B97F4A7C15ull; h ^= h >> 29 ^ (u64)x.sampler; h *= 0xC2B2AE3D27D4EB4Full; h ^= h >> 32 ^ x.imageLayout; }
    auto same = [&](const Chip::Set& s) { if (s.hash != h || s.used != used || s.buffer != r.buffer) return false; u32 k = s.first; for (u32 m = used; m; m &= m - 1, k++) { const VkDescriptorImageInfo &x = c.unit[std::countr_zero(m)].image, &y = c.pictures[k]; if (x.imageView != y.imageView || x.sampler != y.sampler || x.imageLayout != y.imageLayout) return false; } return true; };
    u32 at = (u32)h & (kSets * 2 - 1); for (; c.sets[at].set; at = (at + 1) & (kSets * 2 - 1)) if (same(c.sets[at])) { c.set = c.sets[at].set; return; }
    if (c.pools.empty() || c.set_count == kSets) { next_pool(c); forget_sets(c); at = (u32)h & (kSets * 2 - 1); }
    Chip::Set s{ h, VK_NULL_HANDLE, r.buffer, used, (u32)c.pictures.size() }; VkDescriptorSetAllocateInfo i{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO }; i.descriptorPool = c.pools[c.pool].pool; i.descriptorSetCount = 1; i.pSetLayouts = &device.layout; if (VkResult e = vkAllocateDescriptorSets(device.device, &i, &s.set)) { ONCE("rsx: no descriptor set (%d)", e); return; }
    const VkDescriptorBufferInfo b[3] = { { r.buffer, 0, sizeof(VertexBlock) }, { r.buffer, 0, sizeof(FragmentBlock) }, { r.buffer, 0, room_size(r, bytes) } }; VkWriteDescriptorSet w[3 + kTextures + kVertexTextures]; u32 n = 0;
    auto write = [&](u32 binding, VkDescriptorType type) -> VkWriteDescriptorSet& { VkWriteDescriptorSet& x = w[n++]; x = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET }; x.dstSet = s.set; x.dstBinding = binding; x.descriptorCount = 1; x.descriptorType = type; return x; };
    for (u32 k = 0; k < 3; k++) write(k, k == 2 ? VK_DESCRIPTOR_TYPE_STORAGE_BUFFER : VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC).pBufferInfo = &b[k]; for (u32 m = used; m; m &= m - 1) { const u32 k = (u32)std::countr_zero(m); c.pictures.push_back(c.unit[k].image); write(3 + k, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER).pImageInfo = &c.unit[k].image; }
    vkUpdateDescriptorSets(device.device, n, w, 0, nullptr); chip_stats.descriptors += n; c.set_count++; c.sets[at] = s; c.set = s.set;
}
static void send_early(Chip& c) {                                     // at the start of a draw, before anything of it is in the ring. New targets: after a few draws; in the middle of a pass only after many
    static const u32 every = [] { const char* e = getenv("TMX_EARLY"); return e ? (u32)atoi(e) :
#ifdef __linux__
        512u;                                                         // Steam Deck: every submission takes 0.07 ms, and the card, which has two pictures to do, does not wait for the first of it
#else
        128u;
#endif
    }(); u32 n = ++c.unsent; if (c.sent_number != recording_number()) { c.sent_number = recording_number(); c.unsent = 1; return; }
    if (every && n >= (c.in_pass ? every * 4 : every)) { send(c); c.sent_number = recording_number(); c.unsent = 1; chip_stats.early++; }
}
static bool looks_at_depth(const State& s) { return (s(0xA74) | s(0x328) | s(0x380)) & 1; }
static float aa_across(const Chip& c) { return c.s && ((*c.s)(0x208) >> 12 & 15) ? 2.f : 1.f; }
static bool scene_draw(const Chip& c, const State& s) { return c.bound.width == 1280 && c.bound.height == 720 && (scene_two_samples ? s(0x208) >> 12 & 15 : scene_marked && scene_open()); }      // it goes into the scene
static bool shaken(const Chip& c, const State& s) { return upscale::shake.x != 0 && scene_draw(c, s); }
static float shifted(const Chip& c, u32 k) { if (!scene_two_samples && !scene_marked) return 0; const float x = (float)c.bound.width * c.scale[0] / (float)std::max(1.f, aa_across(c)); return k ? -2 * upscale::shake.y / ((float)c.bound.height * c.scale[1]) : 2 * upscale::shake.x / x; }      // of the whole picture, by a part of a pixel of the scene
static void fill_vertex(Chip& c, const State& s) {
    VertexBlock& v = c.vblock; memcpy(v.attribute, c.geo.attribute, sizeof v.attribute); memcpy(v.current, c.geo.current, sizeof v.current); viewport(s, c.bound.width, c.bound.height, v);
    // For an upscaler the whole scene is shifted by a part of a pixel, each picture another one. All its draws, the triangles over the whole picture too: they find their pixels by the place on the screen and take only the ray of the view from the
    // corners, and that has to be shifted with the rest. Smoke is drawn at half the size into the same pictures: half the way there
    if (upscale::shake.x != 0 && of_the_scene(c.bound)) { const float half = 1280.f > std::abs(s.f(0xA30)) * 3 ? 0.5f : 1; v.clip_offset[0] += 2 * upscale::shake.x * half / ((float)c.bound.width * c.scale[0]); v.clip_offset[1] -= 2 * upscale::shake.y * half / ((float)c.bound.height * c.scale[1]); }
    if (shaken(c, s)) { v.clip_offset[0] += shifted(c, 0); v.clip_offset[1] += shifted(c, 1); }
    v.first_index = c.geo.first_index; v.base_index = (s32)s(0x173C); v.frequency_modulo = s(0x1FC0); v.point_size = s.f(0x1EE0) * c.scale[1];       // the rest: fill_fragment
}
static u32 fill_fragment(Chip& c, const State& s) {                   // returns the number of constants
    FragmentBlock& f = c.fblock; u32 n = (u32)std::min<size_t>(c.fs->info.constants.size(), 512); if (n) fragment_constants(s, c.fs->info, f.constants); float sx = c.scale[0], sy = c.scale[1];
    if (c.values_old) {                                               // what depends on units and on the registers behind the programs' numbers only
        c.values_old = false; for (u32 i = 0; i < kTextures; i++) { const Unit& u = c.unit[i]; bool raw = u.on && u.info.unnormalised; f.texture_scale[i][0] = raw && u.info.width ? 1.0f / u.info.width : 1; f.texture_scale[i][1] = raw && u.info.height ? 1.0f / u.info.height : 1; f.texture_scale[i][2] = u.kind.type != VK_IMAGE_VIEW_TYPE_3D ? (float)u.kind.compare : raw && u.info.depth ? 1.0f / u.info.depth : 1; f.texture_scale[i][3] = 1; if (u.on && u.kind.compare && ((u.info.chip_format & 0xFF) == 0x91 || (u.info.chip_format & 0xFF) == 0x93)) { f.texture_scale[i][2] += 4; static bool told; if (!told) { told = true; log("graphics: this game compares with depths in floats (format %X)", u.info.chip_format & 0xFF); } } }
        general_values(s, std::span<const TextureKind, kTextures>(c.kinds), c.vblock, f); for (u32 a = 0; a < kAttributes; a++) c.formats[a] = c.vblock.attribute[a][3];
    }
    for (u32 a = 0; a < kAttributes; a++) c.vblock.attribute[a][3] = c.formats[a];
    u32 w = s(0x1D88); bool bottom = w >> 12 & 1; float whole = w >> 16 & 1 ? 0.5f : 0.0f; f.position_scale[0] = 1 / sx; f.position_scale[1] = (bottom ? -1 : 1) / sy; f.position_scale[2] = -whole; f.position_scale[3] = (bottom ? (float)(w & 0xFFF) : 0) - whole;   // height, where row 0 is, whether pixels sit at whole numbers
    f.fog[0] = (float)s(0x8CC); f.fog[1] = s.f(0x8D0); f.fog[2] = s.f(0x8D4); u32 a = s(0x30C), t = s(0x208) & 31; f.alpha_reference = t == 11 ? half(a & 0xFFFF) : float_target(t) ? s.f(0x30C) : (a & 0xFF) / 255.0f; if (!float_target(t)) { u32 how = s(0x308) & 7, r = a & 0xFF; if (!r && (how == 1 || how == 6)) f.alpha_reference = -1e30f; if (r == 255 && (how == 3 || how == 4)) f.alpha_reference = 1e30f; }   // such a target knows nothing below 0 or above 1
    f.fog[3] = 0; if (scene_glow && light_target && hdr::active && s(0x310) & 1 && (s(0x318) & 0xFFFF) == 1 && (s(0x320) & 0xFFFF) == 0x8006) { const float k = hdr::wish.look == hdr::FAITHFUL ? 0.f : hdr::wish.look == hdr::STRONG ? 7.f : 3.f; f.fog[3] = (s(0x314) & 0xFFFF) == 0x302 ? -k : k; }      // light that is added
    f.stipple = s(0x147C) & 1; return n;
}
// Tests: how much a faster drawing thread could bring. TMX_SLOW_DRAW=NS makes every draw so many nanoseconds longer: as the picture's time follows, so it would the other way. TMX_SKIP_DRAW=SECONDS: from then on nothing is drawn at all, the most that can be won
static void draw_test(bool& skip) {
    static const long long begun = std::chrono::steady_clock::now().time_since_epoch().count(); auto passed = [] { return (double)(std::chrono::steady_clock::now().time_since_epoch().count() - begun) * std::chrono::steady_clock::period::num / std::chrono::steady_clock::period::den; };
    static const double slow = [] { const char* e = getenv("TMX_SLOW_DRAW"); return e ? atof(e) / 1e9 : 0; }(), from = [] { const char* e = getenv("TMX_SKIP_DRAW"); return e ? atof(e) : 1e9; }();
    if (slow > 0) { const double until = passed() + slow; while (passed() < until) _mm_pause(); } if (from < 1e9) { static bool now; static u32 n; if (!now && ++n % 256 == 0) now = passed() > from; skip = now; }
}
// The draw was a filter over the finished picture (hdr_filter in hdr_window.h): the same draw once more, for the light
static bool draw(Chip& c, State& s, bool again = false);
static void light_too(Chip& c, State& s, u32 used) {
    Image* target = nullptr; VkDescriptorImageInfo light{}; u32 which = 0; for (u32 m = used & 0xFFFF; m && !which; m &= m - 1) { const u32 i = (u32)std::countr_zero(m); if (hdr_filter(c.bound, c.unit[i].image.imageView, target, light)) which = 1u << i; } if (!which) return; bool made = false;
    if (target) {
        const VkImageView scene = c.unit[std::countr_zero(which)].image.imageView; const Bound was = c.bound; leave_pass(c); c.bound.colour[0] = target; for (u32 m = used & 0xFFFF; m; m &= m - 1) if (VkDescriptorImageInfo& u = c.unit[std::countr_zero(m)].image; u.imageView == scene) { u.imageView = light.imageView; u.imageLayout = light.imageLayout; }
        c.new_pictures = true; c.dirty |= STATE; made = draw(c, s, true); leave_pass(c); c.bound = was;
    }
    leave_pass(c); hdr_filtered(made); c.new_pictures = true; c.unit_bound = 0; c.dirty |= TARGETS | STATE;
}
// The draw has taken the finished scene on (light_scene.inc): the same draw once more, for its light above white. Before after_drawing, which may already hand the scene to an upscaler
static void scene_light_too(Chip& c, State& s, u32 used) {
    Image* target = nullptr; VkDescriptorImageInfo light{}; int step = 0; u32 which = 0; for (u32 m = used & 0xFFFF; m && !step; m &= m - 1) { which = (u32)std::countr_zero(m); step = light_step(c.bound, c.unit[which].image.imageView, target, light); } if (!step) return; const bool other = light.imageView != VK_NULL_HANDLE;
    const VkImageView scene = c.unit[which].image.imageView; const Bound was = c.bound; const u32 what = c.what; leave_pass(c); c.bound.colour[0] = target; if (other) for (u32 m = used & 0xFFFF; m; m &= m - 1) if (VkDescriptorImageInfo& u = c.unit[std::countr_zero(m)].image; u.imageView == scene) { u.imageView = light.imageView; u.imageLayout = light.imageLayout; }
    c.new_pictures = true; c.dirty |= STATE; const bool made = draw(c, s, true); leave_pass(c); c.bound = was; c.what = what; light_stepped(step, c.bound, made); c.new_pictures = true; c.unit_bound = 0; c.dirty |= TARGETS | STATE;
}
static u64 steps_base; static bool draw(Chip& c, State& s, bool again) {
    static const bool test = getenv("TMX_SLOW_DRAW") || getenv("TMX_SKIP_DRAW"); if (test) { bool skip = false; draw_test(skip); if (skip) { chip_stats.draws++; return true; } }
    if (c.parts.empty() && c.inline_data.empty() && c.inline_indices.empty()) return false; chip_stats.draws++; if (c.condition == Chip::NEVER) { chip_stats.skipped++; return false; }
    if (!targets(c, s, looks_at_depth(s), s(0x324) & 0x1010101) || !shaders(c, s)) { chip_stats.lost++; return false; } send_early(c);
    const bool shelf = shelf_begin(); c.geo.find = shelf ? shelf_find : nullptr; c.geo.narrow = !shelf;
    if (!geometry(s, c.primitive, c.indexed, c.parts, c.inline_data, c.inline_indices, c.geo)) { ONCE("rsx: vertices of a draw (primitive %u) cannot be read", c.primitive); chip_stats.lost++; return false; } if (!c.geo.count) { chip_stats.empty++; return false; }
    for (auto& p : c.geo.pieces) if (!s.memory->at(p.space, p.offset, 1) || (p.bytes && !s.memory->at(p.space, p.offset + p.bytes - 1, 1))) ONCE("rsx: vertices (attributes %X) lie at %X (%X bytes) of %s, where not everywhere is memory: what is missing is read as zero", p.attributes, p.offset, p.bytes, p.space ? "main memory" : "graphics memory");
    u32 used = units_used(c); textures(c, s, used); if ((scene_two_samples || scene_marked) && !again && light_due(c.bound.colour[0])) { bool glow = false; for (u32 m = scene_marked ? 0 : used & 0xFFFF; m; m &= m - 1) glow |= light_glow(c.unit[std::countr_zero(m)].image.imageView); if (!glow) { leave_pass(c); light_finish(); c.new_pictures = true; c.unit_bound = 0; c.dirty |= TARGETS | STATE; } } if (s(0x17CC) & 1) room_for_query(c);
    fill_vertex(c, s); u32 n = fill_fragment(c, s); constexpr u32 tail = sizeof(FragmentBlock) - sizeof(FragmentBlock::constants), at_tail = sizeof(FragmentBlock::constants);

    // Memory: the vertices, indices and blocks of this draw in one piece. A block that did not change since the last draw stays where it is, unless room() had to begin new commands.
    const u64 align = std::max<u64>({ c.limits.minUniformBufferOffsetAlignment, c.limits.minStorageBufferOffsetAlignment, 16 }); auto up = [&](u64 x) { return (x + align - 1) / align * align; };
    if (shelf && c.geo.vertex_bytes < 16u << 20 && c.geo.indices.size() < 4u << 20) shelf_draw(s, c.geo); mirror_draw(s, c.geo); bool own = c.inline_data.empty() && !c.geo.pieces.empty(); for (auto& p : c.geo.pieces) own &= p.shelf != 0;       // own: nothing of the vertices has to be sent
    u64 vertices = own ? 0 : up(c.geo.vertex_bytes + 16), index_bytes = !c.geo.indexed || c.geo.ready ? 0 : c.geo.as_shorts ? c.geo.count * 2ull : c.geo.indices.size() * 4, indices = up(index_bytes); Room r; bool keep;
    for (;;) {
        keep = !fresh(c) && c.fblock_ok && n == c.fsent_constants && !memcmp(c.fblock.constants, c.fsent.constants, n * 16) && !memcmp(c.fblock.texture_scale, c.fsent.texture_scale, tail);
        r = room(vertices + indices + up(sizeof(VertexBlock)) + (keep ? 0 : up(sizeof(FragmentBlock))), align); if (keep && r.buffer != c.fblock_buffer) { c.fblock_ok = false; continue; } if (!keep || !fresh(c)) break;
    }
    // TMX_COPIES=1: large pieces out of main memory are copied by the recorder (relay.h). Only there: the chip itself writes into graphics memory all the time
    static const bool later = [] { const char* e = getenv("TMX_COPIES"); return e && *e == '1'; }(); if (later && c.inline_data.empty()) for (auto& p : c.geo.pieces) if (!p.shelf && p.space == MAIN && p.bytes >= 1024) if (const u8* from = s.memory->at(MAIN, p.offset, p.bytes)) { relay_copy(r.data + p.to, from, p.bytes); p.shelf = ~0ull; }
    write_vertices(s, c.geo, c.inline_data, r.data); if (later) for (auto& p : c.geo.pieces) if (p.shelf == ~0ull) p.shelf = 0; u64 at = vertices; if (indices) { memcpy(r.data + at, c.geo.as_shorts ? (const void*)c.geo.shorts.data() : c.geo.indices.data(), index_bytes); at += indices; } u64 index_at = r.offset + vertices;
    {   // shaders count from the beginning of the buffer
        u64 moved[kAttributes]; for (u64& x : moved) x = r.offset; for (auto& p : c.geo.pieces) if (p.shelf) for (u32 a = 0; a < kAttributes; a++) if (p.attributes >> a & 1) moved[a] = p.shelf - p.to; for (u32 a = 0; a < kAttributes; a++) c.vblock.attribute[a][0] = (s32)((u64)(long long)c.geo.attribute[a][0] + moved[a]);
    }
    for (const Span& x : c.vs->reads) memcpy(r.data + at + x.from * 16, s.constants[x.from], (x.to - x.from) * 16); memcpy(r.data + at + sizeof c.vblock.constants, (u8*)&c.vblock + sizeof c.vblock.constants, sizeof(VertexBlock) - sizeof c.vblock.constants); c.offsets[0] = (u32)(r.offset + at); at += up(sizeof(VertexBlock));
    if (!keep) { memcpy(r.data + at, &c.fblock, n * 16); memcpy(r.data + at + at_tail, (u8*)&c.fblock + at_tail, tail); c.offsets[1] = (u32)(r.offset + at); memcpy(c.fsent.constants, c.fblock.constants, n * 16); memcpy(c.fsent.texture_scale, c.fblock.texture_scale, tail); c.fsent_constants = n; c.fblock_ok = true; c.fblock_buffer = r.buffer; }
    chip_stats.vertex_bytes += c.geo.vertex_bytes; chip_stats.index_bytes += indices; set_for(c, used, r, vertices + indices + at_tail);

    VkCommandBuffer b = open_pass(c); c.recorded = c.touched = true;
    VkViewport second{}; VkRect2D second_part{};
    const Flat flat = game.flat ? game.flat(s, c.primitive, c.inline_data) : Flat{};
    const bool all = fresh(c), other = all || c.dirty & STATE || !c.pipe || c.key.vertex != c.vertex_now || c.key.fragment != c.fragment_now || c.sent.topology != (u32)c.geo.topology || c.restart != c.geo.restart || !flat.plain() || c.was_flat;      // otherwise nothing that pipe_key() and dynamic_state() look at is new
    if (other) { PipeKey k; pipe_key(c, s, k); if (!c.pipe || !(k == c.key)) { c.pipe = pipe_of(k, s, std::span<const TextureKind, kTextures>(c.kinds), c.vs, c.fs); c.key = k; } } const VkPipeline now = c.pipe->now.load(std::memory_order_acquire); if (!now) { chip_stats.lost++; return false; }     // it may become another one: the exact one, made in the background
    if (all || c.sent_pipe != now) { bind_pipe(b, *c.pipe, now); c.sent_pipe = now; chip_stats.binds++; }
    if (other) {
        Dynamic d; dynamic_state(c, s, d);
    c.was_flat = !flat.plain(); if (const Flat& f = flat; c.was_flat) {      // a sign in a picture wider than 16:9: it takes only this part of the width, so its circles stay round
        const float w = d.viewport[0]; d.from = f.from * w; d.viewport[0] = f.part * w; const float x0 = d.from + d.scissor[0] * f.part, x1 = x0 + d.scissor[2] * f.part; d.scissor[0] = std::max(0, (s32)std::floor(x0)); d.scissor[2] = std::max(0, std::min((s32)std::ceil(x1), (s32)std::ceil(w)) - d.scissor[0]);
        if (f.tall != 1 || f.top) { const float h = d.viewport[1]; d.low = f.top * h; d.viewport[1] = f.tall * h; const float y0 = d.low + d.scissor[1] * f.tall, y1 = y0 + d.scissor[3] * f.tall; d.scissor[1] = std::max(0, (s32)std::floor(y0)); d.scissor[3] = std::max(0, std::min((s32)std::ceil(y1), (s32)std::ceil(h)) - d.scissor[1]); }
        if (const s32 left = (s32)std::floor(d.from), right = (s32)std::ceil(d.from + d.viewport[0]); f.alone && c.bound.colour[0]) for (u32 k = 0; k < 2; k++) if (const s32 at = k ? right : 0, end = k ? (s32)std::ceil(w) : left; end > at) {
            VkClearAttachment black{ VK_IMAGE_ASPECT_COLOR_BIT, 0, {} }; black.clearValue.color.float32[3] = 1; const VkClearRect q{ { { at, 0 }, { (u32)(end - at), (u32)std::ceil(d.viewport[1]) } }, 0, 1 }; vkCmdClearAttachments(b, 1, &black, 1, &q);
        }
    }
    if (flat.right > -1) {                                             // two halves: the viewport and the scissor of the second one wait until the first is drawn
        const float middle = d.from + d.viewport[0] / 2, x = flat.right * d.viewport[0] / flat.part, to = x + d.viewport[0] / 2; const s32 end = d.scissor[0] + d.scissor[2]; const float moved = x - d.from; second = { x, d.low + d.viewport[1], d.viewport[0], -d.viewport[1], 0, 1 };
        const s32 from = std::max((s32)std::lround(to), d.scissor[0] + (s32)std::floor(moved)); second_part = { { from, d.scissor[1] }, { (u32)std::max(0, end + (s32)std::ceil(moved) - from), (u32)d.scissor[3] } }; d.scissor[2] = std::max(0, std::min(end, (s32)std::lround(middle)) - d.scissor[0]);
    }
    send_dynamic(c, b, d, all); c.restart = c.geo.restart; c.dirty &= ~STATE;
        u32 what = 0; for (u32 i = 0; i < c.key.targets; i++) if (c.key.mask[i]) what |= 1u << i; auto writes = [](const StencilSide& x) { return x.write && !(x.fail == VK_STENCIL_OP_KEEP && x.pass == VK_STENCIL_OP_KEEP && x.depth_fail == VK_STENCIL_OP_KEEP); }; if (d.depth_write || (d.stencil_on && (writes(d.side[0]) || writes(d.side[1])))) what |= d.depth_write ? 16 : 48; c.what = what;
    }
    vkCmdBindDescriptorSets(b, VK_PIPELINE_BIND_POINT_GRAPHICS, device.pipeline_layout, 0, 1, &c.set, 2, c.offsets); c.state = state_number();      // every draw has a VertexBlock of its own
    if (s(0x17CC) & 1) { if (c.active < 0) begin_query(c, b); } else end_query(c);
    if (c.condition == Chip::ASK) { VkConditionalRenderingBeginInfoEXT i{ VK_STRUCTURE_TYPE_CONDITIONAL_RENDERING_BEGIN_INFO_EXT }; i.buffer = c.condition_buffer; i.offset = c.condition_slot * 4; c.begin_condition(b, &i); }
    if (all) c.sent_index_buffer = VK_NULL_HANDLE;                    // also when this draw has no indices: the next one must not take it for bound
    static VkPipeline told_pipe; const auto tell_about = [&] { if (!lost::mark) return; u64 x = 1ull << 31 | (u64)c.geo.count << 32; for (u32 i = 0; i < kTargets; i++) { if (i < c.key.targets && c.key.mask[i]) x |= 1ull << i; if (c.bound.colour[i]) x |= 1ull << (9 + i); } if (c.bound.depth) x |= 1ull << 13; if (c.what & 16) x |= 1ull << 4; if (c.active >= 0) x |= 1ull << 5; if (c.condition == Chip::ASK) x |= 1ull << 6; if (c.pipe->exact == Pipe::THERE) x |= 1ull << 7; if (now != told_pipe) { x |= 1ull << 8; told_pipe = now; } lost::about[0] = c.key.vertex; lost::about[1] = c.key.fragment; lost::about[2] = (u64)s(0x210) << 32 | s(0x214); lost::about[3] = x; };
    tell_about();
    const auto paint = [&] { if (c.geo.indexed) { const VkBuffer indices_in = c.geo.ready ? shelf_memory().buffer : r.buffer; const VkIndexType type = c.geo.as_shorts ? VK_INDEX_TYPE_UINT16 : VK_INDEX_TYPE_UINT32; if (indices_in != c.sent_index_buffer || type != c.sent_index_type) { vkCmdBindIndexBuffer(b, indices_in, 0, type); c.sent_index_buffer = indices_in; c.sent_index_type = type; } vkCmdDrawIndexed(b, c.geo.count, 1, (u32)((c.geo.ready ? c.geo.got.at : index_at) / (c.geo.as_shorts ? 2 : 4)), c.geo.as_shorts ? -(s32)c.geo.lowest : 0, 0); } else vkCmdDraw(b, c.geo.count, 1, 0, 0); };
    if (static const bool each = getenv("TMX_STEP_DRAWS") != nullptr; each) { char t[160]; snprintf(t, sizeof t, "draw %4u: %6u corners, program %llX %llX, colour %X %ux%u, report %u, condition %d", (u32)(chip_stats.draws - steps_base), c.geo.count, (unsigned long long)c.vertex_now, (unsigned long long)c.fragment_now, s(0x210), c.bound.width, c.bound.height, s(0x17CC) & 1, (int)c.condition); step_mark(t); }
    paint(); if (flat.right > -1) { vkCmdSetViewport(b, 0, 1, &second); vkCmdSetScissor(b, 0, 1, &second_part); paint(); c.sent.from = -1; c.sent.scissor[2] = -1; }
    if (moves_on && scene_draw(c, s) && s(0xA74) & 1 && s(0xA70) & 1 && !c.vs->info.textures && c.inline_data.empty())      // the scene: a target with two samples a pixel
    { if (!c.vs->place.known) vertex_place(s, c.vs->place); if (!c.vs->way_asked) moves_seen_first(c.vs); scene_depth = c.bound.depth; for (u32 i = 0; i < 4; i++) { scene_view[i] = c.vblock.clip_scale[i]; scene_view[i + 4] = c.vblock.clip_offset[i]; } scene_view[4] -= shifted(c, 0); scene_view[5] -= shifted(c, 1);
        moves_note(s, c.vs->place, c.vertex_now, c.vs->info.attributes, c.indexed, c.parts, { c.vs, r.buffer, c.sent_index_buffer, c.offsets[0], (u32)c.geo.topology, c.sent.cull, c.sent.front, c.geo.count, (u32)((c.geo.ready ? c.geo.got.at : index_at) / (c.geo.as_shorts ? 2 : 4)), c.geo.as_shorts ? -(s32)c.geo.lowest : 0, (u8)c.geo.as_shorts, c.geo.indexed, c.geo.restart }, c.vblock); if (std::abs(scene_view[0]) < 0.99f || std::abs(scene_view[1]) < 0.99f) scene_halves = true; }
    else if (moves_on && scene_waits() && c.bound.width == 1280 && c.bound.height == 720 && s(0xA74) & 1 && s(0xA70) & 1 && (std::abs(c.vblock.clip_scale[0]) < 0.99f || std::abs(c.vblock.clip_scale[1]) < 0.99f)) scene_halves = true;      // two players: the next picture is not drawn small either
    if (c.condition == Chip::ASK) c.end_condition(b);
    if (again) return true; if (scene_two_samples && !light_target) scene_light_too(c, s, used); after_drawing(c, c.what, c.sent.scissor); if (scene_place != ~0u && scene_over_due(c.bound)) { leave_pass(c); scene_over_white(c.bound); c.new_pictures = true; c.unit_bound = 0; c.dirty |= TARGETS | STATE; } if (chip_watch) chip_watch(0, c.bound); if (hdr::active) light_too(c, s, used); return true;
}

// ---- clears
static void clear_colour(const State& s, float (&to)[4]) {            // 0x1D90 in the target's own order
    u32 x = s(0x1D90); switch (s(0x208) & 31) {
    case 1: case 2: to[0] = (x >> 10 & 31) / 31.f; to[1] = (x >> 5 & 31) / 31.f; to[2] = (x & 31) / 31.f; to[3] = (float)(x >> 15 & 1); return; case 3: to[0] = (x >> 11 & 31) / 31.f; to[1] = (x >> 5 & 63) / 63.f; to[2] = (x & 31) / 31.f; to[3] = 1; return;
    case 9: to[0] = (x & 255) / 255.f; to[1] = to[2] = 0; to[3] = 1; return; case 10: to[0] = (x & 255) / 255.f; to[1] = (x >> 8 & 255) / 255.f; to[2] = 0; to[3] = 1; return;
    case 14: case 15: case 16: to[2] = (x >> 16 & 255) / 255.f; to[1] = (x >> 8 & 255) / 255.f; to[0] = (x & 255) / 255.f; to[3] = (x >> 24) / 255.f; return; }
    to[0] = (x >> 16 & 255) / 255.f; to[1] = (x >> 8 & 255) / 255.f; to[2] = (x & 255) / 255.f; to[3] = (x >> 24) / 255.f;
}
static u32 clears_all(const State& s, u32 x) {                          // the targets of which nothing old is left after this clear: bits as for bind_targets
    if (s(0x200) & 0xFFFF || s(0x204) & 0xFFFF || s(0x8C0) & 0xFFFF || s(0x8C4) & 0xFFFF || s(0x8C0) >> 16 < s(0x200) >> 16 || s(0x8C4) >> 16 < s(0x204) >> 16) return 0; const bool d16 = (s(0x208) >> 5 & 7) == 1;
    return ((x & 0xF0) == 0xF0 ? 15 : 0) | (x & 1 && (d16 || (x & 2 && (s(0x32C) & 0xFF) == 0xFF)) ? 16 : 0);
}
static void clear(Chip& c, const State& s, u32 x) {                         // 1 depth, 2 stencil, 0x10 red, 0x20 green, 0x40 blue, 0x80 alpha
    if (!(x & 0xF3) || !targets(c, s, x & 3, x & 0xF0, clears_all(s, x))) return; if (x & 3 && x & 0xF0 && depth_alone(s, true, false)) ONCE("rsx: colour and depth at one place (%X) are cleared together: only the colour is", s(0x210)); Dynamic d{}; s32 (&r)[4] = d.scissor; scissor(c, s, false, r); if (r[2] <= 0 || r[3] <= 0) return;
    if (s(0x1D98) >> 16 && s(0x1D98) >> 16 != 0x1000) ONCE("rsx: a clear rectangle (%X, %X) is not used", s(0x1D98), s(0x1D9C)); if (scene_marked && moves_on && scene_depth && x & 1 && !(x & 0xF0) && c.bound.depth && scene_draw(c, s)) { leave_pass(c); scene_depth_kept(*c.bound.depth); } VkCommandBuffer b = open_pass(c); c.recorded = c.touched = true; chip_stats.clears++; end_query(c);
    u32 mask = (x >> 4 & 1 ? VK_COLOR_COMPONENT_R_BIT : 0) | (x >> 5 & 1 ? VK_COLOR_COMPONENT_G_BIT : 0) | (x >> 6 & 1 ? VK_COLOR_COMPONENT_B_BIT : 0) | (x >> 7 & 1 ? VK_COLOR_COMPONENT_A_BIT : 0), z = s(0x1D8C); const bool signs = mask && hdr_tracks(c.bound.colour[0]); if (signs) mask = mask & 7 ? mask | 8 : 0; bool d16 = (s(0x208) >> 5 & 7) == 1; VkClearAttachment a[5]; u32 n = 0;
    VkClearDepthStencilValue ds = d16 ? VkClearDepthStencilValue{ (z & 0xFFFF) / 65535.f, 0 } : VkClearDepthStencilValue{ (float)((z >> 8) / 16777215.0), z & 0xFF }; VkImageAspectFlags aspects = (x & 1 && c.bound.depth ? VK_IMAGE_ASPECT_DEPTH_BIT : 0) | (x & 2 && has_stencil(c) ? VK_IMAGE_ASPECT_STENCIL_BIT : 0);
    u32 write = s(0x32C) & 0xFF; bool part_stencil = aspects & VK_IMAGE_ASPECT_STENCIL_BIT && write && write != 0xFF; if (write != 0xFF) aspects &= ~VK_IMAGE_ASPECT_STENCIL_BIT;   // the stencil's write mask holds for clears too, with the test on or off (the game sets FF before them); colour masks do not
    if (aspects) { a[n] = {}; a[n].aspectMask = aspects; a[n++].clearValue.depthStencil = ds; } VkClearValue colour; clear_colour(s, colour.color.float32); if (signs) colour.color.float32[3] = 0;      /* nothing of the scene is left there */ bool part_colour = mask && mask != 15 && (s(0x208) & 31) != 9 && (s(0x208) & 31) != 10;
    if (mask && !part_colour) for (u32 i = 0;  i < kTargets; i++) if (c.bound.colour[i]) { a[n] = {}; a[n].aspectMask = VK_IMAGE_ASPECT_COLOR_BIT; a[n].colorAttachment = i; a[n++].clearValue = colour; }
    if (n) { VkClearRect q{ { { r[0], r[1] }, { (u32)r[2], (u32)r[3] } }, 0, 1 }; vkCmdClearAttachments(b, n, a, 1, &q); }
    if (part_colour || part_stencil) {                                // Vulkan's clears know no masks: a triangle over everything
        PipeKey k; memset(&k, 0, sizeof k); target_key(c, k); k.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST; if (part_colour) for (u32 i = 0; i < k.targets; i++) if (k.formats[i]) k.mask[i] = (u8)mask;
        if (VkPipeline p = clear_pipe(k)->now) {
            d.viewport[0] = c.bound.width * c.scale[0]; d.viewport[1] = c.bound.height * c.scale[1]; d.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST; d.line = 1; if (part_stencil) { d.stencil_on = 1; d.side[0] = d.side[1] = { VK_STENCIL_OP_REPLACE, VK_STENCIL_OP_REPLACE, VK_STENCIL_OP_REPLACE, VK_COMPARE_OP_ALWAYS, 0xFF, write, ds.stencil }; }
            vkCmdBindPipeline(b, VK_PIPELINE_BIND_POINT_GRAPHICS, p); send_dynamic(c, b, d, true); vkCmdPushConstants(b, clear_layout(), VK_SHADER_STAGE_FRAGMENT_BIT, 0, 16, colour.color.float32); vkCmdDraw(b, 3, 1, 0, 0); c.state = ~0ull;   // another pipeline and layout: everything has to be sent again
        }
    }
    after_drawing(c, (mask ? c.bound.colours : 0) | (x & 3 && c.bound.depth ? 16 : 0), r); if (chip_watch) chip_watch(1, c.bound);
}

// ---- transfers
static void unit_memory_changed(Chip& c, Space space, u32 offset, u32 bytes) { for (u32 m = c.unit_bound; m; m &= m - 1) { const u32 i = (u32)std::countr_zero(m); const Unit& u = c.unit[i]; if (u.on && u.info.space == space && offset < u.info.offset + u.info.bytes && u.info.offset < offset + bytes) c.unit_bound &= ~(1u << i); } }
static void inline_pixels(Chip& c, State& s) {                        // NV308A: the pixels came one by one, now all at once
    u32 n = (u32)c.words.size(), at = s(0xA304), out = s(0xA308), in = s(0xA30C), f = s(0x6300), bpp = f == 1 ? 1 : f >= 6 ? 4 : 2, x = at & 0xFFFF, y = at >> 16, pitch = s(0x6304) >> 16, w = std::max(1u, in & 0xFFFF), words = (w * bpp + 3) / 4, take = std::min(out & 0xFFFF, w) * bpp; Space space = space_of(s(0x6188)); chip_stats.inlines++;
    if (s(0xA2FC) != 3 && s(0xA2FC)) ONCE("rsx: an inline transfer with operation %X is done as a copy", s(0xA2FC)); if (s(0xA19C) == 0x31337A73) ONCE("rsx: an inline transfer into a swizzled surface is done as a linear one");
    for (u32& k : c.words) k = bpp == 4 ? _byteswap_ulong(k) : bpp == 2 ? _byteswap_ulong(_rotl(k, 16)) : k;                      // in words with several pixels the lowest comes first
    for (u32 row = 0; row * words < n && row < std::max(1u, out >> 16); row++) { u32 place = s(0x630C) + (y + row) * pitch + x * bpp, bytes = std::min(take, (n - row * words) * 4); cpu_will_change(space, place, bytes); if (!s.memory->write(space, place, c.words.data() + row * words, bytes)) ONCE("rsx: an inline transfer goes to %X, which is not mapped", place); changed_by_cpu(space, place, bytes); unit_memory_changed(c, space, place, bytes); }
    c.words.clear(); c.dirty |= FRAGMENT;                              // nearly always constants inside a fragment program
}
static void copy_in_memory(State& s, Space from, u32 a, s32 from_pitch, Space to, u32 b, s32 to_pitch, u32 row, u32 rows) {
    write_back(from, from_pitch < 0 ? a + from_pitch * (rows - 1) : a, (u32)std::abs(from_pitch) * (rows - 1) + row); chip->scratch.resize(row);
    cpu_will_change(to, to_pitch < 0 ? b + to_pitch * (rows - 1) : b, (u32)std::abs(to_pitch) * (rows - 1) + row); for (u32 i = 0; i < rows; i++) { bool ok = s.memory->read(from, a + from_pitch * (s32)i, chip->scratch.data(), row); ok = s.memory->write(to, b + to_pitch * (s32)i, chip->scratch.data(), row) && ok; if (!ok) ONCE("rsx: a copy from %X to %X leaves the mapped memory", a, b); }
    changed_by_cpu(to, to_pitch < 0 ? b + to_pitch * (rows - 1) : b, (u32)std::abs(to_pitch) * (rows - 1) + row);
}
static void buffer_copy(Chip& c, State& s) {                          // NV0039
    u32 a = s(0x230C), b = s(0x2310), row = s(0x231C), rows = s(0x2320); s32 pa = (s32)s(0x2314), pb = (s32)s(0x2318); Space from = space_of(s(0x2184)), to = space_of(s(0x2188)); if (!row || !rows) return; if (s(0x2324) != 0x101 && s(0x2324)) ONCE("rsx: a buffer copy with format %X is done byte by byte", s(0x2324));
    chip_stats.copies++; c.recorded = true; if (rows == 1) pa = pb = (s32)row; bool done = pa >= (s32)row && pb >= (s32)row && copy(from, a, (u32)pa, to, b, (u32)pb, row, rows); if (!done) { chip_stats.by_cpu++; copy_in_memory(s, from, a, pa, to, b, pb, row, rows); } else if (to == MAIN) to_cpu(c, b, (u32)pb * (rows - 1) + row); changed_outside(c);
}
static u32 spread(u32 x) { x &= 0xFFFF; x = (x | x << 8) & 0xFF00FF; x = (x | x << 4) & 0xF0F0F0F; x = (x | x << 2) & 0x33333333; return (x | x << 1) & 0x55555555; }
static u32 swizzle(u32 x, u32 y, u32 log_w, u32 log_h) { u32 k = std::min(log_w, log_h), m = (1u << k) - 1; return spread(x & m) | spread(y & m) << 1 | ((x >> k) | (y >> k)) << 2 * k; }
static bool blit_in_memory(State& s, const Blit& b) {                 // slow, for what surfaces.cpp does not do: 1, 2 and 4 bytes per pixel, 565 and 8888 into each other
    auto size = [](u32 f, bool to) { return to ? (f == 1 ? 1u : f >= 6 ? 4u : 2u) : (f == 3 || f == 4 ? 4u : f == 8 ? 1u : 2u); }; u32 in = size(b.from_format, false), out = size(b.to_format, true); if (!b.to_pitch && !b.swizzled) return false;
    write_back(b.from_space, b.from_offset, b.from_pitch * b.from_height); u32 lw = 0, lh = 0; while (1u << lw < b.to_width) lw++; while (1u << lh < b.to_height) lh++; cpu_will_change(b.to_space, b.to_offset, b.swizzled ? out << (lw + lh) : b.to_pitch * (u32)std::max(0, b.clip_y + b.clip_h)); u32 high = 0; bool ok = true;
    auto pixel = [&](s32 x, s32 y) { x = std::clamp(x, 0, (s32)b.from_width - 1); y = std::clamp(y, 0, (s32)b.from_height - 1); u8 p[4]{}; ok &= s.memory->read(b.from_space, b.from_offset + y * b.from_pitch + x * in, p, in); return in == 4 ? (u32)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3] : in == 2 ? (u32)p[0] << 8 | p[1] : p[0]; };
    for (s32 y = std::max(b.out_y, b.clip_y); y < std::min(b.out_y + b.out_h, b.clip_y + b.clip_h); y++) for (s32 x = std::max(b.out_x, b.clip_x); x < std::min(b.out_x + b.out_w, b.clip_x + b.clip_w); x++) {
        float u = b.x + (x - b.out_x + 0.5f) * b.dx, v = b.y + (y - b.out_y + 0.5f) * b.dy; u32 p;
        if (b.smooth && in == 4 && (b.dx != 1 || b.dy != 1)) {
            u -= 0.5f; v -= 0.5f; s32 i = (s32)std::floor(u), j = (s32)std::floor(v); float fu = u - i, fv = v - j; u32 q[4] = { pixel(i, j), pixel(i + 1, j), pixel(i, j + 1), pixel(i + 1, j + 1) }; p = 0;
            for (u32 k = 0; k < 32; k += 8) { float t = ((q[0] >> k & 255) * (1 - fu) + (q[1] >> k & 255) * fu) * (1 - fv) + ((q[2] >> k & 255) * (1 - fu) + (q[3] >> k & 255) * fu) * fv; p |= (u32)(t + 0.5f) << k; }
        } else p = pixel((s32)std::floor(u), (s32)std::floor(v));
        if (in == 4 && out == 2) p = (p >> 19 & 31) << 11 | (p >> 10 & 63) << 5 | (p >> 3 & 31); else if (in == 2 && out == 4) { u32 r = p >> 11, e = p >> 5 & 63, l = p & 31; p = 0xFF000000 | (r << 3 | r >> 2) << 16 | (e << 2 | e >> 4) << 8 | (l << 3 | l >> 2); }
        u8 t[4]; for (u32 k = 0; k < out; k++) t[k] = (u8)(p >> (out - 1 - k) * 8); u32 at = b.swizzled ? swizzle((u32)x, (u32)y, lw, lh) * out : (u32)y * b.to_pitch + (u32)x * out; high = std::max(high, at + out); ok &= s.memory->write(b.to_space, b.to_offset + at, t, out);
    }
    changed_by_cpu(b.to_space, b.to_offset, high); return ok;
}
static void scaled_copy(Chip& c, State& s) {                          // NV3089
    Blit b{}; b.swizzled = s(0xC198) == 0x31337A73; b.from_space = space_of(s(0xC184)); b.to_space = space_of(s(b.swizzled ? 0x8184 : 0x6188)); u32 in = s(0xC400), f = s(0xC404), at = s(0xC40C), p = s(0xC308), w = s(0xC30C), o = s(0xC310), z = s(0xC314); auto lo = [](u32 x) { return (s32)(x & 0xFFFF); }; auto hi = [](u32 x) { return (s32)(x >> 16); };
    b.from_offset = s(0xC408); b.from_pitch = f & 0xFFFF; b.from_width = in & 0xFFFF; b.from_height = in >> 16; b.from_format = s(0xC300); b.x = lo(at) / 16.0f; b.y = hi(at) / 16.0f; b.dx = (s32)s(0xC318) / 1048576.0f; b.dy = (s32)s(0xC31C) / 1048576.0f; b.smooth = f >> 24 & 1; b.operation = s(0xC304);
    b.clip_x = lo(p); b.clip_y = hi(p); b.clip_w = lo(w); b.clip_h = hi(w); b.out_x = lo(o); b.out_y = hi(o); b.out_w = lo(z); b.out_h = hi(z);
    if (b.swizzled) { u32 t = s(0x8300); b.to_offset = s(0x8304); b.to_format = t & 0xFFFF; b.to_width = 1u << (t >> 16 & 15); b.to_height = 1u << (t >> 24 & 15); b.to_pitch = 0; } else { b.to_offset = s(0x630C); b.to_pitch = s(0x6304) >> 16; b.to_format = s(0x6300); b.to_width = (u32)std::min(b.out_x + b.out_w, b.clip_x + b.clip_w); b.to_height = (u32)std::min(b.out_y + b.out_h, b.clip_y + b.clip_h); }
    if (!b.from_width || !b.from_height || b.out_w <= 0 || b.out_h <= 0) return; if (b.operation != 3) ONCE("rsx: a scaled copy with operation %X is done as a plain one", b.operation); chip_stats.blits++; c.recorded = true;
    if (game.scaled_copy && game.scaled_copy(b)) { changed_outside(c); return; }                  // the picture effects are done on the card
    if (!blit(b)) { chip_stats.by_cpu++; if (!blit_in_memory(s, b)) ONCE("rsx: a scaled copy from %X to %X (formats %X, %X) failed", b.from_offset, b.to_offset, b.from_format, b.to_format); }
    else if (b.to_space == MAIN) { u32 bpp = b.to_format == 1 ? 1 : b.to_format >= 6 ? 4 : 2, y = (u32)std::max(b.out_y, b.clip_y), x = (u32)std::max(b.out_x, b.clip_x); if (b.swizzled) to_cpu(c, b.to_offset, b.to_width * b.to_height * bpp); else if (b.to_height > y) to_cpu(c, b.to_offset + y * b.to_pitch + x * bpp, (b.to_height - y - 1) * b.to_pitch + (b.to_width - x) * bpp); }
    changed_outside(c);
}

// ---- the interface
void chip_start(State& s, const Settings& settings) {
    make_table(); if (chip) { delete chip; chip = nullptr; } if (!device.device && !device_start(settings)) return; chip = new Chip{}; Chip& c = *chip; pass_counter = &chip_stats.draws; c.s = &s; c.state = ~0ull; before_render_end = pass_ends;
    VkPhysicalDeviceFeatures2 f{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2 }; vkGetPhysicalDeviceFeatures2(device.physical, &f); pipes_start(); c.can = f.features; c.limits = device.properties.limits;       // surfaces.cpp turns on everything the chip can
    VkQueryPoolCreateInfo q{ VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO }; q.queryType = VK_QUERY_TYPE_OCCLUSION; q.queryCount = kSlots; vkCreateQueryPool(device.device, &q, nullptr, &c.queries); make_none(c);
    c.begin_condition = (PFN_vkCmdBeginConditionalRenderingEXT)vkGetDeviceProcAddr(device.device, "vkCmdBeginConditionalRenderingEXT"); c.end_condition = (PFN_vkCmdEndConditionalRenderingEXT)vkGetDeviceProcAddr(device.device, "vkCmdEndConditionalRenderingEXT");
    if (c.begin_condition && c.end_condition) {
        VkBufferCreateInfo b{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO }; b.size = kSlots * 4; b.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_CONDITIONAL_RENDERING_BIT_EXT; VkMemoryRequirements r{}; vkCreateBuffer(device.device, &b, nullptr, &c.condition_buffer); vkGetBufferMemoryRequirements(device.device, c.condition_buffer, &r);
        VkMemoryAllocateInfo a{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO }; a.allocationSize = r.size; a.memoryTypeIndex = memory_type(r.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT); vkAllocateMemory(device.device, &a, nullptr, &c.condition_memory); vkBindBufferMemory(device.device, c.condition_buffer, c.condition_memory, 0);
    } else { c.begin_condition = nullptr; log("rsx: VK_EXT_conditional_rendering is not on: conditional draws wait for the chip"); }
}
// Vertices given one by one: inside a draw every value of attribute 0 (the position) makes a vertex of what all attributes hold in that moment. For the rest of the way they are vertices sent through the queue,
// four floats for each attribute that is not the same everywhere; whatever arrays the registers speak of are not looked at
static void draw_single(Chip& c, State& s) {
    const u32 n = (u32)c.single.size() / (4 * kAttributes); u32 varies = 1, was[kAttributes], *format = &s.reg[0x1740 >> 2]; for (u32 v = 0; v < n; v++) for (u32 a = 1; a < kAttributes; a++) if (memcmp(&c.single[(v * kAttributes + a) * 4], &s.reg[(0x1C00 >> 2) + a * 4], 16)) varies |= 1u << a;
    for (u32 v = 0; v < n; v++) for (u32 a = 0; a < kAttributes; a++) if (varies >> a & 1) { const u32* x = &c.single[(v * kAttributes + a) * 4]; c.inline_data.insert(c.inline_data.end(), x, x + 4); }
    memcpy(was, format, sizeof was); for (u32 a = 0; a < kAttributes; a++) format[a] = varies >> a & 1 ? 16 << 8 | 4 << 4 | 2 : 2; c.dirty |= VERTEX; c.parts.clear(); c.inline_indices.clear(); c.indexed = false; draw(c, s); memcpy(format, was, sizeof was); c.dirty |= VERTEX;
}
static void answers_end(); void chip_stop() {                                                    // before device_stop
    if (!chip) return; Chip& c = *chip; render_end(); submit(); before_render_end = nullptr; answers_end(); pictures_out(); vkDeviceWaitIdle(device.device); if (game.card_stop) game.card_stop(); moves_forget(); pipes_stop(); VkDevice d = device.device;
    vkDestroyQueryPool(d, c.queries, nullptr); for (VkImageView v : c.none_view) vkDestroyImageView(d, v, nullptr); for (VkImage i : c.none_image) vkDestroyImage(d, i, nullptr); for (VkDeviceMemory m : c.none_memory) vkFreeMemory(d, m, nullptr); for (auto& p : c.pools) vkDestroyDescriptorPool(d, p.pool, nullptr); vkDestroySampler(d, c.none_sampler, nullptr); vkDestroyBuffer(d, c.condition_buffer, nullptr); vkFreeMemory(d, c.condition_memory, nullptr); delete chip; chip = nullptr;
}
static bool holds(const State& s, u32 method, u32 value) {             // writing it changes nothing. 0x1EFC only says which constants come next
    if (method >= 0x1F00 && method < 0x1F80) { const u32 at = (s(0x1EFC) + ((method - 0x1F00) >> 4)) & 511; return s.constants[at][method >> 2 & 3] == value; }
    return method == 0x1EFC || (s(method) == value && (method & 0xFF80) != 0xB80 && method != 0x8E4);
}
static u32 unit_of(u32 method, u32 k) { return k & UNIT ? 1u << (method >= 0x1A00 && method < 0x1C00 ? (method - 0x1A00) >> 5 : method >= 0x1D00 ? (method - 0x1D00) >> 2 : method >= 0x1840 ? (method - 0x1840) >> 2 : (method - 0xB00) >> 2) : k & VERTEX_UNIT ? 1u << (kTextures + ((method - 0x900) >> 5)) : 0; }
static u32 constants(State& s, u32 method, const u8* words, u32 n) {    // vertex constants: methods 0x1F00 to 0x1F7C
    auto word = [&](u32 i) { u32 x; memcpy(&x, words + i * 4, 4); return _byteswap_ulong(x); };
    const u32 w = (method - 0x1F00) >> 2, at = s(0x1EFC) * 4 + w; u32 *r = &s.reg[method >> 2], i = 0; const __m128i order = _mm_set_epi8(12, 13, 14, 15, 8, 9, 10, 11, 4, 5, 6, 7, 0, 1, 2, 3);
    if (!(at & 3)) for (; i + 4 <= n; i += 4) { __m128i x = _mm_shuffle_epi8(_mm_loadu_si128((const __m128i*)(words + i * 4)), order); _mm_storeu_si128((__m128i*)(r + i), x); _mm_store_si128((__m128i*)s.constants[(at + i) >> 2 & 511], x); }
    for (; i < n; i++) s.constants[(at + i) >> 2 & 511][(at + i) & 3] = r[i] = word(i); if (moves_on) moves_constants(at >> 2 & 511, (n + (at & 3) + 3) >> 2); return n;
}
u32 chip_values(State& s, u32 method, u32 step, const u8* words, u32 n) {
    if (!chip || !n) return 0; Chip& c = *chip; auto word = [&](u32 i) { u32 x; memcpy(&x, words + i * 4, 4); return _byteswap_ulong(x); };
    if (step && method >= 0xA400 && method + n * 4 <= 0xC000) { size_t at = c.words.size(); c.words.resize(at + n); for (u32 i = 0; i < n; i++) c.words[at + i] = word(i); return n; }
    if (!c.words.empty()) return 0;                                    // the pixels that came before are written first: chip_method does that
    if (s(0x1808) && method != 0x1814 && method != 0x1818 && method != 0x1824) return 0;      // between the beginning and the end of a draw a new value may cut it: chip_method looks at each
    u32 had = 0, dirty = 0; for (;; method += step) {                  // nearly all: values that only stay in their registers
        const u32 m = method & 0xFFFC, k = kind_of[m >> 2]; if (!k || k & (ACTS | TOLD | WIDE | VALUE)) break; const u32 x = word(had); u32& r = s.reg[m >> 2]; if (r != x || k & AGAIN) { r = x; dirty |= k; if (k & (UNIT | VERTEX_UNIT)) c.unit_dirty |= unit_of(m, k); }
        if (++had == n) { c.dirty |= dirty & DIRTY; return n; }
    }
    c.dirty |= dirty & DIRTY; words += had * 4; n -= had;
    if (step && method >= 0x1F00 && method + n * 4 <= 0x1F80) return had + constants(s, method, words, n);
    if (step && method >= 0xB80 && method + n * 4 <= 0xC00) {          // a vertex program
        u32 slot = s(0x1E9C), other = 0; for (u32 i = 0, k = method >> 2; i < n; i++, k++) { const u32 x = word(i); s.reg[k] = x; if (slot < kProgram) { u32& to = s.program[slot][k & 3]; other |= to ^ x; to = x; } slot += (k & 3) == 3; } s.reg[0x1E9C >> 2] = slot; if (other) c.programs += n; c.dirty |= VERTEX; return had + n;
    }
    if (!step || n == 1) switch (method) {                             // what a draw is made of
    case 0x1814: case 0x1824: c.indexed = method == 0x1824; for (u32 i = 0; i < n; i++) { u32 x = word(i); c.parts.push_back({ x & 0xFFFFFF, (x >> 24) + 1 }); } return had + n;
    case 0x1818: { size_t at = c.inline_data.size(); c.inline_data.resize(at + n); for (u32 i = 0; i < n; i++) c.inline_data[at + i] = word(i); return had + n; }
    }
    u32 i = 0; for (; i < n; i++, method += step) {
        const u32 m = method & 0xFFFC, k = kind_of[m >> 2]; if (!k || k & (ACTS | TOLD | VALUE)) break; const u32 x = word(i); u32& r = s.reg[m >> 2]; const bool as_before = r == x && !(k & AGAIN);
        if (k & WIDE) { if (m >= 0xB80 && m < 0xC00) c.programs += s(0x1E9C) < kProgram && s.program[s(0x1E9C)][m >> 2 & 3] != x; s.set(m, x); } else r = x; if (!as_before) { c.dirty |= k & DIRTY; c.unit_dirty |= unit_of(m, k); }
    }
    return had + i;
}
u32 chip_run(State& s, const u8* from, u32 bytes, u32 most, u32& headers, u32& done) {
    headers = done = 0; if (!chip || !chip->words.empty() || s(0x1808)) return 0; Chip& c = *chip; const u8 *p = from, *const end = from + bytes; u32 dirty = 0, units = 0; auto word = [](const u8* w) { u32 x; memcpy(&x, w, 4); return _byteswap_ulong(x); };
    while (headers < most && p < end) {
        const u32 h = word(p); if (h & 0xA0030003) break; const u32 n = h >> 18 & 0x7FF, step = h & 0x40000000 ? 0 : 4; const u8* w = p + 4; if ((u64)(end - w) < n * 4ull) break; _mm_prefetch((const char*)p + 640, _MM_HINT_T0); u32 m = h & 0xFFFC, i = 0;
        for (; i < n; i++, m = (m + step) & 0xFFFC) { const u32 k = kind_of[m >> 2]; if (!k || k & (ACTS | TOLD | WIDE | VALUE)) break; const u32 x = word(w + i * 4); u32& r = s.reg[m >> 2]; if (r != x || k & AGAIN) { r = x; dirty |= k; if (k & (UNIT | VERTEX_UNIT)) units |= unit_of(m, k); } }
        if (i < n) { c.dirty |= dirty & DIRTY; c.unit_dirty |= units; dirty = units = 0; i += chip_values(s, m, step, w + i * 4, n - i); if (i < n) { done = i; break; } if (!c.words.empty()) { p = w + n * 4; headers++; break; } }
        p = w + n * 4; headers++;
    }
    c.dirty |= dirty & DIRTY; c.unit_dirty |= units; return (u32)(p - from);
}
void chip_method(State& s, u32 method, u32 value) {
    method &= 0xFFFC; if (!chip) { s.set(method, value); return; } Chip& c = *chip; u32 k = kind_of[method >> 2]; if (!c.words.empty() && (method < 0xA400 || method >= 0xC000)) inline_pixels(c, s);
    if (!k) { log("rsx: method %04X (value %08X) is not known", method, value); kind_of[method >> 2] = KNOWN; chip_stats.unknown++; }        // once each
    // Values that change between the pieces of one draw: what has been asked for until now is drawn with the old ones (the same plant three times, each with a place of its own, between one beginning and one end)
    if (!(k & ACTS) && s(0x1808) && (k & VALUE || !holds(s, method, value))) {      // something else from here on. Lists are cut; a strip or fan would lose what joins its pieces, and what comes through the queue word by word may be in the middle of a vertex
        const bool list = c.primitive == 1 || c.primitive == 2 || c.primitive == 5 || c.primitive == 8; if (!c.parts.empty() && list) { draw(c, s); c.parts.clear(); }
        else if (!c.parts.empty() || (!(k & VALUE) && !(c.inline_data.empty() && c.inline_indices.empty()))) ONCE("rsx: values change within a draw that is not cut (primitive %u, method %04X): all of it is drawn with the last ones", c.primitive, method);
    }
    if (k & VALUE) { s.set(method, value); if (k & LAST && s(0x1808)) { const u32* v = &s.reg[0x1C00 >> 2]; c.single.insert(c.single.end(), v, v + 4 * kAttributes); } return; }      // not compared with the value before: eight ways lead to one place
    if (!(k & ACTS)) {
        if ((method & 0xFF80) == 0xB80) c.programs += s(0x1E9C) < kProgram && s.program[s(0x1E9C)][method >> 2 & 3] != value; bool as_before = s(method) == value && !(k & AGAIN); s.set(method, value); if (as_before) return; c.dirty |= k & DIRTY;            // AGAIN: 0x8E4, the program behind the same address may be another
        c.unit_dirty |= unit_of(method, k); return;
    }
    if (method >= 0xA400) { if (method < 0xC000) { c.words.push_back(value); return; } }                    // the registers of the pixels themselves are never read
    switch (method) {
    case 0x1808: if (value) { if ((value == 1) != (c.primitive == 1)) c.dirty |= FRAGMENT; c.primitive = value; c.indexed = false; c.parts.clear(); c.inline_data.clear(); c.inline_indices.clear(); c.single.clear(); s.set(method, value); } else { if (auto* p = photo::hooks.load(std::memory_order_relaxed); !p || !p->skips(s, false)) { if (c.single.empty()) draw(c, s); else draw_single(c, s); } s.set(method, value); } return;
    case 0x1814: case 0x1824: c.indexed = method == 0x1824; c.parts.push_back({ value & 0xFFFFFF, (value >> 24) + 1 }); return;
    case 0x1818: c.inline_data.push_back(value); return;
    case 0x180C: c.indexed = true; c.inline_indices.push_back(value & 0xFFFF); c.inline_indices.push_back(value >> 16); return;
    case 0x1810: c.indexed = true; c.inline_indices.push_back(value); return;
    }
    s.set(method, value);
    switch (method) {
    case 0x0068: if (c.recorded) send(c); break;                                                            // the queue may stand here for long: let the chip work meanwhile. chip_waited follows
    case 0x1FD8: c.unit_bound = 0; c.dirty |= FRAGMENT; break;                          // texture caches are out of date: surfaces.cpp looks at the memory again
    case 0x17CC: if (!(value & 1)) end_query(c); break;
    case 0x17C8: end_query(c); c.span.clear(); break;                                                       // counting starts anew
    case 0x1800: { end_query(c); Report& r = c.reports[value & 0xFFFFFF]; if (!r.slots.empty()) resolve(c, r, false); r.slots = c.span; r.pixels = c.scale[0] * c.scale[1]; r.number = c.span_number; r.known = false; if (r.slots.empty()) { r.known = r.ever = true; r.value = 0; } chip_stats.reports++; break; }
    case 0x1D94: if (auto* p = photo::hooks.load(std::memory_order_relaxed); p && p->skips(s, true)) break; clear(c, s, value); break;
    case 0x1E98: set_condition(c, value); break;
    case 0x2328: buffer_copy(c, s); break;
    case 0xC40C: scaled_copy(c, s); break;
    }
}
void chip_tell(u32 method) { kind_of[method >> 2] |= TOLD; }
void chip_waited(State&) { if (!chip) return; memory_may_have_changed(); changed_outside(*chip); }
void chip_before_label(State& s, bool counts) {
    if (!chip) return; Chip& c = *chip; if (!c.words.empty()) inline_pixels(c, s); if (c.to_cpu.empty() || counts) { reads_done(); return; } end_query(c); render_end();
    for (auto r : c.to_cpu) { write_back(MAIN, r.offset, r.bytes); chip_stats.written_back += r.bytes; changed_by_cpu(MAIN, r.offset, r.bytes); } reads_done(); c.to_cpu.clear(); chip_stats.syncs++; changed_outside(c);   // from here on that memory belongs to the CPU
}
static u64 pixels_of(const Report& r) { float a = r.pixels; return r.value && a > 0 ? std::max<u64>(1, (u64)(r.value / a)) : 0; }
void chip_report(State& s, u32 kind, u64& samples) {                  // the newest value that is there. Only the first report to a place waits, later ones are one frame behind instead of stopping everything
    samples = 0; if (!chip || kind != 1) return; Chip& c = *chip; auto i = c.reports.find(s(0x1800) & 0xFFFFFF); if (i == c.reports.end()) return; Report& r = i->second; static const bool exact = getenv("TMX_EXACT_REPORTS") != nullptr;
    if (!resolve(c, r, false) && (exact || !r.ever)) { chip_stats.waits++; resolve(c, r, true); } samples = pixels_of(r);
}
// Reports that the game reads in memory itself: exact, for it may ask about another object at the same place in the next frame (then a value one frame old hides the wrong one). They are noted
// and answered together, so a hundred questions cost one wait. The caller asks for the answers before it tells anybody about later work, and before it waits itself
// TMX_ANSWERS=1: a thread of its own waits for the card and tells them, as exact as before and as soon as they are there; the reader of the commands goes on meanwhile. Only for a game that waits for the report itself (the second game: it looks at its place, up to 0.2 s for
// each) and not for a label behind it. Before, the reader stood still for as long as the card needed: 0.7 to 2.7 ms in every picture
struct Answer { u32 where; bool counts; float pixels; std::vector<u32> slots; bool known; u64 value; }; struct Answers { u64 number; void (*tell)(u32, u64); std::vector<Answer> all; };
static std::mutex answers_lock; static std::condition_variable answers_news; static std::deque<Answers> answers; static std::atomic<bool> answers_over, answers_inside; static std::thread* answerer;
static void answer_all(VkQueryPool pool) {
    SetThreadDescription(GetCurrentThread(), L"answers"); std::unique_lock l(answers_lock); for (;;) {
        answers_news.wait(l, [] { return !answers.empty() || answers_over; }); if (answers_over) return; Answers a = std::move(answers.front()); l.unlock(); answers_inside = true; bool there = false; while (!answers_over && !(there = done_within(a.number, 100)) && !card_lost) {}
        if (there) for (auto& q : a.all) { u64 sum = q.value, x; if (q.counts && !q.known) for (u32 k : q.slots) { x = 0; if (!vkGetQueryPoolResults(device.device, pool, k, 1, 8, &x, 8, VK_QUERY_RESULT_64_BIT)) sum += x; } a.tell(q.where, q.counts && sum && q.pixels > 0 ? std::max<u64>(1, (u64)(sum / q.pixels)) : 0); }
        answers_inside = false; l.lock(); answers.pop_front(); if (!there) return; }
}
static void answers_stop() { { std::lock_guard l(answers_lock); answers_over = true; } answers_news.notify_all(); for (int i = 0; i < 500 && answers_inside; i++) Sleep(1); }
static void answers_end() { if (!answerer) return; answers_stop(); answerer->join(); delete answerer; answerer = nullptr; answers.clear(); answers_over = false; answers_halt = nullptr; }
void chip_answers(State&, void (*tell)(u32 where, u64 samples)) {
    if (!chip || chip->asked.empty()) return; Chip& c = *chip;
    static const bool apart = [] { const char* e = getenv("TMX_ANSWERS"); return e && atoi(e) == 1; }(); if (apart && !answers_over) {
        Answers a{ 0, tell, {} }; for (auto& q : c.asked) { auto i = c.reports.find(q.report & 0xFFFFFF); Answer x{ q.where, false, 0, {}, true, 0 }; if (q.report >> 24 == 1 && i != c.reports.end()) { Report& r = i->second; x = { q.where, true, r.pixels, r.slots, r.known, r.known ? r.value : 0 }; if (!r.known) a.number = std::max(a.number, r.number); } a.all.push_back(std::move(x)); }
        c.asked.clear(); if (a.number >= recording_number()) send(c); if (!answerer) { answerer = new std::thread(answer_all, c.queries); answers_halt = answers_stop; } { std::lock_guard l(answers_lock); answers.push_back(std::move(a)); } answers_news.notify_one(); return;
    }
     auto list = std::move(c.asked); c.asked.clear(); u64 last = 0; for (auto& q : list) { auto i = c.reports.find(q.report & 0xFFFFFF); if (i != c.reports.end() && !i->second.known) last = std::max(last, i->second.number); }
    if (last > last_done()) { chip_stats.waits++; if (last >= recording_number()) send(c); wait_done(last); }
    for (auto& q : list) { auto i = c.reports.find(q.report & 0xFFFFFF); u64 n = 0; if (q.report >> 24 == 1 && i != c.reports.end()) { resolve(c, i->second, true); n = pixels_of(i->second); } tell(q.where, n); }
}
bool chip_owes_answers() { return chip && !chip->asked.empty(); }
bool chip_asked(u32 report) { return chip && std::any_of(chip->asked.begin(), chip->asked.end(), [&](auto& q) { return !((q.report ^ report) & 0xFFFFFF); }); }
void chip_ask(u32 report, u32 where) { if (chip) chip->asked.push_back({ report, where }); }
bool chip_scene_finished(Space space, u32 offset, u32 pitch, u32 width, u32 height) { if (!chip) return false; Chip& c = *chip; leave_pass(c); end_query(c); const bool done = scene_finished(space, offset, pitch, width, height); if (auto* p = photo::hooks.load(std::memory_order_relaxed); p && c.s) p->flat(*c.s);      /* what is drawn into this picture from here on are signs */ c.recorded = true; changed_outside(c); return done; }
void chip_flip(State& s, const Shown& shown) {
    if (!chip) return; Chip& c = *chip; chip_before_label(s); leave_pass(c); end_query(c); show(shown); c.recorded = false; changed_outside(c); chip_stats.frames++; steps_frame(); steps_base = chip_stats.draws; if (static bool told; !told) if (const u32 j = far_jump) { told = true; log("shaders: a vertex program jumps behind place 512 (%u to %u)", j >> 16, j & 0xFFFF); } moves_picture(); shelf_flip(); mirror_flip(); pipes_flip();
}
}
