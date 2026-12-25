// Sizes, shake and texture bias of the upscalers (upscale.cpp) against AMD's own functions in the FSR 3 that is built in, and against the numbers in the makers' documents. No graphics card
#include "../../runtime/src/upscale.h"
#include "../../runtime/src/upscale_fsr3.h"
#include "../../runtime/src/picture_size.h"
#include "fsr3/api/include/ffx_api.h"
#include "fsr3/upscalers/include/ffx_upscale.h"
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
namespace tmx::rt { void log(const char*, ...) {} }
using namespace tmx::rt::gpu; using namespace tmx::rt::gpu::upscale;
static int bad; static void need(bool ok, const char* f, ...) { bad += !ok; if (ok && !getenv("ALL")) return; va_list a; va_start(a, f); printf(ok ? "right " : "WRONG "); vprintf(f, a); printf("\n"); va_end(a); }
int main() {
    effects = true; const Step* l; const uint32_t displays[][2] = { { 1280, 720 }, { 1280, 800 }, { 1920, 1080 }, { 2560, 1440 }, { 3440, 1440 }, { 3840, 2160 }, { 5120, 1440 } };
    need(steps(FSR3, l) == 5, "FSR has five steps"); for (uint32_t q = 0; q < 5; q++) for (auto& d : displays) {
        uint32_t w = 0, h = 0, a, b; ffxQueryDescUpscaleGetRenderResolutionFromQualityMode x{}; x.header.type = FFX_API_QUERY_DESC_TYPE_UPSCALE_GETRENDERRESOLUTIONFROMQUALITYMODE; x.displayWidth = d[0]; x.displayHeight = d[1]; x.qualityMode = q; x.pOutRenderWidth = &w; x.pOutRenderHeight = &h; const uint32_t e = fsr3_query(nullptr, &x); render_size({ FSR3, q }, d[0], d[1], a, b); need(!e && a == w && b == h, "%ux%u %s: %ux%u, AMD says %ux%u", d[0], d[1], l[q].name, a, b, w, h);
        // the scene of the renderer is that size
        SizeWish s{ d[1], 1.5, (double)d[0] / d[1], true, d[0], d[1], 0, 0, l[q].ratio, 1e-6 }; const Size2 z = size_for(s, {}); need(z.w == d[0] && z.h == d[1] && z.scene_w == a && z.scene_h == b, "%ux%u %s: the renderer draws %ux%u of %ux%u", d[0], d[1], l[q].name, z.scene_w, z.scene_h, z.w, z.h); }
    // what NVIDIA's and Intel's own functions said on this PC for 2560x1408 (upscale_dlss.cpp and upscale_xess.cpp write it into the log)
    { uint32_t a, b; render_size({ DLSS, 1 }, 2560, 1408, a, b); need(a == 1707 && b == 939, "DLSS Quality: %ux%u", a, b); render_size({ XESS, 3 }, 2560, 1408, a, b); need(a == 1506 && b == 829, "XeSS Quality: %ux%u", a, b);
      Size2 z = size_for({ 1440, 1, 16 / 9., true, 2560, 1440, 0, 0, 1.5, .5 }, {}); need(z.scene_w == 1707 && z.scene_h == 960, "DLSS Quality: the renderer draws %ux%u", z.scene_w, z.scene_h); z = size_for({ 1440, 1, 16 / 9., true, 2560, 1440, 0, 0, 1.7, 1 - 1e-6 }, {}); need(z.scene_w == 1506 && z.scene_h == 848, "XeSS Quality: the renderer draws %ux%u", z.scene_w, z.scene_h); }
    // the shake
    for (double k : { 1., 1.5, 1.7, 2., 3. }) {
        const uint32_t out = 3000, in = (uint32_t)(out / k); int32_t n = 0; ffxQueryDescUpscaleGetJitterPhaseCount c{}; c.header.type = FFX_API_QUERY_DESC_TYPE_UPSCALE_GETJITTERPHASECOUNT; c.renderWidth = in; c.displayWidth = out; c.pOutPhaseCount = &n; fsr3_query(nullptr, &c); shake_next(false, 0, 0); need(shake.x == 0 && shake.y == 0, "off: no shake"); std::vector<Shake> v; for (int i = 0; i < 400; i++) { shake_next(true, in, out); v.push_back(shake); }
        int length = 0; for (int i = 1; i < 200 && !length; i++) { bool same = true; for (int j = 0; j < 150; j++) same &= v[j].x == v[j + i].x && v[j].y == v[j + i].y; if (same) length = i; } need(length >= n && length <= n + 1, "%.1f: the row is %d long, AMD's %d", k, length, n); double mx = 0, my = 0; bool in_ = true; for (int j = 0; j < length; j++) mx += v[j].x, my += v[j].y, in_ &= std::abs(v[j].x) <= .5 && std::abs(v[j].y) <= .5 && (v[j].x != 0 || v[j].y != 0); need(in_, "%.1f: never more than half a pixel, never none", k); need(std::abs(mx / length) < .07 && std::abs(my / length) < .07, "%.1f: no side is preferred (%.3f %.3f)", k, mx / length, my / length);
        bool amd = false; for (int i = 0; i < length && !amd; i++) { bool all = true; for (int j = 0; j < length; j++) { float x, y; ffxQueryDescUpscaleGetJitterOffset q{}; q.header.type = FFX_API_QUERY_DESC_TYPE_UPSCALE_GETJITTEROFFSET; q.index = i + j; q.phaseCount = length; q.pOutX = &x; q.pOutY = &y; fsr3_query(nullptr, &q); all &= std::abs(x - v[j].x) < 1e-5f && std::abs(y - v[j].y) < 1e-5f; } amd = all; } need(amd, "%.1f: AMD's own places", k); }
    // texture bias: the tables of AMD (super-resolution-upscaler.md) and Intel (developer guide, 1.3+)
    set("upscaling", "fsr3"); for (auto [r, b] : { std::pair{ 1.5, -1.58 }, { 1.7, -1.76 }, { 2., -2. }, { 3., -2.58 } }) need(std::abs(mip_bias(r) - b) < .01, "bias for %.1f: %.3f", r, mip_bias(r)); need(mip_bias(0) == 0, "no upscaler, no bias");
    need(steps(XESS, l) == 7 && l[5].ratio == 2.3 && l[3].ratio == 1.7 && l[6].ratio == 3, "XeSS: Intel's seven steps"); need(steps(DLSS, l) == 5 && !strcmp(l[0].name, "DLAA") && std::abs(1 / l[2].ratio - .58) < 1e-9, "DLSS: NVIDIA's five steps");
    // words, and what happens when a step is not there or a maker cannot be used
    need(!set("upscaling", "FSR3") && !set("upscaling_quality", "best") && set("upscaling_quality", "ultra_quality"), "words"); need(wanted().step == 1, "FSR has no Ultra Quality: Quality"); effects = false; need(now().maker == OFF && ratio_now() == 0 && !strcmp(why_not(FSR3), "effects"), "without the effects on the card: off"); effects = true; need(now().maker == FSR3, "and back");
    printf("%d wrong\n", bad); return bad != 0;
}
