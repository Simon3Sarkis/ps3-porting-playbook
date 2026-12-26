// The photo mode on the graphics thread, see photo.h. The world stands still, so a picture larger than the screen needs neither tiles nor a larger one in the card's memory: the same picture is drawn again and again, each time shifted by a part of a pixel,
// and every one of them has exactly the points of the large picture that lie between those of the others. So glow, unsharpness and dark corners have no seams, and a picture of four times the size needs no more of the card than playing.
#include "photo.h"
#include "photo_eye.h"
#include "rt.h"
#if __has_include("post_game.h")
#include "passes.h"
#include "post_game.h"
#define TMX_OWN_EFFECTS 1                                              // the game has effects of its own on the card; else the scene ends in light_scene.inc
#endif
#include "upscale.h"
#if __has_include("hdr.h")
#include "hdr.h"
#define TMX_LIGHT 1
#endif
#include <algorithm>
#include <immintrin.h>
#include <mutex>
#ifdef _WIN32
#include <shlobj.h>
#include <wincodec.h>
#endif
#include <array>
#include <thread>
#pragma clang diagnostic ignored "-Wmissing-field-initializers"
namespace tmx::ui { std::wstring widen(std::string_view); std::string narrow(std::wstring_view); }
#ifdef TMX_OWN_EFFECTS
namespace tmx::rt::gpu { u32 effects_gave_up(u32 now); }               // post_game.cpp
#else
namespace tmx::rt::gpu { static u32 effects_gave_up(u32) { return 0; } }
#endif
namespace tmx::rt::photo {
static std::atomic<bool> stop_it; void card_cancel() { stop_it = true; }
using namespace gpu; static std::atomic<bool> showing; static std::mutex lock; static Wish wish; static News news; static Order order; static bool ordered; static std::atomic<float> middle; static std::atomic<u32> size_w{ 1280 }, size_h{ 720 };      // lock: wish, news, order, ordered
void card_wish(const Wish& w) { std::lock_guard l(lock); wish = w; } float card_distance() { return middle; }
#ifdef TMX_LIGHT
bool card_hdr() { return hdr::active; }
#else
bool card_hdr() { return false; }
#endif
 void card_order(const Order& o) { std::lock_guard l(lock); if (news.work == Work::TAKING || news.work == Work::SAVING || ordered) return; order = o; ordered = true; stop_it = false; news = { Work::TAKING, 0, "", news.number, "" }; } News card_news() { std::lock_guard l(lock); return news; }
extern const Hooks kHooks; void card_open(bool on) { showing = on; if (on) hooks = &kHooks; } void card_size(u32& w, u32& h) { w = size_w; h = size_h; }
static void tell(Work w, float part, const std::string& file = {}, const char* more = "") { std::lock_guard l(lock); news = { w, part, file, news.number + (w == Work::SAVED || w == Work::FAILED), more }; }
static const char kFull[] = "There is not enough memory for this picture. Try a smaller size.", kNoLight[] = "The HDR picture could not be saved.", kLess[] = "It is less sharp than usual: the graphics card could not do more.";
std::wstring folder() {                                               // the player's Pictures, or TMX_PHOTOS for tests
    std::wstring f; if (wchar_t t[600]; GetEnvironmentVariableW(L"TMX_PHOTOS", t, 600)) f = t; else { PWSTR p = nullptr; if (SHGetKnownFolderPath(FOLDERID_Pictures, 0, nullptr, &p) == S_OK) f = p; CoTaskMemFree(p); if (f.empty()) f = ui::widen(paths.user) + L"/photos"; } return f + L"\\" + ui::widen(game.name);
}
// ---- signs away
static std::atomic<bool> no_smoke; void card_smoke(bool on) { no_smoke = !on; } static bool flat; static u32 over[2];      // over: the picture that lies under the pen when the scene is complete; signs and menus go into the same one, before the game copies it to the screen
static void card_flat(const State& s) { flat = showing; over[0] = s(0x210); over[1] = s(0x20C); }
static bool card_skips(const State& s, bool clears) {
    if (no_smoke && !clears && s(0x304) && (s(0x208) & 0x1F) == 11 && (s(0x200) >> 16) == 640) return true;       // smoke, fire and sparks are laid into a picture of half the size with 16-bit floats, one over the other; it is still cleared, and then empty
    return flat && s(0x210) == over[0] && s(0x20C) == over[1];
}
// ---- how far away the middle of the picture is: one pixel of the scene's depth, read when the card is done with it
static struct { VkBuffer buffer; VkDeviceMemory memory; const u32* data; struct { u64 number; bool waits; u32 set; } at[4]; u32 next; VkFormat format; u64 device_; } probe; static float depth_of[2]{}; static bool depth_known[2]{};
static bool probe_there() {
    if (probe.buffer && probe.device_ == (u64)device.device) return true; probe = {}; VkBufferCreateInfo c{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO }; c.size = 64; c.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT; if (vkCreateBuffer(device.device, &c, nullptr, &probe.buffer)) return false; VkMemoryRequirements q; vkGetBufferMemoryRequirements(device.device, probe.buffer, &q); VkPhysicalDeviceMemoryProperties m; vkGetPhysicalDeviceMemoryProperties(device.physical, &m); VkMemoryAllocateInfo a{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO }; a.allocationSize = q.size; a.memoryTypeIndex = ~0u;
    for (u32 i = 0; i < m.memoryTypeCount && a.memoryTypeIndex == ~0u; i++) if (q.memoryTypeBits >> i & 1 && (m.memoryTypes[i].propertyFlags & (VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)) == (VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)) a.memoryTypeIndex = i;
    void* p = nullptr; if (a.memoryTypeIndex == ~0u || vkAllocateMemory(device.device, &a, nullptr, &probe.memory) || vkBindBufferMemory(device.device, probe.buffer, probe.memory, 0) || vkMapMemory(device.device, probe.memory, 0, VK_WHOLE_SIZE, 0, &p)) { vkDestroyBuffer(device.device, probe.buffer, nullptr); probe = {}; return false; } probe.data = (const u32*)p; probe.device_ = (u64)device.device; return true;
}
// ---- a picture is taken: SETTLE until the size without an upscaler is there, then look after look
struct Points { int width = 0, height = 0; std::vector<u32> px; Points() = default; Points(int w, int h) : width(w), height(h), px((size_t)w * h) {} u32* row(int y) { return px.data() + (size_t)y * width; } };
struct Light { u32 w = 0, h = 0, x0 = 0, y0 = 0, cw = 0, ch = 0, times = 1; float paper = 0, peak = 0; std::vector<float> sum; std::vector<u16> out; };      // the same picture with everything brighter than white, only with HDR on
static struct Taking { bool on = false; Order order; Looks looks; u32 settle = 0, next = 0, had = 0, w = 0, h = 0, x0 = 0, y0 = 0, cw = 0, ch = 0; std::vector<u16> sum; Points out; Light light; u32 lines = 0; float scale = 1, play = 1; Patience patience; bool again = false, less = false, light_too = false; u32 whole = 0; } take_; static u32 after;      /* play: how large the scene is in play, as a part of the whole; again: the second try, in that size; less: smaller than asked; after: so many pictures more until everything is as before */ static u32 set_look[2] = { ~0u, ~0u }, shown_look = ~0u; static bool looks_run; static u32 shake_look = ~0u;
static void card_next() {                                            // for the scene that is drawn next
    if (!looks_run) return; if (take_.next >= take_.looks.all()) { shake_look = ~0u; upscale::shake = { 0, 0 }; return; } const auto o = take_.looks.at(take_.next); shake_look = take_.next++; upscale::shake = { o.x, o.y };
}
static void card_scene(Image& depth, const VkRect2D& part, u32 set) {
    if (!showing) return; set &= 1; set_look[set] = shake_look; if (!probe_there()) return; for (auto& a : probe.at) if (a.waits && last_done() >= a.number) { a.waits = false; const u32 raw = probe.data[&a - probe.at]; float d; if (probe.format == VK_FORMAT_D24_UNORM_S8_UINT) d = (float)(raw & 0xFFFFFF) / 16777215.f; else memcpy(&d, &raw, 4); depth_of[a.set] = d; depth_known[a.set] = true; }
    const u32 n = probe.next++ & 3; if (probe.at[n].waits) return; to_layout(depth, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT); VkBufferImageCopy c{}; c.bufferOffset = n * 4; c.imageSubresource = { VK_IMAGE_ASPECT_DEPTH_BIT, 0, 0, 1 }; c.imageOffset = { part.offset.x + (s32)part.extent.width / 2, part.offset.y + (s32)part.extent.height / 2, 0 }; c.imageExtent = { 1, 1, 1 };
    vkCmdCopyImageToBuffer(commands(), depth.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, probe.buffer, 1, &c); VkMemoryBarrier2 b{ VK_STRUCTURE_TYPE_MEMORY_BARRIER_2 }; b.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT; b.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT; b.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT; b.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT; VkDependencyInfo d{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO }; d.memoryBarrierCount = 1; d.pMemoryBarriers = &b; vkCmdPipelineBarrier2(commands(), &d);
    probe.format = depth.format; probe.at[n] = { recording_number(), true, set };
}
static Lens card_lens(u32 set, float to_z, float add_z, float far_, float exposure) {
    if (!showing) return {}; far_ *= (float)(10 / 3. / game.metre);      /* this file and photo.cpp count in 30 cm */ shown_look = set_look[set & 1]; Wish w; { std::lock_guard l(lock); w = wish; } Lens o; o.edges = !take_.on; if (!w.on) return o; o.plain = true; static float kept; if (!take_.on) kept = 0; else o.exposure = kept = kept > 0 ? kept : exposure;      /* all looks of a picture need the same light */ if (depth_known[set & 1]) { const float z = 1 / (depth_of[set & 1] * to_z + add_z) * far_; middle = !(z > 0) || depth_of[set & 1] >= 0.999999f ? -1.f : z; }
    o.sharp = w.sharp; if (!w.own) return o; float focus = w.focus; if (w.point && middle != 0) focus = middle < 0 ? 3000.f : middle.load(); o.own = true; o.focus = std::max(focus, 0.5f) / std::max(far_, 1e-6f); o.circle = (float)circle_of(w.strength, focus, w.fov) * 704 / 1080; o.most = 30; if (looks_run && shown_look != ~0u) { const u32 all = take_.looks.smooth * take_.looks.smooth, i = shown_look % all; o.of = (float)all; o.look = (float)i; } return o;
}
static bool card_holds() { return take_.on; }
template <class T> struct Com { T* p = nullptr; ~Com() { if (p) p->Release(); } T** operator&() { return &p; } T* operator->() { return p; } operator T*() { return p; } };
static std::atomic<int> writing; static std::atomic<bool> hurry;      // hurry: the program ends and cannot wait any longer
// Row after row, so that a picture of 130 million points is not in memory a second time. Nothing but the points goes into the file: no name, no device, no program
#ifndef _WIN32
#include "../../linux/photo_file.inl"
#else
static bool write_png(const std::wstring& at, Points& p) {
    Com<IWICImagingFactory> f; Com<IWICStream> s; Com<IWICBitmapEncoder> e; Com<IWICBitmapFrameEncode> o; GUID format = GUID_WICPixelFormat24bppBGR; if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f))) || FAILED(f->CreateStream(&s)) || FAILED(s->InitializeFromFilename(at.c_str(), GENERIC_WRITE)) || FAILED(f->CreateEncoder(GUID_ContainerFormatPng, nullptr, &e))) return false;
    if (FAILED(e->Initialize(s, WICBitmapEncoderNoCache)) || FAILED(e->CreateNewFrame(&o, nullptr)) || FAILED(o->Initialize(nullptr)) || FAILED(o->SetSize((UINT)p.width, (UINT)p.height)) || FAILED(o->SetPixelFormat(&format)) || format != GUID_WICPixelFormat24bppBGR) return false; std::vector<u8> row((size_t)p.width * 3);
    for (int y = 0; y < p.height; y++) { const u32* q = p.row(y); u8* d = row.data(); for (int x = 0; x < p.width; x++, d += 3) d[0] = (u8)q[x], d[1] = (u8)(q[x] >> 8), d[2] = (u8)(q[x] >> 16); if (hurry || FAILED(o->WritePixels(1, (UINT)row.size(), (UINT)row.size(), row.data()))) return false; } return SUCCEEDED(o->Commit()) && SUCCEEDED(e->Commit());
}
#endif
// First under another name: what is called .png is always whole
static bool under_its_name(const std::wstring& part, const std::wstring& at) { return MoveFileExW(part.c_str(), at.c_str(), MOVEFILE_WRITE_THROUGH) != 0; }
static void wait_for_writes(int code) { const u32 most = code ? 3000 : 10000; if (writing) log("photo: a picture is still being written"); for (u32 i = 0; writing && i < most; i += 20) Sleep(20); hurry = true; for (u32 i = 0; writing && i < 1000; i += 20) Sleep(20); }
static int slip_turn = -1; static bool slip(const char* what) {        // tests: TMX_PHOTO_SLIP: a word for each picture: ok,png,hdr,memory,hdr_memory
    static const char* const e = getenv("TMX_PHOTO_SLIP"); const char* q = e; for (int i = 0; q && i < slip_turn; i++) { q = strchr(q, ','); if (q) q++; } return q && !strncmp(q, what, strlen(what)) && (!q[strlen(what)] || q[strlen(what)] == ',');
}
static void write(Points p, Light l, const char* more, bool light_too) {      // a thread of its own: packing a large picture takes seconds. light_too: the player waits for an HDR file as well
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL); (void)CoInitializeEx(nullptr, COINIT_MULTITHREADED); const std::wstring f = folder(); SHCreateDirectoryExW(nullptr, f.c_str(), nullptr); SYSTEMTIME t; GetLocalTime(&t); wchar_t n[80]; std::wstring at;
    for (int i = 0; i < 100; i++) { swprintf(n, 80, i ? L" %04u-%02u-%02u %02u.%02u.%02u (%d).png" : L" %04u-%02u-%02u %02u.%02u.%02u.png", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, i + 1); at = f + L"\\" + ui::widen(game.name) + n; if (GetFileAttributesW(at.c_str()) == INVALID_FILE_ATTRIBUTES) break; }
    slip_turn++; const std::wstring part = at + L".part"; bool ok = false; try { if (slip("memory")) throw std::bad_alloc(); ok = write_png(part, p) && !slip("png") && under_its_name(part, at); } catch (const std::bad_alloc&) { more = kFull; } if (!ok) DeleteFileW(part.c_str()); if (!ok && more == kLess) more = ""; const int wide = p.width, high = p.height; bool light = false; p = {}; (void)l;
#ifdef TMX_LIGHT
    try { if (slip("hdr_memory")) throw std::bad_alloc(); if (const u32 w = l.cw * l.times, h = l.ch * l.times, H = w == (u32)wide ? (u32)high : h; ok && !l.out.empty() && H != h) {      // the light of the scene has the console's 704 lines, the picture on the screen 720: stretched as there
        std::vector<u16> to((size_t)w * H * 4); for (u32 y = 0; y < H; y++) { const float at_ = std::clamp((y + .5f) * h / H - .5f, 0.f, (float)h - 1), k = at_ - std::floor(at_); const u16 *a = l.out.data() + (size_t)std::floor(at_) * w * 4, *b = std::min<const u16*>(a + (size_t)w * 4, l.out.data() + (size_t)(h - 1) * w * 4); u16* d = to.data() + (size_t)y * w * 4; const __m128 q = _mm_set1_ps(k);
            for (u32 x = 0; x < w; x++, a += 4, b += 4, d += 4) { const __m128 u = _mm_cvtph_ps(_mm_loadl_epi64((const __m128i*)a)), v = _mm_cvtph_ps(_mm_loadl_epi64((const __m128i*)b)); _mm_storel_epi64((__m128i*)d, _mm_cvtps_ph(_mm_add_ps(u, _mm_mul_ps(_mm_sub_ps(v, u), q)), 0)); } }
        l.out.swap(to); l.ch = H; l.cw = w; l.times = 1;
    }
    if (ok && !hurry && !l.out.empty()) { std::wstring second = at.substr(0, at.size() - 4) + L" HDR.png", half = second + L".part"; try { light = hdr::hdr_file(ui::narrow(half).c_str(), l.out.data(), l.cw * l.times, l.ch * l.times, l.paper, l.peak) && !slip("hdr") && under_its_name(half, second); } catch (const std::bad_alloc&) {} if (!light) DeleteFileW(half.c_str()); log(light ? "photo: and once more with all its light" : "photo: the HDR file cannot be written"); } } catch (const std::bad_alloc&) { log("photo: there is not enough memory for the HDR file"); }
#endif
    if (ok && light_too && !light) more = kNoLight;
    log(ok ? "photo: a picture of %d x %d is saved" : "photo: a picture of %d x %d cannot be written", wide, high); CoUninitialize(); tell(ok ? Work::SAVED : Work::FAILED, 1, ui::narrow(at), more);
}
static void end_taking() { Taking& t = take_; upscale::rest(false); picture_size(t.lines, t.scale); after = 8; upscale::shake = { 0, 0 }; mips = 0; looks_run = false; shake_look = set_look[0] = set_look[1] = shown_look = ~0u; t = {}; }
static void give_up(const char* why, const char* say) { log("photo: no picture: %s", why); end_taking(); tell(Work::FAILED, 0, {}, say); }
static void once_more() {                                              // from the beginning, in the size that is running in play: for that the card has room
    Taking& t = take_; log("photo: the card does not finish it in full size, once more with %.0f %%", t.play * 100); effects_gave_up(0); t.again = t.less = true; looks_run = false; t.settle = 1; t.next = t.had = 0; t.sum = {}; t.out = {}; t.light = {}; shake_look = set_look[0] = set_look[1] = shown_look = ~0u; upscale::shake = { 0, 0 }; picture_size(0, t.play);
}
static void cut(u32 w, u32 h, float shape, u32& x0, u32& y0, u32& cw, u32& ch) {      // the part of the picture that has the wanted shape, in its middle
    cw = w; ch = h; if (shape > 0) { if (shape < (float)w / h) cw = std::clamp((u32)std::lround(h * shape), 2u, w); else ch = std::clamp((u32)std::lround(w / shape), 2u, h); } x0 = (w - cw) / 2; y0 = (h - ch) / 2;
}
#ifdef TMX_LIGHT
static void add_light(Taking& t) {                                     // the same look as light: half floats, red first
    Light& l = t.light;
#ifdef TMX_OWN_EFFECTS
    const post::Image& i = post::light_picture();
#else
    struct { VkImage image = VK_NULL_HANDLE; u32 w = 0, h = 0; } i; scene_light(i.image, i.w, i.h);
#endif
    if (!t.order.hdr || !i.image) return; if (!t.had) { l = {}; l.w = i.w; l.h = i.h; l.times = t.order.times; l.paper = hdr::paper_white(); l.peak = hdr::peak(); cut(l.w, l.h, t.order.shape, l.x0, l.y0, l.cw, l.ch); l.sum.assign((size_t)l.cw * l.ch * 4, 0); l.out.assign((size_t)l.cw * l.ch * l.times * l.times * 4, 0); }
    if (l.out.empty() || i.w != l.w || i.h != l.h) { l = {}; return; } static std::vector<u8> px; image_pixels(i.image, i.w, i.h, 8, px); const auto o = t.looks.at(t.had); const float n = 1.f / (t.looks.smooth * t.looks.smooth); if (o.first) std::fill(l.sum.begin(), l.sum.end(), 0.f);
    for (u32 y = 0; y < l.ch; y++) { const u8* s = px.data() + ((size_t)(y + l.y0) * l.w + l.x0) * 8; float* d = l.sum.data() + (size_t)y * l.cw * 4; for (u32 x = 0; x < l.cw; x++, s += 8, d += 4) _mm_storeu_ps(d, _mm_add_ps(_mm_loadu_ps(d), _mm_cvtph_ps(_mm_loadl_epi64((const __m128i*)s))));
        if (o.last) { const float* q = l.sum.data() + (size_t)y * l.cw * 4; u16* to = l.out.data() + (((size_t)y * l.times + o.py) * l.cw * l.times + o.px) * 4; for (u32 x = 0; x < l.cw; x++, q += 4, to += l.times * 4) _mm_storel_epi64((__m128i*)to, _mm_cvtps_ph(_mm_mul_ps(_mm_loadu_ps(q), _mm_set1_ps(n)), 0)); } }
}
#endif
static void add(Taking& t, const std::vector<u8>& px) {                // one look, blue first
    const auto o = t.looks.at(t.had); const u32 n = t.looks.smooth * t.looks.smooth, k = t.order.times; if (o.first) std::fill(t.sum.begin(), t.sum.end(), (u16)0);
    for (int y = 0; y < (int)t.ch; y++) { const u8* s = px.data() + ((size_t)(y + (int)t.y0) * t.w + t.x0) * 4; u16* d = t.sum.data() + (size_t)y * t.cw * 3; for (u32 x = 0; x < t.cw; x++, s += 4, d += 3) { d[0] = (u16)(d[0] + s[0]); d[1] = (u16)(d[1] + s[1]); d[2] = (u16)(d[2] + s[2]); }
        if (o.last) { const u16* q = t.sum.data() + (size_t)y * t.cw * 3; u32* to = t.out.row(y * (int)k + (int)o.py) + o.px; for (u32 x = 0; x < t.cw; x++, q += 3, to += k) *to = 0xFF000000u | (q[2] + n / 2) / n << 16 | (q[1] + n / 2) / n << 8 | (q[0] + n / 2) / n; } }
}
static void card_flip(const Shown& s) {
    shown();
    flat = false; Taking& t = take_; if (after && !t.on) { size_rests = 0; effects_gave_up(0); if (!--after) size_rests = 250; }      // the size of play comes back at once, and with it the card's effects, should the large size have been too much for them
    if (!showing) { if (t.on) end_taking(), tell(Work::FAILED, 0); if (after) return; { std::lock_guard l(lock); if (ordered) ordered = false, news.work = Work::NONE; } hooks = nullptr; return; }      // shut: from the next picture on nobody is asked any more
    if (!t.on) { { u32 w, h; size_photo(w, h); size_w = w; size_h = h; } std::lock_guard l(lock); if (!ordered) return; ordered = false; t = {}; t.on = true; t.order = order; t.light_too = order.hdr; t.whole = size_h; u32 w, h, percent; size_now(w, h, percent); t.play = std::clamp((float)h / std::max(size_h.load(), 1u), .25f, 1.f); }
    if (t.settle && stop_it.exchange(false)) { give_up("the player has stopped it", "The picture was stopped."); return; }      // settle: not before the size of play is kept
    if (!looks_run) {                                                  // the size of the window, without an upscaler: some pictures until everything of that size is there and the exposure stands
        if (!t.settle) { picture_size_now(t.lines, t.scale); size_rests = 0; upscale::rest(true); picture_size(0, 1); t.looks = { std::clamp(t.order.times, 1u, 4u), t.order.times > 1 ? 2u : 4u }; mips = -std::log2((float)t.looks.times) - 0.5f; } if (++t.settle < 24) return; looks_run = true; t.next = t.had = 0; t.patience.came(seconds()); return; }
    static const bool watch = getenv("TMX_PHOTO_WATCH") != nullptr; static u32 told_ = 0; if (watch && told_++ < 40) log("photo: watch: look %d is shown, %u wanted, next %u, shake %d (%.3f %.3f)", (int)shown_look, t.had, t.next, (int)shake_look, upscale::shake.x, upscale::shake.y);
    if (shown_look == ~0u || shown_look != t.had) { switch (t.patience.missed(seconds())) { case Patience::AGAIN: t.next = t.had; break; case Patience::GIVE_UP: if (!t.again && t.play < .99f) once_more(); else give_up("the looks do not come", "The graphics card did not finish the picture. Nothing was saved."); break; default: break; } return; }
    t.patience.came(seconds()); std::vector<u8> px; u32 w, h; const char* wrong = nullptr; try {
    if (!screen_pixels(s, px, w, h)) wrong = "there is no picture"; else if (!t.had) {
        t.w = w; t.h = h; cut(w, h, t.order.shape, t.x0, t.y0, t.cw, t.ch);
        if (h < t.whole) t.less = true; t.sum.assign((size_t)t.cw * t.ch * 3, 0); t.out = Points((int)(t.cw * t.order.times), (int)(t.ch * t.order.times));
    } else if (w != t.w || h != t.h) wrong = "the size has changed";
    if (wrong) { give_up(wrong, ""); return; } add(t, px); } catch (const std::bad_alloc&) { give_up("there is not enough memory", kFull); return; }
#ifdef TMX_LIGHT
    try { add_light(t); } catch (const std::bad_alloc&) { t.order.hdr = false; t.light = {}; log("photo: there is not enough memory for the HDR file"); }
#endif
    if (++t.had < t.looks.all()) { tell(Work::TAKING, (float)t.had / t.looks.all()); return; }
    Points out = std::move(t.out); Light light = std::move(t.light); const char* more = t.less ? kLess : ""; const bool light_too = t.light_too; end_taking(); tell(Work::SAVING, 1); ends = wait_for_writes; writing++;
    try { std::thread([out = std::move(out), light = std::move(light), more, light_too]() mutable { try { write(std::move(out), std::move(light), more, light_too); } catch (const std::exception&) { tell(Work::FAILED, 1, {}, kFull); } writing--; }).detach(); } catch (const std::exception&) { writing--; log("photo: the picture cannot be written: no thread for it"); tell(Work::FAILED, 1, {}, kFull); }
}
extern const Hooks kHooks{ card_flat, card_skips, card_flip, card_scene, card_lens, card_next, card_holds };
}
