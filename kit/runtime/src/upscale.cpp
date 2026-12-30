// The makers' upscalers behind one door (upscale.h): what they offer, which one is used, the shake of the scene, and one context for each view.
#include "upscale.h"
#include "upscale_inner.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <vector>
namespace tmx::rt::gpu::upscale {
// ---- what the makers offer. Names and numbers are theirs: AMD, super-resolution-upscaler.md and -ml.md; NVIDIA, DLSS Programming Guide 3.2.1; Intel, xess_sr_developer_guide_english.md, "XeSS 1.3+"
static const Step kFsr[] = { { "native", "Native AA", 1 }, { "quality", "Quality", 1.5 }, { "balanced", "Balanced", 1.7 }, { "performance", "Performance", 2 }, { "ultra_performance", "Ultra Performance", 3 } };
static const Step kDlss[] = { { "native", "DLAA", 1 }, { "quality", "Quality", 1.5 }, { "balanced", "Balanced", 1 / 0.58 }, { "performance", "Performance", 2 }, { "ultra_performance", "Ultra Performance", 3 } };
static const Step kXess[] = { { "native", "Native Anti-Aliasing", 1 }, { "ultra_quality_plus", "Ultra Quality Plus", 1.3 }, { "ultra_quality", "Ultra Quality", 1.5 }, { "quality", "Quality", 1.7 }, { "balanced", "Balanced", 2 }, { "performance", "Performance", 2.3 }, { "ultra_performance", "Ultra Performance", 3 } };
int steps(Maker m, const Step*& l) { switch (m) { case FSR3: case FSR4: l = kFsr; return (int)std::size(kFsr); case DLSS: l = kDlss; return (int)std::size(kDlss); case XESS: l = kXess; return (int)std::size(kXess); default: l = nullptr; return 0; } }
// NVIDIA, nvsdk_ngx_defs.h 310.9.16 (NVSDK_NGX_DLSS_Hint_Render_Preset) and DLSS Programming Guide 3.12. Left out: A to D (taken away by NVIDIA), E and F ("deprecated"), G, H, I, N, O ("do not use")
static const Model kPresets[] = { { "default", "Default", 0 }, { "j", "Preset J", 10 }, { "k", "Preset K", 11 }, { "l", "Preset L", 12 }, { "m", "Preset M", 13 } };
int models(Maker m, const Model*& l) { l = m == DLSS ? kPresets : nullptr; return m == DLSS ? (int)std::size(kPresets) : 0; }
// NVIDIA's own words, 310.9.16, a line for each quality, whichever is used: "(Quality) Using App hint Preset K", "(Perf) Using DRS Overridden Preset L" (DRS: the driver's store of settings, where NVIDIA's app writes), ".. using title default Preset M". Ray Reconstruction has presets of its own
uint32_t preset_told(const std::string& s, const char* quality) {
    const size_t k = s.rfind("Preset"); if (k == s.npos || !quality || s.find(quality) == s.npos || s.find("RayRec") != s.npos) return 0; size_t i = k + 6; while (i < s.size() && (s[i] == ' ' || s[i] == '_' || s[i] == ':')) i++;
    if (i >= s.size() || s[i] < 'A' || s[i] > 'Z' || (i + 1 < s.size() && isalnum((unsigned char)s[i + 1]))) return 0; return (uint32_t)s[i] | (s.find("Using DRS") != s.npos || s.find("Using Default Overriden") != s.npos ? 256u : 0u);
}
std::atomic<uint32_t> truth; Truth model_now() { const u32 t = truth; return running() == DLSS ? Truth{ (char)(t & 255), t > 255 } : Truth{}; }
static const char* const kWords[MAKERS] = { "off", "fsr3", "fsr4", "dlss", "xess" };
// The quality is kept as a word, so that it stays when another maker is chosen; a maker without this word takes its "quality"
static std::atomic<u32> maker_wanted, word_wanted{ 1 }, preset_wanted; static const char* const kQualities[] = { "native", "quality", "balanced", "performance", "ultra_performance", "ultra_quality", "ultra_quality_plus" };
std::atomic<bool> effects; static const Door* doors[MAKERS]; Enter::Enter(Maker m, const Door& d) { doors[m] = &d; } const char* (*files_now)(Maker); static std::atomic<const char*> broken[MAKERS];                       // a maker that failed on this PC since the start
bool set(const std::string& name, const std::string& v) {
    if (name == "upscaling") { for (u32 i = 0; i < MAKERS; i++) if (v == kWords[i]) { maker_wanted = i; return true; } return false; }
    if (name == "upscaling_quality") { for (u32 i = 0; i < std::size(kQualities); i++) if (v == kQualities[i]) { word_wanted = i; return true; } }
    if (name == "dlss_preset") { for (u32 i = 0; i < std::size(kPresets); i++) if (v == kPresets[i].word) { preset_wanted = i; return true; } preset_wanted = 0; } return false;      // a preset that a later version took away: NVIDIA's own choice
}
static u32 step_of(Maker m) { const Step* l; const int n = steps(m, l); for (int pass = 0; pass < 2; pass++) for (int i = 0; i < n; i++) if (!strcmp(l[i].word, pass ? "quality" : kQualities[word_wanted])) return (u32)i; return 0; }
static std::atomic<bool> resting; void rest(bool on) { resting = on; }
static u32 model_of(Maker m) { return m == DLSS ? preset_wanted.load() : 0; }
Choice wanted() { const Maker m = (Maker)maker_wanted.load(); return { m, step_of(m), model_of(m) }; }
const char* why_not(Maker m) { if (m == OFF) return nullptr; if (!doors[m]) return "absent"; if (!effects) return "effects"; const char *b = broken[m], *f = files_now ? files_now(m) : nullptr; return f && (!b || !strcmp(b, "files")) ? f : b; }
bool card_can(Maker m) { const char* b = broken[m]; return doors[m] && !(b && (!strcmp(b, "card") || !strcmp(b, "linux"))); }
bool can(Maker m) { return !why_not(m); }
Choice now() { if (resting) return {}; Maker m = (Maker)maker_wanted.load(); if (m != OFF && !can(m)) m = m != FSR3 && can(FSR3) ? FSR3 : OFF; return { m, step_of(m), model_of(m) }; }
double ratio_now() { const Choice c = now(); const Step* l; return c.maker == OFF || !steps(c.maker, l) ? 0 : l[c.step].ratio; }
static double rounding(Maker m) { return m == DLSS ? 0.5 : m == XESS ? 1 - 1e-6 : 1e-6; }      // what their own functions do with a half pixel: AMD cuts off, NVIDIA rounds, Intel takes the next larger one (1440p: 1706x938, 1707x939, 1506x829 of 2560x1408)
double rounding_now() { return rounding(now().maker); }
void render_size(Choice c, u32 w, u32 h, u32& rw, u32& rh) { const Step* l; if (!steps(c.maker, l)) { rw = w; rh = h; return; } const double r = l[c.step].ratio; const double up = rounding(c.maker); rw = std::max(1u, (u32)((double)w / r + up)); rh = std::max(1u, (u32)((double)h / r + up)); }
bool fits(Choice c, u32 rw, u32 rh, u32 ow, u32 oh) { u32 w, h; render_size(c, ow, oh, w, h); const auto near_ = [](u32 a, u32 b) { return a > b ? a - b <= 2 : b - a <= 2; }; return near_(rw, w) && near_(rh, h) && rw <= ow && rh <= oh; }
float mip_bias(double ratio) { return ratio <= 0 ? 0 : (float)(-std::log2(ratio) - (now().maker == XESS ? 0 : 1)); }     // AMD and NVIDIA: log2(small / large) - 1; Intel: without the 1

// ---- the shake: AMD's row of places (Halton 2, 3), its length by the ratio. Intel and NVIDIA ask for the same kind of row, at least 8 * ratio^2 long
Shake shake{ 0, 0 }; static u32 shaken;
static float halton(u32 i, u32 base) { float f = 1, r = 0; for (; i; i /= base) { f /= (float)base; r += f * (float)(i % base); } return r; }
void shake_next(bool on, u32 rw, u32 ow) { if (!on || !rw) { shake = { 0, 0 }; return; } const float k = (float)ow / (float)rw; const u32 n = std::max(8u, (u32)std::ceil(8 * k * k - 0.01f)); shaken = shaken % n + 1; shake = { halton(shaken, 2) - 0.5f, halton(shaken, 3) - 0.5f }; }

// ---- the card
Card card; struct Context { Maker maker = OFF; void* it = nullptr; u32 step = 0, model = 0, rw = 0, rh = 0, ow = 0, oh = 0;}; static Context contexts[4];
void want(std::vector<const char*>& e, const char* name) { if (std::none_of(e.begin(), e.end(), [&](const char* x) { return !strcmp(x, name); })) e.push_back(name); }
static std::vector<VkExtensionProperties> offered; bool has_extension(const char* name) { return std::any_of(offered.begin(), offered.end(), [&](auto& x) { return !strcmp(x.extensionName, name); }); }
static bool begun[MAKERS]; static std::atomic<u32> ran; Maker running() { return now().maker == OFF ? OFF : (Maker)ran.load(); } static u32 worked, anew;                     // views done since the start; how many of them without a past
static bool wished[MAKERS], refused;                                   // wished: something of it is in the device that is being made. refused: the driver did not take that; for the whole run, also when the card is lost and comes back
bool take_back(int result) { if (refused) return false; bool any = false; for (u32 m = FSR3; m < MAKERS; m++) if (wished[m]) { any = true; log("upscaling: the driver refuses to start with what %s needs (%d): it is off, the game starts without it", kWords[m], result); } return refused = any; }
void before_device(VkInstance i, VkPhysicalDevice p, std::vector<const char*>& extensions, VkPhysicalDeviceFeatures2& chain) {
    card = { i, p, VK_NULL_HANDLE, {} }; vkGetPhysicalDeviceProperties(p, &card.properties); u32 n = 0; vkEnumerateDeviceExtensionProperties(p, nullptr, &n, nullptr); offered.resize(n); vkEnumerateDeviceExtensionProperties(p, nullptr, &n, offered.data());
    for (u32 m = FSR3; m < MAKERS; m++) { begun[m] = false; if (!doors[m]) continue; const Door& d = *doors[m]; const char* w = d.suits(); if (!w && d.there && !d.there()) w = "files"; wished[m] = false; if (!w && d.wish) { if (refused) w = "refused"; else { const size_t n = extensions.size(); const void* before = chain.pNext; w = d.wish(extensions, chain); wished[m] = !w || extensions.size() != n || chain.pNext != before; } } broken[m] = w; }
}
// The makers' files are only started when they are asked for: each of them takes memory and time
static bool ready(Maker m) { if (broken[m]) return false; if (begun[m]) return true; if (!doors[m]) return false; const char* w = doors[m]->begin(); if (w) { broken[m] = w; log("upscaling: %s cannot be used here: %s", kWords[m], w); return false; } return begun[m] = true; }
void devices(VkInstance, VkPhysicalDevice, VkDevice d) { card.device = d; }
static void end(Context& c) { if (c.it) doors[c.maker]->end(c.it); c = {}; }
void drop() { for (Context& c : contexts) end(c); }
void stop() { if (worked) log("upscaling: %u views were made large, %u of them without a past (new sizes, jumps of the camera)", worked, anew); worked = anew = 0; ran = OFF; drop(); for (u32 m = FSR3; m < MAKERS; m++) { if (begun[m] && doors[m]->stop) doors[m]->stop(); begun[m] = false; } card.device = {}; shake = { 0, 0 }; }
bool work(const Work& w) {
    Choice n = w.choice; while (n.maker != OFF && !ready(n.maker)) n = now(); static Maker said = OFF; if (const Maker w_ = wanted().maker; w_ != n.maker && w_ != said) { said = w_; const char* why = why_not(w_); log("upscaling: %s was chosen but cannot be used here (%s). What really runs is %s", kWords[w_], why ? why : "?", kWords[n.maker]); } if (n.maker == OFF || w.view >= std::size(contexts)) return false;
    // When the size, the step or the internal resolution changes, one picture is still made of the scene of the size before: larger than the picture that is wanted, or more than three times smaller. No maker takes that, and it is no reason to give one up:
    // such a picture is stretched. Sizes that fit are those of render_size(), give or take what the renderer rounds
    static bool told[4]; if (!fits(n, w.colour.w, w.colour.h, w.out.w, w.out.h)) { if (!told[w.view]) { told[w.view] = true; if (!w.view) log("upscaling: %ux%u is not the size for %ux%u yet: only stretched until it is", w.colour.w, w.colour.h, w.out.w, w.out.h); } return false; } told[w.view] = false; Context& c = contexts[w.view]; if (c.it && c.maker != n.maker && n.maker != w.choice.maker) return false;      // the maker has just failed in another view: this picture is only stretched, the next one begins anew
    const Door& d = *doors[n.maker]; bool forget = w.forget; auto fail = [&] { log("upscaling: %s is off until the next start", kWords[n.maker]); broken[n.maker] = "broken"; return false; };
    if (c.maker != n.maker || c.step != n.step || c.model != n.model || c.rw != w.colour.w || c.rh != w.colour.h || c.ow != w.out.w || c.oh != w.out.h) { if (c.it) { log("upscaling: MID-PICTURE: a view's upscaler goes while the card may still use it"); if (before_idle) before_idle(); vkDeviceWaitIdle(card.device); } end(c); c = { n.maker, d.make(w, n), n.step, n.model, w.colour.w, w.colour.h, w.out.w, w.out.h }; if (!c.it) { c = {}; return fail(); } /* run() in post_game.cpp drops them before, so that line must never be seen */ forget = true; const Model* l; const bool named = models(n.maker, l) > 0; if (!w.view) log("upscaling: %s, %ux%u to %ux%u%s%s", kWords[n.maker], c.rw, c.rh, c.ow, c.oh, named ? ", " : "", named ? l[c.model].name : ""); }
    worked++; anew += forget; if (!d.work(c.it, w, forget)) return fail(); ran = n.maker; return true;
}
}
