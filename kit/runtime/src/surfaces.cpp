// The Vulkan device, the window, and the images behind the console's memory: render targets by address, textures, copies in both directions, showing a screen.
//
// Who holds the newest data. The console has one memory; here a byte can also live in images. Every surface keeps two lists of rectangles (bytes across, rows down):
//   valid   what in the image equals the console's memory as the chip sees it
//   dirty   the part of it that the console's memory (the host copy the CPU reads) does not have yet. A byte is dirty in one surface at most
// Reading brings a rectangle up to date (`fetch`): from other surfaces that have it, else from memory. Writing (`written`) takes it away from all other surfaces.
// Surfaces with the same pitch may lie inside or beside each other in any way; those with different pitches or other layouts go through memory.
#include "gpu.h"
#include "game.h"
#include "surfaces_shaders.h"
#include "window.h"
#include "direct.h"
#include "shelf.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <immintrin.h>
#include <map>
#pragma clang diagnostic ignored "-Wmissing-field-initializers"          // Vulkan's structures begin with their type, the rest is zero
namespace tmx::rt { void log(const char* format, ...); [[noreturn]] void stop(const char* format, ...); }

namespace tmx::rt::gpu {
using s64 = int64_t;
Device device{}; void (*before_render_end)() = nullptr; u32 validation_messages = 0; Statistics statistics{};
static Memory* memory;                                                // the one of the last State seen
static u64 epoch = 1, frame = 1, texture_epoch = 1, state_count = 1;
std::atomic<bool> card_lost;                                          // the driver has said so. gcm.cpp: card_lost_early
static void tell_lost(bool really); static void must(VkResult r, const char* what) { if (r == VK_ERROR_DEVICE_LOST) tell_lost(true); if (r < 0) stop("Vulkan: %s failed (%d)", what, r); }
template <class T> static T align(T x, u64 n) { return (T)((x + n - 1) / n * n); }

// ---- memory: blocks cut into pieces, one list per kind of memory; images and buffers apart, so that they need no distance from each other
struct Block { VkDeviceMemory memory; VkDeviceSize size; u8* data; std::map<VkDeviceSize, VkDeviceSize> gaps; u32 users; bool own; };
struct Piece { Block* block = nullptr; VkDeviceSize offset = 0, size = 0; u32 pool = 0; };
struct Buffer { VkBuffer buffer; Piece piece; u8* data; VkDeviceSize size; };
static VkPhysicalDeviceMemoryProperties kinds; static std::vector<Block*> pools[VK_MAX_MEMORY_TYPES * 2]; static constexpr VkDeviceSize kBlock = 64 << 20;
static bool forget_textures(u64 older_than, VkDeviceSize down_to); static void drop_spares(u64 older_than);
static int kind_of(u32 bits, VkMemoryPropertyFlags need, VkMemoryPropertyFlags like) { for (VkMemoryPropertyFlags w : { need | like, need }) for (u32 i = 0; i < kinds.memoryTypeCount; i++) if (bits >> i & 1 && (kinds.memoryTypes[i].propertyFlags & w) == w) return (int)i; return -1; }
static bool cut_from(Block& b, VkDeviceSize size, VkDeviceSize alignment, Piece& p) {
    for (auto i = b.gaps.begin(); i != b.gaps.end(); ++i) {
        VkDeviceSize at = i->first, end = at + i->second, from = align(at, alignment); if (from + size > end) continue;
        b.gaps.erase(i); if (from > at) b.gaps[at] = from - at; if (from + size < end) b.gaps[from + size] = end - from - size; b.users++; p.block = &b; p.offset = from; p.size = size; return true;
    }
    return false;
}
static Block* new_block(u32 kind, VkDeviceSize size, bool own) {
    VkMemoryAllocateInfo a{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO }; a.allocationSize = size; a.memoryTypeIndex = kind; VkDeviceMemory m; VkResult r = vkAllocateMemory(device.device, &a, nullptr, &m); if (r != VK_SUCCESS) return nullptr;
    Block* b = new Block{ m, size, nullptr, { { 0, size } }, 0, own }; if (kinds.memoryTypes[kind].propertyFlags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) must(vkMapMemory(device.device, m, 0, VK_WHOLE_SIZE, 0, (void**)&b->data), "mapping memory"); statistics.blocks++; statistics.bytes += size; return b;
}
static bool take(const VkMemoryRequirements& r, VkMemoryPropertyFlags need, VkMemoryPropertyFlags like, bool image, Piece& p) {
    for (int round = 0; round < 3; round++) {
        int k = kind_of(r.memoryTypeBits, need, round < 2 ? like : 0); if (k < 0) return false; auto& pool = pools[p.pool = (u32)k * 2 + image]; bool own = r.size > kBlock / 2;
        if (!own) for (Block* b : pool) if (!b->own && cut_from(*b, r.size, r.alignment, p)) return true;
        if (Block* b = new_block((u32)k, own ? r.size : kBlock, own)) { pool.push_back(b); return cut_from(*b, r.size, r.alignment, p); }
        if (!round) { log("graphics memory is full (%llu MB): textures that were not used in this frame go", statistics.bytes >> 20); forget_textures(frame, 0); drop_spares(~0ull); wait_done(submit()); }     // then again, then any other memory that would do
    }
    return false;
}
static void give(Piece& p) {
    if (!p.block) return; Block& b = *p.block; VkDeviceSize at = p.offset, size = p.size; auto n = b.gaps.lower_bound(at); if (n != b.gaps.end() && at + size == n->first) { size += n->second; n = b.gaps.erase(n); }
    if (n != b.gaps.begin()) { auto q = std::prev(n); if (q->first + q->second == at) { at = q->first; size += q->second; b.gaps.erase(q); } } b.gaps[at] = size;
    if (!--b.users) { auto& pool = pools[p.pool]; u32 empty = 0; for (Block* o : pool) empty += !o->users; if (b.own || empty > 1) { vkFreeMemory(device.device, b.memory, nullptr); statistics.blocks--; statistics.bytes -= b.size; pool.erase(std::find(pool.begin(), pool.end(), &b)); delete &b; } }
    p.block = nullptr;
}

// ---- commands. Every submission has a number; what it uses is freed when the timeline has reached it
struct Slot { VkCommandPool pool; VkCommandBuffer buffer; u64 number; }; static Slot slots[16]; static u32 slot; static u64 next = 1, done; static bool used, rendering; static VkSemaphore timeline;
struct Dead { u64 number; VkImage image; VkImageView view; VkBuffer buffer; VkSemaphore semaphore; VkSwapchainKHR chain; Piece piece; }; static std::deque<Dead> dead;
static void kill(Dead& d) { if (d.view) vkDestroyImageView(device.device, d.view, nullptr); if (d.image) { vkDestroyImage(device.device, d.image, nullptr); statistics.images--; } if (d.buffer) vkDestroyBuffer(device.device, d.buffer, nullptr); if (d.semaphore) vkDestroySemaphore(device.device, d.semaphore, nullptr); if (d.chain) vkDestroySwapchainKHR(device.device, d.chain, nullptr); give(d.piece); }
static void bury() { while (!dead.empty() && dead.front().number <= done) { kill(dead.front()); dead.pop_front(); } }
static void later(Dead d) { d.number = next; dead.push_back(d); }
// Windows ends all fences of a lost device by giving them the highest number there is, and the driver passes that on as a success: a number that was never sent is a loss, not progress. `done` never follows it, so nothing is freed or used
// again because of a loss, and the report can tell what the card had really finished
static bool never_sent(u64 v) { return v >= next; }
static void tell_lost(bool really) { if (really) card_lost = true; static bool told; if (told) return; told = true; u64 v = 0; if (timeline && vkGetSemaphoreCounterValue(device.device, timeline, &v) == VK_SUCCESS && !never_sent(v)) done = std::max(done, v); lost::tell(device.device, device.queue, done, really, v); }
static void retire(Buffer& b) { if (b.buffer) { Dead d{}; d.buffer = b.buffer; d.piece = b.piece; later(d); } b = {}; }
u64 last_done() { u64 v = done; must(vkGetSemaphoreCounterValue(device.device, timeline, &v), "asking the timeline"); if (never_sent(v)) must(VK_ERROR_DEVICE_LOST, "the work on the graphics card"); return done = v; }
static void wait_for(u64 n) {
    if (n <= done) return; struct Timer { u64 since = __rdtsc(); ~Timer() { statistics.waited += __rdtsc() - since; } } timer; VkSemaphoreWaitInfo w{ VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO }; w.semaphoreCount = 1; w.pSemaphores = &timeline; w.pValues = &n; VkResult r = vkWaitSemaphores(device.device, &w, 10'000'000'000ull);
    if (r == VK_TIMEOUT) tell_lost(false); if (r == VK_TIMEOUT) stop("the graphics chip did not finish its work in 10 s"); must(r, "waiting for the graphics chip"); last_done(); bury();
}
static void open_slot() {
    Slot& s = slots[slot]; wait_for(s.number); must(vkResetCommandPool(device.device, s.pool, 0), "emptying commands"); VkCommandBufferBeginInfo b{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO }; b.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT; must(vkBeginCommandBuffer(s.buffer, &b), "beginning commands"); used = false; state_count++; lost::number = next;
}
static VkCommandBuffer cb() { used = true; return slots[slot].buffer; }
VkCommandBuffer commands() { return cb(); }
u64 recording_number() { return next; }
u64 state_number() { return state_count; }
static void pretend_loss();
static u64 send(VkSemaphore wait = VK_NULL_HANDLE, VkSemaphore signal = VK_NULL_HANDLE, bool always = false) {
    if (!used && !wait && !signal && !always) return next - 1; pretend_loss(); render_end(); Slot& s = slots[slot]; must(vkEndCommandBuffer(s.buffer), "ending commands"); s.number = next;
    VkCommandBufferSubmitInfo c{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO }; c.commandBuffer = s.buffer; VkSemaphoreSubmitInfo w{ VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO }, g[2] = { { VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO }, { VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO } };
    w.semaphore = wait; w.stageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT; g[0].semaphore = timeline; g[0].value = next; g[0].stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT; g[1].semaphore = signal; g[1].stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    VkSubmitInfo2 i{ VK_STRUCTURE_TYPE_SUBMIT_INFO_2 }; i.commandBufferInfoCount = 1; i.pCommandBufferInfos = &c; i.waitSemaphoreInfoCount = wait ? 1 : 0; i.pWaitSemaphoreInfos = &w; i.signalSemaphoreInfoCount = signal ? 2 : 1; i.pSignalSemaphoreInfos = g;
    must(vkQueueSubmit2(device.queue, 1, &i, VK_NULL_HANDLE), "sending commands"); statistics.submits++; slot = (slot + 1) % (u32)std::size(slots); lost::number = ++next; open_slot(); last_done(); bury(); return next - 1;
}
static void pretend_loss() {                                          // tests: TMX_LOSS_AT=n, the program behaves from submission n on as if the card were lost; n,m: and the one that it starts after that from m on. The card is not touched and not asked
    static const u64 at = [] { const char* e = getenv("TMX_LOSS_AT"); if (e && getenv("TMX_ONCE_MORE")) { e = strchr(e, ','); if (e) e++; } return e ? strtoull(e, nullptr, 10) : 0ull; }(); if (at && next >= at) { card_lost = true; stop("Vulkan: sending commands failed (%d), as TMX_LOSS_AT wants it", VK_ERROR_DEVICE_LOST); }
}
u64 submit() { return send(); }
void wait_done(u64 n) { if (n >= next) send({}, {}, true); wait_for(std::min(n, next - 1)); }

static Buffer make_buffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags need, VkMemoryPropertyFlags like) {
    Buffer b{}; VkBufferCreateInfo c{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO }; c.size = b.size = size; c.usage = usage; must(vkCreateBuffer(device.device, &c, nullptr, &b.buffer), "making a buffer"); VkMemoryRequirements r; vkGetBufferMemoryRequirements(device.device, b.buffer, &r);
    if (!take(r, need, like, false, b.piece)) stop("no graphics memory left for a buffer of %llu MB", size >> 20); must(vkBindBufferMemory(device.device, b.buffer, b.piece.block->memory, b.piece.offset), "placing a buffer"); if (b.piece.block->data) b.data = b.piece.block->data + b.piece.offset; return b;
}
static u64 reading_until; void reads_done() { if (reading_until > done) wait_done(reading_until); }      // the last commands that read the game's memory themselves
// Room: a ring. A part becomes free one submission after the one it was asked for in, because the ring itself may have to send commands between two parts of one draw.
static Buffer ring; static u64 ring_head, ring_tail; struct Mark { u64 end, number; }; static std::deque<Mark> ring_marks; static constexpr VkDeviceSize kRing = 128 << 20;
static constexpr VkBufferUsageFlags kRoomUsage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
static constexpr VkMemoryPropertyFlags kHost = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
static bool shelf_there; Room shelf_memory() { return shelf_there && ring.buffer ? Room{ ring.buffer, kRing, ring.data + kRing } : Room{}; }
Room room(VkDeviceSize bytes, VkDeviceSize alignment) {
    alignment = std::max<VkDeviceSize>(alignment, 16); if (bytes > kRing / 2) { Buffer b = make_buffer(bytes, kRoomUsage, kHost, 0); Room r{ b.buffer, 0, b.data }; retire(b); dead.back().number++; return r; }
    u64 at = align(ring_head, alignment); if (at % kRing + bytes > kRing) at = align(ring_head, kRing);
    while (at + bytes - ring_tail > kRing) {
        while (!ring_marks.empty() && ring_marks.front().number < done) { ring_tail = ring_marks.front().end; ring_marks.pop_front(); } if (at + bytes - ring_tail <= kRing) break; if (ring_marks.empty()) { ring_tail = at; break; }
        u64 n = ring_marks.front().number + 1; while (n >= next) send({}, {}, true); wait_for(n); statistics.ring_waits++;
    }
    ring_head = at + bytes; if (ring_marks.empty() || ring_marks.back().number != next) ring_marks.push_back({ ring_head, next }); else ring_marks.back().end = ring_head; return { ring.buffer, at % kRing, ring.data + at % kRing };
}

// ---- layouts and barriers
static constexpr VkAccessFlags2 kWrites = VK_ACCESS_2_SHADER_WRITE_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_TRANSFER_WRITE_BIT | VK_ACCESS_2_HOST_WRITE_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
void to_layout(Image& i, VkImageLayout layout, VkPipelineStageFlags2 stage, VkAccessFlags2 access) {
    bool reads = i.layout == layout && !(access & kWrites) && !(i.access & kWrites); if (reads && (i.stage & stage) == stage && (i.access & access) == access) return;
    render_end(); VkImageMemoryBarrier2 b{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2 }; b.srcStageMask = i.stage; b.srcAccessMask = i.access & kWrites; b.dstStageMask = stage; b.dstAccessMask = access; b.oldLayout = i.layout; b.newLayout = layout;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED; b.image = i.image; b.subresourceRange = { i.aspects, 0, VK_REMAINING_MIP_LEVELS, 0, VK_REMAINING_ARRAY_LAYERS };
    VkDependencyInfo d{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO }; d.imageMemoryBarrierCount = 1; d.pImageMemoryBarriers = &b; vkCmdPipelineBarrier2(cb(), &d); statistics.barriers++;
    if (reads) { i.stage |= stage; i.access |= access; } else { i.layout = layout; i.stage = stage; i.access = access; }
}
// Between the steps of a conversion, which all go over the same few buffers
static void step(VkPipelineStageFlags2 more = 0, VkAccessFlags2 access = 0) {
    render_end(); VkMemoryBarrier2 b{ VK_STRUCTURE_TYPE_MEMORY_BARRIER_2 }; b.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT; b.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    b.dstStageMask = b.srcStageMask | more; b.dstAccessMask = b.srcAccessMask | VK_ACCESS_2_TRANSFER_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_READ_BIT | access; VkDependencyInfo d{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO }; d.memoryBarrierCount = 1; d.pMemoryBarriers = &b; vkCmdPipelineBarrier2(cb(), &d);
}

// ---- rectangles
struct Rect { u32 x0, y0, x1, y1; bool operator==(const Rect&) const = default; }; using Region = std::vector<Rect>;   // the rectangles of a region do not overlap; the ends are not part of them
static bool meet(const Rect& a, const Rect& b, Rect& c) { c = { std::max(a.x0, b.x0), std::max(a.y0, b.y0), std::min(a.x1, b.x1), std::min(a.y1, b.y1) }; return c.x0 < c.x1 && c.y0 < c.y1; }
static bool inside(const Rect& a, const Rect& b) { return a.x0 >= b.x0 && a.y0 >= b.y0 && a.x1 <= b.x1 && a.y1 <= b.y1; }
static bool cut(Region& g, const Rect& c) {
    bool any = false; Rect m; for (size_t i = g.size(); i-- > 0;) {
        Rect r = g[i]; if (!meet(r, c, m)) continue; any = true; g[i] = g.back(); g.pop_back();
        if (r.y0 < m.y0) g.push_back({ r.x0, r.y0, r.x1, m.y0 }); if (m.y1 < r.y1) g.push_back({ r.x0, m.y1, r.x1, r.y1 }); if (r.x0 < m.x0) g.push_back({ r.x0, m.y0, m.x0, m.y1 }); if (m.x1 < r.x1) g.push_back({ m.x1, m.y0, r.x1, m.y1 });
    }
    return any;
}
static bool covers(const Region& g, const Rect& c) { for (const Rect& r : g) if (inside(c, r)) return true; if (g.size() < 2) return false; static Region left; left.assign(1, c); for (const Rect& r : g) cut(left, r); return left.empty(); }
static void add(Region& g, Rect c) {
    cut(g, c); for (bool again = true; again;) {                      // joined with neighbours that have a whole side in common
        again = false; for (size_t i = 0; i < g.size(); i++) { Rect r = g[i]; if (r.x0 == c.x0 && r.x1 == c.x1 && (r.y1 == c.y0 || r.y0 == c.y1)) { c.y0 = std::min(c.y0, r.y0); c.y1 = std::max(c.y1, r.y1); } else if (r.y0 == c.y0 && r.y1 == c.y1 && (r.x1 == c.x0 || r.x0 == c.x1)) { c.x0 = std::min(c.x0, r.x0); c.x1 = std::max(c.x1, r.x1); } else continue; g[i] = g.back(); g.pop_back(); again = true; break; }
    }
    g.push_back(c);
}
static bool touches(const Region& g, const Rect& c) { Rect m; for (const Rect& r : g) if (meet(r, c, m)) return true; return false; }

// ---- places in the console's memory
struct Place { Space space; u32 offset, pitch, row, rows; bool swizzled; u32 w, h, bytes; };          // row: bytes used of each pitch. Swizzled pictures count as one row; w, h: pixels (samples), bytes: of a pixel
static Place place(Space space, u32 offset, u32 pitch, u32 w, u32 h, u32 bytes, bool swizzled = false) { u32 all = w * h * bytes; return swizzled ? Place{ space, offset, all, all, 1, true, w, h, bytes } : Place{ space, offset, h == 1 ? std::max(pitch, w * bytes) : pitch, w * bytes, h, false, w, h, bytes }; }
static Rect whole(const Place& p) { return { 0, 0, p.row, p.rows }; }
static u64 last(const Place& p) { return p.offset + (u64)p.pitch * (p.rows - 1) + p.row; }
static bool near_to(const Place& a, const Place& b) { return a.space == b.space && a.offset < last(b) && b.offset < last(a); }
static bool like(const Place& a, const Place& b) { return a.space == b.space && a.swizzled == b.swizzled && (a.swizzled ? a.offset == b.offset && a.w == b.w && a.h == b.h && a.bytes == b.bytes : a.pitch == b.pitch); }
static u32 onto(const Place& a, const Rect& r, const Place& b, Rect out[2]) {                         // a rectangle of a, as far as it lies in b (two when it goes over the end of b's rows). Only for places that are `like` each other
    s64 d = (s64)a.offset - b.offset, p = a.pitch, dy = d >= 0 ? d / p : -((p - 1 - d) / p), dx = d - dy * p; u32 n = 0;
    for (s64 k = 0; k < 2; k++) {
        s64 x0 = std::max<s64>(r.x0 + dx - k * p, 0), x1 = std::min<s64>({ r.x1 + dx - k * p, p, b.row }), y0 = std::max<s64>(r.y0 + dy + k, 0), y1 = std::min<s64>(r.y1 + dy + k, b.rows); if (x0 < x1 && y0 < y1) out[n++] = { (u32)x0, (u32)y0, (u32)x1, (u32)y1 };
    }
    return n;
}
static u32 lines(const Place& p, u64 from, u64 to, Rect out[3]) {     // the bytes from..to of memory, as far as they lie in p
    from = std::max<u64>(from, p.offset); to = std::min(to, last(p)); if (from >= to) return 0; u64 a = from - p.offset, b = to - p.offset; u32 ya = (u32)(a / p.pitch), xa = (u32)(a % p.pitch), yb = (u32)(b / p.pitch), xb = (u32)(b % p.pitch), n = 0;
    auto put = [&](u32 x0, u32 y0, u32 x1, u32 y1) { x1 = std::min(x1, p.row); y1 = std::min(y1, p.rows); if (x0 < x1 && y0 < y1) out[n++] = { x0, y0, x1, y1 }; };
    if (ya == yb) put(xa, ya, xb, ya + 1); else { if (xa) put(xa, ya, p.row, ya + 1); put(0, xa ? ya + 1 : ya, p.row, yb); put(0, yb, xb, yb + 1); } return n;
}

// ---- formats
struct Form { VkFormat format; u32 bytes, unit; bool depth; u32 keep, set; };                         // unit: size of the numbers whose bytes are turned round between console and host. keep, set: bits the format does not have, in the host's order
static VkFormat depth24;                                              // D24S8, or D32S8 where the GPU does not have it (AMD)
static bool form_of_target(u32 f, bool depth, Form& o) {
    if (depth) { if (f == 1) o = { VK_FORMAT_D16_UNORM, 2, 2, true, ~0u, 0 }; else if (f == 2) o = { depth24, 4, 4, true, ~0u, 0 }; else return false; return true; }
    switch (f) {
    case 0x1: o = { VK_FORMAT_A1R5G5B5_UNORM_PACK16, 2, 2, false, 0x7FFF, 0 }; break; case 0x2: o = { VK_FORMAT_A1R5G5B5_UNORM_PACK16, 2, 2, false, 0x7FFF, 0x8000 }; break;
    case 0x3: o = { VK_FORMAT_R5G6B5_UNORM_PACK16, 2, 2, false, ~0u, 0 }; break; case 0x4: o = { VK_FORMAT_B8G8R8A8_UNORM, 4, 4, false, 0xFFFFFF, 0 }; break; case 0x5: o = { VK_FORMAT_B8G8R8A8_UNORM, 4, 4, false, 0xFFFFFF, 0xFF000000 }; break;
    case 0x8: o = { VK_FORMAT_B8G8R8A8_UNORM, 4, 4, false, ~0u, 0 }; break; case 0x9: o = { VK_FORMAT_R8_UNORM, 1, 1, false, ~0u, 0 }; break; case 0xA: o = { VK_FORMAT_R8G8_UNORM, 2, 2, false, ~0u, 0 }; break;
    case 0xB: o = { VK_FORMAT_R16G16B16A16_SFLOAT, 8, 2, false, ~0u, 0 }; break; case 0xC: o = { VK_FORMAT_R32G32B32A32_SFLOAT, 16, 4, false, ~0u, 0 }; break; case 0xD: o = { VK_FORMAT_R32_SFLOAT, 4, 4, false, ~0u, 0 }; break;
    case 0xE: o = { VK_FORMAT_R8G8B8A8_UNORM, 4, 4, false, 0xFFFFFF, 0 }; break; case 0xF: o = { VK_FORMAT_R8G8B8A8_UNORM, 4, 4, false, 0xFFFFFF, 0xFF000000 }; break; case 0x10: o = { VK_FORMAT_R8G8B8A8_UNORM, 4, 4, false, ~0u, 0 }; break;
    default: return false;
    }
    return true;
}
static bool is_depth24(VkFormat f) { return f == VK_FORMAT_D24_UNORM_S8_UINT || f == VK_FORMAT_X8_D24_UNORM_PACK32 || f == VK_FORMAT_D32_SFLOAT_S8_UINT || f == VK_FORMAT_D32_SFLOAT; }
static VkFormat plain(VkFormat f) { return f == VK_FORMAT_B8G8R8A8_SRGB ? VK_FORMAT_B8G8R8A8_UNORM : f == VK_FORMAT_R8G8B8A8_SRGB ? VK_FORMAT_R8G8B8A8_UNORM : f; }      // images of these two can be looked at both ways
static u32 bytes_of(VkFormat f) {
    switch (f) {
    case VK_FORMAT_R8_UNORM: case VK_FORMAT_R8_SNORM: return 1; case VK_FORMAT_R5G6B5_UNORM_PACK16: case VK_FORMAT_A1R5G5B5_UNORM_PACK16: case VK_FORMAT_B4G4R4A4_UNORM_PACK16: case VK_FORMAT_R8G8_UNORM: case VK_FORMAT_R8G8_SNORM: case VK_FORMAT_R16_UNORM: case VK_FORMAT_R16_SNORM: case VK_FORMAT_D16_UNORM: return 2;
    case VK_FORMAT_B8G8R8A8_UNORM: case VK_FORMAT_B8G8R8A8_SNORM: case VK_FORMAT_R8G8B8A8_UNORM: case VK_FORMAT_R8G8B8A8_SNORM: case VK_FORMAT_R16G16_UNORM: case VK_FORMAT_R16G16_SNORM: case VK_FORMAT_R16G16_SFLOAT: case VK_FORMAT_R32_SFLOAT: return 4;
    case VK_FORMAT_R16G16B16A16_SFLOAT: return 8; case VK_FORMAT_R32G32B32A32_SFLOAT: return 16; default: return 0;
    }
}
static bool form_of_texture(const TextureInfo& t, Form& o) {          // textures that can be read from a render target: one flat picture of pixels that the decoder only turns into the host's byte order (not 5:5:5:1, not floating point depth, no border in memory)
    if (t.cube || t.levels > 1 || t.faces > 1 || t.depth > 1 || t.type != VK_IMAGE_TYPE_2D) return false; u32 bytes, unit;
    switch (t.chip_format) {
    case 0x81: bytes = unit = 1; break; case 0x82: case 0x83: case 0x84: case 0x8B: case 0x92: case 0x94: case 0x98: case 0x99: case 0x9D: bytes = unit = 2; break; case 0x85: case 0x90: case 0x95: case 0x9C: case 0x9E: case 0x9F: bytes = unit = 4; break; case 0x9A: bytes = 8; unit = 2; break; case 0x9B: bytes = 16; unit = 4; break; default: return false;
    }
    if (t.chip_format == 0x90) { o = { depth24, 4, 4, true, ~0u, 0 }; return is_depth24(t.format); } VkFormat f = plain(t.format); o = { f, bytes, unit, f == VK_FORMAT_D16_UNORM, ~0u, 0 }; return bytes_of(f) == bytes;
}

// ---- images
struct Look { Swizzle swizzle; VkImageViewType type; VkFormat format; VkImageView view; };
struct Kept { Piece piece; std::vector<Look> looks; };                // what belongs to an image besides Image
static VkImageView make_view(const Image& i, VkImageAspectFlags aspects, const Swizzle& s, VkImageViewType type, VkFormat format) {
    VkImageViewCreateInfo v{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO }; v.image = i.image; v.viewType = type; v.format = format; v.components = s; v.subresourceRange = { aspects, 0, VK_REMAINING_MIP_LEVELS, 0, type == VK_IMAGE_VIEW_TYPE_CUBE ? 6 : VK_REMAINING_ARRAY_LAYERS }; if (type == VK_IMAGE_VIEW_TYPE_2D || type == VK_IMAGE_VIEW_TYPE_1D || type == VK_IMAGE_VIEW_TYPE_3D) v.subresourceRange.layerCount = 1;
    VkImageView r; must(vkCreateImageView(device.device, &v, nullptr, &r), "making a view"); return r;
}
// format: S8_UINT is the stencil part of a depth image
static VkImageView look_at(const Image& i, Kept& k, const Swizzle& s, VkImageViewType type, VkFormat format) { for (const Look& l : k.looks) if (l.type == type && l.format == format && l.swizzle == s) return l.view; k.looks.push_back({ s, type, format, make_view(i, format == VK_FORMAT_S8_UINT ? VK_IMAGE_ASPECT_STENCIL_BIT : i.aspects & VK_IMAGE_ASPECT_DEPTH_BIT ? VK_IMAGE_ASPECT_DEPTH_BIT : i.aspects, s, type, format == VK_FORMAT_S8_UINT ? i.format : format) }); return k.looks.back().view; }
static bool make_image(Image& i, Kept& k, const VkImageCreateInfo& c) {
    if (vkCreateImage(device.device, &c, nullptr, &i.image) != VK_SUCCESS) return false; VkMemoryRequirements r; vkGetImageMemoryRequirements(device.device, i.image, &r); if (!take(r, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 0, true, k.piece)) { vkDestroyImage(device.device, i.image, nullptr); return false; }
    must(vkBindImageMemory(device.device, i.image, k.piece.block->memory, k.piece.offset), "placing an image"); statistics.images++; i.format = c.format; i.width = c.extent.width; i.height = c.extent.height; i.layout = VK_IMAGE_LAYOUT_UNDEFINED; i.stage = 0; i.access = 0; i.view = VK_NULL_HANDLE;
    i.aspects = c.format == VK_FORMAT_D16_UNORM || c.format == VK_FORMAT_D32_SFLOAT || c.format == VK_FORMAT_X8_D24_UNORM_PACK32 ? VK_IMAGE_ASPECT_DEPTH_BIT : is_depth24(c.format) ? VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT : VK_IMAGE_ASPECT_COLOR_BIT; return true;
}
static void retire(Image& i, Kept& k) { for (Look& l : k.looks) { Dead d{}; d.view = l.view; later(d); } Dead d{}; d.image = i.image; d.view = i.view; d.piece = k.piece; later(d); k.looks.clear(); k.piece.block = nullptr; }

// ---- the size of images. A picture of 1280x720 gets grown_w x grown_h host pixels; kx, ky: that scale, across and down, in parts of kOne (both 1280 and 720 go into it). A wide picture is larger across only.
// Column x of the console covers the host's across(x) .. across(x + 1), row y edge(y) .. edge(y + 1): the host pixels whose centres lie in it. The shaders pack and convert count the same way
constexpr u32 kOne = 11520; static u32 kx = kOne, ky = kOne, grown_w = 1280, grown_h = 720; static u32 grown(u32 x, u32 k) { return (u32)(((u64)x * 2 * k + kOne - 1) / (2 * kOne)); } static u32 across(u32 x) { return grown(x, kx); } static u32 edge(u32 y) { return grown(y, ky); }
static constexpr u32 kBands = 32;
struct Surface : Image, Place {
    bool numbers = false;                                             // holds the bytes of a depth picture, though it looks like colour: a mean of such pixels would be nonsense
    Form form; Kept kept; bool temporary; Region valid, dirty; u64 painted; u64 used, checked, settled, bound, looked, remembered; Rect settled_at; u32 aa_x, aa_y; u64 sample[kBands]; std::vector<std::pair<u32, u64>> partly;      // partly: pages that hold other things too, with a sum of our bytes in them. temporary: a copy in another form or size, for a texture; never dirty
};
static u64 paint_clock;                                               // Surface::painted, never the same twice: a texture that was copied out of a picture on the card knows whether it is still the same picture
static std::vector<Surface*> surfaces; static u64 stamp = 1, bind_count = 1; static u32 limit;                // stamp: counts changes of any surface's regions
static u64 page_stamp[2][0x20000000 >> 16], page_clock = 1; static void touch_pages(Space s, u64 from, u64 to) { page_clock++; for (u64 p = from >> 16; p << 16 < to && p < std::size(page_stamp[0]); p++) page_stamp[s][p] = page_clock; }

// The CPU can write graphics memory at any time. The game's memory can say which pages were written (Windows keeps count); what these hold of an image is then newer than the image.
// `exact`: memory can tell. It is asked for all of graphics memory after every wait and flip (0.15 ms), and for one image at its first use in a frame: every question slows all threads of the program for a while
// (measured: 370 a frame cost 10 ms). Main memory is not asked about. Otherwise (some tests) nothing tells: once per epoch a surface that is used compares a few words of memory in 32 bands with what stood there; where they differ, the CPU's
// data is the newer one. A small change can be missed this way. Main memory belongs to the CPU: there, images count only while they hold something newer.
static Rect band(const Place& p, u32 b) { return p.rows >= kBands ? Rect{ 0, p.rows * b / kBands, p.row, p.rows * (b + 1) / kBands } : Rect{ (u32)((u64)p.row * b / kBands), 0, (u32)((u64)p.row * (b + 1) / kBands), p.rows }; }
static u64 spot(const Place& p, u32 b, u32& bytes) { Rect r = band(p, b); u32 w = r.x1 - r.x0; bytes = std::min(w, 8u); return (u64)(r.y0 + r.y1) / 2 * p.pitch + r.x0 + (w > 8 ? (w - 8) / 31 * (b * 7 % 32) : 0); }     // the words of a band that are compared, from the beginning of the place
static bool touches(const Region& g, const Rect& c);
static bool exact; static Memory* asked; static void ask() { if (asked == memory) return; asked = memory; std::vector<u32> p; exact = memory && memory->written(LOCAL, 0, 0x0F900000, p); }
static u64 sum(const Surface& s, const Rect* m, u32 n) {
    u64 h = n; static u8 t[4104]; for (u32 k = 0; k < n; k++) for (u32 y = m[k].y0; y < m[k].y1; y++) {
        u32 w = m[k].x1 - m[k].x0, i = 0, at = s.offset + y * s.pitch + m[k].x0; const u8* p = memory->at(s.space, at, w); if (!p) { memory->read(s.space, at, t, w); p = t; }
        for (; i + 8 <= w; i += 8) { u64 v; memcpy(&v, p + i, 8); h = _mm_crc32_u64(h, v) ^ (h << 32) * 31; } for (; i < w; i++) h = _mm_crc32_u8((u32)h, p[i]) ^ (h << 32) * 31;
    }
    return h;                                                         // of at most one page
}
static u32 bytes_in(const Rect* m, u32 n) { u32 r = 0; for (u32 k = 0; k < n; k++) r += (m[k].x1 - m[k].x0) * (m[k].y1 - m[k].y0); return r; }
static bool current(const Surface& s) { if (!s.remembered) return false; for (u64 p = s.offset >> 16, e = (last(s) - 1) >> 16; p <= e; p++) if (page_stamp[LOCAL][p] > s.remembered) return false; return true; }     // nobody wrote there since the sums were made
static void remember(Surface& s) {                                    // before an empty image begins to count, and after our own writing: what memory holds in the pages we share with others. A temporary copy never holds anything newer: it is simply made again
    if (!exact || s.space == MAIN || s.temporary) return;
    if (current(s)) return; s.remembered = page_clock; s.partly.clear(); u32 a = s.offset >> 12, b = (u32)((last(s) - 1) >> 12); Rect m[3]; auto one = [&](u32 p) { u32 n = lines(s, (u64)p << 12, (u64)(p + 1) << 12, m); if (n && bytes_in(m, n) < 4096) s.partly.push_back({ p, sum(s, m, n) }); };
    if (s.row == s.pitch) { one(a); if (b != a) one(b); } else for (u32 p = a; p <= b; p++) one(p);
}
static void news(Surface& s, u32 from, u32 to) {                      // the pages from..to were written
    Rect m[3]; bool any = false; for (u32 p = std::max(from, s.offset >> 12), e = std::min(to, (u32)((last(s) - 1) >> 12) + 1); p < e; p++) {
        u32 n = lines(s, (u64)p << 12, (u64)(p + 1) << 12, m); if (!n) continue;
        if (bytes_in(m, n) < 4096) { u64 h = sum(s, m, n); auto i = std::lower_bound(s.partly.begin(), s.partly.end(), p, [](auto& x, u32 q) { return x.first < q; }); if (i != s.partly.end() && i->first == p) { if (i->second == h) continue; i->second = h; } }     // only a neighbour changed
        while (n-- > 0) if (cut(s.valid, m[n])) { cut(s.dirty, m[n]); any = true; }
    }
    if (any) { statistics.found_changed++; stamp++; if (s.valid.size() > 48) s.valid = s.dirty; }
}
static bool look(Space space, u64 from, u64 to) {                     // takes note of what was written there by others. false: memory cannot tell
    static std::vector<u32> pages; pages.clear(); if (from >= to) return false; u64 since = __rdtsc(); bool told = memory->written(space, (u32)from, (u32)(to - from), pages); statistics.asked++; statistics.ask_ticks += __rdtsc() - since; statistics.pages_written += pages.size(); if (!told) return false;
    for (size_t i = 0; i < pages.size();) { size_t k = i + 1; while (k < pages.size() && pages[k] == pages[k - 1] + 1) k++; u32 a = pages[i], b = pages[k - 1] + 1; i = k; touch_pages(space, (u64)a << 12, (u64)b << 12); if (space == LOCAL) for (Surface* s : surfaces) if (s->space == LOCAL && !s->valid.empty() && s->offset < (u64)b << 12 && (u64)a << 12 < last(*s)) news(*s, a, b); }
    return true;
}
// Asking costs time for every page that is asked about. Only parts of graphics memory (64 KB each) where images, textures or the shelf have something are asked about after every wait; Windows keeps the others in mind until somebody takes an interest in them.
static u8 watched[0x0F900000 >> 16]; static std::vector<std::pair<u32, u32>> watched_runs[2]; static bool runs_old; enum : u8 { ANYBODY = 1, SHELF = 2 };      // runs: of all, of the shelf's
static void take_interest(Space s, u64 from, u64 to, u8 who = ANYBODY) {
    if (s != LOCAL || !exact || from >= to) return; for (u64 p = from >> 16, e = std::min<u64>(((to - 1) >> 16) + 1, std::size(watched)); p < e; p++) if (!(watched[p] & who)) { u64 q = p; while (q < e && !(watched[q] & who)) watched[q++] |= who | ANYBODY; runs_old = true; look(LOCAL, p << 16, q << 16); p = q; }
}
static bool nobody_looks(u32 from, u64 to) { for (u64 p = from >> 16, e = std::min<u64>(((to - 1) >> 16) + 1, std::size(watched)); p < e; p++) if (watched[p]) return false; return true; }      // of graphics memory: no picture, no texture, nothing on the shelf. Whoever comes there first looks then, so nothing has to be asked now
static void look_all(bool shelf = false) {
    if (runs_old) { runs_old = false; for (u32 k = 0; k < 2; k++) { auto& r = watched_runs[k]; r.clear(); for (u32 p = 0; p < std::size(watched); p++) if (watched[p] >> k & 1) { if (!r.empty() && p - r.back().second <= 8) r.back().second = p + 1; else r.push_back({ p, p + 1 }); } } }
    for (auto [a, b] : watched_runs[shelf]) look(LOCAL, (u64)a << 16, (u64)b << 16);
}
u64 memory_clock() { return page_clock; }
static bool doubt; void memory_doubt() { doubt = true; statistics.doubts++; }
void still_forget() { for (u8& w : watched) w &= ~SHELF; runs_old = true; }
bool still(u32 offset, u32 bytes, u64 since) { if (!exact || !bytes) return false; if (doubt) { doubt = false; look_all(true); statistics.looks++; } take_interest(LOCAL, offset, (u64)offset + bytes, SHELF); for (u64 p = offset >> 16, e = ((u64)offset + bytes - 1) >> 16; p <= e; p++) if (p >= std::size(watched) || page_stamp[LOCAL][p] > since) return false; return true; }
static void sample(Surface& s, u64* to) {
    if (exact) { if (to == s.sample) remember(s); return; } if (s.space == MAIN) return; u8* m = memory->at(s.space, s.offset, (u32)(last(s) - s.offset)); for (u32 b = 0; b < kBands; b++) { u32 n; u64 at = spot(s, b, n); to[b] = 0; if (m) memcpy(&to[b], m + at, n); else if (n) memory->read(s.space, s.offset + (u32)at, &to[b], n); }
}
static void check(Surface& s, u64 from = 0, u64 to = 0) {             // from..to: memory that is known to have changed
    if (s.checked == epoch) return; s.checked = epoch; if (exact && s.space == LOCAL) return; if (s.valid.empty()) { sample(s, s.sample); return; }
    if (s.space == MAIN) { if (s.valid != s.dirty) { s.valid = s.dirty; stamp++; } return; }
    u64 now[kBands]; sample(s, now); for (u32 b = 0; b < kBands; b++) if (now[b] != s.sample[b]) { s.sample[b] = now[b]; u32 n; u64 at = s.offset + spot(s, b, n); if (at < to && from < at + n) continue; Rect r = band(s, b); if (cut(s.valid, r)) stamp++; cut(s.dirty, r); statistics.found_changed++; }
}
static void before_memory(const Place& p) { if (exact && p.space == LOCAL) { if (nobody_looks(p.offset, last(p))) return; look(LOCAL, p.offset, last(p)); return; } for (Surface* s : surfaces) if (near_to(*s, p)) check(*s); }                                       // we are about to write there ourselves
static void after_memory(const Place& p) {                            // our own writing is no news
    if (!exact || p.space == MAIN) { touch_pages(p.space, p.offset, last(p)); for (Surface* s : surfaces) if (near_to(*s, p)) sample(*s, s->sample); return; }
    if (nobody_looks(p.offset, last(p))) return;
    static std::vector<u32> own; own.clear(); memory->written(LOCAL, p.offset, (u32)(last(p) - p.offset), own); static std::vector<Surface*> beside; beside.clear(); Rect m[2]; for (Surface* s : surfaces) if (near_to(*s, p) && like(*s, p) && !onto(p, whole(p), *s, m) && current(*s)) beside.push_back(s);      // in the same rows, but none of its bytes
    touch_pages(LOCAL, p.offset, last(p)); for (Surface* s : beside) s->remembered = page_clock; for (Surface* s : surfaces) if (near_to(*s, p)) { if (s->dirty.empty()) { s->remembered = 0; s->partly.clear(); } else remember(*s); }       // without sums every written page counts as news, which for an image that memory has too only means loading it again
}

static u32 aligned_stride(u32 w, u32 bytes) { return align(w * bytes, 4); }
static void memory_rows(bool out, Space space, u32 at, u32 pitch, u32 line, u32 rows, u8* p, u32 stride) {      // out: from the console's memory to p
    u64 all = (u64)pitch * (rows - 1) + line; if (u8* m = all <= ~0u ? memory->at(space, at, (u32)all) : nullptr) { if (line == pitch && line == stride) { if (out) memcpy(p, m, all); else memcpy(m, p, all); } else for (u32 y = 0; y < rows; y++) if (out) memcpy(p + (size_t)y * stride, m + (size_t)y * pitch, line); else memcpy(m + (size_t)y * pitch, p + (size_t)y * stride, line); }
    else for (u32 y = 0; y < rows; y++) if (out) memory->read(space, at + y * pitch, p + (size_t)y * stride, line); else memory->write(space, at + y * pitch, p + (size_t)y * stride, line);
}
static void swizzle_rows(bool out, u32 w, u32 h, u32 bytes, u8* block, u8* p, u32 stride) {                     // out: from the console's order to rows. The bits of x and y take turns, x first, as long as both have some
    static std::vector<u32> tx, ty; tx.resize(w); ty.resize(h); auto spread = [](u32 v, u32 own, u32 other, u32 first) { u32 r = 0; for (u32 b = 0, at = 0; b < own; b++) { at = b < other ? b * 2 + first : b + other; r |= (v >> b & 1) << at; } return r; };
    u32 lw = 0, lh = 0; while (1u << lw < w) lw++; while (1u << lh < h) lh++; for (u32 x = 0; x < w; x++) tx[x] = spread(x, lw, lh, 0); for (u32 y = 0; y < h; y++) ty[y] = spread(y, lh, lw, 1);
    for (u32 y = 0; y < h; y++) for (u32 x = 0; x < w; x++) { u8 *a = block + (size_t)(tx[x] | ty[y]) * bytes, *b = p + (size_t)y * stride + (size_t)x * bytes; if (out) memcpy(b, a, bytes); else memcpy(a, b, bytes); }
}

// ---- conversions on the GPU: images <-> buffers with the console's bytes (rows packed, at multiples of 4). Host: the image's own pixels, else the console's size
struct Push { u32 mode, grid, kx, ky, width, height, out_x, out_y, in_x, in_y, bytes, swap, in_row, out_row, keep, set, a_at, o_at, real; };
struct Part { VkBuffer buffer; u64 offset, size; }; static VkDescriptorSetLayout convert_set, pack_set, stretch_set; static VkPipelineLayout convert_layout, pack_layout, stretch_layout; static VkPipeline convert_pipeline, pack_pipelines[2], depth_pipeline; static VkSampler stretch_samplers[2]; static Buffer scratch[2], readback; static constexpr u64 kPiece = 64 << 20;
static VkBuffer scratch_buffer(u32 n, u64 size) { Buffer& b = scratch[n]; if (b.size < size) { retire(b); u64 s = 4 << 20; while (s < size) s *= 2; b = make_buffer(s, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 0); } return b.buffer; }
static void convert(Push p, Part a, Part o) {
    Part all[2] = { a, o }; u32* at[2] = { &p.a_at, &p.o_at }; VkDescriptorBufferInfo b[2]; VkWriteDescriptorSet w[2]; for (u32 i = 0; i < 2; i++) { u64 from = all[i].offset & ~255ull; *at[i] = (u32)(all[i].offset - from) / 4; b[i] = { all[i].buffer, from, align(all[i].offset + all[i].size - from, 4) }; w[i] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET }; w[i].dstBinding = i; w[i].descriptorCount = 1; w[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; w[i].pBufferInfo = &b[i]; }
    p.kx = kx; p.ky = ky; p.real = depth24 == VK_FORMAT_D32_SFLOAT_S8_UINT; VkCommandBuffer c = cb(); vkCmdBindPipeline(c, VK_PIPELINE_BIND_POINT_COMPUTE, convert_pipeline); vkCmdPushDescriptorSetKHR(c, VK_PIPELINE_BIND_POINT_COMPUTE, convert_layout, 0, 2, w); vkCmdPushConstants(c, convert_layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof p, &p); vkCmdDispatch(c, (p.out_row / 4 + 15) / 16, (p.height + 3) / 4, 1);
}
static u32 turned(u32 v, u32 unit) { return unit == 4 ? _byteswap_ulong(v) : unit == 2 ? (v & 0x00FF00FF) << 8 | (v >> 8 & 0x00FF00FF) : v; }
struct Half { Rect host; u32 w, h, row, s_row; u64 colour, stencil; VkBufferImageCopy copy[2]; u32 copies; };                // how the image side of a conversion lies in the scratch buffer
static Half half(const Surface& s, const Rect& r) {
    Half h{}; h.host = { across(r.x0), edge(r.y0), across(r.x1), edge(r.y1) }; h.w = h.host.x1 - h.host.x0; h.h = h.host.y1 - h.host.y0; u32 n = s.form.bytes, len = align(h.w, n < 4 ? 4 / n : 1); h.row = len * n; h.colour = align((u64)h.row * h.h, 256); bool both = s.form.depth && n == 4; if (both) { h.s_row = align(h.w, 4); h.stencil = align((u64)h.s_row * h.h, 256); }
    for (u32 i = 0; i < (both ? 2u : 1u); i++) { VkBufferImageCopy& c = h.copy[h.copies++]; c.bufferOffset = i ? h.colour : 0; c.bufferRowLength = i ? h.s_row : len; c.imageSubresource = { (VkImageAspectFlags)(!s.form.depth ? VK_IMAGE_ASPECT_COLOR_BIT : i ? VK_IMAGE_ASPECT_STENCIL_BIT : VK_IMAGE_ASPECT_DEPTH_BIT), 0, 0, 1 }; c.imageOffset = { (s32)h.host.x0, (s32)h.host.y0, 0 }; c.imageExtent = { h.w, h.h, 1 }; }
    return h;
}
static bool eight_bits(const Surface& s) { return s.format == VK_FORMAT_B8G8R8A8_UNORM || s.format == VK_FORMAT_R8G8B8A8_UNORM; } static bool deep(const Surface& s) { return s.form.depth && s.form.bytes == 4; }
static void look_through(Surface& s, VkPipelineStageFlags2 stage, VkDescriptorImageInfo i[2]) { to_layout(s, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, stage, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT); i[0] = { stretch_samplers[0], look_at(s, s.kept, {}, VK_IMAGE_VIEW_TYPE_2D, s.format), s.layout }; if (deep(s)) i[1] = { stretch_samplers[0], look_at(s, s.kept, {}, VK_IMAGE_VIEW_TYPE_2D, VK_FORMAT_S8_UINT), s.layout }; }
static void pack_quickly(Surface& s, Rect r, VkBuffer to, u64 offset, u32 stride, bool host) {
    struct { u32 mode, kx, ky, width, height, x0, y0, row, o_at, keep, set; } p{ (u32)(s.format == VK_FORMAT_R8G8B8A8_UNORM) | (u32)s.numbers << 1, host ? 0 : kx, ky, r.x1 - r.x0, r.y1 - r.y0, r.x0, r.y0, stride / 4, (u32)(offset & 255) / 4, s.form.keep, s.form.set }; if (host) { p.x0 = across(r.x0); p.y0 = edge(r.y0); p.width = across(r.x1) - p.x0; p.height = edge(r.y1) - p.y0; }
    VkDescriptorImageInfo i[2]; look_through(s, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, i); step(); VkDescriptorBufferInfo b{ to, offset & ~255ull, (u64)stride * p.height + (offset & 255) }; VkWriteDescriptorSet w[3]; for (u32 n = 0; n < 3; n++) { w[n] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET }; w[n].dstBinding = 2 - n; w[n].descriptorCount = 1; w[n].descriptorType = n ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; if (n) w[n].pImageInfo = &i[2 - n]; else w[n].pBufferInfo = &b; } if (!deep(s)) w[1] = w[2];
    VkCommandBuffer c = cb(); vkCmdBindPipeline(c, VK_PIPELINE_BIND_POINT_COMPUTE, pack_pipelines[deep(s)]); vkCmdPushDescriptorSetKHR(c, VK_PIPELINE_BIND_POINT_COMPUTE, pack_layout, 0, deep(s) ? 3 : 2, w); vkCmdPushConstants(c, pack_layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof p, &p); vkCmdDispatch(c, (p.width + 15) / 16, (p.height + 3) / 4, 1);
}
static void pack(Surface& s, Rect r, VkBuffer to, u64 offset, u32 stride, bool host) {
    if (eight_bits(s) || deep(s)) { pack_quickly(s, r, to, offset, stride, host); return; }
    Half h = half(s, r); if (h.colour + h.stencil > kPiece && r.y1 - r.y0 > 1) { u32 m = (r.y0 + r.y1) / 2; pack(s, { r.x0, r.y0, r.x1, m }, to, offset, stride, host); pack(s, { r.x0, m, r.x1, r.y1 }, to, offset + (u64)stride * (host ? edge(m) - edge(r.y0) : m - r.y0), stride, host); return; }
    VkBuffer t = scratch_buffer(0, h.colour + h.stencil); to_layout(s, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT); step(); vkCmdCopyImageToBuffer(cb(), s.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, t, h.copies, h.copy); step();
    Push p{}; p.grid = host ? 0 : 2; p.width = host ? h.w : r.x1 - r.x0; p.height = host ? h.h : r.y1 - r.y0; if (!host) { p.out_x = r.x0; p.out_y = r.y0; p.in_x = h.host.x0; p.in_y = h.host.y0; } p.bytes = s.form.bytes; p.swap = s.form.unit; p.in_row = h.row; p.out_row = stride; p.keep = turned(s.form.keep, p.swap); p.set = turned(s.form.set, p.swap);
    if (p.bytes == 2) { p.keep = (p.keep & 0xFFFF); p.set &= 0xFFFF; } convert(p, { t, 0, h.colour }, { to, offset, (u64)stride * p.height });
}
static void unpack(VkBuffer from, u64 offset, u32 stride, Surface& s, Rect r, bool host) {
    Half h = half(s, r); if (h.colour + h.stencil > kPiece && r.y1 - r.y0 > 1) { u32 m = (r.y0 + r.y1) / 2; unpack(from, offset, stride, s, { r.x0, r.y0, r.x1, m }, host); unpack(from, offset + (u64)stride * (host ? edge(m) - edge(r.y0) : m - r.y0), stride, s, { r.x0, m, r.x1, r.y1 }, host); return; }
    VkBuffer t = scratch_buffer(0, h.colour + h.stencil); step();
    for (u32 i = 0; i < h.copies; i++) {
        Push p{}; p.mode = h.stencil ? 1 + i : 0; p.grid = host ? 0 : 1; p.width = h.w; p.height = h.h; if (!host) { p.out_x = h.host.x0; p.out_y = h.host.y0; p.in_x = r.x0; p.in_y = r.y0; } p.bytes = s.form.bytes; p.swap = s.form.unit; p.in_row = stride; p.out_row = i ? h.s_row : h.row; p.keep = s.form.keep; p.set = s.form.set;
        convert(p, { from, offset, (u64)stride * (host ? h.h : r.y1 - r.y0) }, { t, i ? h.colour : 0, i ? h.stencil : h.colour });
    }
    to_layout(s, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT); step(); vkCmdCopyBufferToImage(cb(), t, s.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, h.copies, h.copy);
}
static Rect pixels(const Place& p, const Rect& r) { return p.swizzled ? Rect{ 0, 0, p.w, p.h } : Rect{ r.x0 / p.bytes, r.y0, (r.x1 + p.bytes - 1) / p.bytes, r.y1 }; }       // all pixels that the bytes touch
static bool on_pixels(const Place& p, const Rect& r) { return p.swizzled ? r == whole(p) : r.x0 % p.bytes == 0 && r.x1 % p.bytes == 0; }
// Drawing of our own: one triangle over a part of an image. The caller sets the constants, draws and ends it
static VkPipeline make_drawing(VkFormat f, const u32* code, size_t bytes, bool over = false) {     // over: laid over what is there, colours already multiplied by alpha
    VkShaderModule m[2]; VkShaderModuleCreateInfo c{ VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO }; c.codeSize = sizeof k_stretch_vert; c.pCode = k_stretch_vert; must(vkCreateShaderModule(device.device, &c, nullptr, &m[0]), "making a shader"); c.codeSize = bytes; c.pCode = code; must(vkCreateShaderModule(device.device, &c, nullptr, &m[1]), "making a shader");
    VkPipelineShaderStageCreateInfo s[2]{}; for (u32 i = 0; i < 2; i++) { s[i].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO; s[i].stage = i ? VK_SHADER_STAGE_FRAGMENT_BIT : VK_SHADER_STAGE_VERTEX_BIT; s[i].module = m[i]; s[i].pName = "main"; }
    VkPipelineVertexInputStateCreateInfo v{ VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO }; VkPipelineInputAssemblyStateCreateInfo a{ VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO }; a.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST; VkPipelineViewportStateCreateInfo p{ VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO }; p.viewportCount = p.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo r{ VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO }; r.cullMode = VK_CULL_MODE_NONE; r.lineWidth = 1; VkPipelineMultisampleStateCreateInfo ms{ VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO }; ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT; VkPipelineColorBlendAttachmentState w{}; w.colorWriteMask = 15; if (over) { w.blendEnable = VK_TRUE; w.srcColorBlendFactor = w.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE; w.dstColorBlendFactor = w.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA; } VkPipelineColorBlendStateCreateInfo b{ VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO }; b.attachmentCount = 1; b.pAttachments = &w;
    VkDynamicState d[2] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR }; VkPipelineDynamicStateCreateInfo ds{ VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO }; ds.dynamicStateCount = 2; ds.pDynamicStates = d; VkPipelineRenderingCreateInfo o{ VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO }; o.colorAttachmentCount = 1; o.pColorAttachmentFormats = &f;
    VkGraphicsPipelineCreateInfo g{ VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO }; g.pNext = &o; g.stageCount = 2; g.pStages = s; g.pVertexInputState = &v; g.pInputAssemblyState = &a; g.pViewportState = &p; g.pRasterizationState = &r; g.pMultisampleState = &ms; g.pColorBlendState = &b; g.pDynamicState = &ds; g.layout = stretch_layout; VkPipeline l; must(vkCreateGraphicsPipelines(device.device, device.cache, 1, &g, nullptr, &l), "making a pipeline"); for (VkShaderModule x : m) vkDestroyShaderModule(device.device, x, nullptr); return l;
}
static void draw_into(Image& to, VkRect2D area, bool clear, VkPipeline l, const VkDescriptorImageInfo* i, u32 images) {
    to_layout(to, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT); render_end(); state_count++;
    VkRenderingAttachmentInfo a{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO }; a.imageView = to.view; a.imageLayout = to.layout; a.loadOp = clear ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD; a.storeOp = VK_ATTACHMENT_STORE_OP_STORE; a.clearValue.color.float32[3] = 1; VkRenderingInfo r{ VK_STRUCTURE_TYPE_RENDERING_INFO }; r.renderArea = clear ? VkRect2D{ {}, { to.width, to.height } } : area; r.layerCount = 1; r.colorAttachmentCount = 1; r.pColorAttachments = &a;
    VkCommandBuffer c = cb(); vkCmdBeginRendering(c, &r); VkViewport v{ 0, 0, (float)to.width, (float)to.height, 0, 1 }; vkCmdSetViewport(c, 0, 1, &v); vkCmdSetScissor(c, 0, 1, &area); vkCmdBindPipeline(c, VK_PIPELINE_BIND_POINT_GRAPHICS, l);
    VkWriteDescriptorSet w[2]; for (u32 n = 0; n < images; n++) { w[n] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET }; w[n].dstBinding = n; w[n].descriptorCount = 1; w[n].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w[n].pImageInfo = &i[n]; } vkCmdPushDescriptorSetKHR(c, VK_PIPELINE_BIND_POINT_GRAPHICS, stretch_layout, 0, images, w);
}
static void depth_as_colour(Surface& a, const Rect& p, Surface& b, const Rect& q) {     // the same through buffers takes ten times as long, and the game reads its depth in most passes
    if (!depth_pipeline) depth_pipeline = make_drawing(VK_FORMAT_B8G8R8A8_UNORM, k_depth_as_colour_frag, sizeof k_depth_as_colour_frag); VkDescriptorImageInfo i[2]; look_through(a, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, i); draw_into(b, { { (s32)across(q.x0), (s32)edge(q.y0) }, { across(q.x1) - across(q.x0), edge(q.y1) - edge(q.y0) } }, false, depth_pipeline, i, 2);
    s32 d[2] = { (s32)across(p.x0) - (s32)across(q.x0), (s32)edge(p.y0) - (s32)edge(q.y0) }; VkCommandBuffer c = cb(); vkCmdPushConstants(c, stretch_layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof d, d); vkCmdDraw(c, 3, 1, 0, 0); vkCmdEndRendering(c);
}
// From one image to another. Both rectangles are in bytes, on whole pixels, equally large.
static void transfer(Surface& a, const Rect& from, Surface& b, const Rect& to) {
    Rect p = pixels(a, from), q = pixels(b, to); s32 dx = (s32)p.x0 - (s32)q.x0, dy = (s32)p.y0 - (s32)q.y0; bool same = a.form.bytes == b.form.bytes && !((s64)dx * kx % kOne) && !((s64)dy * ky % kOne); statistics.transfers++;      // same: host pixels fall on host pixels
    b.numbers = deep(a) || a.numbers;
    if (same && &a != &b && a.form.unit == b.form.unit && a.form.depth == b.form.depth && a.form.keep == b.form.keep && a.form.set == b.form.set && (a.format == b.format || !a.form.depth)) {
        VkImageCopy c{}; c.srcSubresource = { a.aspects, 0, 0, 1 }; c.dstSubresource = { b.aspects, 0, 0, 1 }; c.srcOffset = { (s32)across(p.x0), (s32)edge(p.y0), 0 }; c.dstOffset = { (s32)across(q.x0), (s32)edge(q.y0), 0 }; c.extent = { across(p.x1) - across(p.x0), edge(p.y1) - edge(p.y0), 1 };
        to_layout(a, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT); to_layout(b, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT); render_end(); vkCmdCopyImage(cb(), a.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, b.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c); return;
    }
    if (same && deep(a) && b.format == VK_FORMAT_B8G8R8A8_UNORM && b.form.keep == ~0u) { depth_as_colour(a, p, b, q); return; }
    u32 w = same ? across(p.x1) - across(p.x0) : p.x1 - p.x0, stride = aligned_stride(w, a.form.bytes); u32 rows = p.y1 - p.y0, some = (u32)std::max<u64>(1, kPiece / std::max<u64>(1, (u64)stride * (same ? ky / kOne + 1 : 1)));
    for (u32 y = 0; y < rows; y += some) { u32 n = std::min(some, rows - y); u32 hn = same ? edge(p.y0 + y + n) - edge(p.y0 + y) : n; VkBuffer t = scratch_buffer(1, (u64)stride * hn); pack(a, { p.x0, p.y0 + y, p.x1, p.y0 + y + n }, t, 0, stride, same); unpack(t, 0, stride, b, { q.x0, q.y0 + y, q.x1, q.y0 + y + n }, same); }
}
static void load(Surface& s, const Rect& bytes) {                     // memory -> image
    Rect r = pixels(s, bytes); u32 line = (r.x1 - r.x0) * s.bytes, stride = align(line, 4), some = s.swizzled ? r.y1 : std::max(1u, (16u << 20) / stride); statistics.loads++; statistics.loaded += (u64)line * (r.y1 - r.y0);
    for (u32 y = r.y0; y < r.y1; y += some) {
        u32 n = std::min(some, r.y1 - y); Room m = room((u64)stride * n, 256);
        if (s.swizzled) { static std::vector<u8> block, rows; block.resize(s.row); rows.resize((size_t)stride * n); memory_rows(true, s.space, s.offset, s.row, s.row, 1, block.data(), s.row); swizzle_rows(true, s.w, s.h, s.bytes, block.data(), rows.data(), stride); memcpy(m.data, rows.data(), rows.size()); }
        else memory_rows(true, s.space, s.offset + y * s.pitch + r.x0 * s.bytes, s.pitch, line, n, m.data, stride);
        unpack(m.buffer, m.offset, stride, s, { r.x0, y, r.x1, y + n }, false);
    }
}
static void load_from(Surface& s, const Rect& to, Space space, u32 at, u32 pitch) {      // the same out of other memory, whole pixels
    Rect r = pixels(s, to); u32 line = (r.x1 - r.x0) * s.bytes, rows = r.y1 - r.y0; u64 all = (u64)pitch * (rows - 1) + line; statistics.loads++; statistics.loaded += (u64)line * rows;
    if (Direct x = pitch % 4 || all > kPiece ? Direct{} : direct(*memory, space, at, (u32)all); x.buffer) { VkBuffer t = scratch_buffer(1, align(all, 4)); step(); VkBufferCopy c{ x.at, 0, all }; vkCmdCopyBuffer(cb(), x.buffer, t, 1, &c); reading_until = next; statistics.direct += all; unpack(t, 0, pitch, s, r, false); return; }
    u32 stride = align(line, 4), some = std::max(1u, (16u << 20) / stride); for (u32 y = 0; y < rows; y += some) { u32 n = std::min(some, rows - y); Room m = room((u64)stride * n, 256); memory_rows(true, space, at + y * pitch, pitch, line, n, m.data, stride); unpack(m.buffer, m.offset, stride, s, { r.x0, r.y0 + y, r.x1, r.y0 + y + n }, false); }
}
static void store(const std::vector<Surface*>& list) {                // everything dirty in these: images -> memory, and waits
    struct Job { Surface* s; Rect bytes, r; u32 stride; u64 at; Direct to; }; static std::vector<Job> jobs; jobs.clear(); u64 size = 0;
    for (Surface* s : list) if (!s->dirty.empty()) before_memory(*s);
    for (Surface* s : list) { if (s->dirty.empty()) continue; if (s->swizzled) { Rect r = pixels(*s, {}); u32 stride = aligned_stride(s->w, s->bytes); jobs.push_back({ s, {}, r, stride, size }); size = align(size + (u64)stride * s->h, 256); } else for (const Rect& d : s->dirty) { Rect r = pixels(*s, d); u32 stride = aligned_stride(r.x1 - r.x0, s->bytes); jobs.push_back({ s, d, r, stride, size }); size = align(size + (u64)stride * (r.y1 - r.y0), 256); } }
    if (jobs.empty()) return; if (readback.size < size) { retire(readback); readback = make_buffer(align(size * 5 / 4, 1 << 20), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, kHost, VK_MEMORY_PROPERTY_HOST_CACHED_BIT); }
    VkBuffer near_buffer = scratch_buffer(1, size); for (Job& j : jobs) pack(*j.s, j.r, near_buffer, j.at, j.stride, false); step(); static std::vector<VkBufferCopy> moves, own; moves.clear(); static constexpr u32 kTail = 64;     // plain copies over the bus are much faster than shaders that write over it
    auto first = [](const Job& j) { return j.s->offset + j.bytes.y0 * j.s->pitch + j.bytes.x0; }; auto tail = [](const Job& j) { return std::min(kTail, j.bytes.x1 - j.bytes.x0); }; auto last_row = [](const Job& j) { return j.at + (u64)(j.bytes.y1 - j.bytes.y0 - 1) * j.stride + (j.bytes.x0 - j.r.x0 * j.s->bytes); };
    for (Job& j : jobs) {                                             // straight into the game's main memory where that works; the end of the last row also comes the other way, to see that it did
        Surface& s = *j.s; u32 line = j.bytes.x1 - j.bytes.x0, rows = j.bytes.y1 - j.bytes.y0; j.to = s.swizzled || s.space != MAIN ? Direct{} : direct(*memory, s.space, first(j), s.pitch * (rows - 1) + line); if (!j.to.buffer) { moves.push_back({ j.at, j.at, (u64)j.stride * (j.r.y1 - j.r.y0) }); continue; }
        u64 from = j.at + (j.bytes.x0 - j.r.x0 * s.bytes); own.clear(); if (line == s.pitch && line == j.stride) own.push_back({ from, j.to.at, (u64)line * rows }); else for (u32 y = 0; y < rows; y++) own.push_back({ from + (u64)y * j.stride, j.to.at + (u64)y * s.pitch, line });
        vkCmdCopyBuffer(cb(), near_buffer, j.to.buffer, (u32)own.size(), own.data()); u64 t = last_row(j) + line - tail(j); moves.push_back({ t, t, tail(j) }); statistics.direct += (u64)line * rows;
    }
    vkCmdCopyBuffer(cb(), near_buffer, readback.buffer, (u32)moves.size(), moves.data()); step(VK_PIPELINE_STAGE_2_HOST_BIT, VK_ACCESS_2_HOST_READ_BIT); wait_done(submit()); statistics.stores++; statistics.stored += size;
    bool wrong = false; for (Job& j : jobs) if (j.to.buffer) { const u8* m = memory->at(j.s->space, first(j) + (j.bytes.y1 - j.bytes.y0 - 1) * j.s->pitch + j.bytes.x1 - j.bytes.x0 - tail(j), tail(j)); wrong |= !m || memcmp(m, readback.data + last_row(j) + j.bytes.x1 - j.bytes.x0 - tail(j), tail(j)); }
    if (wrong) { direct_failed("a picture did not arrive"); VkBufferCopy move{ 0, 0, size }; step(); vkCmdCopyBuffer(cb(), near_buffer, readback.buffer, 1, &move); step(VK_PIPELINE_STAGE_2_HOST_BIT, VK_ACCESS_2_HOST_READ_BIT); wait_done(submit()); for (Job& j : jobs) j.to = {}; }
    for (Job& j : jobs) {
        Surface& s = *j.s; if (j.to.buffer) continue; u8* p = readback.data + j.at; if (!s.swizzled) { memory_rows(false, s.space, s.offset + j.bytes.y0 * s.pitch + j.bytes.x0, s.pitch, j.bytes.x1 - j.bytes.x0, j.bytes.y1 - j.bytes.y0, p + (j.bytes.x0 - j.r.x0 * s.bytes), j.stride); continue; }
        static std::vector<u8> block; block.resize(s.row); swizzle_rows(false, s.w, s.h, s.bytes, block.data(), p, j.stride); for (const Rect& d : s.dirty) memory->write(s.space, s.offset + d.x0, block.data() + d.x0, d.x1 - d.x0);
    }
    for (Job& j : jobs) if (!j.s->dirty.empty()) { j.s->dirty.clear(); after_memory(*j.s); } stamp++;
}
static void store(Surface* s) { static std::vector<Surface*> one; one.assign(1, s); store(one); }

// ---- keeping surfaces up to date
// Images whose picture is gone wait here for the next one of the same size and kind: a game that lays out its shadow maps anew for every picture would have some made and destroyed each time, which costs milliseconds
struct Spare { Image image; Kept kept; u32 w, h; VkFormat format; VkImageUsageFlags usage; u64 since; }; static std::vector<Spare> spares; constexpr size_t kSpares = 24;
static void drop_spares(u64 older_than) { for (size_t i = spares.size(); i-- > 0;) if (spares[i].since < older_than) { retire(spares[i].image, spares[i].kept); spares.erase(spares.begin() + i); } }
static VkImageUsageFlags usage_of(const Form& f, bool temporary) { VkImageUsageFlags u = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT; if (!temporary || f.format == VK_FORMAT_B8G8R8A8_UNORM) u |= f.depth ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT; return u; }      // copies too: depth is drawn into them
static void put_away(Surface& s) {
    if (spares.size() >= kSpares) { size_t old = 0; for (size_t i = 1; i < spares.size(); i++) if (spares[i].since < spares[old].since) old = i; retire(spares[old].image, spares[old].kept); spares.erase(spares.begin() + old); }
    spares.push_back({ (Image&)s, std::move(s.kept), across(s.w), edge(s.h), s.form.format, usage_of(s.form, s.temporary), frame }); s.kept = {};
}
static bool take_again(Surface& s, u32 w, u32 h, VkFormat format, VkImageUsageFlags usage) {      // its layout and last use come along, so the next barrier is right
    for (size_t i = spares.size(); i-- > 0;) if (Spare& x = spares[i]; x.w == w && x.h == h && x.format == format && x.usage == usage) { (Image&)s = x.image; s.kept = std::move(x.kept); spares.erase(spares.begin() + i); statistics.images_again++; return true; } return false;
}
static void remove(Surface* s) { put_away(*s); surfaces.erase(std::find(surfaces.begin(), surfaces.end(), s)); delete s; stamp++; }
static Surface* make(const Place& p, const Form& f, bool temporary) {
    if (!temporary) take_interest(p.space, p.offset, last(p));         // from its first moment on: what was written there before is no news for it, and what comes later is
    if (across(p.w) > limit || edge(p.h) > limit) { static u32 told; if (told++ < 5) log("a picture of %ux%u does not fit the GPU at this scale", p.w, p.h); return nullptr; }
    Surface* s = new Surface{}; (Place&)*s = p; s->form = f; s->temporary = temporary; s->aa_x = s->aa_y = 1; s->used = frame; VkImageCreateInfo c{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO }; c.imageType = VK_IMAGE_TYPE_2D; c.format = f.format; c.extent = { across(p.w), edge(p.h), 1 }; c.mipLevels = c.arrayLayers = 1; c.samples = VK_SAMPLE_COUNT_1_BIT; c.tiling = VK_IMAGE_TILING_OPTIMAL;
    c.usage = usage_of(f, temporary);
    static const VkFormat ways[2][2] = { { VK_FORMAT_B8G8R8A8_UNORM, VK_FORMAT_B8G8R8A8_SRGB }, { VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_R8G8B8A8_SRGB } }; VkImageFormatListCreateInfo fl{ VK_STRUCTURE_TYPE_IMAGE_FORMAT_LIST_CREATE_INFO }; fl.viewFormatCount = 2; for (auto& w : ways) if (w[0] == f.format) { fl.pViewFormats = w; c.pNext = &fl; c.flags = VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT; }
    if (!spares.empty() || surfaces.size() > 8) for (u32 round = 0; round < 2; round++) {
        if (take_again(*s, c.extent.width, c.extent.height, c.format, c.usage)) { surfaces.push_back(s); sample(*s, s->sample); s->checked = epoch; stamp++; return s; }
        Surface* gone = nullptr; for (Surface* x : surfaces) if (x->valid.empty() && x->dirty.empty() && x->used < frame && x->bound != bind_count && x->form.format == f.format && x->temporary == temporary && across(x->w) == c.extent.width && edge(x->h) == c.extent.height) gone = x; if (!gone) break; remove(gone);      // its picture was overwritten in another shape
    }
    if (!make_image(*s, s->kept, c)) { static u32 told; if (told++ < 5) log("no image of %ux%u in Vulkan's format %u", c.extent.width, c.extent.height, f.format); delete s; return nullptr; } s->view = make_view(*s, s->aspects, {}, VK_IMAGE_VIEW_TYPE_2D, s->format); surfaces.push_back(s); sample(*s, s->sample); s->checked = epoch; stamp++; statistics.surfaces_made++; return s;
}
// Two pictures of different shape in the same memory. When the bytes lie without gaps in both, they go from one to the other on the card: out of x as memory would hold them, and into s
static bool in_one_piece(const Place& p, const Rect& r) { return !p.swizzled && ((r.x0 == 0 && r.x1 == p.pitch) || r.y1 == r.y0 + 1); }
struct Reshape { Surface* x; u32 y0, y1; u64 from, to; };              // rows of x, and the bytes of memory that s takes out of them
static bool can_reshape(Surface& x, const Surface& s, const Region& need, std::vector<Reshape>& jobs) {      // all that is newer in x, as far as s needs it; false: over memory. s: on whole pixels, four bytes at least
    const size_t before = jobs.size(); if (x.swizzled || s.swizzled || x.temporary || x.pitch % 4 || s.pitch % 4 || x.offset % 4 || s.offset % 4) return false; const u32 unit = std::max({ 4u, s.bytes, x.bytes });
    for (const Rect& d : x.dirty) for (const Rect& n : need) {
        u64 a = x.offset + (u64)d.y0 * x.pitch + d.x0, b = x.offset + (u64)(d.y1 - 1) * x.pitch + d.x1, c = s.offset + (u64)n.y0 * s.pitch + n.x0, e = s.offset + (u64)(n.y1 - 1) * s.pitch + n.x1, f = std::max(a, c), t = std::min(b, e); if (f >= t) continue;
        const u32 y0 = (u32)((f - x.offset) / x.pitch), y1 = (u32)((t - x.offset + x.pitch - 1) / x.pitch); if (!in_one_piece(x, d) || !in_one_piece(s, n) || (f - x.offset) % unit || (t - x.offset) % unit || (f - s.offset) % unit || (t - s.offset) % unit || y1 <= y0 || (u64)(y1 - y0) * x.pitch > kPiece) { jobs.resize(before); return false; }
        jobs.push_back({ &x, y0, y1, f, t });
    }
    return true;
}
static void reshape(const Reshape& j, Surface& s) {
    Surface& x = *j.x; u64 base = x.offset + (u64)j.y0 * x.pitch; VkBuffer t = scratch_buffer(1, align((u64)(j.y1 - j.y0) * x.pitch + s.pitch, 256));      // a row more: the last one is described as a whole one
    x.used = frame; statistics.reshapes++; pack(x, { 0, j.y0, x.w, j.y1 }, t, 0, x.pitch, false);
    Rect m[3]; for (u32 k = lines(s, j.from, j.to, m); k-- > 0;) unpack(t, s.offset + (u64)m[k].y0 * s.pitch + m[k].x0 - base, s.pitch, s, pixels(s, m[k]), false); s.numbers = deep(x) || x.numbers;
}
static void fetch(Surface& s, const Rect& want) {
    take_interest(s.space, s.offset, last(s));
    if (exact && s.space == LOCAL && s.looked != frame) { s.looked = frame; look(LOCAL, s.offset, last(s)); } s.used = frame; check(s); if (covers(s.valid, want)) return;  static Region need, rest; static std::vector<Surface*> stores; need.assign(1, want); for (const Rect& r : s.valid) cut(need, r); stores.clear();
    if (s.swizzled) need.assign(1, whole(s)); else { rest.clear(); for (Rect r : need) { r.x0 = r.x0 / s.bytes * s.bytes; r.x1 = align(r.x1, s.bytes); add(rest, r); } need.swap(rest); }     // whole pixels
    static std::vector<Reshape> shapes; shapes.clear(); auto later_store = [&](Surface* x) { if (std::find(stores.begin(), stores.end(), x) == stores.end()) stores.push_back(x); };
    for (const Rect& n : need) if (touches(s.dirty, n)) later_store(&s);                              // a pixel of which one half is newer here and the other one elsewhere
    for (Surface* x : surfaces) if (x != &s && near_to(*x, s)) {
        check(*x); if (x->dirty.empty()) continue; if (!like(*x, s)) { if (can_reshape(*x, s, need, shapes)) continue; for (const Rect& n : need) { u64 a = s.offset + (u64)n.y0 * s.pitch + n.x0, b = s.offset + (u64)(n.y1 - 1) * s.pitch + n.x1; if (a < last(*x) && x->offset < b) { later_store(x); break; } } continue; }
        Rect m[2], i, back[2]; for (const Rect& d : x->dirty) for (u32 k = onto(*x, d, s, m); k-- > 0;) for (const Rect& n : need) if (meet(m[k], n, i) && (!on_pixels(s, i) || onto(s, i, *x, back) != 1 || !on_pixels(*x, back[0]))) later_store(x);
    }
    if (!stores.empty()) {                                            // that looks at memory again, and what the CPU wrote meanwhile takes parts out of the pictures: the reshapes are planned anew
        statistics.forced_stores++; store(stores); for (bool again = !shapes.empty(); again;) { again = false; shapes.clear(); for (Surface* x : surfaces) if (x != &s && near_to(*x, s) && !like(*x, s) && !x->dirty.empty() && !can_reshape(*x, s, need, shapes)) { store(x); again = true; break; } }
    }
    struct Job { Surface* x; Rect from, to; }; static std::vector<Job> jobs; jobs.clear(); rest = need;
    for (u32 pass = 0; pass < 2; pass++) for (Surface* x : surfaces) if (x != &s && !x->temporary && near_to(*x, s) && like(*x, s)) {
        Rect m[2], i, back[2]; for (const Rect& v : pass ? x->valid : x->dirty) for (u32 k = onto(*x, v, s, m); k-- > 0;) { static Region now; now = rest; for (const Rect& n : now) if (meet(m[k], n, i) && on_pixels(s, i) && onto(s, i, *x, back) == 1 && on_pixels(*x, back[0])) { jobs.push_back({ x, back[0], i }); cut(rest, i); } }
    }
    for (const Reshape& j : shapes) { Rect m[3]; for (u32 k = lines(s, j.from, j.to, m); k-- > 0;) cut(rest, m[k]); }
    for (const Rect& r : rest) load(s, r); for (const Reshape& j : shapes) reshape(j, s); for (const Job& j : jobs) { j.x->used = frame; transfer(*j.x, j.from, s, j.to); }
    for (const Rect& r : need) add(s.valid, r); stamp++;
}
static void written(Surface& s, const Rect& r);
static void begin_anew(Surface& s, const Rect& all) {                 // like fetch, when all of it is going to be written at once: what was there does not matter
    take_interest(s.space, s.offset, last(s)); if (exact && s.space == LOCAL && s.looked != frame) { s.looked = frame; look(LOCAL, s.offset, last(s)); } s.used = frame; check(s); if (covers(s.valid, all)) return; written(s, all); statistics.begun_anew++;
}
static void written(Surface& s, const Rect& r) {
    s.painted = ++paint_clock;
    if (s.settled == stamp && s.settled_at == r) return; bool changed = !covers(s.dirty, r);
    for (size_t i = 0; i < surfaces.size(); i++) if (Surface* x = surfaces[i]; x != &s && near_to(*x, s) && !x->valid.empty()) {
        if (like(*x, s)) { Rect m[2]; for (u32 k = onto(s, r, *x, m); k-- > 0;) if (cut(x->valid, m[k])) { cut(x->dirty, m[k]); changed = true; } } else { u64 a = s.offset + (u64)r.y0 * s.pitch + r.x0, b = s.offset + (u64)(r.y1 - 1) * s.pitch + r.x1; if (a >= last(*x) || x->offset >= b) continue;
            if (in_one_piece(s, r) && !x->swizzled) { Rect m[3]; for (u32 k = lines(*x, a, b, m); k-- > 0;) if (cut(x->valid, m[k])) { cut(x->dirty, m[k]); changed = true; } continue; }      // every byte from a to b is new
            if (!x->dirty.empty()) { statistics.forced_stores++; store(x); } x->valid.clear(); changed = true; }
    }
    if (changed) { if (s.dirty.empty()) remember(s); add(s.valid, r); add(s.dirty, r); stamp++; if (s.dirty.size() > 24) store(&s); if (s.valid.size() > 48) s.valid = s.dirty; } s.settled = stamp; s.settled_at = r;
}
static void memory_changed(const Place& p) {                          // rows of memory were written. Everything of images there that these bytes do not touch stays
    for (Surface* x : surfaces) if (near_to(*x, p) && !x->valid.empty()) {
        Rect m[3]; bool any = false; if (like(*x, p) && !p.swizzled) { for (u32 k = onto(p, whole(p), *x, m); k-- > 0;) if (cut(x->valid, m[k])) { cut(x->dirty, m[k]); any = true; } }
        else for (u32 y = 0; y < p.rows; y++) for (u32 k = lines(*x, p.offset + (u64)y * p.pitch, p.offset + (u64)y * p.pitch + p.row, m); k-- > 0;) if (cut(x->valid, m[k])) { cut(x->dirty, m[k]); any = true; }
        if (any) stamp++; if (x->valid.size() > 48) { if (x->dirty.size() > 24) store(x); x->valid = x->dirty; }
    }
    after_memory(p);
}
void changed_by_cpu(Space space, u32 offset, u32 bytes) { if (!memory || !bytes) return; if (!exact) for (Surface* s : surfaces) if (s->space == space && s->offset < (u64)offset + bytes && offset < last(*s)) check(*s, offset, (u64)offset + bytes); memory_changed(place(space, offset, bytes, bytes, 1, 1)); }
void cpu_will_change(Space space, u32 offset, u32 bytes) { if (space == MAIN) reads_done(); if (memory && bytes) { ask(); if (exact && space == LOCAL && !nobody_looks(offset, (u64)offset + bytes)) look(LOCAL, offset, (u64)offset + bytes); } }
void memory_may_have_changed() { direct_check(); epoch++; texture_epoch++; if (exact) { doubt = false; look_all(); } for (Surface* s : surfaces) check(*s); }      // all at once: later a word may have been changed by the queue as well, and nobody could tell

static bool holds(const Surface& s, const Place& p, Rect& r) { Rect m[2]; if (s.temporary || !near_to(s, p) || !like(s, p) || onto(p, whole(p), s, m) != 1 || m[0].x1 - m[0].x0 != p.row || m[0].y1 - m[0].y0 != p.rows || !on_pixels(s, m[0])) return false; r = m[0]; return true; }
static Surface* target(const Place& p, const Form& f) {               // the render target with this beginning. A larger one serves smaller pictures too; a smaller one is replaced
    Place all = p; bool grow = false; auto fits = [&](const Surface& s) { return !s.temporary && s.space == p.space && s.offset == p.offset && s.swizzled == p.swizzled && s.pitch == p.pitch && s.form.format == f.format && s.form.keep == f.keep && s.form.set == f.set && (!p.swizzled || (s.w == p.w && s.h == p.h)); };
    for (Surface* s : surfaces) if (fits(*s)) { if (s->w >= p.w && s->h >= p.h) return s; all = place(p.space, p.offset, p.pitch, std::max(all.w, s->w), std::max(all.h, s->h), p.bytes); grow = true; }
    Surface* n = make(all, f, false); if (n && grow) for (size_t i = surfaces.size(); i-- > 0;) if (Surface* o = surfaces[i]; o != n && fits(*o)) { check(*o); for (const Rect& r : o->valid) { Rect x = r; x.x0 = x.x0 / o->bytes * o->bytes; x.x1 = align(x.x1, o->bytes); transfer(*o, x, *n, x); } if (!o->dirty.empty()) remember(*n); n->valid = o->valid; n->dirty = o->dirty; n->painted = ++paint_clock; remove(o); } return n;
}

// ---- render targets
static Bound now_bound; static float shape_x = 1, shape_y = 1;
static u32 now_registers[25]; static u64 now_stamp, now_epoch; static u32 now_want;
bool bind_targets(const State& st, Bound& out, u32 want, u32 anew) {   // anew: these targets (bits as in want) are cleared entirely right after
    memory = st.memory; ask(); static const u16 at[25] = { 0x18C, 0x194, 0x198, 0x1B4, 0x1B8, 0x200, 0x204, 0x208, 0x20C, 0x210, 0x214, 0x218, 0x21C, 0x220, 0x22C, 0x280, 0x284, 0x288, 0x28C, 0x208, 0x208, 0x208, 0x208, 0x208, 0x208 };
    bool same = now_stamp == stamp && now_epoch == epoch && now_want == want; for (u32 i = 0; i < 19; i++) { u32 x = st(at[i]); same &= now_registers[i] == x; now_registers[i] = x; } if (same) { out = now_bound; return true; }
    Bound b{}; now_stamp = 0; u32 f = st(0x208), kind = f >> 8 & 15, aa = f >> 12 & 15, on = st(0x220), ax = aa ? 2 : 1, ay = aa >= 4 ? 2 : 1; b.width = (st(0x200) & 0xFFFF) + (st(0x200) >> 16); b.height = (st(0x204) & 0xFFFF) + (st(0x204) >> 16); out = b; if (!b.width || !b.height) return false; bool swizzled = kind == 2; u32 lw = 1u << (f >> 16 & 15), lh = 1u << (f >> 24 & 15);
    static const u16 dma[5] = { 0x194, 0x18C, 0x1B4, 0x1B8, 0x198 }, offset[5] = { 0x210, 0x218, 0x288, 0x28C, 0x214 }, pitch[5] = { 0x20C, 0x21C, 0x280, 0x284, 0x22C }; u32 mask = (on & 15) | 16;
    Surface* s[5] = {}; Rect r[5]; mask &= want | ~31u; bind_count++;
    for (u32 i = 0; i < 5; i++) if (mask >> i & 1) {
        Form form; bool depth = i == 4; u32 w = b.width * ax, h = b.height * ay; if (!form_of_target(depth ? f >> 5 & 7 : f & 31, depth, form)) { static u32 told; if (told++ < 5 && !depth) log("render target format %X is not known", f & 31); continue; } u32 p = st(pitch[i]); if (swizzled) { w = lw; h = lh; } else if (p < w * form.bytes) { static u32 told; if (told++ < 5 && !depth) log("render target %u: pitch %u is too small for %u pixels", i, p, w); continue; }
        u32 d = st(dma[i]); Place q = place(d == 0xFEED0001 ? MAIN : LOCAL, st(offset[i]), p, w, h, form.bytes, swizzled); if (depth && !swizzled) { bool twice = false; for (u32 k = 0; k < 4; k++) twice |= s[k] && near_to(*s[k], q) && like(*s[k], q) && s[k]->offset == q.offset; if (twice) continue; }       // depth is off in the pipeline when a colour target lies in the same place
        if (!(s[i] = target(q, form))) continue; r[i] = whole(q); s[i]->aa_x = ax; s[i]->aa_y = ay; s[i]->bound = bind_count; (depth ? b.depth : b.colour[i]) = s[i]; if (!depth) b.colours |= 1u << i;
    }
    for (u32 i = 0; i < 5; i++) if (s[i]) { if (anew >> i & 1 && !s[i]->swizzled) begin_anew(*s[i], r[i]); else fetch(*s[i], r[i]); } out = now_bound = b; shape_x = (float)kx / kOne * ax; shape_y = (float)ky / kOne * ay; if (!b.colours && !b.depth) return false; now_stamp = stamp; now_epoch = epoch; now_want = want; return true;
}
bool bind_targets(const State& st, Bound& out) { return bind_targets(st, out, ~0u, 0); }
void render_scale(const Bound& b, float& x, float& y) { const Image* i = b.depth; for (Image* c : b.colour) if (c) i = c; const Surface* s = static_cast<const Surface*>(i); x = (float)kx / kOne * (s ? s->aa_x : 1); y = (float)ky / kOne * (s ? s->aa_y : 1); }
static Bound rendered;
void render_begin(const Bound& b) {
    if (rendering && !memcmp(b.colour, rendered.colour, sizeof b.colour) && b.depth == rendered.depth && b.width == rendered.width && b.height == rendered.height) return; render_end(); VkRenderingAttachmentInfo a[kTargets + 2]; for (auto& x : a) x = { VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO }; float sx, sy; render_scale(b, sx, sy); VkExtent2D size{ limit, limit }; u32 n = 0;
    auto fill = [&](VkRenderingAttachmentInfo& t, Image& i, bool depth) { VkImageLayout l = depth ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL; to_layout(i, l, depth ? VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT : VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, depth ? VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT : VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT); t.imageView = i.view; t.imageLayout = l; t.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD; t.storeOp = VK_ATTACHMENT_STORE_OP_STORE; size = { std::min(size.width, i.width), std::min(size.height, i.height) }; };
    for (u32 i = 0; i < kTargets; i++) if (b.colour[i]) { fill(a[i], *b.colour[i], false); n = i + 1; } if (b.depth) { fill(a[4], *b.depth, true); a[5] = a[4]; } VkRenderingInfo r{ VK_STRUCTURE_TYPE_RENDERING_INFO }; r.renderArea.extent = { std::min(size.width, (u32)ceilf((float)b.width * sx)), std::min(size.height, (u32)ceilf((float)b.height * sy)) }; r.layerCount = 1; r.colorAttachmentCount = n; r.pColorAttachments = a; if (b.depth) { r.pDepthAttachment = &a[4]; if (b.depth->aspects & VK_IMAGE_ASPECT_STENCIL_BIT) r.pStencilAttachment = &a[5]; }
    vkCmdBeginRendering(cb(), &r); rendering = true; rendered = b; statistics.passes++;
}
void render_end() { if (!rendering) return; if (before_render_end) before_render_end(); vkCmdEndRendering(slots[slot].buffer); rendering = false; }
void drawn(const Bound& b, u32 what, const s32* area) {             // area: x, y, width, height in the host's pixels; pixels of the console that are touched at all count as whole
    u32 x0 = 0, y0 = 0, x1 = ~0u, y1 = ~0u; if (area) { auto less = [](s32 v, u32 k, u32 up) { return (u32)(((u64)std::max(v, 0) * kOne + (up ? k - 1 : 0)) / k); }; x0 = less(area[0], kx, 0); y0 = less(area[1], ky, 0); x1 = less(area[0] + area[2], kx, 1); y1 = less(area[1] + area[3], ky, 1); if (x0 >= x1 || y0 >= y1) return; }
    for (u32 i = 0; i < 5; i++) if (Image* m = i < 4 ? b.colour[i] : b.depth; m && what >> i & 1) { Surface& s = *static_cast<Surface*>(m); s.numbers = false; if (s.swizzled) { written(s, whole(s)); continue; } Rect r{ x0 * s.bytes, y0, std::min({ b.width * s.aa_x, s.w, x1 }) * s.bytes, std::min({ b.height * s.aa_y, s.rows, y1 }) }; if (r.x0 < r.x1 && r.y0 < r.y1) written(s, r); }
}
void drawn(const Bound& b) { drawn(b, ~0u, nullptr); }

// ---- textures
struct Texture : Image { TextureInfo info; Kept kept; u64 used, checked, pages, hash, sample, full, painted; bool lively; }; struct InfoHash { size_t operator()(const TextureInfo& t) const { u64 h = (u64)t.space << 62 ^ (u64)t.offset << 24 ^ t.bytes; for (u64 v : { (u64)t.width << 32 | t.height, (u64)t.levels << 32 | (u32)t.format, (u64)t.pitch << 32 | t.chip_format << 8 | (u32)t.linear << 1 | (u32)t.cube }) h = (h ^ v) * 0x9E3779B97F4A7C15ull, h ^= h >> 32; return (size_t)h; } };
static std::unordered_map<TextureInfo, Texture*, InfoHash> textures; static u64 texture_bytes, texture_limit; static u32 full_budget;
static void drop(Texture* t) { texture_bytes -= t->kept.piece.size; retire(*t, t->kept); delete t; }
static bool forget_textures(u64 older_than, VkDeviceSize down_to) { bool any = false; for (auto i = textures.begin(); i != textures.end();) if (i->second->used < older_than && texture_bytes > down_to) { drop(i->second); i = textures.erase(i); any = true; } else ++i; return any; }
static u64 spots(const u8* m, u32 bytes) {                            // 16 places of 64 bytes
    u64 step_ = (bytes - 64) / 15 & ~63ull, h = bytes; for (u32 i = 0; i < 16; i++) _mm_prefetch((const char*)m + i * step_, _MM_HINT_T0); for (u32 i = 0; i < 16; i++) for (u32 k = 0; k < 64; k += 8) { u64 v; memcpy(&v, m + i * step_ + k, 8); h = (h ^ v) * 0x9E3779B97F4A7C15ull; h ^= h >> 29; } return h;
}
// Has the memory of a texture changed? Memory that can tell is asked, and hashed when its pages were written. Without that: At most one look per texture and epoch (a frame, or memory_may_have_changed), and again whenever the queue or we ourselves wrote into its pages. Up to 32 KB, and for textures
// that have changed before, the whole content is hashed. Of large ones that never changed only 16 places are compared, and the whole every 16 to 31 frames (32 MB a frame at most): a small change in one of these can come late.
static bool changed(Texture& t, bool fresh) {
    const TextureInfo& i = t.info; take_interest(i.space, i.offset, (u64)i.offset + i.bytes); u64 pages = 0; for (u64 p = i.offset >> 16, e = ((u64)i.offset + i.bytes - 1) >> 16; p <= e && p < std::size(page_stamp[0]); p++) pages = std::max(pages, page_stamp[i.space][p]); bool written_to = pages > t.pages; if (!fresh && t.checked == texture_epoch && !written_to) return false; t.checked = texture_epoch;
    bool known = exact && i.space == LOCAL; t.pages = page_clock; if (known && !fresh && !written_to) return false;
    u8* m = !known && i.bytes > 0x8000 ? memory->at(i.space, i.offset, i.bytes) : nullptr; if (m) { u64 s = spots(m, i.bytes); bool other = s != t.sample; t.sample = s; if (!fresh && !other && !written_to && !t.lively) { if (frame - t.full < 16 + (i.offset >> 7) % 16 || full_budget < i.bytes) return false; full_budget -= i.bytes; } }
    t.full = frame; statistics.hashed += i.bytes; u64 h = content_hash(*memory, i.space, i.offset, i.bytes); if (h == t.hash && !fresh) return false; if (!fresh) t.lively = true; t.hash = h; return true;
}
static Texture* texture(const State& st, const TextureInfo& info, Surface* from = nullptr, const Rect& there = {}) {    // from: its blocks lie in one row of this picture, which is newer than memory: they are copied on the card, without waiting
    TextureInfo key = info; key.swizzle = {}; key.kind = {}; key.unnormalised = false; auto [i, fresh] = textures.try_emplace(key, nullptr);
    if (fresh) {
        Texture* t = new Texture{}; t->info = key; VkImageCreateInfo c{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO }; c.flags = info.cube ? VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT : 0; c.imageType = info.type; c.format = info.format; c.extent = { std::max(1u, info.width), std::max(1u, info.height), info.type == VK_IMAGE_TYPE_3D ? std::max(1u, info.depth) : 1 }; c.mipLevels = std::max(1u, info.levels); c.arrayLayers = std::max(1u, info.faces); c.samples = VK_SAMPLE_COUNT_1_BIT; c.tiling = VK_IMAGE_TILING_OPTIMAL; c.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        VkFormatProperties p; vkGetPhysicalDeviceFormatProperties(device.physical, c.format, &p); if (!(p.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT) && (c.format == VK_FORMAT_D24_UNORM_S8_UINT || c.format == VK_FORMAT_X8_D24_UNORM_PACK32)) { c.format = VK_FORMAT_D32_SFLOAT; vkGetPhysicalDeviceFormatProperties(device.physical, c.format, &p); } if (!(p.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT) || !make_image(*t, t->kept, c)) { static u32 told; if (told++ < 5) log("no texture of %ux%u in Vulkan's format %u", c.extent.width, c.extent.height, c.format); delete t; textures.erase(i); return nullptr; }
        i->second = t; texture_bytes += t->kept.piece.size;
    }
    Texture& t = *i->second; t.used = frame;
    if (from) {
        if (t.painted == from->painted) return &t; t.painted = from->painted; VkBuffer b = scratch_buffer(1, align(info.bytes, 256)); pack(*from, pixels(*from, there), b, 0, info.bytes, false); statistics.block_copies++; VkBufferImageCopy c{}; c.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }; c.imageExtent = { info.width, info.height, 1 };
        to_layout(t, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT); step(VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT); vkCmdCopyBufferToImage(cb(), b, t.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c); return &t;
    }
    const bool other = t.painted != 0; t.painted = 0; if (!changed(t, fresh || other)) return &t;
    static std::vector<TextureLevel> levels; levels.clear(); std::vector<u8> data = decode_texture(st, info, levels); statistics.uploads++; statistics.uploaded += data.size(); if (data.empty()) return &t; static std::vector<VkBufferImageCopy> copies; copies.clear();
    if (t.format != info.format) for (size_t k = 0; k + 4 <= data.size(); k += 4) { u32 v; memcpy(&v, &data[k], 4); float f = (float)((v & 0xFFFFFF) / 16777215.0); memcpy(&data[k], &f, 4); }
    Room r = room(data.size(), 256); memcpy(r.data, data.data(), data.size()); VkImageAspectFlags aspect = t.aspects & VK_IMAGE_ASPECT_DEPTH_BIT ? VK_IMAGE_ASPECT_DEPTH_BIT : t.aspects;
    for (const TextureLevel& l : levels) { VkBufferImageCopy c{}; c.bufferOffset = r.offset + l.at; c.imageSubresource = { aspect, l.level, l.face, 1 }; c.imageExtent = { l.width, l.height, info.type == VK_IMAGE_TYPE_3D ? std::max(1u, l.depth) : 1 }; copies.push_back(c); }
    to_layout(t, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT); render_end(); vkCmdCopyBufferToImage(cb(), r.buffer, t.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, (u32)copies.size(), copies.data()); return &t;
}
struct SamplerKey { u32 v[17]; bool operator==(const SamplerKey&) const = default; }; struct SamplerHash { size_t operator()(const SamplerKey& k) const { u64 h = 0; for (u32 x : k.v) h = (h ^ x) * 0x9E3779B97F4A7C15ull, h ^= h >> 32; return (size_t)h; } }; static std::unordered_map<SamplerKey, VkSampler, SamplerHash> samplers;
static VkSampler sampler(VkSamplerCreateInfo c, VkFormat f) {
    VkFormatFeatureFlags has = 0; { static std::unordered_map<u32, VkFormatFeatureFlags> known; auto [i, fresh] = known.try_emplace((u32)f, 0); if (fresh) { VkFormatProperties p; vkGetPhysicalDeviceFormatProperties(device.physical, f, &p); i->second = p.optimalTilingFeatures; } has = i->second; }
    if (!(has & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT)) { c.magFilter = c.minFilter = VK_FILTER_NEAREST; c.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST; c.anisotropyEnable = VK_FALSE; } c.maxAnisotropy = std::clamp(c.maxAnisotropy, 1.0f, device.properties.limits.maxSamplerAnisotropy); if (c.maxAnisotropy <= 1) c.anisotropyEnable = VK_FALSE; c.mipLodBias = std::clamp(c.mipLodBias, -device.properties.limits.maxSamplerLodBias, device.properties.limits.maxSamplerLodBias);
    c.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO; c.pNext = nullptr; SamplerKey k{ { c.flags, (u32)c.magFilter, (u32)c.minFilter, (u32)c.mipmapMode, (u32)c.addressModeU, (u32)c.addressModeV, (u32)c.addressModeW, 0, c.anisotropyEnable, 0, c.compareEnable, (u32)c.compareOp, 0, 0, (u32)c.borderColor, c.unnormalizedCoordinates } }; memcpy(&k.v[7], &c.mipLodBias, 4); memcpy(&k.v[9], &c.maxAnisotropy, 4); memcpy(&k.v[12], &c.minLod, 4); memcpy(&k.v[13], &c.maxLod, 4);
    auto [i, fresh] = samplers.try_emplace(k, VK_NULL_HANDLE); if (fresh) must(vkCreateSampler(device.device, &c, nullptr, &i->second), "making a sampler"); return i->second;
}
static void for_shaders(Image& i) { to_layout(i, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT); }
bool bind_texture(const State& st, u32 unit, bool vertex, const TextureInfo& info, VkDescriptorImageInfo& out) {
    memory = st.memory; ask(); if (!info.width || !info.height || !info.bytes) return false; Form f{}; bool flat = form_of_texture(info, f) && (!info.linear || info.pitch >= info.width * f.bytes), near_target = false; if (flat && !info.linear && ((info.width & (info.width - 1)) || (info.height & (info.height - 1)))) flat = false;
    Place p = flat ? place(info.space, info.offset, info.pitch, info.width, info.height, f.bytes, !info.linear) : place(info.space, info.offset, info.bytes, info.bytes, 1, 1); static std::vector<Surface*> stores; stores.clear(); Surface* exact = nullptr;
    for (Surface* x : surfaces) if (!x->temporary && !x->valid.empty() && near_to(*x, p)) {
        check(*x); Rect m[3]; if (!flat || !like(*x, p)) { if (x->dirty.empty()) continue; bool hit = false; for (u32 k = lines(*x, p.offset, last(p), m); k-- > 0;) hit |= touches(x->dirty, m[k]); if (hit) stores.push_back(x); continue; }
        for (u32 k = onto(p, whole(p), *x, m); k-- > 0;) if (touches(x->valid, m[k])) { near_target = true; if (x->offset == p.offset && x->w == p.w && x->h == p.h && (x->form.format == f.format || (x->form.depth && x->form.bytes == f.bytes && (info.chip_format == 0x90 || info.chip_format == 0x92))) && x->bound != bind_count && (!exact || !x->dirty.empty())) exact = x; }
    }
    if (near_target) {
        Surface* s = exact; if (!s) { for (Surface* x : surfaces) if (x->temporary && like(*x, p) && x->offset == p.offset && x->w == p.w && x->h == p.h && x->form.format == f.format && x->form.unit == f.unit) s = x; if (!s) s = make(p, f, true); if (!s) return false; }
        if (s->numbers) {                                              // once for each order: a card that keeps depth in another form (AMD: 32 bits) gives other bytes, and an order that is not the plain one would show it
            static std::vector<Swizzle> told; if (told.size() < 24 && std::find(told.begin(), told.end(), info.swizzle) == told.end()) {
                told.push_back(info.swizzle); auto from = [](VkComponentSwizzle x, char own) { return x == VK_COMPONENT_SWIZZLE_IDENTITY ? own : "?01rgba"[x < 7 ? x : 0]; };
                log("graphics: a copy of the depth is read as a colour picture, red green blue alpha come from %c%c%c%c; %ux%u, the chip's format %02X, unit %u", from(info.swizzle.r, 'r'), from(info.swizzle.g, 'g'), from(info.swizzle.b, 'b'), from(info.swizzle.a, 'a'), s->w, s->rows, info.chip_format, unit);
            }
        }
        fetch(*s, whole(*s)); for_shaders(*s); out.sampler = sampler(sampler_info(st, unit, vertex, info), s->format); out.imageView = look_at(*s, s->kept, info.swizzle, VK_IMAGE_VIEW_TYPE_2D, s->form.depth || s->format != plain(info.format) ? s->format : info.format); out.imageLayout = s->layout; return true;
    }
    Surface* blocks = nullptr; Rect there[3]; if (stores.size() == 1 && info.chip_format >= 0x86 && info.chip_format <= 0x88 && info.type == VK_IMAGE_TYPE_2D && info.levels <= 1 && info.faces <= 1 && info.width % 4 == 0 && info.height % 4 == 0) {      // compressed blocks, as memory holds them, in one row of one picture
        Surface* x = stores[0]; if (!x->swizzled && x->form.bytes == 4 && info.bytes == info.width / 4 * (info.height / 4) * (info.chip_format == 0x86 ? 8 : 16) && lines(*x, p.offset, last(p), there) == 1 && there[0].y1 == there[0].y0 + 1 && there[0].x1 - there[0].x0 == info.bytes && there[0].x0 % 4 == 0 && covers(x->valid, there[0])) blocks = x; }
    if (!stores.empty() && !blocks) { statistics.forced_stores++; store(stores); }
    Texture* t = texture(st, info, blocks, there[0]); if (!t || t->layout == VK_IMAGE_LAYOUT_UNDEFINED) return false; for_shaders(*t); out.sampler = sampler(sampler_info(st, unit, vertex, info), t->format); out.imageView = look_at(*t, t->kept, info.swizzle, info.view, t->format); out.imageLayout = t->layout; return true;
}

// ---- memory
void write_back(Space space, u32 offset, u32 bytes) {
    if (!memory) return; static std::vector<Surface*> list; list.clear(); u64 end = (u64)offset + bytes; Rect m[3];
    for (Surface* s : surfaces) if (s->space == space && !s->dirty.empty()) { bool hit = false; for (u32 k = lines(*s, offset, end, m); k-- > 0;) hit |= touches(s->dirty, m[k]); if (hit) list.push_back(s); } store(list); epoch++;
}
static void settle(const Place& p) { static std::vector<Surface*> list; list.clear(); for (Surface* s : surfaces) if (near_to(*s, p) && !s->dirty.empty()) list.push_back(s); store(list); }       // memory has everything there
static Surface* keeper(const Place& p, const Form* f, Rect& r) { for (Surface* s : surfaces) if (holds(*s, p, r) && (!f || (s->form.format == f->format && s->form.unit == f->unit))) return s; return nullptr; }
static bool newer_there(const Place& p) { Rect m[3]; for (Surface* s : surfaces) if (near_to(*s, p)) { check(*s); if (s->dirty.empty()) continue; if (!like(*s, p)) return true; for (u32 k = onto(p, whole(p), *s, m); k-- > 0;) if (touches(s->dirty, m[k])) return true; } return false; }
bool copy(Space from, u32 from_offset, u32 from_pitch, Space to, u32 to_offset, u32 to_pitch, u32 row, u32 rows) {
    if (!memory) return false; if (!row || !rows) return true; if (rows == 1) from_pitch = to_pitch = row; if (from_pitch < row || to_pitch < row) { settle(place(from, from_offset, std::max(row, from_pitch) * rows, std::max(row, from_pitch) * rows, 1, 1)); settle(place(to, to_offset, std::max(row, to_pitch) * rows, std::max(row, to_pitch) * rows, 1, 1)); return false; }
    Place a = place(from, from_offset, from_pitch, row, rows, 1), b = place(to, to_offset, to_pitch, row, rows, 1);
    if (newer_there(a) && row % 4 == 0 && row / 4 <= limit && rows <= limit && !(from_offset & 3) && !(to_offset & 3) && !(near_to(a, b) && from == to)) {
        Form f; form_of_target(8, false, f); Rect r, q; Place a4 = place(from, from_offset, from_pitch, row / 4, rows, 4), b4 = place(to, to_offset, to_pitch, row / 4, rows, 4); a4.pitch = a.pitch; b4.pitch = b.pitch;
        Surface *d = keeper(b, nullptr, q), *s; if (!d) { d = target(b4, f); q = whole(b4); }      // first, because it may replace a smaller surface
        s = keeper(a, nullptr, r); if (!s) { for (Surface* x : surfaces) if (x->temporary && like(*x, a4) && x->offset == a4.offset && x->w == a4.w && x->h == a4.h && x->form.format == f.format) s = x; if (!s) s = make(a4, f, true); r = whole(a4); }
        if (s && d) { fetch(*s, r); d->used = frame; check(*d); transfer(*s, r, *d, q); add(d->valid, q); written(*d, q); statistics.copies++; return true; }
    }
    if (Rect q; from == MAIN && to == LOCAL && !near_to(a, b)) if (Surface* d = keeper(b, nullptr, q); d && !d->swizzled && frame - d->used < 3 && !newer_there(a)) { check(*d); d->used = frame; load_from(*d, q, from, from_offset, from_pitch); add(d->valid, q); written(*d, q); statistics.copies++; return true; }      // a picture that comes back from the SPUs: like a chip's copy, memory behind the image stays old
    settle(a); if (exact) before_memory(b); for (Surface* s : surfaces) if (near_to(*s, b)) { check(*s); if (!like(*s, b) && !s->dirty.empty()) { settle(b); break; } }     // rows of another pitch would cut the surface's region into very many parts
    if (to == MAIN) reads_done(); if (near_to(a, b)) { static std::vector<u8> t; t.resize((size_t)row * rows); memory_rows(true, from, from_offset, a.pitch, row, rows, t.data(), row); memory_rows(false, to, to_offset, b.pitch, row, rows, t.data(), row); }
    else { u8 *x = memory->at(from, from_offset, (u32)(last(a) - a.offset)); if (x) memory_rows(false, to, to_offset, b.pitch, row, rows, x, a.pitch); else { static std::vector<u8> t; t.resize(row); for (u32 y = 0; y < rows; y++) { memory->read(from, from_offset + y * a.pitch, t.data(), row); memory->write(to, to_offset + y * b.pitch, t.data(), row); } } }
    memory_changed(b); return true;
}

// A picture stretched into another one or into the window, by drawing
struct Stretch { float start[2], pace[2], low[2], high[2], size[2]; }; static std::unordered_map<u32, VkPipeline> stretch_pipelines;
static void stretch(Surface& s, const Stretch& p, bool smooth, Image& to, VkRect2D area, bool clear) {
    VkPipeline& l = stretch_pipelines[(u32)to.format]; if (!l) l = make_drawing(to.format, k_stretch_frag, sizeof k_stretch_frag); for_shaders(s); VkDescriptorImageInfo i{ stretch_samplers[smooth], look_at(s, s.kept, {}, VK_IMAGE_VIEW_TYPE_2D, s.format), s.layout }; draw_into(to, area, clear, l, &i, 1);
    VkCommandBuffer c = cb(); vkCmdPushConstants(c, stretch_layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof p, &p); vkCmdDraw(c, 3, 1, 0, 0); vkCmdEndRendering(c);
}
void prepare_drawings() {                                             // so that no picture waits for these either: the formats that windows and the game's surfaces have
    if (!depth_pipeline) depth_pipeline = make_drawing(VK_FORMAT_B8G8R8A8_UNORM, k_depth_as_colour_frag, sizeof k_depth_as_colour_frag); for (VkFormat f : { VK_FORMAT_B8G8R8A8_UNORM, VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_R16G16B16A16_SFLOAT }) { VkPipeline& l = stretch_pipelines[(u32)f]; if (!l) l = make_drawing(f, k_stretch_frag, sizeof k_stretch_frag); }
}
bool blit(const Blit& b) {
    if (!memory) return false; auto from_bytes = b.from_format == 3 || b.from_format == 4 ? 4u : b.from_format == 7 ? 2u : 0u, to_bytes = b.to_format == 0xA || b.to_format == 6 || b.to_format == 7 || b.to_format == 0xB ? 4u : b.to_format == 4 ? 2u : 0u; s32 x0 = std::max({ b.out_x, b.clip_x, 0 }), y0 = std::max({ b.out_y, b.clip_y, 0 }), x1 = std::min(b.out_x + b.out_w, b.clip_x + b.clip_w), y1 = std::min(b.out_y + b.out_h, b.clip_y + b.clip_h); if (x0 >= x1 || y0 >= y1) return true;
    auto by_hand = [&] { u32 fp = std::max(b.from_pitch, 1u) * std::max(b.from_height, 1u), tp = b.swizzled ? std::max(1u, b.to_width * b.to_height * std::max(to_bytes, 4u)) : std::max(b.to_pitch, 1u) * (u32)y1; settle(place(b.from_space, b.from_offset, fp, fp, 1, 1)); settle(place(b.to_space, b.to_offset, tp, tp, 1, 1)); return false; };     // memory is right on both sides, whatever the caller then does there
    if (b.swizzled || b.operation != 3 || !from_bytes || from_bytes != to_bytes || (b.from_format == 4) != (b.to_format == 6 || b.to_format == 7) || !b.from_width || !b.from_height || b.from_pitch < b.from_width * from_bytes || b.to_pitch < (u32)x1 * to_bytes) return by_hand();
    float fx = b.x + (float)(x0 - b.out_x) * b.dx, fy = b.y + (float)(y0 - b.out_y) * b.dy;
    if (b.from_format != 4 && b.dx == 1 && b.dy == 1 && fx == floorf(fx) && fy == floorf(fy) && fx >= 0 && fy >= 0 && fx + (float)(x1 - x0) <= (float)b.from_width && fy + (float)(y1 - y0) <= (float)b.from_height)
        return copy(b.from_space, b.from_offset + (u32)fy * b.from_pitch + (u32)fx * from_bytes, b.from_pitch, b.to_space, b.to_offset + (u32)y0 * b.to_pitch + (u32)x0 * to_bytes, b.to_pitch, (u32)(x1 - x0) * from_bytes, (u32)(y1 - y0));
    if (b.dx <= 0 || b.dy <= 0) return by_hand(); Form f, g; form_of_target(b.from_format == 7 ? 3 : 8, false, f); form_of_target(b.to_format == 4 ? 3 : 8, false, g); if (b.from_format == 4) return by_hand();
    Place p = place(b.from_space, b.from_offset, b.from_pitch, b.from_width, b.from_height, from_bytes), q = place(b.to_space, b.to_offset, b.to_pitch, (u32)std::max(x1, b.to_pitch >= (u32)(b.clip_x + b.clip_w) * to_bytes ? b.clip_x + b.clip_w : x1), (u32)(b.clip_y + b.clip_h <= y1 * 2 ? std::max(y1, b.clip_y + b.clip_h) : y1), to_bytes); q.pitch = b.to_pitch; if (b.from_space == b.to_space && near_to(p, q)) return by_hand();
    Rect r, t; Surface *d = keeper(q, &g, t), *s; if (!d) { d = target(q, g); t = whole(q); } s = keeper(p, &f, r); if (!s || s == d) { s = nullptr; for (Surface* x : surfaces) if (x->temporary && like(*x, p) && x->offset == p.offset && x->w == p.w && x->h == p.h && x->form.format == f.format && x->form.unit == f.unit) s = x; if (!s) s = make(p, f, true); r = whole(p); } if (!s || !d) return by_hand();
    fetch(*s, r); check(*d); d->used = frame; float zx = (float)kx / kOne, zy = (float)ky / kOne; u32 sx = r.x0 / s->bytes, sy = r.y0, tx = t.x0 / d->bytes, ty = t.y0; Stretch e; e.pace[0] = b.dx; e.pace[1] = b.dy; e.start[0] = zx * ((float)sx + b.x - (float)((s32)tx + b.out_x) * b.dx); e.start[1] = zy * ((float)sy + b.y - (float)((s32)ty + b.out_y) * b.dy); e.low[0] = (float)across(sx); e.low[1] = (float)edge(sy); e.high[0] = (float)across(sx + b.from_width); e.high[1] = (float)edge(sy + b.from_height); e.size[0] = (float)s->width; e.size[1] = (float)s->height;
    VkRect2D area{ { (s32)across(tx + (u32)x0), (s32)edge(ty + (u32)y0) }, { across(tx + (u32)x1) - across(tx + (u32)x0), edge(ty + (u32)y1) - edge(ty + (u32)y0) } }; stretch(*s, e, b.smooth, *d, area, false); Rect w{ (tx + (u32)x0) * d->bytes, ty + (u32)y0, (tx + (u32)x1) * d->bytes, ty + (u32)y1 }; add(d->valid, w); written(*d, w); statistics.blits++; return true;
}

// For effects of a game on the graphics card
bool image_at(Space space, u32 offset, u32 pitch, u32 w, u32 h, u32 bytes, bool depth, bool write, ImagePart& out) {
    if (!memory) return false; Place p = place(space, offset, pitch, w, h, bytes); Rect r{}; Surface* s = nullptr; for (Surface* x : surfaces) if (x->form.depth == depth && x->bytes == bytes && holds(*x, p, r)) { s = x; break; } if (!s) return false;
    render_end(); state_count++; if (write) check(*s); else fetch(*s, r); s->used = frame; const u32 x0 = across(r.x0 / bytes), y0 = edge(r.y0); out = { s, { { (s32)x0, (s32)y0 }, { across(r.x1 / bytes) - x0, edge(r.y1) - y0 } }, r.x0, r.y0, r.x1, r.y1 }; return true;
}
void image_filled(const ImagePart& i) { Surface& s = *static_cast<Surface*>(i.image); Rect r{ i.x0, i.y0, i.x1, i.y1 }; add(s.valid, r); written(s, r); }

// ---- the window, on its own thread: moving or resizing it must not stop the game, nor the other way round
WindowHooks window_hooks{}; void (*window_closes)();
static struct { HANDLE thread, ready; std::atomic<HWND> handle; std::atomic<bool> closed; std::atomic<u32> changes; std::atomic<bool> full; RECT before; std::atomic<bool> drawn; bool first_full; u32 first_width, first_height; } win;
bool window_is_full() { return win.full; } bool window_drawn() { return win.drawn; } bool window_asked() { return win.closed; } void (*window_paint)(HWND, HDC, int, int);
static std::wstring window_title() { const std::string& t = game_file().title; std::wstring w((size_t)MultiByteToWideChar(CP_UTF8, 0, t.data(), (int)t.size(), nullptr, 0), 0); MultiByteToWideChar(CP_UTF8, 0, t.data(), (int)t.size(), w.data(), (int)w.size()); return w; }
static void toggle_full(HWND h) {                                     // a borderless window over the whole screen it is on
    MONITORINFO m{ sizeof m }; if (!win.full) { GetWindowRect(h, &win.before); GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &m); } win.full = !win.full; DWORD shown = GetWindowLongW(h, GWL_STYLE) & WS_VISIBLE; SetWindowLongW(h, GWL_STYLE, (LONG)((win.full ? WS_POPUP : WS_OVERLAPPEDWINDOW) | shown)); RECT r = win.full ? m.rcMonitor : win.before; SetWindowPos(h, HWND_TOP, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_FRAMECHANGED | SWP_NOACTIVATE);
}
static LRESULT CALLBACK window_events(HWND h, UINT m, WPARAM a, LPARAM b) {
    if (LRESULT r = 0; window_hooks.message && window_hooks.message(h, m, a, b, r)) return r;
    switch (m) {
    case WM_CLOSE: win.closed = true; SetPropW(h, L"tmx.closing", (HANDLE)1); ShowWindow(h, SW_HIDE); if (window_closes) window_closes(); return 0;                       // the game ends itself; the window stays until device_stop
    case WM_SIZE: win.changes++; break;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: if (window_paint && !win.drawn) { PAINTSTRUCT p; RECT r; HDC d = BeginPaint(h, &p); GetClientRect(h, &r); window_paint(h, d, r.right, r.bottom); EndPaint(h, &p); return 0; } ValidateRect(h, nullptr); return 0;
    case WM_SYSKEYDOWN: if (a == VK_RETURN && !(b & 1 << 30)) { toggle_full(h); return 0; } break;
    case WM_SYSCHAR: if (a == VK_RETURN) return 0; break;             // no beep
    case WM_SETCURSOR: if (LOWORD(b) == HTCLIENT && win.full) { SetCursor(nullptr); return TRUE; } break;
    case WM_GETMINMAXINFO: ((MINMAXINFO*)b)->ptMinTrackSize = { 320, 240 }; return 0;
    case WM_SYSCOMMAND: if ((a & 0xFFF0) == SC_KEYMENU || (a & 0xFFF0) == SC_SCREENSAVE || (a & 0xFFF0) == SC_MONITORPOWER) return 0; break;   // Alt alone would stop the keys, and playing with a controller does not count as being there
    case WM_DPICHANGED: { RECT* r = (RECT*)b; if (!win.full) SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE); return 0; }
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, m, a, b);
}
static DWORD WINAPI window_thread(void*) {
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2); bool hidden = getenv("TMX_HIDDEN_WINDOW") != nullptr; HINSTANCE me = GetModuleHandleW(nullptr); WNDCLASSW c{}; c.lpfnWndProc = window_events; c.hInstance = me; c.lpszClassName = L"tmx"; c.hCursor = LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW); RegisterClassW(&c);
    POINT o{ 0, 0 }; HMONITOR m = MonitorFromPoint(o, MONITOR_DEFAULTTOPRIMARY); MONITORINFO i{ sizeof i }; GetMonitorInfoW(m, &i); HWND h = CreateWindowExW(0, L"tmx", window_title().c_str(), WS_OVERLAPPEDWINDOW, i.rcWork.left, i.rcWork.top, 100, 100, nullptr, nullptr, me, nullptr);
    u32 width = win.first_width, height = win.first_height; if (const char* x = getenv("TMX_WINDOW_SIZE")) { u32 a = 0, b = 0; if (sscanf(x, "%ux%u", &a, &b) == 2 && a >= 320 && b >= 180 && a <= 16384 && b <= 16384) { width = a; height = b; } else log("TMX_WINDOW_SIZE: %s is not a size like 1280x720", x); }
    if (h) { UINT dpi = GetDpiForWindow(h); RECT r{ 0, 0, MulDiv((int)width, (int)dpi, 96), MulDiv((int)height, (int)dpi, 96) }; AdjustWindowRectExForDpi(&r, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi); int w = std::min(r.right - r.left, i.rcWork.right - i.rcWork.left), t = std::min(r.bottom - r.top, i.rcWork.bottom - i.rcWork.top); SetWindowPos(h, nullptr, i.rcWork.left + (i.rcWork.right - i.rcWork.left - w) / 2, i.rcWork.top + (i.rcWork.bottom - i.rcWork.top - t) / 2, w, t, SWP_NOZORDER | SWP_NOACTIVATE);
        if (const char* x = getenv("TMX_WINDOW_AT")) { RECT a; int full; if (sscanf(x, "%ld,%ld,%ld,%ld,%d", &a.left, &a.top, &a.right, &a.bottom, &full) == 5 && a.right - a.left >= 320 && a.bottom - a.top >= 180 && MonitorFromRect(&a, MONITOR_DEFAULTTONULL)) { SetWindowPos(h, nullptr, a.left, a.top, a.right - a.left, a.bottom - a.top, SWP_NOZORDER | SWP_NOACTIVATE); win.first_full = full != 0; } }      // where it was before the program started itself again
        if (win.first_full) toggle_full(h); if (!hidden) { ShowWindow(h, SW_SHOW); SetForegroundWindow(h); SetThreadExecutionState(ES_CONTINUOUS | ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED); } }
    win.handle = h; SetEvent(win.ready); if (!h) return 1; MSG g; while (GetMessageW(&g, nullptr, 0, 0) > 0) { TranslateMessage(&g); DispatchMessageW(&g); } DestroyWindow(h); UnregisterClassW(L"tmx", me); return 0;
}
HWND window() { return win.handle; }
std::string window_where() {                                          // for TMX_WINDOW_AT: left, top, right, bottom, over the whole screen or not. Empty: no window, or one that is minimised
    HWND h = win.handle; RECT r; char b[80]; if (!h || IsIconic(h) || !GetWindowRect(h, &r)) return {}; bool full = win.full; if (full) r = win.before; snprintf(b, sizeof b, "%ld,%ld,%ld,%ld,%d", r.left, r.top, r.right, r.bottom, full); return b;
}
struct Shown_Image : Image { VkSemaphore ready; }; static VkSurfaceKHR surface; static VkSwapchainKHR chain; static std::vector<Shown_Image> chain_images; static u32 chain_changes; static bool chain_old = true; static struct { VkSemaphore semaphore; u64 number; } taken[8]; static u32 taken_at;
static void drop_chain(bool now) { for (Shown_Image& i : chain_images) { Dead d{}; d.view = i.view; d.semaphore = i.ready; later(d); } chain_images.clear(); if (chain) { Dead d{}; d.chain = chain; later(d); chain = VK_NULL_HANDLE; } if (now) { vkDeviceWaitIdle(device.device); wait_done(send({}, {}, true)); } }
static bool make_chain() {
    VkSurfaceCapabilitiesKHR c; VkResult r = vkGetPhysicalDeviceSurfaceCapabilitiesKHR(device.physical, surface, &c); if (r != VK_SUCCESS) return false; chain_changes = win.changes; if (!c.currentExtent.width || !c.currentExtent.height || !c.maxImageExtent.width) return false;   // minimised
    u32 n = 0; vkGetPhysicalDeviceSurfaceFormatsKHR(device.physical, surface, &n, nullptr); std::vector<VkSurfaceFormatKHR> f(n); vkGetPhysicalDeviceSurfaceFormatsKHR(device.physical, surface, &n, f.data()); if (!n) return false; VkSurfaceFormatKHR best = f[0]; for (auto& x : f) if ((x.format == VK_FORMAT_B8G8R8A8_UNORM || x.format == VK_FORMAT_R8G8B8A8_UNORM) && x.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) { best = x; break; }
    vkGetPhysicalDeviceSurfacePresentModesKHR(device.physical, surface, &n, nullptr); std::vector<VkPresentModeKHR> m(n); vkGetPhysicalDeviceSurfacePresentModesKHR(device.physical, surface, &n, m.data()); VkPresentModeKHR mode = VK_PRESENT_MODE_FIFO_KHR; if (!device.settings.vsync) for (VkPresentModeKHR w : { VK_PRESENT_MODE_MAILBOX_KHR, VK_PRESENT_MODE_IMMEDIATE_KHR }) if (std::find(m.begin(), m.end(), w) != m.end()) mode = w;
    VkSwapchainKHR old = chain; VkSwapchainCreateInfoKHR i{ VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR }; i.surface = surface; i.minImageCount = std::max(3u, c.minImageCount); if (c.maxImageCount) i.minImageCount = std::min(i.minImageCount, c.maxImageCount); i.imageFormat = best.format; i.imageColorSpace = best.colorSpace; i.imageExtent = c.currentExtent; i.imageArrayLayers = 1; i.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT; i.preTransform = c.currentTransform; i.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR; i.presentMode = mode; i.clipped = VK_TRUE; i.oldSwapchain = old;
    VkSwapchainKHR fresh = VK_NULL_HANDLE; r = vkCreateSwapchainKHR(device.device, &i, nullptr, &fresh); drop_chain(true); if (r != VK_SUCCESS) return false; chain = fresh; vkGetSwapchainImagesKHR(device.device, chain, &n, nullptr); std::vector<VkImage> g(n); vkGetSwapchainImagesKHR(device.device, chain, &n, g.data());
    for (VkImage x : g) { Shown_Image s{}; s.image = x; s.format = best.format; s.aspects = VK_IMAGE_ASPECT_COLOR_BIT; s.width = c.currentExtent.width; s.height = c.currentExtent.height; s.view = make_view(s, VK_IMAGE_ASPECT_COLOR_BIT, {}, VK_IMAGE_VIEW_TYPE_2D, s.format); VkSemaphoreCreateInfo q{ VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO }; must(vkCreateSemaphore(device.device, &q, nullptr, &s.ready), "making a semaphore"); chain_images.push_back(s); }
    chain_old = false; statistics.chains++; static int told = -1; if (told != (int)mode) {
        const char* how = mode == VK_PRESENT_MODE_IMMEDIATE_KHR ? "immediate: at once, no limit" : mode == VK_PRESENT_MODE_MAILBOX_KHR ? "mailbox: the newest one at each turn of the screen, a driver may hold the game to the screen's rate" : "fifo: each one, not faster than the screen"; told = (int)mode;
        log("graphics: vertical sync %s, the window shows pictures by %s; %ux%u, %u in the chain", device.settings.vsync ? "on" : "off", how, c.currentExtent.width, c.currentExtent.height, n);
    } return true;
}
}
namespace tmx::rt { std::atomic<float> picture_shape{ 0 }, window_shape{ 0 }; }        // width / height: what the game wants the picture to be (0: as it comes; a game that can draw other shapes sets it), and that of the window
namespace tmx::rt::gpu {
static u32 shown_w, shown_h;                                          // host pixels of the game's picture in the window
static void draw_screen(Surface& s, const Rect& r, Image& to) {         // as large as it fits, in the middle of black; its shape: its own, or what wide.cpp says
    float w = (float)(r.x1 - r.x0), h = (float)(r.y1 - r.y0), shape = picture_shape, sw = h * (shape > 0 ? shape : w / h * ((float)ky / (float)kx)), z = std::min((float)to.width / sw, (float)to.height / h); window_shape = (float)to.width / (float)to.height; u32 pw = std::clamp((u32)lroundf(sw * z), 1u, to.width), ph = std::clamp((u32)lroundf(h * z), 1u, to.height); shown_w = pw; shown_h = ph; s32 px = (s32)(to.width - pw) / 2, py = (s32)(to.height - ph) / 2;
    Stretch e; e.pace[0] = w / (float)pw; e.pace[1] = h / (float)ph; e.start[0] = (float)r.x0 - (float)px * e.pace[0]; e.start[1] = (float)r.y0 - (float)py * e.pace[1]; e.low[0] = (float)r.x0; e.low[1] = (float)r.y0; e.high[0] = (float)r.x1; e.high[1] = (float)r.y1; e.size[0] = (float)s.width; e.size[1] = (float)s.height; stretch(s, e, true, to, { { px, py }, { pw, ph } }, true);
}
// What lies over the game's picture (window.h), pixel for pixel
static Image cover_image{}; static Kept cover_kept; static u64 cover_number; static std::unordered_map<u32, VkPipeline> cover_pipelines;
static void drop_cover() { if (cover_image.image) retire(cover_image, cover_kept); cover_image = {}; cover_number = 0; }
static void draw_cover(const Cover& v, Image& to) {
    if (!cover_image.image || cover_image.width != v.width || cover_image.height != v.height) {
        drop_cover(); VkImageCreateInfo c{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO }; c.imageType = VK_IMAGE_TYPE_2D; c.format = VK_FORMAT_B8G8R8A8_UNORM; c.extent = { v.width, v.height, 1 }; c.mipLevels = c.arrayLayers = 1; c.samples = VK_SAMPLE_COUNT_1_BIT; c.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT; if (!make_image(cover_image, cover_kept, c)) { cover_image = {}; return; }
    }
    if (cover_number != v.number) {
        cover_number = v.number; Room r = room((VkDeviceSize)v.width * v.height * 4, 256); memcpy(r.data, v.pixels, (size_t)v.width * v.height * 4); to_layout(cover_image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT); VkBufferImageCopy c{}; c.bufferOffset = r.offset; c.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }; c.imageExtent = { v.width, v.height, 1 }; vkCmdCopyBufferToImage(cb(), r.buffer, cover_image.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c);
    }
    VkPipeline& l = cover_pipelines[(u32)to.format]; if (!l) l = make_drawing(to.format, k_stretch_frag, sizeof k_stretch_frag, true); for_shaders(cover_image); VkDescriptorImageInfo i{ stretch_samplers[0], look_at(cover_image, cover_kept, {}, VK_IMAGE_VIEW_TYPE_2D, cover_image.format), cover_image.layout };
    for (int part = v.pixels[0] ? 0 : 1; part < 2; part++) {          // 0: the first pixel, over everything
        s32 x0 = part ? std::max(v.x, 0) : 0, y0 = part ? std::max(v.y, 0) : 0, x1 = part ? std::min<s32>(v.x + (s32)v.width, (s32)to.width) : (s32)to.width, y1 = part ? std::min<s32>(v.y + (s32)v.height - 1, (s32)to.height) : (s32)to.height; if (x0 >= x1 || y0 >= y1) continue;
        Stretch p{ { part ? (float)-v.x : 0, part ? (float)(1 - v.y) : 0 }, { part ? 1.0f : 0, part ? 1.0f : 0 }, { 0, 0 }, { part ? (float)v.width : 1, part ? (float)v.height : 1 }, { (float)v.width, (float)v.height } };
        draw_into(to, { { x0, y0 }, { (u32)(x1 - x0), (u32)(y1 - y0) } }, false, l, &i, 1); VkCommandBuffer c = cb(); vkCmdPushConstants(c, stretch_layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof p, &p); vkCmdDraw(c, 3, 1, 0, 0); vkCmdEndRendering(c);
    }
}
static u64 present_time() { LARGE_INTEGER t, f; QueryPerformanceCounter(&t); QueryPerformanceFrequency(&f); return (u64)t.QuadPart * 1000 / (u64)f.QuadPart; } static u64 presented; static bool covered;     // milliseconds
static void present(Surface* s, const Rect& r) {                       // null: black
    presented = present_time();
    for (int round = 0; round < 2; round++) {
        if ((chain_old || !chain || chain_changes != win.changes) && !make_chain()) { chain_old = true; return; } auto& t = taken[taken_at]; wait_for(t.number); u32 n = 0; VkResult a = vkAcquireNextImageKHR(device.device, chain, 200'000'000, t.semaphore, VK_NULL_HANDLE, &n); if (a == VK_ERROR_OUT_OF_DATE_KHR || a == VK_ERROR_SURFACE_LOST_KHR) { chain_old = true; continue; } if (a == VK_TIMEOUT || a == VK_NOT_READY) return; must(a, "asking for a picture of the window");
        Shown_Image& i = chain_images[n]; i.layout = VK_IMAGE_LAYOUT_UNDEFINED; i.stage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT; i.access = 0; if (s) draw_screen(*s, r, i); else { VkRenderingAttachmentInfo b{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO }; to_layout(i, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT); render_end(); state_count++; b.imageView = i.view; b.imageLayout = i.layout; b.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR; b.storeOp = VK_ATTACHMENT_STORE_OP_STORE; b.clearValue.color.float32[3] = 1; VkRenderingInfo g{ VK_STRUCTURE_TYPE_RENDERING_INFO }; g.renderArea.extent = { i.width, i.height }; g.layerCount = 1; g.colorAttachmentCount = 1; g.pColorAttachments = &b; vkCmdBeginRendering(cb(), &g); vkCmdEndRendering(cb()); }
        Cover v; covered = window_hooks.cover && window_hooks.cover(i.width, i.height, v) && v.pixels && v.width && v.height; if (covered) draw_cover(v, i); to_layout(i, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, 0, 0);
        t.number = send(t.semaphore, i.ready); taken_at = (taken_at + 1) % (u32)std::size(taken); VkPresentInfoKHR p{ VK_STRUCTURE_TYPE_PRESENT_INFO_KHR }; p.waitSemaphoreCount = 1; p.pWaitSemaphores = &i.ready; p.swapchainCount = 1; p.pSwapchains = &chain; p.pImageIndices = &n; a = vkQueuePresentKHR(device.queue, &p); if (a == VK_SUCCESS || a == VK_SUBOPTIMAL_KHR) win.drawn = true; if (a == VK_SUCCESS) statistics.presents++; else if (a == VK_SUBOPTIMAL_KHR) { statistics.presents++; chain_old = true; } else if (a == VK_ERROR_OUT_OF_DATE_KHR || a == VK_ERROR_SURFACE_LOST_KHR) chain_old = true; else must(a, "showing a picture"); return;
    }
}
static Surface* screen(const Shown& s, Rect& r) {
    if (!memory || !s.width || !s.height || s.pitch < s.width * 4) return nullptr; Form f; form_of_target(8, false, f); Place p = place(s.space, s.offset, s.pitch, s.width, s.height, 4); Surface* x = keeper(p, &f, r); if (!x) { x = target(p, f); r = whole(p); } if (!x) return nullptr; fetch(*x, r); r = { across(r.x0 / 4), edge(r.y0), across(r.x1 / 4), edge(r.y1) }; return x;
}
// The size that the pictures should have: as many lines as asked for (0: as many as the game's picture has in the window) times the scale, across by the shape of the picture. A new one is used from the end of a
// picture on: everything that only images hold goes into the game's memory first, at the console's size, so what is not drawn anew for the next picture is soft once
static std::atomic<u32> lines_wanted; static std::atomic<float> scale_wanted; static bool auto_wide;
static void size_wanted(u32& w, u32& h) {
    u32 lines = lines_wanted; if (!lines) lines = shown_h ? shown_h : grown_h; double z = std::clamp(lines / 720. * scale_wanted, 1., 8.), shape = picture_shape; if (shape <= 0 || !auto_wide) shape = 16 / 9.; h = (u32)lround(720 * z); double w0 = std::clamp(h * shape, 1280., 10240.);
    if (lines == shown_h && scale_wanted == 1 && auto_wide && std::abs(w0 - shown_w) <= 2) w0 = std::max(1280u, shown_w); w = (u32)lround(w0);      // pixel for pixel in the window
}
static void size_use(u32 w, u32 h) { grown_w = w; grown_h = h; kx = w * (kOne / 1280); ky = h * (kOne / 720); device.settings.scale = (float)h / 720; }
static void first_size(const Settings& s) { if (!s.lines) shown_h = std::max(s.window_height, 720u); u32 w, h; size_wanted(w, h); shown_h = 0; size_use(w, h); }
u32 size_rests = 250;                                                  // milliseconds that a new size has to last
static void follow_size() {
    static u32 next_w, next_h; static u64 since; u32 w, h; size_wanted(w, h); if (w == grown_w && h == grown_h) { next_w = 0; return; } if (w != next_w || h != next_h) { next_w = w; next_h = h; since = present_time(); if (size_rests) return; } if (present_time() - since < size_rests) return; next_w = 0;      // the window's size stands still
    std::vector<Surface*> all = surfaces; store(all); while (!surfaces.empty()) remove(surfaces.back()); drop_spares(~0ull); size_use(w, h); now_stamp = 0; bind_count++; stamp++; state_count++; statistics.resized++; log("pictures are now %ux%u", w, h);
}
void picture_size(u32 lines, float scale) { if (lines != ~0u) lines_wanted = lines; if (scale > 0) scale_wanted = scale; }
u32 lines_of(const char* s) { u32 w = 0, h = 0; if (!_stricmp(s, "display")) return 0; return sscanf(s, "%ux%u", &w, &h) == 2 && h >= 720 && h <= 5760 ? h : h == 704 || !h ? 720 : std::clamp(h, 720u, 5760u); }
static std::deque<u64> ends; static Shown last_shown; static bool just_shown;
void show(const Shown& s) {
    Rect r; if (surface) { last_shown = s; if (Surface* x = screen(s, r)) { present(x, r); if (window_hooks.shown) window_hooks.shown(); } } just_shown = true; ends.push_back(submit()); while (ends.size() > 2) { wait_for(ends.front()); ends.pop_front(); }     // two frames may wait at the GPU
    last_done(); bury(); frame++; if (!(frame & 63)) drop_spares(frame > 300 ? frame - 300 : 0); memory_may_have_changed(); full_budget = 32 << 20; for (size_t i = surfaces.size(); i-- > 0;) { Surface* x = surfaces[i]; if (frame - x->used > (x->temporary ? 120u : 600u) && x->dirty.empty()) remove(x); } if (surfaces.size() > 96) { Surface* old = nullptr; for (Surface* x : surfaces) if (!x->temporary && frame - x->used > 120 && (!old || x->used < old->used)) old = x; if (old) { store(old); remove(old); } }
    follow_size(); if (!(frame & 63)) forget_textures(frame > 1800 ? frame - 1800 : 0, 0); if (texture_bytes > texture_limit) for (u64 age : { 300, 60, 8 }) if (frame > age) forget_textures(frame - age, texture_limit * 3 / 4);
}

// Asked by the thread that shows the pictures whenever it waits for something. The game may show none for seconds, while it loads or while it waits for an answer: then the last one is shown again when something lies over it
// or the window has changed. The first question behind a picture never does that, however long the picture took: the game already knows of it, and the commands behind it must be read before the game writes over them. Memory is not looked at for that: in the middle of a picture nothing may move.
bool window_closed() {
    if (just_shown) { just_shown = false; presented = present_time(); } else if (surface && present_time() - presented >= (window_hooks.held && window_hooks.held() ? 6 : 30)) {
        bool now = covered; Cover v; if (window_hooks.cover && chain && !chain_images.empty()) now |= window_hooks.cover(chain_images[0].width, chain_images[0].height, v);
        if (now || (chain_changes != win.changes && last_shown.width)) { Rect r{}; Surface* x = nullptr; if (last_shown.width) { Form f; form_of_target(8, false, f); Place p = place(last_shown.space, last_shown.offset, last_shown.pitch, last_shown.width, last_shown.height, 4); x = keeper(p, &f, r); r = { across(r.x0 / 4), edge(r.y0), across(r.x1 / 4), edge(r.y1) }; } present(x, r); }
    }
    return win.closed && (!window_hooks.may_close || window_hooks.may_close());
}

// ---- pictures as PNG files, not compressed
bool screenshot(const Shown& s, const char* png) {
    Rect r; Surface* x = screen(s, r); if (!x) return false; u32 w = r.x1 - r.x0, h = r.y1 - r.y0; Buffer b = make_buffer((u64)w * h * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, kHost, VK_MEMORY_PROPERTY_HOST_CACHED_BIT); to_layout(*x, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT); VkBufferImageCopy c{}; c.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }; c.imageOffset = { (s32)r.x0, (s32)r.y0, 0 }; c.imageExtent = { w, h, 1 }; render_end(); vkCmdCopyImageToBuffer(cb(), x->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, b.buffer, 1, &c); step(VK_PIPELINE_STAGE_2_HOST_BIT, VK_ACCESS_2_HOST_READ_BIT); wait_done(submit());
    std::vector<u8> raw; raw.reserve((size_t)h * (w * 3 + 1)); for (u32 y = 0; y < h; y++) { raw.push_back(0); const u8* p = b.data + (size_t)y * w * 4; for (u32 i = 0; i < w; i++, p += 4) { raw.push_back(p[2]); raw.push_back(p[1]); raw.push_back(p[0]); } } retire(b);
    static u32 table[256]; if (!table[1]) for (u32 i = 0; i < 256; i++) { u32 v = i; for (int k = 0; k < 8; k++) v = v & 1 ? 0xEDB88320 ^ v >> 1 : v >> 1; table[i] = v; } FILE* f = fopen(png, "wb"); if (!f) { log("cannot write %s", png); return false; } auto big = [](u8* p, u32 v) { p[0] = (u8)(v >> 24); p[1] = (u8)(v >> 16); p[2] = (u8)(v >> 8); p[3] = (u8)v; };
    auto chunk = [&](const char* name, const std::vector<u8>& d) { u8 n[8]; big(n, (u32)d.size()); memcpy(n + 4, name, 4); u32 v = ~0u; for (int i = 4; i < 8; i++) v = table[(v ^ n[i]) & 255] ^ v >> 8; for (u8 q : d) v = table[(v ^ q) & 255] ^ v >> 8; fwrite(n, 1, 8, f); fwrite(d.data(), 1, d.size(), f); big(n, ~v); fwrite(n, 1, 4, f); };
    fwrite("\x89PNG\r\n\x1A\n", 1, 8, f); std::vector<u8> d(13); big(&d[0], w); big(&d[4], h); d[8] = 8; d[9] = 2; chunk("IHDR", d); d = { 0x78, 1 }; u32 a1 = 1, a2 = 0; for (u8 q : raw) { a1 += q; if (a1 >= 65521) a1 -= 65521; a2 += a1; if (a2 >= 65521) a2 -= 65521; }
    for (size_t i = 0; i < raw.size(); i += 65535) { u32 n = (u32)std::min<size_t>(65535, raw.size() - i); u8 e[5] = { i + n == raw.size(), (u8)n, (u8)(n >> 8), (u8)~n, (u8)(~n >> 8) }; d.insert(d.end(), e, e + 5); d.insert(d.end(), raw.begin() + (ptrdiff_t)i, raw.begin() + (ptrdiff_t)(i + n)); } d.resize(d.size() + 4); big(&d[d.size() - 4], a2 << 16 | a1); chunk("IDAT", d); chunk("IEND", {}); bool ok = !ferror(f); fclose(f); return ok;
}

// ---- the device
static VkDebugUtilsMessengerEXT messenger;
// Programs of the console may write colours for which no target is on; the layer warns of that, and it is right that nothing happens then
static VkBool32 VKAPI_CALL message(VkDebugUtilsMessageSeverityFlagBitsEXT, VkDebugUtilsMessageTypeFlagsEXT, const VkDebugUtilsMessengerCallbackDataEXT* d, void*) { if (d->pMessageIdName && strstr(d->pMessageIdName, "ShaderOutputNotConsumed")) return VK_FALSE; if (++validation_messages <= 50) log("Vulkan: %.1800s", d->pMessage); return VK_FALSE; }
static bool choose() {
    u32 n = 0; vkEnumeratePhysicalDevices(device.instance, &n, nullptr); std::vector<VkPhysicalDevice> all(n); vkEnumeratePhysicalDevices(device.instance, &n, all.data()); int best = -1; const char* wanted = getenv("TMX_GPU");
    for (VkPhysicalDevice p : all) {
        VkPhysicalDeviceProperties q; vkGetPhysicalDeviceProperties(p, &q); if (q.apiVersion < VK_API_VERSION_1_3) continue; u32 m = 0; vkGetPhysicalDeviceQueueFamilyProperties(p, &m, nullptr); std::vector<VkQueueFamilyProperties> f(m); vkGetPhysicalDeviceQueueFamilyProperties(p, &m, f.data()); vkEnumerateDeviceExtensionProperties(p, nullptr, &n, nullptr); std::vector<VkExtensionProperties> e(n); vkEnumerateDeviceExtensionProperties(p, nullptr, &n, e.data());
        auto has = [&](const char* name) { return std::any_of(e.begin(), e.end(), [&](auto& x) { return !strcmp(x.extensionName, name); }); }; if (!has(VK_KHR_PUSH_DESCRIPTOR_EXTENSION_NAME) || (surface && !has(VK_KHR_SWAPCHAIN_EXTENSION_NAME))) continue;
        int score = q.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 3 : q.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 2 : 1; if (wanted && strstr(q.deviceName, wanted)) score += 10;
        for (u32 i = 0; i < m; i++) if ((f[i].queueFlags & (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT)) == (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT)) { VkBool32 ok = VK_TRUE; if (surface) vkGetPhysicalDeviceSurfaceSupportKHR(p, i, surface, &ok); if (ok && score > best) { best = score; device.physical = p; device.family = i; device.properties = q; break; } }
    }
    return best >= 0;
}
static VkDescriptorSetLayout set_layout(std::vector<VkDescriptorSetLayoutBinding> b) { VkDescriptorSetLayoutCreateInfo c{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO }; c.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR; c.bindingCount = (u32)b.size(); c.pBindings = b.data(); VkDescriptorSetLayout l; must(vkCreateDescriptorSetLayout(device.device, &c, nullptr, &l), "making a descriptor layout"); return l; }
static VkPipelineLayout pipeline_layout(VkDescriptorSetLayout s, VkShaderStageFlags stage, u32 bytes) { VkPushConstantRange r{ stage, 0, bytes }; VkPipelineLayoutCreateInfo c{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO }; c.setLayoutCount = 1; c.pSetLayouts = &s; c.pushConstantRangeCount = bytes ? 1 : 0; c.pPushConstantRanges = &r; VkPipelineLayout l; must(vkCreatePipelineLayout(device.device, &c, nullptr, &l), "making a pipeline layout"); return l; }
static void window_stop() { if (!win.thread) return; if (win.handle) PostThreadMessageW(GetThreadId(win.thread), WM_QUIT, 0, 0); WaitForSingleObject(win.thread, 5000); CloseHandle(win.thread); CloseHandle(win.ready); win.thread = nullptr; win.handle = nullptr; win.closed = false; win.full = false; }
bool window_open(bool full, u32 width, u32 height) { if (win.thread) return win.handle != nullptr; win.first_full = full; win.first_width = width; win.first_height = height; win.ready = CreateEventW(nullptr, TRUE, FALSE, nullptr); win.closed = win.drawn = false; win.thread = CreateThread(nullptr, 0, window_thread, nullptr, 0, nullptr); WaitForSingleObject(win.ready, INFINITE); return win.handle != nullptr; }
bool device_start(const Settings& settings) {
    device = {}; device.settings = settings; lines_wanted = settings.lines; scale_wanted = settings.scale; auto_wide = settings.across; shown_h = 0; first_size(settings); if (!vk_load()) { log("this PC has no Vulkan"); return false; } u32 version = VK_API_VERSION_1_0; if (vkEnumerateInstanceVersion) vkEnumerateInstanceVersion(&version); if (version < VK_API_VERSION_1_3) { log("Vulkan 1.3 is needed, this PC has %u.%u", VK_API_VERSION_MAJOR(version), VK_API_VERSION_MINOR(version)); return false; }
    std::vector<const char*> layers, extensions; if (settings.window) { extensions.push_back(VK_KHR_SURFACE_EXTENSION_NAME); extensions.push_back(VK_KHR_WIN32_SURFACE_EXTENSION_NAME); } static const char* kLayer = "VK_LAYER_KHRONOS_validation"; bool check_ = false;
    if (settings.check) { u32 n = 0; vkEnumerateInstanceLayerProperties(&n, nullptr); std::vector<VkLayerProperties> l(n); vkEnumerateInstanceLayerProperties(&n, l.data()); for (auto& x : l) check_ |= !strcmp(x.layerName, kLayer); if (check_) { layers.push_back(kLayer); extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME); extensions.push_back(VK_EXT_LAYER_SETTINGS_EXTENSION_NAME); } else log("Vulkan's validation layer was asked for, but is not there (VK_ADD_LAYER_PATH)"); }
    VkApplicationInfo a{ VK_STRUCTURE_TYPE_APPLICATION_INFO }; a.apiVersion = VK_API_VERSION_1_3; VkInstanceCreateInfo c{ VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO }; c.pApplicationInfo = &a; c.enabledLayerCount = (u32)layers.size(); c.ppEnabledLayerNames = layers.data(); c.enabledExtensionCount = (u32)extensions.size(); c.ppEnabledExtensionNames = extensions.data();
    VkBool32 yes = VK_TRUE; VkLayerSettingEXT set[] = { { kLayer, "validate_sync", VK_LAYER_SETTING_TYPE_BOOL32_EXT, 1, &yes }, { kLayer, "syncval_full_validation", VK_LAYER_SETTING_TYPE_BOOL32_EXT, 1, &yes }, { kLayer, "syncval_shader_accesses_heuristic", VK_LAYER_SETTING_TYPE_BOOL32_EXT, 1, &yes } }; VkLayerSettingsCreateInfoEXT ls{ VK_STRUCTURE_TYPE_LAYER_SETTINGS_CREATE_INFO_EXT }; ls.settingCount = (u32)std::size(set); ls.pSettings = set;
    VkDebugUtilsMessengerCreateInfoEXT dm{ VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT }; dm.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT; dm.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT; dm.pfnUserCallback = message; if (check_) { c.pNext = &ls; ls.pNext = &dm; } if (VkResult r = vkCreateInstance(&c, nullptr, &device.instance); r != VK_SUCCESS) { log("Vulkan does not start (%d)", r); device.instance = nullptr; return false; }
    vk_load_instance(device.instance); if (check_) must(vkCreateDebugUtilsMessengerEXT(device.instance, &dm, nullptr, &messenger), "listening to the validation layer");
    if (settings.window) { if (!window_open(settings.fullscreen, settings.window_width, settings.window_height)) { log("no window (%lu)", GetLastError()); device_stop(); return false; } VkWin32SurfaceCreateInfoKHR s{ VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR }; s.hinstance = GetModuleHandleW(nullptr); s.hwnd = win.handle; must(vkCreateWin32SurfaceKHR(device.instance, &s, nullptr, &surface), "joining Vulkan and the window"); }
    if (!choose()) { log("no graphics card here has Vulkan 1.3 with push descriptors"); device_stop(); return false; }
    // everything the GPU can do is switched on, apart from what costs time or needs more settings
    VkPhysicalDeviceVulkan13Features f13{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES }; VkPhysicalDeviceVulkan12Features f12{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES }; VkPhysicalDeviceVulkan11Features f11{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES }; VkPhysicalDeviceFeatures2 f{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2 }; f.pNext = &f11; f11.pNext = &f12; f12.pNext = &f13; vkGetPhysicalDeviceFeatures2(device.physical, &f);
    if (!f13.dynamicRendering || !f13.synchronization2 || !f12.timelineSemaphore) { log("%s cannot do what the renderer needs", device.properties.deviceName); device_stop(); return false; } f.features.sparseBinding = f.features.sparseResidencyBuffer = f.features.sparseResidencyImage2D = f.features.sparseResidencyImage3D = f.features.sparseResidency2Samples = f.features.sparseResidency4Samples = f.features.sparseResidency8Samples = f.features.sparseResidency16Samples = f.features.sparseResidencyAliased = VK_FALSE;
    f11.protectedMemory = f12.bufferDeviceAddressCaptureReplay = f12.bufferDeviceAddressMultiDevice = f13.robustImageAccess = f13.privateData = f13.descriptorBindingInlineUniformBlockUpdateAfterBind = VK_FALSE; float one = 1; VkDeviceQueueCreateInfo q{ VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO }; q.queueFamilyIndex = device.family; q.queueCount = 1; q.pQueuePriorities = &one;
    std::vector<const char*> de{ VK_KHR_PUSH_DESCRIPTOR_EXTENSION_NAME }; if (surface) de.push_back(VK_KHR_SWAPCHAIN_EXTENSION_NAME); 
    VkPhysicalDeviceConditionalRenderingFeaturesEXT fc{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_CONDITIONAL_RENDERING_FEATURES_EXT }; fc.conditionalRendering = VK_TRUE;       // rsx.cpp draws on conditions with it and waits without it
    { u32 m = 0; vkEnumerateDeviceExtensionProperties(device.physical, nullptr, &m, nullptr); std::vector<VkExtensionProperties> e(m); vkEnumerateDeviceExtensionProperties(device.physical, nullptr, &m, e.data()); for (auto& x : e) if (!strcmp(x.extensionName, VK_EXT_CONDITIONAL_RENDERING_EXTENSION_NAME)) { de.push_back(VK_EXT_CONDITIONAL_RENDERING_EXTENSION_NAME); fc.pNext = f.pNext; f.pNext = &fc; } }
    bool import_there = false; if (direct_wanted()) { u32 m = 0; vkEnumerateDeviceExtensionProperties(device.physical, nullptr, &m, nullptr); std::vector<VkExtensionProperties> e(m); vkEnumerateDeviceExtensionProperties(device.physical, nullptr, &m, e.data()); for (auto& x : e) import_there |= !strcmp(x.extensionName, VK_EXT_EXTERNAL_MEMORY_HOST_EXTENSION_NAME); if (import_there) de.push_back(VK_EXT_EXTERNAL_MEMORY_HOST_EXTENSION_NAME); }     // direct.cpp
    VkPhysicalDeviceGraphicsPipelineLibraryFeaturesEXT fl{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_GRAPHICS_PIPELINE_LIBRARY_FEATURES_EXT }; VkPhysicalDeviceExtendedDynamicState3FeaturesEXT fd{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTENDED_DYNAMIC_STATE_3_FEATURES_EXT }, fd_all = fd;       // for pipes.cpp: pipelines out of parts
    { u32 m = 0; vkEnumerateDeviceExtensionProperties(device.physical, nullptr, &m, nullptr); std::vector<VkExtensionProperties> e(m); vkEnumerateDeviceExtensionProperties(device.physical, nullptr, &m, e.data()); auto has = [&](const char* name) { return std::any_of(e.begin(), e.end(), [&](auto& x) { return !strcmp(x.extensionName, name); }); }; bool parts = has(VK_KHR_PIPELINE_LIBRARY_EXTENSION_NAME) && has(VK_EXT_GRAPHICS_PIPELINE_LIBRARY_EXTENSION_NAME), more = has(VK_EXT_EXTENDED_DYNAMIC_STATE_3_EXTENSION_NAME);
      VkPhysicalDeviceFeatures2 q2{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2 }; if (parts) { fl.pNext = q2.pNext; q2.pNext = &fl; } if (more) { fd_all.pNext = q2.pNext; q2.pNext = &fd_all; } vkGetPhysicalDeviceFeatures2(device.physical, &q2);
      if (parts && fl.graphicsPipelineLibrary) { de.push_back(VK_KHR_PIPELINE_LIBRARY_EXTENSION_NAME); de.push_back(VK_EXT_GRAPHICS_PIPELINE_LIBRARY_EXTENSION_NAME); fl.pNext = f.pNext; f.pNext = &fl; device.libraries = true; }
      if (more && fd_all.extendedDynamicState3PolygonMode && fd_all.extendedDynamicState3DepthClampEnable) { de.push_back(VK_EXT_EXTENDED_DYNAMIC_STATE_3_EXTENSION_NAME); fd.extendedDynamicState3PolygonMode = fd.extendedDynamicState3DepthClampEnable = VK_TRUE; fd.pNext = f.pNext; f.pNext = &fd; device.dynamic_raster = true; } }
    lost::Wish wish; lost::wish(wish, device.physical, de, f.pNext); VkDeviceCreateInfo d{ VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO }; d.pNext = &f; d.queueCreateInfoCount = 1; d.pQueueCreateInfos = &q; d.enabledExtensionCount = (u32)de.size(); d.ppEnabledExtensionNames = de.data(); if (VkResult r = vkCreateDevice(device.physical, &d, nullptr, &device.device); r != VK_SUCCESS) { log("%s does not start (%d)", device.properties.deviceName, r); device.device = nullptr; device_stop(); return false; }
    vk_load_device(device.device); lost::begin(device.device, wish); direct_start(import_there); vkGetDeviceQueue(device.device, device.family, 0, &device.queue); vkGetPhysicalDeviceMemoryProperties(device.physical, &kinds); limit = device.properties.limits.maxImageDimension2D; VkFormatProperties fp; vkGetPhysicalDeviceFormatProperties(device.physical, VK_FORMAT_D24_UNORM_S8_UINT, &fp); depth24 = fp.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT ? VK_FORMAT_D24_UNORM_S8_UINT : VK_FORMAT_D32_SFLOAT_S8_UINT; if (getenv("TMX_DEPTH32")) depth24 = VK_FORMAT_D32_SFLOAT_S8_UINT;
    VkDeviceSize heap = 0; for (u32 i = 0; i < kinds.memoryHeapCount; i++) if (kinds.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) heap = std::max(heap, kinds.memoryHeaps[i].size); texture_limit = std::min<u64>(heap / 3, 4ull << 30);
    VkSemaphoreTypeCreateInfo ty{ VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO }; ty.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE; VkSemaphoreCreateInfo se{ VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO }; se.pNext = &ty; must(vkCreateSemaphore(device.device, &se, nullptr, &timeline), "making the timeline"); se.pNext = nullptr; if (surface) for (auto& t : taken) must(vkCreateSemaphore(device.device, &se, nullptr, &t.semaphore), "making a semaphore");
    for (Slot& s : slots) { VkCommandPoolCreateInfo p{ VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO }; p.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT; p.queueFamilyIndex = device.family; must(vkCreateCommandPool(device.device, &p, nullptr, &s.pool), "making a command pool"); VkCommandBufferAllocateInfo b{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO }; b.commandPool = s.pool; b.commandBufferCount = 1; must(vkAllocateCommandBuffers(device.device, &b, &s.buffer), "making a command buffer"); s.number = 0; }
    slot = 0; next = 1; done = 0; ring_head = ring_tail = 0; ring_marks.clear(); open_slot(); bool whole_window = false; for (u32 i = 0; i < kinds.memoryTypeCount; i++) { auto& t = kinds.memoryTypes[i]; whole_window |= (t.propertyFlags & (kHost | VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) == (kHost | VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT) && kinds.memoryHeaps[t.heapIndex].size > 1ull << 30; }      // the CPU writes straight into graphics memory where all of it can be reached
    shelf_there = device.properties.limits.maxStorageBufferRange >= kRing + kShelf; ring = make_buffer(kRing + (shelf_there ? kShelf : 0), kRoomUsage, kHost, whole_window ? VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT : 0); VkPipelineCacheCreateInfo pc{ VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO }; must(vkCreatePipelineCache(device.device, &pc, nullptr, &device.cache), "making a pipeline cache");
    std::vector<VkDescriptorSetLayoutBinding> b; for (u32 i = 0; i < 3 + kTextures + kVertexTextures; i++) b.push_back({ i, i < 2 ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER : i == 2 ? VK_DESCRIPTOR_TYPE_STORAGE_BUFFER : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, (VkShaderStageFlags)(i == 1 || (i >= 3 && i < 3 + kTextures) ? VK_SHADER_STAGE_FRAGMENT_BIT : VK_SHADER_STAGE_VERTEX_BIT), nullptr }); device.layout = set_layout(b); device.pipeline_layout = pipeline_layout(device.layout, 0, 0);
    auto binding = [](u32 i, bool image, VkShaderStageFlags stage) { return VkDescriptorSetLayoutBinding{ i, image ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, stage, nullptr }; }; convert_set = set_layout({ binding(0, false, VK_SHADER_STAGE_COMPUTE_BIT), binding(1, false, VK_SHADER_STAGE_COMPUTE_BIT) }); convert_layout = pipeline_layout(convert_set, VK_SHADER_STAGE_COMPUTE_BIT, sizeof(Push));
    pack_set = set_layout({ binding(0, true, VK_SHADER_STAGE_COMPUTE_BIT), binding(1, true, VK_SHADER_STAGE_COMPUTE_BIT), binding(2, false, VK_SHADER_STAGE_COMPUTE_BIT) }); pack_layout = pipeline_layout(pack_set, VK_SHADER_STAGE_COMPUTE_BIT, 44); stretch_set = set_layout({ binding(0, true, VK_SHADER_STAGE_FRAGMENT_BIT), binding(1, true, VK_SHADER_STAGE_FRAGMENT_BIT) }); stretch_layout = pipeline_layout(stretch_set, VK_SHADER_STAGE_FRAGMENT_BIT, sizeof(Stretch));
    auto compute = [](const u32* code, size_t bytes, VkPipelineLayout l) { VkShaderModuleCreateInfo sm{ VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO }; sm.codeSize = bytes; sm.pCode = code; VkShaderModule m; must(vkCreateShaderModule(device.device, &sm, nullptr, &m), "making a shader"); VkComputePipelineCreateInfo c{ VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO }; c.stage = { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO }; c.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT; c.stage.module = m; c.stage.pName = "main"; c.layout = l; VkPipeline p; must(vkCreateComputePipelines(device.device, device.cache, 1, &c, nullptr, &p), "making a pipeline"); vkDestroyShaderModule(device.device, m, nullptr); return p; };
    convert_pipeline = compute(k_convert_comp, sizeof k_convert_comp, convert_layout); pack_pipelines[0] = compute(k_pack_comp, sizeof k_pack_comp, pack_layout); pack_pipelines[1] = compute(k_pack_comp_DEPTH, sizeof k_pack_comp_DEPTH, pack_layout);
    for (u32 i = 0; i < 2; i++) { VkSamplerCreateInfo s{ VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO }; s.magFilter = s.minFilter = i ? VK_FILTER_LINEAR : VK_FILTER_NEAREST; s.addressModeU = s.addressModeV = s.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE; must(vkCreateSampler(device.device, &s, nullptr, &stretch_samplers[i]), "making a sampler"); }
    log("graphics: %s, Vulkan %u.%u, pictures of %ux%u, depth in %s%s", device.properties.deviceName, VK_API_VERSION_MAJOR(device.properties.apiVersion), VK_API_VERSION_MINOR(device.properties.apiVersion), grown_w, grown_h, depth24 == VK_FORMAT_D24_UNORM_S8_UINT ? "24 bits" : "32-bit floats", check_ ? ", checked" : ""); return true;
}
void device_stop() {
    if (device.device) {
        if (slots[0].pool) { render_end(); vkDeviceWaitIdle(device.device); direct_stop(); reading_until = 0; shelf_stop(); memset(watched, 0, sizeof watched); runs_old = true; drop_chain(false); drop_cover(); last_shown = {}; covered = false; while (!surfaces.empty()) remove(surfaces.back()); drop_spares(~0ull); for (auto& [k, t] : textures) drop(t); textures.clear(); retire(ring); retire(readback); for (Buffer& b : scratch) retire(b); for (Dead& d : dead) kill(d); dead.clear(); }
        for (auto& [k, s] : samplers) vkDestroySampler(device.device, s, nullptr); samplers.clear(); for (auto& [k, p] : stretch_pipelines) vkDestroyPipeline(device.device, p, nullptr); stretch_pipelines.clear(); for (auto& [k, p] : cover_pipelines) vkDestroyPipeline(device.device, p, nullptr); cover_pipelines.clear(); for (VkSampler& s : stretch_samplers) { vkDestroySampler(device.device, s, nullptr); s = VK_NULL_HANDLE; } for (VkPipeline* p : { &convert_pipeline, &pack_pipelines[0], &pack_pipelines[1], &depth_pipeline }) { vkDestroyPipeline(device.device, *p, nullptr); *p = VK_NULL_HANDLE; } for (VkPipelineLayout l : { device.pipeline_layout, convert_layout, pack_layout, stretch_layout }) vkDestroyPipelineLayout(device.device, l, nullptr); for (VkDescriptorSetLayout l : { device.layout, convert_set, pack_set, stretch_set }) vkDestroyDescriptorSetLayout(device.device, l, nullptr);
        vkDestroyPipelineCache(device.device, device.cache, nullptr); for (Slot& s : slots) { vkDestroyCommandPool(device.device, s.pool, nullptr); s = {}; } vkDestroySemaphore(device.device, timeline, nullptr); for (auto& t : taken) { vkDestroySemaphore(device.device, t.semaphore, nullptr); t = {}; }
        for (auto& pool : pools) { for (Block* b : pool) { if (b->users) log("%u pieces of graphics memory were not given back", b->users); vkFreeMemory(device.device, b->memory, nullptr); statistics.blocks--; statistics.bytes -= b->size; delete b; } pool.clear(); } vkDestroyDevice(device.device, nullptr);
    }
    if (surface) { vkDestroySurfaceKHR(device.instance, surface, nullptr); surface = VK_NULL_HANDLE; } window_stop(); if (messenger) { vkDestroyDebugUtilsMessengerEXT(device.instance, messenger, nullptr); messenger = VK_NULL_HANDLE; } if (device.instance) vkDestroyInstance(device.instance, nullptr); device = {}; memory = nullptr; now_stamp = 0; now_bound = {}; chain_old = true; texture_bytes = 0; ends.clear(); epoch++; texture_epoch++; stamp++;
}
}
