// See relay.h. One writer (the thread "graphics"), one reader (the thread "recorder"), a ring between them. A packet: its size, the function that carries it out, and everything the call points to.
#include "relay.h"
#pragma comment(lib, "synchronization")
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <new>
#include <thread>
#include <tuple>
#include <vector>
#include <immintrin.h>
namespace tmx::rt { void log(const char* format, ...); [[noreturn]] void stop(const char* format, ...); }
namespace tmx::rt::gpu {
RelayStats relay_stats; void (*recorder_begins)(); VkResult (*show_by)(PFN_vkQueuePresentKHR, VkQueue, const VkPresentInfoKHR*) = nullptr;
namespace {
using u8 = uint8_t; using u32 = uint32_t; using u64 = unsigned long long;
constexpr u64 kSize = 4 << 20; constexpr u32 kMost = 256 << 10;       // of the ring; of one packet
struct alignas(16) Head { u32 size, unused; void (*run)(u8* data); };
u8* ring; u64 at, told, batch = 32 << 10;                             // the writer's: where it writes; up to where the recorder may read
alignas(64) std::atomic<u64> head; alignas(64) std::atomic<u64> tail; alignas(64) std::atomic<u32> bell, asleep; std::atomic<bool> ending; std::atomic<int> failed; std::thread recorder;
static std::mutex queue_mine; static DWORD writer;                       // whoever talks to the queue holds it: the recorder sends, and a thread of surfaces.cpp may show pictures. writer: the one thread that has something to say here, the first that did
static std::atomic<bool> halted, inside; static u64 last_copy;      // last_copy, the writer's: behind the last relay_copy
 void skip(u8*) {}
void tell() { if (at == told) return; _mm_sfence(); /* what the writer put into the card's memory goes first */ told = at; head.store(at, std::memory_order_seq_cst); if (asleep.load(std::memory_order_seq_cst)) { bell++; WakeByAddressSingle((void*)&bell); } }
void drain() { tell(); relay_stats.drains++; for (u32 i = 0; tail.load(std::memory_order_acquire) != at; i++) if (i < 2000) _mm_pause(); else std::this_thread::yield(); }
u8* room(u32 bytes, void (*run)(u8*)) {                               // for the data of a packet; it counts as written with the next call here or tell()
    if (const DWORD me = GetCurrentThreadId(); me != writer) { if (writer) stop("graphics: two threads give commands to the recorder"); writer = me; }
    const u32 size = (u32)((sizeof(Head) + bytes + 15) & ~15u); if (size > kMost) stop("graphics: a packet of %u bytes for the recorder", size); if (at - told >= batch) tell(); u64 left = kSize - at % kSize; const u64 need = left < size ? left + size : size;
    if (at + need - tail.load(std::memory_order_acquire) > kSize) { relay_stats.full++; tell(); while (at + need - tail.load(std::memory_order_acquire) > kSize) std::this_thread::yield(); }
    if (left < size) { new (ring + at % kSize) Head{ (u32)left, 0, skip }; at += left; } Head* h = new (ring + at % kSize) Head{ size, 0, run }; at += size; relay_stats.packets++; relay_stats.bytes += size; return (u8*)(h + 1);
}
void work() {
    SetThreadDescription(GetCurrentThread(), L"recorder"); if (recorder_begins) recorder_begins(); u64 t = tail; for (u32 idle = 0;;) {
        const u64 h = head.load(std::memory_order_acquire); if (t == h) {
            if (ending) return; if (idle++ < 200) { _mm_pause(); continue; } const u32 b = bell; asleep.store(1, std::memory_order_seq_cst); if (head.load(std::memory_order_seq_cst) == t && !ending) { u32 same = b; relay_stats.sleeps++; WaitOnAddress((volatile void*)&bell, &same, 4, 1000); } asleep = 0; idle = 0; continue; }
        idle = 0; inside = true; while (t != h) { Head& x = *(Head*)(ring + t % kSize); _mm_prefetch((const char*)&x + x.size, _MM_HINT_T0); if (!halted.load(std::memory_order_relaxed)) x.run((u8*)(&x + 1)); t += x.size; } inside = false; tail.store(t, std::memory_order_release);
    }
}
VkResult answer(VkResult r) { if (r < 0) { int none = 0; failed.compare_exchange_strong(none, r); } return r; }

// ---- the calls that only have numbers: all of one kind
template <class T> T* put(u8*& p, const T* from, u32 n) { T* to = (T*)p; if (n) memcpy(to, from, n * sizeof(T)); p += (n * sizeof(T) + 7) & ~7ull; return to; }
template <class T> constexpr u32 room_for(u32 n) { return (u32)((n * sizeof(T) + 7) & ~7ull); }
template <int N, class F> struct Plain; template <int N, class... A> struct Plain<N, void(VKAPI_PTR*)(A...)> {
    using F = void(VKAPI_PTR*)(A...); static inline F real; static void VKAPI_PTR call(A... a) { new (room(sizeof(std::tuple<A...>), run)) std::tuple<A...>(a...); } static void run(u8* p) { std::apply(real, *(std::tuple<A...>*)p); }
};
#define PLAIN(X) X(vkCmdBindPipeline) X(vkCmdBindIndexBuffer) X(vkCmdDraw) X(vkCmdDrawIndexed) X(vkCmdDispatch) X(vkCmdDispatchIndirect) X(vkCmdFillBuffer) X(vkCmdEndRendering) X(vkCmdSetDepthBias) X(vkCmdSetDepthBounds) X(vkCmdSetStencilCompareMask) X(vkCmdSetStencilWriteMask) X(vkCmdSetStencilReference) \
    X(vkCmdSetLineWidth) X(vkCmdSetCullMode) X(vkCmdSetFrontFace) X(vkCmdSetPrimitiveTopology) X(vkCmdSetPrimitiveRestartEnable) X(vkCmdSetDepthTestEnable) X(vkCmdSetDepthWriteEnable) X(vkCmdSetDepthCompareOp) X(vkCmdSetDepthBoundsTestEnable) X(vkCmdSetStencilTestEnable) X(vkCmdSetStencilOp) X(vkCmdSetDepthBiasEnable) \
    X(vkCmdResetQueryPool) X(vkCmdBeginQuery) X(vkCmdEndQuery) X(vkCmdCopyQueryPoolResults) X(vkCmdWriteTimestamp2)
enum Number { NONE,
#define X(n) N_##n,
    PLAIN(X)
#undef X
    N_END, N_POLYGON, N_CLAMP, N_MARK };

// ---- those that point to something. Each struct holds the arguments, what it points to stands behind it
#define REAL(name) PFN_##name real_##name
REAL(vkCmdSetViewport); REAL(vkCmdSetScissor); REAL(vkCmdSetBlendConstants); REAL(vkCmdBindDescriptorSets); REAL(vkCmdPushDescriptorSetKHR); REAL(vkCmdPushConstants); REAL(vkCmdBeginRendering); REAL(vkCmdPipelineBarrier2); REAL(vkCmdCopyBuffer); REAL(vkCmdCopyImage); REAL(vkCmdBlitImage); REAL(vkCmdCopyBufferToImage);
REAL(vkCmdCopyImageToBuffer); REAL(vkCmdClearAttachments); REAL(vkCmdClearColorImage); REAL(vkCmdUpdateBuffer); REAL(vkBeginCommandBuffer); REAL(vkEndCommandBuffer); REAL(vkResetCommandPool); REAL(vkQueueSubmit2); REAL(vkQueuePresentKHR); REAL(vkDeviceWaitIdle); REAL(vkQueueWaitIdle); REAL(vkWaitSemaphores); REAL(vkGetDeviceProcAddr); REAL(vkCmdBeginConditionalRenderingEXT);
#undef REAL
template <class T> T* start(u32 behind, void (*run)(u8*), u8*& p) { p = room((u32)((sizeof(T) + 7) & ~7ull) + behind, run); T* t = (T*)p; p += (sizeof(T) + 7) & ~7ull; return t; }

struct View { VkCommandBuffer b; VkViewport v; }; void VKAPI_PTR set_viewport(VkCommandBuffer b, u32 first, u32 n, const VkViewport* v) { if (first || n != 1) stop("graphics: several viewports"); u8* p; *start<View>(0, [](u8* d) { View& x = *(View*)d; real_vkCmdSetViewport(x.b, 0, 1, &x.v); }, p) = { b, *v }; }
struct Cut { VkCommandBuffer b; VkRect2D r; }; void VKAPI_PTR set_scissor(VkCommandBuffer b, u32 first, u32 n, const VkRect2D* r) { if (first || n != 1) stop("graphics: several scissors"); u8* p; *start<Cut>(0, [](u8* d) { Cut& x = *(Cut*)d; real_vkCmdSetScissor(x.b, 0, 1, &x.r); }, p) = { b, *r }; }
struct Four { VkCommandBuffer b; float c[4]; }; void VKAPI_PTR set_blend(VkCommandBuffer b, const float c[4]) { u8* p; *start<Four>(0, [](u8* d) { Four& x = *(Four*)d; real_vkCmdSetBlendConstants(x.b, x.c); }, p) = { b, { c[0], c[1], c[2], c[3] } }; }
struct Sets { VkCommandBuffer b; VkPipelineLayout l; VkDescriptorSet s; VkPipelineBindPoint at; u32 first, n, offsets[2]; };
void VKAPI_PTR bind_sets(VkCommandBuffer b, VkPipelineBindPoint at_, VkPipelineLayout l, u32 first, u32 n, const VkDescriptorSet* s, u32 m, const u32* o) { if (n != 1 || m > 2) stop("graphics: %u descriptor sets, %u offsets", n, m); u8* p; *start<Sets>(0, [](u8* d) { Sets& x = *(Sets*)d; real_vkCmdBindDescriptorSets(x.b, x.at, x.l, x.first, 1, &x.s, x.n, x.offsets); }, p) = { b, l, *s, at_, first, m, { m ? o[0] : 0, m > 1 ? o[1] : 0 } }; }
struct Writes { VkCommandBuffer b; VkPipelineLayout l; VkPipelineBindPoint at; u32 set, n; };
void VKAPI_PTR push_set(VkCommandBuffer b, VkPipelineBindPoint at_, VkPipelineLayout l, u32 set, u32 n, const VkWriteDescriptorSet* w) {
    u32 more = room_for<VkWriteDescriptorSet>(n); for (u32 i = 0; i < n; i++) more += w[i].pImageInfo ? room_for<VkDescriptorImageInfo>(w[i].descriptorCount) : room_for<VkDescriptorBufferInfo>(w[i].descriptorCount); u8* p;
    *start<Writes>(more, [](u8* d) { Writes& x = *(Writes*)d; real_vkCmdPushDescriptorSetKHR(x.b, x.at, x.l, x.set, x.n, (const VkWriteDescriptorSet*)(d + ((sizeof x + 7) & ~7ull))); }, p) = { b, l, at_, set, n }; VkWriteDescriptorSet* to = put(p, w, n);
    for (u32 i = 0; i < n; i++) if (w[i].pImageInfo) to[i].pImageInfo = put(p, w[i].pImageInfo, w[i].descriptorCount); else to[i].pBufferInfo = put(p, w[i].pBufferInfo, w[i].descriptorCount);
}
struct Bytes { VkCommandBuffer b; VkPipelineLayout l; VkShaderStageFlags s; u32 at, n; }; void VKAPI_PTR push_constants(VkCommandBuffer b, VkPipelineLayout l, VkShaderStageFlags s, u32 o, u32 n, const void* v) { u8* p; *start<Bytes>(room_for<u8>(n), [](u8* d) { Bytes& x = *(Bytes*)d; real_vkCmdPushConstants(x.b, x.l, x.s, x.at, x.n, d + ((sizeof x + 7) & ~7ull)); }, p) = { b, l, s, o, n }; put(p, (const u8*)v, n); }
struct Pass { VkCommandBuffer b; VkRenderingInfo i; }; void VKAPI_PTR begin_rendering(VkCommandBuffer b, const VkRenderingInfo* i) {
    u8* p; Pass* x = start<Pass>(room_for<VkRenderingAttachmentInfo>(i->colorAttachmentCount + 2), [](u8* d) { Pass& x = *(Pass*)d; real_vkCmdBeginRendering(x.b, &x.i); }, p); *x = { b, *i }; x->i.pColorAttachments = put(p, i->pColorAttachments, i->colorAttachmentCount); if (i->pDepthAttachment) x->i.pDepthAttachment = put(p, i->pDepthAttachment, 1); if (i->pStencilAttachment) x->i.pStencilAttachment = put(p, i->pStencilAttachment, 1);
}
struct Barrier { VkCommandBuffer b; VkDependencyInfo i; }; void VKAPI_PTR barrier(VkCommandBuffer b, const VkDependencyInfo* i) {
    u8* p; Barrier* x = start<Barrier>(room_for<VkMemoryBarrier2>(i->memoryBarrierCount) + room_for<VkBufferMemoryBarrier2>(i->bufferMemoryBarrierCount) + room_for<VkImageMemoryBarrier2>(i->imageMemoryBarrierCount), [](u8* d) { Barrier& x = *(Barrier*)d; real_vkCmdPipelineBarrier2(x.b, &x.i); }, p); *x = { b, *i };
    x->i.pMemoryBarriers = put(p, i->pMemoryBarriers, i->memoryBarrierCount); x->i.pBufferMemoryBarriers = put(p, i->pBufferMemoryBarriers, i->bufferMemoryBarrierCount); x->i.pImageMemoryBarriers = put(p, i->pImageMemoryBarriers, i->imageMemoryBarrierCount);
}
template <class A, class B, class R> struct Copy { VkCommandBuffer b; A from; B to; VkImageLayout l, m; u32 n; VkFilter f; };
template <class A, class B, class R> void copy_packet(VkCommandBuffer b, A from, VkImageLayout l, B to, VkImageLayout m, u32 n, const R* r, VkFilter f, void (*run)(u8*)) {
    constexpr u32 k = (kMost - 1024) / sizeof(R); for (u32 i = 0; i < n || !n; i += k) { const u32 some = std::min(n - i, k); u8* p; *start<Copy<A, B, R>>(room_for<R>(some), run, p) = { b, from, to, l, m, some, f }; put(p, r + i, some); if (!n) break; }      // a picture's rows can be thousands
}
#define COPY(A, B, R) Copy<A, B, R>& x = *(Copy<A, B, R>*)d; const R* r = (const R*)(d + ((sizeof x + 7) & ~7ull))
void VKAPI_PTR copy_buffer(VkCommandBuffer b, VkBuffer s, VkBuffer t, u32 n, const VkBufferCopy* r) { copy_packet<VkBuffer, VkBuffer, VkBufferCopy>(b, s, {}, t, {}, n, r, {}, [](u8* d) { COPY(VkBuffer, VkBuffer, VkBufferCopy); real_vkCmdCopyBuffer(x.b, x.from, x.to, x.n, r); }); }
void VKAPI_PTR copy_image(VkCommandBuffer b, VkImage s, VkImageLayout l, VkImage t, VkImageLayout m, u32 n, const VkImageCopy* r) { copy_packet<VkImage, VkImage, VkImageCopy>(b, s, l, t, m, n, r, {}, [](u8* d) { COPY(VkImage, VkImage, VkImageCopy); real_vkCmdCopyImage(x.b, x.from, x.l, x.to, x.m, x.n, r); }); }
void VKAPI_PTR blit_image(VkCommandBuffer b, VkImage s, VkImageLayout l, VkImage t, VkImageLayout m, u32 n, const VkImageBlit* r, VkFilter f) { copy_packet<VkImage, VkImage, VkImageBlit>(b, s, l, t, m, n, r, f, [](u8* d) { COPY(VkImage, VkImage, VkImageBlit); real_vkCmdBlitImage(x.b, x.from, x.l, x.to, x.m, x.n, r, x.f); }); }
void VKAPI_PTR copy_to_image(VkCommandBuffer b, VkBuffer s, VkImage t, VkImageLayout m, u32 n, const VkBufferImageCopy* r) { copy_packet<VkBuffer, VkImage, VkBufferImageCopy>(b, s, {}, t, m, n, r, {}, [](u8* d) { COPY(VkBuffer, VkImage, VkBufferImageCopy); real_vkCmdCopyBufferToImage(x.b, x.from, x.to, x.m, x.n, r); }); }
void VKAPI_PTR copy_from_image(VkCommandBuffer b, VkImage s, VkImageLayout l, VkBuffer t, u32 n, const VkBufferImageCopy* r) { copy_packet<VkImage, VkBuffer, VkBufferImageCopy>(b, s, l, t, {}, n, r, {}, [](u8* d) { COPY(VkImage, VkBuffer, VkBufferImageCopy); real_vkCmdCopyImageToBuffer(x.b, x.from, x.l, x.to, x.n, r); }); }
struct Clears { VkCommandBuffer b; u32 n, m; }; void VKAPI_PTR clear_attachments(VkCommandBuffer b, u32 n, const VkClearAttachment* a, u32 m, const VkClearRect* r) { u8* p; *start<Clears>(room_for<VkClearAttachment>(n) + room_for<VkClearRect>(m), [](u8* d) { Clears& x = *(Clears*)d; u8* q = d + ((sizeof x + 7) & ~7ull); real_vkCmdClearAttachments(x.b, x.n, (VkClearAttachment*)q, x.m, (VkClearRect*)(q + room_for<VkClearAttachment>(x.n))); }, p) = { b, n, m }; put(p, a, n); put(p, r, m); }
struct ClearImage { VkCommandBuffer b; VkImage i; VkImageLayout l; VkClearColorValue c; u32 n; }; void VKAPI_PTR clear_image(VkCommandBuffer b, VkImage i, VkImageLayout l, const VkClearColorValue* c, u32 n, const VkImageSubresourceRange* r) { u8* p; *start<ClearImage>(room_for<VkImageSubresourceRange>(n), [](u8* d) { ClearImage& x = *(ClearImage*)d; real_vkCmdClearColorImage(x.b, x.i, x.l, &x.c, x.n, (VkImageSubresourceRange*)(d + ((sizeof x + 7) & ~7ull))); }, p) = { b, i, l, *c, n }; put(p, r, n); }
struct Update { VkCommandBuffer b; VkBuffer t; VkDeviceSize at, n; }; void VKAPI_PTR update_buffer(VkCommandBuffer b, VkBuffer t, VkDeviceSize o, VkDeviceSize n, const void* v) { u8* p; *start<Update>(room_for<u8>((u32)n), [](u8* d) { Update& x = *(Update*)d; real_vkCmdUpdateBuffer(x.b, x.t, x.at, x.n, d + ((sizeof x + 7) & ~7ull)); }, p) = { b, t, o, n }; put(p, (const u8*)v, (u32)n); }
struct Condition { VkCommandBuffer b; VkConditionalRenderingBeginInfoEXT i; }; void VKAPI_PTR begin_condition(VkCommandBuffer b, const VkConditionalRenderingBeginInfoEXT* i) { u8* p; *start<Condition>(0, [](u8* d) { Condition& x = *(Condition*)d; real_vkCmdBeginConditionalRenderingEXT(x.b, &x.i); }, p) = { b, *i }; }

// ---- command buffers and the queue. An error of the recorder's is the answer to the next call
VkResult last_error() { return (VkResult)failed.load(); }
struct Begin { VkCommandBuffer b; VkCommandBufferUsageFlags f; }; VkResult VKAPI_PTR begin_buffer(VkCommandBuffer b, const VkCommandBufferBeginInfo* i) { u8* p; *start<Begin>(0, [](u8* d) { Begin& x = *(Begin*)d; VkCommandBufferBeginInfo i{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr, x.f, nullptr }; answer(real_vkBeginCommandBuffer(x.b, &i)); }, p) = { b, i->flags }; return last_error(); }
VkResult VKAPI_PTR end_buffer(VkCommandBuffer b) { u8* p; *start<VkCommandBuffer>(0, [](u8* d) { answer(real_vkEndCommandBuffer(*(VkCommandBuffer*)d)); }, p) = b; return last_error(); }
struct Reset { VkDevice d; VkCommandPool p; VkCommandPoolResetFlags f; }; VkResult VKAPI_PTR reset_pool(VkDevice d_, VkCommandPool q, VkCommandPoolResetFlags f) { u8* p; *start<Reset>(0, [](u8* d) { Reset& x = *(Reset*)d; answer(real_vkResetCommandPool(x.d, x.p, x.f)); }, p) = { d_, q, f }; return last_error(); }
struct Submit { VkQueue q; VkSubmitInfo2 i; }; VkResult VKAPI_PTR submit(VkQueue q, u32 n, const VkSubmitInfo2* i, VkFence f) {
    if (n != 1 || f) stop("graphics: %u submissions at once", n); u8* p; Submit* x = start<Submit>(room_for<VkSemaphoreSubmitInfo>(i->waitSemaphoreInfoCount) + room_for<VkSemaphoreSubmitInfo>(i->signalSemaphoreInfoCount) + room_for<VkCommandBufferSubmitInfo>(i->commandBufferInfoCount), [](u8* d) { Submit& x = *(Submit*)d; _mm_sfence(); /* what relay_copy put into the card's memory */ std::lock_guard l(queue_mine); answer(real_vkQueueSubmit2(x.q, 1, &x.i, VK_NULL_HANDLE)); }, p); *x = { q, *i };
    x->i.pWaitSemaphoreInfos = put(p, i->pWaitSemaphoreInfos, i->waitSemaphoreInfoCount); x->i.pSignalSemaphoreInfos = put(p, i->pSignalSemaphoreInfos, i->signalSemaphoreInfoCount); x->i.pCommandBufferInfos = put(p, i->pCommandBufferInfos, i->commandBufferInfoCount); tell(); return last_error();
}
static std::atomic<u32> show_state; static std::atomic<int> show_result; struct Show { VkQueue q; VkSwapchainKHR c; VkSemaphore s; u32 i; };      // show_state: 0 none, 1 given to the recorder, 2 shown
static VkResult show(VkQueue q, const VkPresentInfoKHR* i) { return show_by ? show_by(real_vkQueuePresentKHR, q, i) : real_vkQueuePresentKHR(q, i); }
static std::atomic<VkQueue> apart;
static bool stranger() { return writer && GetCurrentThreadId() != writer; }      // it has waited until the card had done what it needs, so nothing has to be sent first
VkResult VKAPI_PTR present(VkQueue q, const VkPresentInfoKHR* i) { if (stranger()) { if (q == apart.load()) return show(q, i); std::lock_guard l(queue_mine); return show(q, i); } drain(); std::lock_guard l(queue_mine); if (VkResult e = last_error()) return e; return show(q, i); }
VkResult VKAPI_PTR device_idle(VkDevice d) { if (!stranger()) drain(); std::lock_guard l(queue_mine); return real_vkDeviceWaitIdle(d); }
VkResult VKAPI_PTR queue_idle(VkQueue q) { if (!stranger()) drain(); std::lock_guard l(queue_mine); return real_vkQueueWaitIdle(q); }
VkResult VKAPI_PTR wait_semaphores(VkDevice d, const VkSemaphoreWaitInfo* i, uint64_t t) { if (stranger()) return real_vkWaitSemaphores(d, i, t); tell(); for (;;) { if (VkResult e = last_error()) return e; const uint64_t some = std::min<uint64_t>(t, 100'000'000); VkResult r = real_vkWaitSemaphores(d, i, some); t -= some; if (r != VK_TIMEOUT || !t) return r; }      /* in pieces: a submission that failed is never done, and its own error says more than a wait of ten seconds */ }
PFN_vkVoidFunction VKAPI_PTR address(VkDevice d, const char* n) {     // functions of extensions that others look up themselves
    PFN_vkVoidFunction r = real_vkGetDeviceProcAddr(d, n); if (!r) return r; if (!strcmp(n, "vkCmdBeginConditionalRenderingEXT")) { real_vkCmdBeginConditionalRenderingEXT = (PFN_vkCmdBeginConditionalRenderingEXT)r; return (PFN_vkVoidFunction)begin_condition; }
    if (!strcmp(n, "vkCmdEndConditionalRenderingEXT")) { using P = Plain<N_END, PFN_vkCmdEndConditionalRenderingEXT>; P::real = (P::F)r; return (PFN_vkVoidFunction)P::call; } if (!strcmp(n, "vkCmdSetPolygonModeEXT")) { using P = Plain<N_POLYGON, PFN_vkCmdSetPolygonModeEXT>; P::real = (P::F)r; return (PFN_vkVoidFunction)P::call; } if (!strcmp(n, "vkCmdSetDepthClampEnableEXT")) { using P = Plain<N_CLAMP, PFN_vkCmdSetDepthClampEnableEXT>; P::real = (P::F)r; return (PFN_vkVoidFunction)P::call; } if (!strcmp(n, "vkCmdSetCheckpointNV")) { using P = Plain<N_MARK, PFN_vkCmdSetCheckpointNV>; P::real = (P::F)r; return (PFN_vkVoidFunction)P::call; }      // lost.h: a mark goes the same way as its command
    return r;
}
#define POINTING(X) X(vkCmdSetViewport, set_viewport) X(vkCmdSetScissor, set_scissor) X(vkCmdSetBlendConstants, set_blend) X(vkCmdBindDescriptorSets, bind_sets) X(vkCmdPushDescriptorSetKHR, push_set) X(vkCmdPushConstants, push_constants) X(vkCmdBeginRendering, begin_rendering) X(vkCmdPipelineBarrier2, barrier) X(vkCmdCopyBuffer, copy_buffer) X(vkCmdCopyImage, copy_image) X(vkCmdBlitImage, blit_image) \
    X(vkCmdCopyBufferToImage, copy_to_image) X(vkCmdCopyImageToBuffer, copy_from_image) X(vkCmdClearAttachments, clear_attachments) X(vkCmdClearColorImage, clear_image) X(vkCmdUpdateBuffer, update_buffer) X(vkBeginCommandBuffer, begin_buffer) X(vkEndCommandBuffer, end_buffer) X(vkResetCommandPool, reset_pool) X(vkQueueSubmit2, submit) X(vkQueuePresentKHR, present) X(vkDeviceWaitIdle, device_idle) X(vkQueueWaitIdle, queue_idle) X(vkWaitSemaphores, wait_semaphores) X(vkGetDeviceProcAddr, address)
// What nobody here uses: rather an end with a word than commands in a wrong order
#define UNUSED(X) X(vkCmdBindVertexBuffers) X(vkCmdClearDepthStencilImage) X(vkCmdResolveImage) X(vkCmdBeginDebugUtilsLabelEXT) X(vkCmdEndDebugUtilsLabelEXT) X(vkResetCommandBuffer) X(vkSignalSemaphore)
bool running;
}
void relay_apart(VkQueue q) { apart = q; }
bool relay_running() { return running; }
void relay_start(VkDevice) {
    const char* e = getenv("TMX_RELAY"); if (e ? !atoi(e) : true) return; if (const char* b = getenv("TMX_RELAY_BATCH")) batch = (u64)std::max(1, atoi(b)) << 10;
    ring = (u8*)_aligned_malloc(kSize, 4096); at = told = last_copy = 0; head = tail = 0; bell = 0; asleep = 0; ending = false; failed = 0; relay_stats = {}; writer = 0; halted = inside = false;
#define X(n) { using P = Plain<N_##n, PFN_##n>; P::real = n; if (n) n = P::call; }
    PLAIN(X)
#undef X
#define X(n, own) real_##n = n; if (n) n = own;
    POINTING(X)
#undef X
#define X(n) n = nullptr;
    UNUSED(X)
#undef X
    running = true; recorder = std::thread(work); log("graphics: a second thread records and sends the commands");
}
bool relay_present(VkQueue q, VkSwapchainKHR c, VkSemaphore s, u32 i) {
    static const bool on = [] { const char* e = getenv("TMX_RELAY_SHOW"); return e && atoi(e) == 1; }(); if (!on || !running || stranger()) return false; show_state = 1; u8* p;
    *start<Show>(0, [](u8* d) { Show& x = *(Show*)d; VkPresentInfoKHR a{ VK_STRUCTURE_TYPE_PRESENT_INFO_KHR }; a.waitSemaphoreCount = 1; a.pWaitSemaphores = &x.s; a.swapchainCount = 1; a.pSwapchains = &x.c; a.pImageIndices = &x.i; VkResult r = last_error(); if (!r) { std::lock_guard l(queue_mine); r = show(x.q, &a); } show_result = r; show_state = 2; WakeByAddressAll((void*)&show_state); }, p) = { q, c, s, i }; tell(); return true;
}
bool relay_presented(VkResult& r) {
    if (!show_state) return false; if (running) tell(); for (u32 i = 0; show_state == 1 && !halted; i++) if (i < 2000) _mm_pause(); else { u32 one = 1; WaitOnAddress((volatile void*)&show_state, &one, 4, 50); }
    const bool done = show_state == 2; show_state = 0; r = (VkResult)show_result.load(); return done;
}
void relay_do(void (*what)(void*), const void* data, unsigned bytes) {
    if (!running) { std::vector<unsigned char> copy((const unsigned char*)data, (const unsigned char*)data + bytes); what(copy.data()); return; } struct Do { void (*what)(void*); void* unused; }; u8* p; Do* d = start<Do>(bytes, [](u8* q) { Do& x = *(Do*)q; x.what(q + sizeof(Do)); }, p); d->what = what; memcpy((u8*)d + sizeof(Do), data, bytes);
}

void relay_copy(void* to, const void* from, size_t bytes) {
    if (!running) { memcpy(to, from, bytes); return; } struct One { void* to; const void* from; size_t bytes; u64 sum; }; static const bool check = getenv("TMX_COPIES_CHECK") != nullptr; auto sum = [](const void* p, size_t n) { u64 h = n; const u8* q = (const u8*)p; for (size_t i = 0; i + 8 <= n; i += 8) { u64 v; memcpy(&v, q + i, 8); h = _mm_crc32_u64(h, v) ^ h << 32; } return h; };
    if (check) { static const auto sum_ = sum; new (room(sizeof(One), [](u8* d) { const One& x = *(One*)d; memcpy(x.to, x.from, x.bytes); static u64 n, bad; n++; if (sum_(x.from, x.bytes) != x.sum && bad++ < 20) log("COPIES: %llu bytes at %p were written again before they were copied", (u64)x.bytes, x.from); if (n % 1000000 == 0) log("COPIES: %llu looked at, %llu written again too early", n, bad); })) One{ to, from, bytes, sum(from, bytes) }; }      // TMX_COPIES_CHECK=1 (tests): did the game write there between the draw and the copy?
    else new (room(sizeof(One), [](u8* d) { const One& x = *(One*)d; memcpy(x.to, x.from, x.bytes); })) One{ to, from, bytes, 0 }; last_copy = at; relay_stats.copies++; relay_stats.copied_bytes += bytes;
}
bool relay_copies() { return running && tail.load(std::memory_order_acquire) < last_copy; }
void relay_copied() { if (!relay_copies()) return; tell(); relay_stats.copy_waits++; for (u32 i = 0; tail.load(std::memory_order_acquire) < last_copy && !halted; i++) if (i < 4000) _mm_pause(); else std::this_thread::yield(); }
PFN_vkCmdBlitImage relay_blit() { return running ? real_vkCmdBlitImage : vkCmdBlitImage; }
void relay_halt() { if (!running) return; halted = true; for (int i = 0; i < 500 && inside; i++) Sleep(1); }
void relay_stop() {
    if (!running) return; drain(); ending = true; bell++; WakeByAddressSingle((void*)&bell); recorder.join(); running = false;
#define X(n) n = Plain<N_##n, PFN_##n>::real;
    PLAIN(X)
#undef X
#define X(n, own) n = real_##n;
    POINTING(X)
#undef X
    _aligned_free(ring); ring = nullptr;
}
}
