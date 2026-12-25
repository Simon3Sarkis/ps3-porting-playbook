// The picture effects of the game on the graphics card: puts passes.h into the game's own order. [picture] effects = gpu (TMX_EFFECTS) turns it on, at any time (post_set); whatever does not fit goes the old way (the SPU programs) and is said in the log.
//
// What the game does for picture N, after it has waited for the SPUs to be done with N-1 (label 420), every copy in two strips (1024 and 256 pixels of 1280; one strip for two players, whose picture is 1024 wide. But their finished picture comes back in one copy for each view, the lower one goes 256 pixels further right):
//   smoke -> main memory, direct light -> main memory, finished picture N-1 -> where the direct light was, ambient light -> main memory, depth -> main memory; then it wakes the thread that starts the SPU jobs of N
// Here instead: the four inputs are copied into pictures of our own at their real size, nothing goes to main memory. At the third copy the passes run for N-1, with the numbers the game has worked out for
// N-1 meanwhile (it writes them anew only after N's last copy), and the result goes where the finished picture would have gone. The jobs of N become empty (spu_natives) and the edge task is switched off with the
// game's own switch. Whether N is ours is decided at N's first copy, before any job of N starts, so a picture is never half one and half the other. It is not when the finished picture before was fetched in pieces other than these: then all of it goes the old way.
// Split screen: the copies hold all views, the SPU jobs work on one view each. Here all passes run once for each view, with its own numbers, and the finished views are put beside each other (WHOLE).
#include "places.h"
#include "post_game.h"
#pragma clang diagnostic ignored "-Wmissing-field-initializers"          // Vulkan's structures begin with their type, the rest is zero
#include "passes.h"
#include "upscale.h"
#include "photo_hooks.h"
#include "colour.h"
#include "hdr.h"
#include "rt.h"
#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <map>
#include <vector>
#if __has_include("effects_simd.h")
#include "effects_simd.h"
#define TMX_EMPTY_JOBS 1
#endif
namespace tmx::rt { void log(const char* format, ...); __declspec(selectany) void (*effects_words)() = nullptr; }      // the second one is in core.cpp too: the tests link this file without the program
namespace tmx::rt::gpu {
using post::Pic;
#define kObjects AT(0x00F5A498)
#define kEdgesOn AT(0x00F6B3A8)
           // the object with the addresses, the game's own switch for its edge task
enum Copy { SMOKE_OUT, SUN_OUT, BACK, COLOUR_OUT, DEPTH_OUT, COPIES };
struct Asked { std::atomic<u32> on, edges, motion_blur, distance_blur, glow, given_up; };                    // what the player wants now; seen from the next picture on
static Asked asked; std::atomic<float> post_time{ 1 };
struct Owned { VkImage image; VkDeviceMemory memory; VkImageView view, number; VkFormat format; u32 w, h; };
struct Set { Owned picture[4]; bool full; float time; u32 wide; upscale::Shake shake; };                // smoke, direct light, ambient light, depth with the object numbers; wide: the console's pixels in a row, 1280, or 1024 for two players
struct Learned { bool known; Space space; u32 offset, pitch, wide; }; // where the game keeps them
struct Sent { u32 turn; u64 number; float exposure[4]; u32 views; bool waiting; };
bool post_slips;                                                       // only for tests: Options::strict, with the slips of the SPU programs
static struct { u8* g; post::Options options; bool on, ready, ours, last, begun, result, any; u32 set, seen, fetched, had, pieces, pictures, missed, w, h, views; Set sets[2]; Learned from[4]; Sent sent[post::kTurns]; u32 turn; int edges_were; bool forget, large; upscale::Choice choice; float view_w; std::vector<const char*> told; std::map<std::string, double> spent; u32 timed; Pic shown; } st;
static std::atomic<bool> jobs_empty; static Room numbers_room; constexpr u32 kNumbers = (sizeof(post::Block) + 255) & ~255u;      // numbers_room: one Block for each view, handed out one after the other
static u32 word(u32 a) { u32 x; memcpy(&x, st.g + a, 4); return _byteswap_ulong(x); }
static double age() {                                                 // seconds since the start of the program, as in the log
    FILETIME born, x, now; GetProcessTimes(GetCurrentProcess(), &born, &x, &x, &x); GetSystemTimePreciseAsFileTime(&now); auto t = [](const FILETIME& f) { return (double)((u64)f.dwHighDateTime << 32 | f.dwLowDateTime); }; return (t(now) - t(born)) / 1e7;
}
// Every picture that the card does not do is counted with its reason (a text that lives for ever). Said: the first time, and again when it comes back after a second without it, at most 20 times; the sums come at the end.
// told = false: a way out that belongs to every start or pause, it is only counted
struct Refusal { const char* why; u32 pictures, said; double last; }; static Refusal refusals[16]; static std::atomic<u32> reasons;
static void refuse(const char* why, bool tell = true) {
    u32 i = 0, n = reasons; while (i < n && strcmp(refusals[i].why, why)) i++; if (i == n) { if (n == std::size(refusals)) return; refusals[i] = { why, 0, 0, -10 }; reasons = n + 1; } Refusal& r = refusals[i]; const double now = age(); r.pictures++;
    if (tell && now - r.last > 1 && r.said++ < 20) { if (r.pictures == 1) log("effects on the graphics card: not for this picture: %s", why); else log("effects on the graphics card: again not for this picture (%u so far): %s", r.pictures, why); } r.last = now;
}
static void sums() { for (u32 i = 0; i < reasons; i++) log("effects on the graphics card: %u times not (of %u pictures done), last at %.1f s: %s", refusals[i].pictures, st.pictures, refusals[i].last, refusals[i].why); }

#ifdef TMX_EMPTY_JOBS
static SpuNative* (*others)(const SpuProgram&); static bool nothing(Spu&, u8*) { return true; }
static SpuNative* lookup(const SpuProgram& p) {
    static const char* const names[] = { "11_job_E15E00", "13_job_E1EB00", "14_job_E21A80", "17_job_E2B800", "18_job_E2E600", "20_job_E33500", "22_job_E37E80", "23_job_E39E80", "24_job_E3C900", "32_job_E55800", "33_job_E57A80", "34_job_E5A680", "35_job_E5DC00" };
    if (jobs_empty.load(std::memory_order_acquire)) for (const char* n : names) if (!strcmp(n, p.name)) return nothing; return others ? others(p) : nullptr;
}
#endif
bool post_jobs_empty() { return jobs_empty; }
// The SPUs' side for the next picture: off while the card does the work. The game's switch gets back what it had
static void spu_side(bool off) {
    u8* s = st.g + kEdgesOn; if (off && st.edges_were < 0) { st.edges_were = *s; *s = 0; } if (!off && st.edges_were >= 0) { *s = (u8)st.edges_were; st.edges_were = -1; } jobs_empty.store(off, std::memory_order_release);
}

static void drop(Owned& o) { VkDevice d = device.device; if (o.number) vkDestroyImageView(d, o.number, nullptr); if (o.view) vkDestroyImageView(d, o.view, nullptr); if (o.image) vkDestroyImage(d, o.image, nullptr); if (o.memory) vkFreeMemory(d, o.memory, nullptr); o = {}; }
static bool make(Owned& o, VkFormat format, bool deep, u32 w, u32 h) {
    if (o.image && o.format == format && o.w == w && o.h == h) return true; if (o.image) wait_done(submit()); drop(o); o.format = format; o.w = w; o.h = h; VkImageCreateInfo c{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO }; c.imageType = VK_IMAGE_TYPE_2D; c.format = format; c.extent = { w, h, 1 }; c.mipLevels = c.arrayLayers = 1; c.samples = VK_SAMPLE_COUNT_1_BIT; c.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    VkMemoryRequirements q; VkPhysicalDeviceMemoryProperties m; vkGetPhysicalDeviceMemoryProperties(device.physical, &m); if (vkCreateImage(device.device, &c, nullptr, &o.image)) { o = {}; return false; } vkGetImageMemoryRequirements(device.device, o.image, &q); VkMemoryAllocateInfo a{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO }; a.allocationSize = q.size; a.memoryTypeIndex = ~0u;
    for (u32 i = 0; i < m.memoryTypeCount && a.memoryTypeIndex == ~0u; i++) if (q.memoryTypeBits >> i & 1 && m.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT) a.memoryTypeIndex = i;
    if (a.memoryTypeIndex == ~0u || vkAllocateMemory(device.device, &a, nullptr, &o.memory) || vkBindImageMemory(device.device, o.image, o.memory, 0)) { size_squeeze(); drop(o); return false; }
    VkImageViewCreateInfo v{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO }; v.image = o.image; v.viewType = VK_IMAGE_VIEW_TYPE_2D; v.format = format; v.subresourceRange = { (VkImageAspectFlags)(deep ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT), 0, 1, 0, 1 }; if (vkCreateImageView(device.device, &v, nullptr, &o.view)) { drop(o); return false; }
    if (deep) { v.subresourceRange.aspectMask = VK_IMAGE_ASPECT_STENCIL_BIT; if (vkCreateImageView(device.device, &v, nullptr, &o.number)) { drop(o); return false; } } return true;
}
static void turn(VkImage i, VkImageAspectFlags aspects, VkImageLayout from, VkImageLayout to) { VkImageMemoryBarrier2 b{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2 }; b.srcStageMask = b.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT; b.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT; b.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT; b.oldLayout = from; b.newLayout = to; b.image = i; b.subresourceRange = { aspects, 0, 1, 0, 1 }; VkDependencyInfo d{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO }; d.imageMemoryBarrierCount = 1; d.pImageMemoryBarriers = &b; vkCmdPipelineBarrier2(commands(), &d); }
static u32 slot(Copy c) { return c == SMOKE_OUT ? 0 : c == SUN_OUT ? 1 : c == COLOUR_OUT ? 2 : 3; }
static bool find(Copy c, ImagePart& p) { const Learned& l = st.from[slot(c)]; const bool smoke = c == SMOKE_OUT; return l.known && image_at(l.space, l.offset, l.pitch, smoke ? l.wide / 2 : l.wide, smoke ? 352 : 704, smoke ? 8 : 4, c == DEPTH_OUT, false, p) && (!smoke || p.image->format == VK_FORMAT_R16G16B16A16_SFLOAT) && (c != DEPTH_OUT || (p.image->aspects & VK_IMAGE_ASPECT_STENCIL_BIT)); }
static bool take(Copy c) {                                            // the game's picture into ours, at its real size
    ImagePart p; if (!find(c, p)) return false; const bool deep = c == DEPTH_OUT; const VkImageAspectFlags a = deep ? VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT : VK_IMAGE_ASPECT_COLOR_BIT; Owned& o = st.sets[st.set].picture[slot(c)]; if (!make(o, p.image->format, deep, p.part.extent.width, p.part.extent.height)) return false;
    to_layout(*p.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT); turn(o.image, a, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    if (deep) if (auto* e = photo::hooks.load()) { e->scene(*p.image, p.part, st.set); to_layout(*p.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT); }
    VkImageCopy q{}; q.srcSubresource = q.dstSubresource = { a, 0, 0, 1 }; q.srcOffset = { p.part.offset.x, p.part.offset.y, 0 }; q.extent = { o.w, o.h, 1 }; vkCmdCopyImage(commands(), p.image->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, o.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &q); turn(o.image, a, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL); return true;
}
static void brightness_back() {                                       // what the card has measured, two pictures ago at the earliest: the thread that reads it sleeps until this picture's last copy
    for (Sent& s : st.sent) if (s.waiting && last_done() >= s.number) {
        s.waiting = false; const u32 at = word(AT(0x00F5A620)), views = at >= 0x10000 && at < 0x10000000 ? word(at + 4) : 1; if (views == s.views) { const auto* p = photo::hooks.load(); post::brightness_to_game(st.g, s.turn, s.exposure, s.views, !(p && p->holds())); }      /* else they are of another way of cutting: the game keeps what it has */ if (getenv("TMX_STATS")) { for (auto& t : post::times(s.turn)) st.spent[t.name] += t.ms; if (++st.timed == 300) { std::string l; double all = 0; char x[80]; for (auto& [n, ms] : st.spent) { snprintf(x, sizeof x, ", %s %.3f", n.c_str(), ms / 300); l += x; all += ms / 300; } log("effects on the graphics card: %.3f ms a picture%s", all, l.c_str()); st.spent.clear(); st.timed = 0; } }
    }
}
// The camera of the game sees the whole picture, whatever its shape; the passes count from the 16:9 in its middle. So: the corners of that part, and places of the last picture in its measure.
// And a picture that stands for less than 1/30 s: what moves passes the threshold and the limit of the blur at the same speed as on the console, and leaves a trail as long as the way of that time
static void fit_shape(post::Block& b, float time) {
    if (const float w = b.size.w; std::abs(w - 1) > 0.002f) { auto part = [&](post::vec4& to, const post::vec4& a, const post::vec4& d, float k) { to = { a.x + d.x * k, a.y + d.y * k, a.z + d.z * k, a.w }; }; const post::vec4 a = b.corner00, d{ b.corner10.x - a.x, b.corner10.y - a.y, b.corner10.z - a.z, 0 }; const float k = (w - 1) / (2 * w);
        part(b.corner00, a, d, k); part(b.corner01, b.corner01, d, k); part(b.corner10, b.corner00, d, 1 / w); for (post::vec4& m : b.matrices) m.x *= w; }
    if (time < 1) b.speed.y *= time, b.speed.z *= time;
}
// ---- the upscaler's part of a picture
static float length3(const post::vec4& a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }
// Another place of the camera from one picture to the next, not a movement: most of what is to be seen now was not in the last picture. Looked at on 49 points of the view, near and far
static bool jumped(const post::Block& b) {
    const float w = std::abs(b.size.w - 1) > 0.002f ? b.size.w : 1; int inside[2]{}; const float away[2] = { 60, 600 };
    for (int k = 0; k < 2; k++) for (int i = 0; i < 49; i++) { const float u = (((float)(i % 7) + .5f) / 7 - .5f) * w + .5f, v = ((float)(i / 7) + .5f) / 7; auto at = [&](float c, float a, float x, float y) { return c + away[k] * (a + u * (x - a) + v * (y - a)); }; const float x = at(b.camera.x, b.corner00.x, b.corner10.x, b.corner01.x), y = at(b.camera.y, b.corner00.y, b.corner10.y, b.corner01.y), z = at(b.camera.z, b.corner00.z, b.corner10.z, b.corner01.z);
        const post::vec4* m = b.matrices; const float qx = x * m[0].x + y * m[1].x + z * m[2].x + m[3].x, qy = x * m[0].y + y * m[1].y + z * m[2].y + m[3].y, qw = x * m[0].w + y * m[1].w + z * m[2].w + m[3].w; inside[k] += qw > 0 && std::abs(qx) < qw * w && std::abs(qy) < qw; }
    return inside[0] < 10 || inside[1] < 17;
}
static bool work_large(post::Frame& f) {
    auto of = [](Pic p) { const post::Image& i = post::picture(p); return upscale::Picture{ i.image, i.view, i.format, i.w, i.h }; }; const post::Block& b = f.block; upscale::Work w{}; w.cb = f.cb; w.view = f.view; w.colour = of(Pic::UP_COLOUR); w.depth = of(Pic::UP_DEPTH); w.moves = of(Pic::UP_MOVES); w.mask = of(Pic::UP_MASK); w.out = of(Pic::UP); w.shake = { f.up->x, f.up->y };
    const Set& s = st.sets[st.set ^ 1]; w.ms = std::max(s.time, 0.05f) * 1000 / 30; w.near_ = 1 / b.depth_to_z.y; w.far_ = 1 / (b.depth_to_z.x + b.depth_to_z.y); if (!(w.far_ > w.near_ && w.far_ < 1e6f)) w.far_ = 1e6f; const post::vec4 up{ b.corner01.x - b.corner00.x, b.corner01.y - b.corner00.y, b.corner01.z - b.corner00.z, 0 }; const post::vec4 mid{ (b.corner10.x + b.corner01.x) / 2, (b.corner10.y + b.corner01.y) / 2, (b.corner10.z + b.corner01.z) / 2, 0 }; if (const float d = length3(mid); d > 1) { w.near_ *= d; w.far_ *= d; w.angle = 2 * std::atan(length3(up) / 2 / d); } else w.angle = 1;      // the corners lie on the far plane and depth_to_z counts in parts of it: d is how far away that is
    w.exposure = b.tone.x; w.forget = st.forget || (!post::still && jumped(b)); w.choice = st.choice; return upscale::work(w);
}
float post_view_width() { return st.view_w > 0 ? st.view_w : 1280; }
// The colours of the scene and the light above white: numbers for post_look.comp. While all of it is as the console has it (and the window gets no HDR), the old shader runs
static void look_into(post::Block& b, bool light) {
    const colour::Numbers n = colour::numbers(); memcpy(&b.look[0], n.v, sizeof n.v); b.look[4] = { colour::white_of(n), colour::black(), n.photo ? 1.0f : 0.0f, 0 }; const hdr::Shine s = hdr::shine_of(hdr::wish.look); b.look[5] = light ? post::vec4{ s.more, s.colour, s.from, s.fire } : post::vec4{};
}
u32 effects_gave_up(u32 now) { return asked.given_up.exchange(now); }       // photo_card.cpp: what was given up only because a picture for the photo mode was too large is taken back
// Tests: TMX_PHOTO_REFUSE=from,count,above;.. (one group for each picture that is taken): so many times from that one on there is no look, but only while the scene has more lines than "above"
static bool photo_slip(u32 lines) {
    static const char* e = getenv("TMX_PHOTO_REFUSE"); if (!e) return false; static u32 from, count, above, n; const auto* p = photo::hooks.load(); if (!p || !p->holds || !p->holds()) { if (n) { n = 0; e = strchr(e, ';'); if (e) e++; } return false; }
    if (!n++) { from = count = above = 0; sscanf(e, "%u,%u,%u", &from, &count, &above); } return n >= from && n < from + count && lines > above;
}
static bool run() {                                                   // all passes for the picture before
    Set& s = st.sets[st.set ^ 1]; const Owned &smoke = s.picture[0], &sun = s.picture[1], &colour = s.picture[2], &depth = s.picture[3]; u32 &w = st.w, &h = st.h; const char* why = nullptr; if (colour.w != sun.w || colour.h != sun.h || depth.w != colour.w || depth.h != colour.h) { refuse("its pictures have different sizes"); return false; } if (photo_slip(colour.h)) { refuse("a test wants it"); return false; }
    post::Frame f{}; st.options.edges = asked.edges; st.options.motion_blur = asked.motion_blur; st.options.distance_blur = asked.distance_blur; st.options.glow = asked.glow; st.options.strict = post_slips; f.options = st.options; const bool light = hdr::active; f.options.light = light; post::Cut cut; if (!post::read_cut(st.g, cut, &why)) { refuse(why); return false; } if (cut.w != s.wide) { refuse("its number of views has just changed"); return false; } const post::Rect one = post::part_of(cut, 0, colour.w, colour.h);
    static post::Block numbers[4], large[4]; static post::Up up[4]; const upscale::Choice pick = upscale::now(); const bool wants = pick.maker != upscale::OFF; u32 W = colour.w, H = colour.h; if (wants) whole_part(cut.w, cut.h, W, H); const post::Rect big = post::part_of(cut, 0, W, H); st.view_w = (float)cut.view[0].w;
    for (u32 i = 0; wants && i < cut.views; i++) { if (!post::read_block(st.g, W, H, large[i], &why, i)) { refuse(why); return false; } fit_shape(large[i], s.time); if (large[i].size.z == 1) large[i].size.z = std::nextafter(1.f, 2.f); }      // not the console's rounding
    for (u32 i = 0; i < cut.views; i++) { if (!post::read_block(st.g, colour.w, colour.h, numbers[i], &why, i)) { refuse(why); return false; } fit_shape(numbers[i], s.time); if (wants && numbers[i].size.z == 1) numbers[i].size.z = std::nextafter(1.f, 2.f); }
    { photo::Lens l; if (const photo::Hooks* const eye = photo::hooks.load(); eye && cut.views == 1) { const post::Block& b = numbers[0]; const post::vec4 mid{ (b.corner10.x + b.corner01.x) / 2, (b.corner10.y + b.corner01.y) / 2, (b.corner10.z + b.corner01.z) / 2, 0 }; l = eye->lens(st.set ^ 1, b.depth_to_z.x, b.depth_to_z.y, length3(mid), b.tone.x); if (l.exposure > 0) numbers[0].tone.x = large[0].tone.x = l.exposure; }      // the photo mode
      if (l.plain) f.options.motion_blur = false; if (!l.edges) f.options.edges = 0; if (l.sharp) f.options.distance_blur = false; if (l.own) { f.options.distance_blur = true; f.options.lens_focus = l.focus; f.options.lens_circle = l.circle; f.options.lens_most = l.most; f.options.lens_of = l.of; f.options.lens_look = l.look; } static bool plain; const bool now = l.own; if (now != plain) { plain = now; post::one_by_one = now || getenv("TMX_EFFECTS_PLAIN"); w = 0; } }
    if (w != colour.w || h != colour.h || st.views != cut.views || st.large != wants || post::light_wanted != light || !(st.choice == pick) || (wants && post::picture(Pic::UP).image && (post::picture(Pic::UP).w != big.w || post::picture(Pic::UP).h != big.h))) { wait_done(submit()); upscale::drop(); st.forget = true; w = h = 0; post::light_wanted = light; if (!post::resize(big.w, big.h, cut.view[0].h, cut.views > 1 ? W : 0, cut.views > 1 ? H : 0, wants ? one.w : 0, wants ? one.h : 0)) { if (size_squeeze()) { refuse("the card has not enough memory for pictures of this size: smaller ones are next"); return false; } refuse("the card has not enough memory for pictures of this size, so the SPU programs do them from now on"); asked.given_up = 1; return false; } w = colour.w; h = colour.h; st.views = cut.views; st.large = wants; st.choice = pick; if (cut.views > 1) log("effects on the graphics card: %ux%u, %u views of %ux%u", w, h, cut.views, one.w, one.h); else log("effects on the graphics card: %ux%u", w, h); }
    Sent& next = st.sent[st.turn % post::kTurns]; if (next.waiting) { wait_done(next.number); brightness_back(); } numbers_room = room(kNumbers * cut.views * (wants ? 2 : 1), 256); f.cb = commands();      /* in this order: asking for room can send the commands */ f.in[post::COLOUR] = { colour.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL }; f.in[post::SUN] = { sun.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL }; f.in[post::DEPTH] = { depth.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL }; f.in[post::NUMBERS] = { depth.number, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL }; f.in[post::SMOKE] = { smoke.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    f.views = cut.views; for (u32 i = 0; i < cut.views; i++) { f.view = i; look_into(numbers[i], light); f.block = numbers[i]; next.exposure[i] = f.block.tone.x; f.up = nullptr; if (wants) { up[i] = post::Up{}; look_into(large[i], light); up[i].block = large[i]; up[i].x = s.shake.x; up[i].y = s.shake.y; up[i].work = work_large; f.up = &up[i]; f.options.edges = 0; } post::light_shown = Pic::PICS; post::begin(f); st.shown = post::all(f); post::place(f, st.shown); post::end(f); } if (cut.views > 1) st.shown = Pic::WHOLE; st.forget = false;
    if (wants && upscale::now().maker == upscale::OFF) { st.large = false; w = h = 0; }      // it has failed: this picture is made without it, the next ones as if it had never been
    next.turn = f.turn; next.number = recording_number(); next.views = cut.views; next.waiting = true; st.turn++; st.pictures++; return true;
}
static u32 wide_of(u32 pitch) { return pitch == 4096 ? 1024 : 1280; }     // the pictures in main memory have no gaps: 4 bytes a pixel, smoke 8 at half the width
// The pieces in which the game fetches the finished picture. Only these two ways are known: two strips of 704 lines, or, from the picture that is 1024 wide, the upper and the lower view
enum Piece : u32 { STRIP_1024 = 1, STRIP_256 = 2, UPPER = 4, LOWER = 8, STRANGE = 16, STRIPS = STRIP_1024 | STRIP_256, HALVES = UPPER | LOWER };
static Piece piece_of(const Blit& b, u32 from) {                      // from: bytes behind the picture's beginning
    if (b.x || b.y || b.out_x || b.out_y) return STRANGE; const u32 w = (u32)b.out_w, h = (u32)b.out_h; if (b.from_pitch == 5120 && h == 704) return !from && w == 1024 ? STRIP_1024 : from == 4096 && w == 256 ? STRIP_256 : STRANGE; if (b.from_pitch == 4096 && h == 352 && w == 1024) return !from ? UPPER : from == 352 * 4096 ? LOWER : STRANGE; return STRANGE;
}
static bool put_back(const Blit& b, u32 line) {                       // the finished picture to where the game wants it; for two players one view of it, which begins at this line
    const u32 wide = wide_of(b.from_pitch), lines = wide == 1024 ? 352 : 704; ImagePart p; if (!post::picture(st.shown).image || !image_at(b.to_space, b.to_offset, b.to_pitch, wide, lines, 4, false, true, p)) return false;
    const post::Image& r = post::picture(st.shown); s32 y0 = (s32)(r.h * line / 704), y1 = (s32)(r.h * (line + lines) / 704); const s32 rows = (s32)p.part.extent.height; if (r.w == p.part.extent.width && lines < 704 && std::abs(y1 - y0 - rows) == 1) { if (line) y0 = y1 - rows; else y1 = y0 + rows; }      /* an odd height: both views have the row in the middle */
    const bool same = r.w == p.part.extent.width && y1 - y0 == rows;      /* not so once after the size has changed */
    const post::Image shine = hdr::active ? post::light_picture() : post::Image{}; u32 to[4][8]{}, parts = 0;      // the light picture goes the same way (hdr.h)
    if (!same && r.w <= p.part.extent.width && y1 - y0 <= rows) {      // below 100 % internal resolution: brought up to the size of the signs, each view for itself
        const bool four = st.views == 4; for (u32 i = 0; i < (four ? 4u : 1u); i++) { const u32 l = i & 1, t = i >> 1, W = p.part.extent.width, H = p.part.extent.height; const u32 from[4] = { four ? r.w * l / 2 : 0, four ? r.h * t / 2 : (u32)y0, four ? (r.w * (l + 1) + 1) / 2 : r.w, four ? (r.h * (t + 1) + 1) / 2 : (u32)y1 };
            enlarge(r.view, r.w, r.h, from, *p.image, four ? VkRect2D{ { p.part.offset.x + (s32)(W * l / 2), p.part.offset.y + (s32)(H * t / 2) }, { (W * (l + 1) + 1) / 2 - W * l / 2, (H * (t + 1) + 1) / 2 - H * t / 2 } } : p.part); u32 (&q)[8] = to[parts++]; for (u32 k = 0; k < 4; k++) q[k] = from[k]; q[4] = four ? W * l / 2 : 0; q[5] = four ? H * t / 2 : 0; q[6] = four ? (W * (l + 1) + 1) / 2 - W * l / 2 : W; q[7] = four ? (H * (t + 1) + 1) / 2 - H * t / 2 : H; }
        image_filled(p); if (hdr::active) hdr_scene_here(p, shine.view, shine.image, shine.w, shine.h, to, parts); return true;
    }
    to_layout(*p.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT); VkImageBlit c{}; c.srcSubresource = c.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }; c.srcOffsets[0] = { 0, y0, 0 }; c.srcOffsets[1] = { (s32)r.w, y1, 1 };
    c.dstOffsets[0] = { p.part.offset.x, p.part.offset.y, 0 }; c.dstOffsets[1] = { p.part.offset.x + (s32)p.part.extent.width, p.part.offset.y + (s32)p.part.extent.height, 1 }; vkCmdBlitImage(commands(), r.image, VK_IMAGE_LAYOUT_GENERAL, p.image->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c, same ? VK_FILTER_NEAREST : VK_FILTER_LINEAR); image_filled(p); if (hdr::active) { const u32 all[1][8] = { { 0, (u32)y0, r.w, (u32)y1, 0, 0, p.part.extent.width, p.part.extent.height } }; hdr_scene_here(p, shine.view, shine.image, shine.w, shine.h, all, 1); } return true;
}
// The finished picture comes back from main memory, whoever made it: behind this copy only signs are drawn (surfaces.cpp: scene_over)
static bool comes_back(const Blit& b) { if (!st.g || b.from_space != MAIN || b.to_space != LOCAL) return false; const u32 r = word(kObjects); if (r < 0x10000 || r >= 0x10000000) return false; const u32 at = word(r + 0x28) - 0x40000000; return b.from_offset >= at && b.from_offset - at < 704 * b.from_pitch; }
static void begin_card();
bool post_copy(const Blit& b) {
    upscale::effects = asked.on && !asked.given_up; if (comes_back(b)) scene_over(asked.on && !asked.given_up);
    if (!st.on) { if (!asked.on || asked.given_up || !st.g || !device.device) return false; render_end(); begin_card(); } if (!st.ready || b.dx != 1 || b.dy != 1) return false; u32 r = word(kObjects); if (r < 0x10000 || r >= 0x10000000) return false; int c = -1; bool more = false; Piece piece = STRANGE; static const u32 field[COPIES] = { 0x40, 0x30, 0x28, 0x28, 0x38 };        // where the object keeps the address in main memory
    for (int k = 0; k < COPIES && c < 0; k++) { if ((k == BACK) != (b.from_space == MAIN) || (b.from_space == MAIN) == (b.to_space == MAIN)) continue; u32 at = word(r + field[k]) - 0x40000000, o = k == BACK ? b.from_offset : b.to_offset, pitch = k == BACK ? b.from_pitch : b.to_pitch; if (k == BACK) { if (o >= at && o - at < 704 * pitch) { c = k; st.fetched |= piece = piece_of(b, o - at); st.pieces++; } } else if (o >= at && o - at < pitch) { c = k; more = o != at || b.out_x > 0; } }
    if (c < 0) return false; if (more) return c == DEPTH_OUT ? st.last : st.ours;                    // the second strip follows the first one
    if (c == BACK && piece != STRIP_1024 && piece != UPPER) {         // the second piece: the first one has brought the whole picture, or with two players only the upper view
        if (!st.any || !st.result || piece == STRANGE) return false; if (piece == STRIP_256 || put_back(b, 352)) return true; refuse("the lower view could not be put back, so the SPU programs do them from now on"); asked.given_up = 1; return false;
    }
    if (c != BACK) { Learned& l = st.from[slot((Copy)c)]; if (c != SMOKE_OUT && st.ours && (l.offset != b.from_offset || l.pitch != b.from_pitch || l.space != b.from_space)) refuse("its pictures have moved"); l = { true, b.from_space, b.from_offset, b.from_pitch, wide_of(b.to_pitch) }; }
    if (c == SMOKE_OUT) {                                             // a new picture begins: is it ours?
        st.seen = 0; st.begun = true; brightness_back(); render_end(); static post::Block numbers; const char* why = nullptr; const bool wish = asked.on && !asked.given_up, fit = wish && post::read_block(st.g, wide_of(b.to_pitch), 704, numbers, &why); ImagePart i; bool all = true;      /* the numbers there now are those of the picture before: at the start and between levels there are none, or for another number of views */ for (int k : { SMOKE_OUT, SUN_OUT, COLOUR_OUT, DEPTH_OUT }) all &= wish && find((Copy)k, i); if (!wish) ; else if (!fit) refuse(why); else if (!all && (st.pictures || ++st.missed == 60)) refuse("its pictures are not on the card");
        const bool two = wide_of(b.to_pitch) == 1024, known = st.fetched == (two ? HALVES : STRIPS); if (st.fetched != st.had && getenv("TMX_STATS")) log("effects on the graphics card: the game fetches the finished picture in %u pieces, kinds %X", st.pieces, st.fetched);
        if (fit && all && !known && st.fetched && st.fetched != (two ? STRIPS : HALVES)) refuse("the finished picture is fetched in pieces that are not known"); else if (fit && all && !known) refuse("the finished picture before it was not fetched", false); st.had = st.fetched; st.fetched = st.pieces = 0;
        st.ours = fit && all && known; st.set ^= 1; st.sets[st.set].full = false;
    }
    if (c == BACK) {
        const bool fresh = st.begun; bool ok = false; st.begun = false; render_end(); st.result = false;
        if (fresh && st.sets[st.set ^ 1].full) { ok = run(); st.forget |= !ok; if (!ok && post::picture(st.shown).image && st.any) ok = true; st.sets[st.set ^ 1].full = false; } else if (!fresh) ok = st.any; else st.forget = true, refuse("the pictures it is made of are not there", false);       // no new inputs since the last one (a menu over a still picture): the same picture again
        if (ok && !put_back(b, 0)) { refuse("its place is not on the card"); ok = false; } st.any = st.result = ok; st.seen |= 1u << BACK; return ok;
    }
    if (!st.ours) { if (c == DEPTH_OUT) { spu_side(false); st.last = false; upscale::shake_next(false, 0, 0); } return false; } render_end();
    if (!take((Copy)c)) { refuse("a picture could not be copied"); st.ours = false; return false; } st.seen |= 1u << c;
    if (c == DEPTH_OUT) { bool full = (st.seen & 0b11011) == 0b11011; st.sets[st.set].full = full; st.sets[st.set].time = post_time; st.sets[st.set].shake = upscale::shake; { u32 W, H; const Owned& c = st.sets[st.set].picture[2]; whole_part(st.from[slot(DEPTH_OUT)].wide, 704, W, H); const upscale::Choice pick = upscale::now(); upscale::shake_next(full && pick.maker != upscale::OFF && upscale::fits(pick, c.w, c.h, W, H), c.w, W); if (auto* e = photo::hooks.load()) e->next(); }      /* the next scene is shifted only when this one was the card's: else nobody would take the shift out again */ st.sets[st.set].wide = st.from[slot(DEPTH_OUT)].wide; spu_side(full); if (!full) refuse("some of its copies did not come"); st.last = full; st.ours = false; st.seen = 0; } return true;
}
static u32 number(const char* name, u32 usual, u32 most) { const char* e = getenv(name); return e && *e ? std::min<u32>((u32)atoi(e), most) : usual; }
void post_start(u8* g) {
    st = {}; st.g = g; reasons = 0; effects_words = sums; st.edges_were = -1; st.shown = post::FINAL; const char* e = getenv("TMX_EFFECTS"); asked.on = number("TMX_GPU_POST", e && !_stricmp(e, "gpu"), 1); asked.given_up = 0; asked.edges = number("TMX_EDGES", 1, 2); asked.motion_blur = number("TMX_MOTION_BLUR", 1, 1); asked.distance_blur = number("TMX_DISTANCE_BLUR", 1, 1); asked.glow = number("TMX_GLOW", 1, 1);
    upscale::effects = asked.on != 0; for (auto [n, e_] : { std::pair{ "upscaling", "TMX_UPSCALING" }, { "upscaling_quality", "TMX_UPSCALING_QUALITY" }, { "dlss_preset", "TMX_DLSS_PRESET" } }) if (const char* v = getenv(e_); v && *v && !upscale::set(n, v)) log("%s: there is no \"%s\"", n, v);
    if (asked.on && device.device) begin_card();
}
bool post_set(const std::string& name, const std::string& v) {
    if (name.starts_with("hdr")) return hdr::set(name, v); if (name.starts_with("colour_")) return colour::set(name.substr(7), v);
    if (name == "upscaling" || name == "upscaling_quality" || name == "dlss_preset") return upscale::set(name, v); if (name == "effects" && (v == "gpu" || v == "cpu")) upscale::effects = v == "gpu";
    std::atomic<u32>* a = name == "effects" ? &asked.on : name == "edges" ? &asked.edges : name == "motion_blur" ? &asked.motion_blur : name == "distance_blur" ? &asked.distance_blur : name == "glow" ? &asked.glow : nullptr; if (!a) return false;
    if (name == "effects") { if (v != "gpu" && v != "cpu") return false; asked.given_up = 0; *a = v == "gpu"; return true; } if (v != "0" && v != "1" && (v != "2" || name != "edges")) return false; *a = (u32)(v[0] - '0'); return true;
}
static void begin_card() {                                            // pipelines and pictures, when they are wanted for the first time
    st.on = true; post::Options& o = st.options; o.occlusion = number("TMX_OCCLUSION", 1, 1); o.lens = number("TMX_LENS", 1, 1); o.clean_glow = number("TMX_CLEAN_GLOW", 0, 1); o.smooth_curve = number("TMX_SMOOTH_CURVE", 0, 1); post::one_by_one = number("TMX_EFFECTS_PLAIN", 0, 1);      // 1: the console's size without its short way, to compare them
    post::Gear gear{ device.physical, device.device, device.cache, [](VkDeviceSize n, VkDeviceSize a) { Room r = numbers_room; (void)n; (void)a; numbers_room.offset += kNumbers; numbers_room.data += kNumbers; return post::Upload{ r.buffer, r.offset, r.data }; }, [](const char* t) { log("%s", t); } };
#ifdef TMX_EMPTY_JOBS
    if (spu_natives != lookup) { others = spu_natives; spu_natives = lookup; }
#else
    log("effects on the graphics card: this build cannot empty the SPU jobs, they go on working for nothing");
#endif
    upscale::devices(device.instance, device.physical, device.device); st.ready = post::start(gear); if (!st.ready) { log("effects on the graphics card: not here, the SPU programs do them"); return; } if (getenv("TMX_STATS")) post::measure(true); post::warm(); log("effects on the graphics card: on, edges %u", asked.edges.load());
}
void post_stop() { if (!st.g) return; sums(); effects_words = nullptr; if (device.device && st.ready) { vkDeviceWaitIdle(device.device); upscale::stop(); post::stop(); for (Set& s : st.sets) for (Owned& o : s.picture) drop(o); } spu_side(false); st = {}; }
u32 post_pictures() { return st.pictures; }
}
