// The internal resolution (surfaces.cpp, picture_size.h, shrink.frag) with a recorded picture of a match, the effects on the card. scale.py looks at the pictures.
//   scale_test FRAME.tmxf A.stages+B.stages OUT LINES WIDTHxHEIGHT SHAPE [x]SCALE ... [--check] [time] [turns] [plain] [shift=X]      each scale after the other in the same renderer: OUT_window_SCALE.png is what a window of that size shows,
//   OUT_raw_SCALE.png (with x before the scale) the picture itself. Prints the size and the memory. "plain": a picture without a scene, the effects have nothing to do. "shift=X": the whole picture moves X of the console's pixels to the right, to see what flickers. "time": 300 pictures of each, with TMX_STATS=1 the renderer says how long each pass takes. "turns": every scale ten times more, in steps, with a look at what is left behind
#include "bench.h"
#include "recording.h"
#include "rsx.h"
#include "post_game.h"
#if __has_include("effects_simd.h")
#include "effects_simd.h"
namespace tmx { static bool had_before(Spu&, u8*) { return false; } static SpuNative* old_natives(const SpuProgram&) { return had_before; } }
#endif
namespace tmx::rt { extern std::atomic<float> picture_shape; }
using namespace tmx; using namespace tmx::rt; using namespace tmx::rt::gpu;
static int bad; static void need(bool ok, const char* what) { bad += !ok; printf("%s %s\n", ok ? "right" : "WRONG", what); }
static void put(u8* g, u32 a, u32 x) { x = _byteswap_ulong(x); memcpy(g + a, &x, 4); }
static int refused; static u32 refused_got;
int main(int n, char** a) {
    setvbuf(stdout, nullptr, _IONBF, 0); if (n < 8) return 2; Settings set; set.window = false; set.vsync = false; std::string out = a[3]; set.lines = (u32)atoi(a[4]); u32 ww = 0, wh = 0; sscanf(a[5], "%ux%u", &ww, &wh); picture_shape = (float)atof(a[6]); std::vector<std::string> scales; bool turns = false, time = false, plain = false; float shift = 0; for (int i = 7; i < n; i++) if (!strcmp(a[i], "--check")) set.check = true; else if (!strcmp(a[i], "turns")) turns = true; else if (!strcmp(a[i], "time")) time = true; else if (!strcmp(a[i], "plain")) plain = true; else if (!strncmp(a[i], "shift=", 6)) shift = (float)atof(a[i] + 6); else scales.push_back(a[i]);
    static Recording r; if (!r.load(a[1])) { printf("cannot read %s\n", a[1]); return 2; } Stages s; { std::string f = a[2]; s.load(f.substr(0, f.find('+'))); if (f.find('+') != f.npos) s.load(f.substr(f.find('+') + 1)); } u8* g = s.memory(); if (const char* store = getenv("STORE")) shader_store(store);
    constexpr u32 R = 0x20000, B = 0x30000, SWITCH = 0x00F6B3A8; if (!s.has("01940000")) { put(g, 0x00F5A498, R); put(g, 0x00F5A620, B); put(g, B + 4, 1); put(g, R + 0x40, 0x40026A80); put(g, R + 0x30, 0x407E2A80); put(g, R + 0x28, 0x40472A80); put(g, R + 0x38, 0x40B52A80); } g[SWITCH] = 1;
    size_rests = 0; size_refused = [](u32 asked, u32 got, u32 w, u32 h) { refused++; refused_got = got; printf("      refused: %u %% asked, %u %% possible, %ux%u\n", asked, got, w, h); };
    static State begin = r.state; State& now = r.state; chip_start(now, set); if (!device.device) return 2; _putenv("TMX_GPU_POST=1");
#if __has_include("effects_simd.h")
    spu_natives = old_natives;
#endif
    post_start(g); bool first = true; Shown shown{ LOCAL, r.screens[r.screen].offset, r.screens[r.screen].pitch, r.screens[r.screen].width, r.screens[r.screen].height };
    auto play = [&] {
        for (u32 i = 0; i < 0x4000 && !first; i++) { u32 m = i << 2; if (m < 0x180 || m >= 0x2000 || m == 0x1808 || m == 0x1D94 || m == 0x1800 || m == 0x17C8 || m == 0x1E98 || (m >= 0xB80 && m < 0xC00) || (m >= 0x1F00 && m < 0x1F80)) continue; if (now.reg[i] != begin.reg[i]) chip_method(now, m, begin.reg[i]); }
        if (!first) { memcpy(now.program, begin.program, sizeof begin.program); memcpy(now.constants, begin.constants, sizeof begin.constants); now.reg[0x1E9C >> 2] = begin.reg[0x1E9C >> 2]; } first = false;
        auto moved = [&](u32 x) { float f; memcpy(&f, &x, 4); f += shift; memcpy(&x, &f, 4); return x; }; if (shift) chip_method(now, 0xA20, moved(begin.reg[0xA20 >> 2])); u32 last = begin.reg[0xA20 >> 2];
        for (auto [m, x] : r.commands) { if (shift && m == 0xA20) { last = x; if (now(0x200) >> 16 == 1280) x = moved(x); } chip_method(now, m, x); if (shift && m == 0x200) chip_method(now, 0xA20, x >> 16 == 1280 ? moved(last) : last); if (m == 0x68) chip_waited(now); if (m == 0x6C || m == 0x104 || m == 0x1D70 || m == 0x1D74) chip_before_label(now); } chip_flip(now, shown); };
    auto go = [&](double scale) { picture_size(~0u, (float)scale); play(); play(); for (int i = 0; i < 4; i++) play(); u32 w, h, p; size_now(w, h, p); return p; }; const u32 had = post_pictures(); play(); play(); play();
    for (auto& x : scales) { const bool raw = x[0] == 'x'; const double z = atof(x.c_str() + raw); const int before = refused; const u32 p = go(z); u32 w, h, q; size_now(w, h, q); printf("scale %s: %ux%u, %u %%, %llu images, %llu MB\n", x.c_str() + raw, w, h, p, statistics.images, statistics.bytes >> 20);
        need(refused != before || p == (u32)(z * 100 + .5), "the whole of what was asked for, or a word about it"); char name[300]; if (ww) { snprintf(name, sizeof name, "%s_window_%s.png", out.c_str(), x.c_str() + raw); need(window_picture(shown, ww, wh, name), "the window's picture"); } if (raw) { snprintf(name, sizeof name, "%s_raw_%s.png", out.c_str(), x.c_str() + 1); need(screenshot(shown, name), "the picture itself"); }
        if (time) { post_stop(); post_start(g); LARGE_INTEGER t0, t1, f; QueryPerformanceFrequency(&f); for (int i = 0; i < 4; i++) play(); wait_done(submit()); const u64 work = statistics.card_work; QueryPerformanceCounter(&t0); for (int i = 0; i < 303; i++) play(); wait_done(submit()); QueryPerformanceCounter(&t1); printf("time %s: %.2f ms a picture, all in all; the graphics card works %.3f ms of it\n", x.c_str() + raw, (t1.QuadPart - t0.QuadPart) * 1000. / f.QuadPart / 303, (double)(statistics.card_work - work) / 303e6); } }
    if (!plain) need(post_pictures() > had, "the effects were made on the card");
    if (turns) { go(atof(scales[0].c_str())); const u64 images = statistics.images, blocks = statistics.bytes; for (int k = 0; k < 10; k++) for (auto& x : scales) go(atof(x.c_str())); go(atof(scales[0].c_str())); printf("      after %zu changes: %llu images, %llu MB; before %llu, %llu\n", scales.size() * 10, statistics.images, statistics.bytes >> 20, images, blocks >> 20); need(statistics.images <= images + 2 && statistics.bytes <= blocks + (128ull << 20), "nothing is left behind"); }
    post_stop(); if (set.check) need(validation_messages == 0, "the validation layer has nothing to say"); chip_stop(); printf("%d wrong\n", bad); fflush(stdout); TerminateProcess(GetCurrentProcess(), bad != 0); return 0;
}
