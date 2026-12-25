#include "side.h"
#include "passes.h"
#include <cstdio>
extern bool fx_upload(VkDeviceSize n, VkDeviceSize a, VkBuffer& b, VkDeviceSize& at, unsigned char*& p);
namespace fx { namespace SIDE_NS {
using namespace tmx::rt::gpu; static unsigned W, H; static post::Cut cut; static post::Frame f; static post::Pic last; static bool whole;
static post::Upload room(VkDeviceSize n, VkDeviceSize a) { post::Upload u; fx_upload(n, a, u.buffer, u.offset, u.data); return u; }
static bool start(VkPhysicalDevice p, VkDevice d) { post::Gear g{ p, d, {}, room, [](const char* t) { printf("%s\n", t); } }; if (!post::start(g)) return false; post::measure(true); post::warm(); return true; }
static bool size(const unsigned char* g, unsigned w, unsigned h) { const char* why = ""; W = w; H = h; if (!post::read_cut(g, cut, &why)) { printf("%s\n", why); return false; } post::Rect r = post::part_of(cut, 0, w, h); return post::resize(r.w, r.h, cut.view[0].h, cut.views > 1 ? w : 0, cut.views > 1 ? h : 0); }
static void frame(VkCommandBuffer cb, const unsigned char* g, const Given& in, const Knobs& k) {
    f = {}; f.cb = cb; f.views = cut.views; post::Options& o = f.options; o.distance_blur = k.distance; o.motion_blur = k.motion; o.occlusion = k.occlusion; o.glow = k.glow; o.lens = k.lens; o.strict = k.strict; o.edges = k.edges; for (int i = 0; i < 5; i++) f.in[i] = { in.view[i], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    for (unsigned i = 0; i < cut.views; i++) { const char* why = ""; f.view = i; if (!post::read_block(g, W, H, f.block, &why, i)) { printf("no numbers: %s\n", why); return; }
        f.block.speed.x *= k.speed; if (k.reach) f.block.ramps.x = f.block.ramps.y + (f.block.ramps.x - f.block.ramps.y) * k.reach; post::begin(f); last = post::all(f); post::place(f, last); post::end(f); } whole = cut.views > 1;
}
static std::vector<Stamp> times() { std::vector<Stamp> r; for (auto& t : post::times(f.turn)) { bool there = false; for (auto& x : r) if (x.name == t.name) x.ms += t.ms, there = true; if (!there) r.push_back({ t.name, t.ms }); } return r; }
static void stop_() { post::stop(); }
static bool sums(float* t) { return post::sums(f.turn, t); }
static VkImage shown(unsigned& w, unsigned& h) { const post::Image& i = post::picture(whole ? post::WHOLE : last); w = i.w; h = i.h; return i.image; }
static VkImage unsmoothed(unsigned& w, unsigned& h) { const post::Image& i = post::picture(post::FINAL); w = i.w; h = i.h; return i.image; }
} extern const Side SIDE{ SIDE_NS::start, SIDE_NS::stop_, SIDE_NS::size, SIDE_NS::frame, SIDE_NS::times, SIDE_NS::sums, SIDE_NS::shown, SIDE_NS::unsmoothed }; }
