// Plays recorded frames (tests/gpu/recording.h) through the renderer, without a window:
//   replay [options] FRAME.tmxf...        one after the other in the same renderer
//   --out FOLDER      writes frameNNNNN.png, the shown screen; with --passes every render target after every pass, with --draws A:B after every draw A <= n < B (counted from 0)
//   --only N          stops the frame before draw N   --loop N   plays every frame N times and prints the time of the last ones   --scale X   --check   Vulkan's validation layer (VK_ADD_LAYER_PATH)
//   --program N       prints the shaders of draw N and the textures it reads
//   --memory OFFSET:BYTES FILE   writes that piece of main memory (hexadecimal) after the last frame, as the SPUs would find it
//   --tiles           a game whose pictures in main memory lie in tiles (gpu::tiles_in_main); TMX_STRIPS=1, TMX_SHADOWS=1: two more of its settings
//   --shaders FOLDER  keeps compiled shaders there    --quiet
// Prints a line of counts per frame, which tests compare. Returns 1 when validation, a shader or a method had something to say.
#include "recording.h"
#include "rsx.h"
#include "mirror.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdlib>
#include <string>
namespace tmx::rt { static unsigned lines; static bool quiet; void log(const char* format, ...) { lines++; if (quiet && lines > 200) return; va_list a; va_start(a, format); vprintf(format, a); va_end(a); printf("\n"); fflush(stdout); }
[[noreturn]] void stop(const char* format, ...) { va_list a; va_start(a, format); vprintf(format, a); va_end(a); printf("\n"); fflush(stdout); TerminateProcess(GetCurrentProcess(), 3); abort(); } }
using namespace tmx::rt; using namespace tmx::rt::gpu;

// ---- PNG, stored without compression
static u32 crc(const u8* p, size_t n, u32 c) { static u32 t[256]; if (!t[1]) for (u32 i = 0; i < 256; i++) { u32 x = i; for (int k = 0; k < 8; k++) x = x & 1 ? 0xEDB88320 ^ x >> 1 : x >> 1; t[i] = x; } for (size_t i = 0; i < n; i++) c = t[(c ^ p[i]) & 255] ^ c >> 8; return c; }
static void png(const std::string& name, u32 w, u32 h, const std::vector<u8>& rgb) {
    FILE* f = fopen(name.c_str(), "wb"); if (!f) { log("cannot write %s", name.c_str()); return; } auto be = [](u8* p, u32 x) { p[0] = (u8)(x >> 24); p[1] = (u8)(x >> 16); p[2] = (u8)(x >> 8); p[3] = (u8)x; };
    auto chunk = [&](const char* type, const std::vector<u8>& d) { u8 b[8]; be(b, (u32)d.size()); memcpy(b + 4, type, 4); fwrite(b, 1, 8, f); fwrite(d.data(), 1, d.size(), f); u32 c = crc(d.data(), d.size(), crc(b + 4, 4, ~0u)); be(b, ~c); fwrite(b, 1, 4, f); };
    fwrite("\x89PNG\r\n\x1A\n", 1, 8, f); std::vector<u8> d(13); be(d.data(), w); be(d.data() + 4, h); d[8] = 8; d[9] = 2; chunk("IHDR", d); d = { 0x78, 1 }; u32 a = 1, b = 0; std::vector<u8> raw; raw.reserve((w * 3 + 1) * (size_t)h); for (u32 y = 0; y < h; y++) { raw.push_back(0); raw.insert(raw.end(), rgb.begin() + (size_t)y * w * 3, rgb.begin() + (size_t)(y + 1) * w * 3); }
    for (size_t i = 0; i < raw.size(); i += 65535) { u32 n = (u32)std::min<size_t>(65535, raw.size() - i); d.insert(d.end(), { (u8)(i + n == raw.size()), (u8)n, (u8)(n >> 8), (u8)~n, (u8)(~n >> 8) }); d.insert(d.end(), raw.begin() + i, raw.begin() + i + n); } for (u8 x : raw) { a += x; if (a >= 65521) a -= 65521; b += a; if (b >= 65521) b -= 65521; }
    d.resize(d.size() + 4); be(&d[d.size() - 4], b << 16 | a); chunk("IDAT", d); chunk("IEND", {}); fclose(f);
}

// ---- reading an image back
static float half(u32 h) { u32 e = h >> 10 & 31, m = h & 0x3FF; float x = e == 0 ? std::ldexp((float)m, -24) : e == 31 ? 65536.f : std::ldexp((float)(m | 0x400), (int)e - 25); return h & 0x8000 ? -x : x; }
static VkBuffer buffer; static VkDeviceMemory memory; static u8* data; static VkDeviceSize size;     // kept for the next picture, given back at the end
static void save(Image& i, const std::string& name) {                 // colours as they are (floats cut to 0..1), depth stretched over what occurs in it
    bool depth = i.aspects & VK_IMAGE_ASPECT_DEPTH_BIT; u32 bytes = 4; switch (i.format) { case VK_FORMAT_R16G16B16A16_SFLOAT: bytes = 8; break; case VK_FORMAT_R32G32B32A32_SFLOAT: bytes = 16; break; case VK_FORMAT_D16_UNORM: case VK_FORMAT_R8G8_UNORM: case VK_FORMAT_R5G6B5_UNORM_PACK16: case VK_FORMAT_A1R5G5B5_UNORM_PACK16: bytes = 2; break; case VK_FORMAT_R8_UNORM: bytes = 1; break; default: break; }
    render_end(); VkDeviceSize need = (VkDeviceSize)i.width * i.height * bytes;
    if (need > size) {
        if (buffer) { wait_done(submit()); vkDestroyBuffer(device.device, buffer, nullptr); vkFreeMemory(device.device, memory, nullptr); } VkBufferCreateInfo b{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO }; b.size = size = need; b.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT; vkCreateBuffer(device.device, &b, nullptr, &buffer); VkMemoryRequirements r; vkGetBufferMemoryRequirements(device.device, buffer, &r); VkPhysicalDeviceMemoryProperties p; vkGetPhysicalDeviceMemoryProperties(device.physical, &p);
        VkMemoryAllocateInfo a{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO }; a.allocationSize = r.size; const VkMemoryPropertyFlags want = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT | VK_MEMORY_PROPERTY_HOST_CACHED_BIT; for (u32 k = 0; k < p.memoryTypeCount; k++) if (r.memoryTypeBits >> k & 1 && (p.memoryTypes[k].propertyFlags & want) == want) { a.memoryTypeIndex = k; break; } vkAllocateMemory(device.device, &a, nullptr, &memory); vkBindBufferMemory(device.device, buffer, memory, 0); vkMapMemory(device.device, memory, 0, VK_WHOLE_SIZE, 0, (void**)&data);
    }
    to_layout(i, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT); VkBufferImageCopy c{}; c.imageSubresource = { depth ? (VkImageAspectFlags)VK_IMAGE_ASPECT_DEPTH_BIT : i.aspects, 0, 0, 1 }; c.imageExtent = { i.width, i.height, 1 }; vkCmdCopyImageToBuffer(commands(), i.image, i.layout, buffer, 1, &c); wait_done(submit());
    std::vector<u8> rgb((size_t)i.width * i.height * 3); size_t n = (size_t)i.width * i.height; auto cut = [](float x) { return (u8)(std::clamp(x, 0.0f, 1.0f) * 255 + 0.5f); };
    if (depth) { std::vector<float> z(n); float lo = 1, hi = 0; for (size_t k = 0; k < n; k++) { u32 x; memcpy(&x, data + k * bytes, bytes); if (bytes == 2) x &= 0xFFFF; z[k] = i.format == VK_FORMAT_D16_UNORM ? x / 65535.f : i.format == VK_FORMAT_D24_UNORM_S8_UINT || i.format == VK_FORMAT_X8_D24_UNORM_PACK32 ? (x & 0xFFFFFF) / 16777215.f : *(float*)&x; if (z[k] < 1) { lo = std::min(lo, z[k]); hi = std::max(hi, z[k]); } } for (size_t k = 0; k < n; k++) rgb[k * 3] = rgb[k * 3 + 1] = rgb[k * 3 + 2] = z[k] >= 1 ? 255 : cut((z[k] - lo) / std::max(hi - lo, 1e-9f) * 0.9f); }
    else for (size_t k = 0; k < n; k++) { const u8* p = data + k * bytes; u8* o = &rgb[k * 3]; switch (i.format) { case VK_FORMAT_R8G8B8A8_UNORM: case VK_FORMAT_R8G8B8A8_SRGB: memcpy(o, p, 3); break; case VK_FORMAT_R16G16B16A16_SFLOAT: for (u32 e = 0; e < 3; e++) o[e] = cut(half(p[e * 2] | p[e * 2 + 1] << 8)); break; case VK_FORMAT_R32G32B32A32_SFLOAT: for (u32 e = 0; e < 3; e++) o[e] = cut(((const float*)p)[e]); break; case VK_FORMAT_R32_SFLOAT: o[0] = o[1] = o[2] = cut(*(const float*)p); break; case VK_FORMAT_R8_UNORM: o[0] = o[1] = o[2] = *p; break; case VK_FORMAT_R8G8_UNORM: o[0] = p[0]; o[1] = p[1]; break; case VK_FORMAT_R5G6B5_UNORM_PACK16: { u32 x = p[0] | p[1] << 8; o[0] = (u8)((x >> 11) * 255 / 31); o[1] = (u8)((x >> 5 & 63) * 255 / 63); o[2] = (u8)((x & 31) * 255 / 31); break; } default: o[0] = p[2]; o[1] = p[1]; o[2] = p[0]; } }
    png(name, i.width, i.height, rgb);
}

static std::string out; static bool passes, together; static u32 from = ~0u, until, pass_number, step; static std::string frame_name; static std::vector<std::string> names;
static void targets_now(const Bound& b, const std::string& what) { std::string base = out + "/" + frame_name + what; for (u32 i = 0; i < kTargets; i++) if (b.colour[i]) save(*b.colour[i], base + "_c" + std::to_string(i) + ".png"); if (b.depth) save(*b.depth, base + "_z.png"); }
static void watch(u32 what, const Bound& b) {
    char t[80]; u32 n = (u32)chip_stats.draws; if (what == 2) { if (passes) { std::string label; for (auto& x : names) label += "_" + x; snprintf(t, sizeof t, "_pass%02u_draw%03u", pass_number, n); targets_now(b, t + label); } pass_number++; return; }
    if (what == 0 && n - 1 >= from && n - 1 < until) { snprintf(t, sizeof t, "_draw%03u", n - 1); targets_now(b, t); } step++;
}
// --counts: the thread's own processor time, and its cycles and instructions outside the system where Linux gives them; middle values of all rounds after the first three. Scaled copies and what is done before labels are left out:
// in the game the picture effects (post_game.cpp) do that on the card, here the pictures go through memory
struct Counts { double cpu, cycles, instructions, wall, system; };
#ifdef __linux__
#include <linux/perf_event.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
static int counter(u64 what) { static_assert(sizeof(perf_event_attr) > 0); perf_event_attr e{}; e.type = PERF_TYPE_HARDWARE; e.size = sizeof e; e.config = what; e.exclude_kernel = e.exclude_hv = 1; return (int)syscall(SYS_perf_event_open, &e, 0, -1, -1, 0); }
static double in_system() { rusage u; getrusage(RUSAGE_THREAD, &u); return u.ru_stime.tv_sec * 1e3 + u.ru_stime.tv_usec / 1e3; }
static Counts counts_now() { static int c = counter(PERF_COUNT_HW_CPU_CYCLES), i = counter(PERF_COUNT_HW_INSTRUCTIONS); u64 x = 0, y = 0; if (c >= 0) (void)!read(c, &x, 8); if (i >= 0) (void)!read(i, &y, 8); timespec t, w; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t); clock_gettime(CLOCK_MONOTONIC, &w); return { t.tv_sec * 1e3 + t.tv_nsec / 1e6, x / 1e6, y / 1e6, w.tv_sec * 1e3 + w.tv_nsec / 1e6, in_system() }; }
#else
static Counts counts_now() { FILETIME a, b, k, u; GetThreadTimes(GetCurrentThread(), &a, &b, &k, &u); u64 c = 0; QueryThreadCycleTime(GetCurrentThread(), &c); auto n = [](FILETIME f) { return ((u64)f.dwHighDateTime << 32 | f.dwLowDateTime) / 1e4; }; return { n(k) + n(u), c / 1e6, 0, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(), n(k) }; }
#endif
static bool counting; static std::vector<Counts> rounds;
static void tell_counts(const std::string& name) {
    if (rounds.size() > 3) rounds.erase(rounds.begin(), rounds.begin() + 3); auto middle = [](double Counts::* m) { std::vector<double> v; for (auto& c : rounds) v.push_back(c.*m); std::sort(v.begin(), v.end()); return v[v.size() / 2]; };
    printf("%s: COUNTS of %zu rounds: %.3f ms of processor time, %.2f million cycles, %.2f million instructions, %.2f ms until sent, %.2f in the system\n", name.c_str(), rounds.size(), middle(&Counts::cpu), middle(&Counts::cycles), middle(&Counts::instructions), middle(&Counts::wall), middle(&Counts::system)); rounds.clear();
}
int main(int n, char** a) { if (const char* e = getenv("TMX_SCENE_PLACE")) sscanf(e, "%x:%u", &scene_place, &scene_pitch); if (const char* e = getenv("TMX_STRIPS"); e && *e == '1') strips_are_lost = true; if (const char* e = getenv("TMX_SHADOWS"); e && *e == '1') shadows_leave_nothing = true; if (const char* e = getenv("TMX_SMALL")) small_colours_stay = (u32)atoi(e);      // as a game that asks for it (gpu.h)
   
    std::vector<std::string> files; Settings set; set.window = false; set.vsync = false; u32 loop = 1, only = ~0u, program = ~0u, piece = 0, piece_bytes = 0; const char* piece_file = nullptr; const char* store = nullptr;
    for (int i = 1; i < n; i++) { std::string x = a[i]; auto next = [&] { return i + 1 < n ? a[++i] : a[0]; }; if (x == "--out") out = next(); else if (x == "--passes") passes = true; else if (x == "--draws") { std::string r = next(); from = (u32)atoi(r.c_str()); until = r.find(':') == r.npos ? from + 1 : (u32)atoi(r.c_str() + r.find(':') + 1); } else if (x == "--only") only = (u32)atoi(next()); else if (x == "--program") program = (u32)atoi(next()); else if (x == "--memory") { std::string r = next(); piece = (u32)strtoul(r.c_str(), nullptr, 16); piece_bytes = (u32)strtoul(r.c_str() + r.find(':') + 1, nullptr, 16); piece_file = next(); } else if (x == "--loop") loop = std::max(1, atoi(next())); else if (x == "--scale") set.scale = (float)atof(next()); else if (x == "--check") set.check = true; else if (x == "--shaders") store = next(); else if (x == "--quiet") quiet = true; else if (x == "--runs") together = true; else if (x == "--counts") counting = true; else if (x == "--tiles") tiles_in_main = true; else files.push_back(x); }
    if (files.empty()) { printf("replay [--out FOLDER] [--passes] [--draws A:B] [--only N] [--loop N] [--scale X] [--check] [--shaders FOLDER] FRAME.tmxf...\n"); return 2; } if (store) shader_store(store); if (!out.empty()) CreateDirectoryA(out.c_str(), nullptr); bool started = false; u32 said = 0; auto r = std::make_unique<Recording>(); static State* state;
    for (auto& name : files) {
        r = std::make_unique<Recording>(); if (!r->load(name.c_str())) { log("cannot read %s", name.c_str()); return 2; } if (started) chip_stop(); state = &r->state; State begin = r->state; chip_start(*state, set); if (!device.device) return 2; started = true; if (!out.empty()) chip_watch = watch; size_t slash = name.find_last_of("/\\"); frame_name = name.substr(slash == name.npos ? 0 : slash + 1); frame_name = frame_name.substr(0, frame_name.find('.'));
        struct Run { u32 method, step, n; size_t at; }; std::vector<Run> runs; std::vector<u32> raw; if (together) for (auto [m, x] : r->commands) {
            if (!runs.empty()) { Run& q = runs.back(); if (q.n < 2047 && m != 0x1808 && (q.n == 1 ? m == q.method || m == q.method + 4 : m == q.method + q.n * q.step)) { if (q.n == 1) q.step = m - q.method; q.n++; raw.push_back(_byteswap_ulong(x)); continue; } } runs.push_back({ m, 4, 1, raw.size() }); raw.push_back(_byteswap_ulong(x)); }
        std::vector<u32> queue; for (auto& q : runs) { queue.push_back(_byteswap_ulong(q.n << 18 | q.method | (q.step ? 0 : 0x40000000))); queue.insert(queue.end(), raw.begin() + (long long)q.at, raw.begin() + (long long)(q.at + q.n)); }
        double best = 1e9, best_record = 0, best_label = 0; auto since = [](std::chrono::steady_clock::time_point t) { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count(); }; ChipStats first{}, last{};
        for (u32 k = 0; k < loop; k++) {
            static u32 before[0x4000]; memcpy(before, begin.reg, sizeof before); chip_stats = {}; pass_number = 0; names.clear(); std::string word; bool in_name = false; double label = 0; auto t0 = std::chrono::steady_clock::now(); Shown shown{ LOCAL, r->screens[r->screen].offset, r->screens[r->screen].pitch, r->screens[r->screen].width, r->screens[r->screen].height };
            for (u32 i = 0; i < 0x4000; i++) if ((i << 2) < 0x180 || (i << 2) >= 0x2000 || (i << 2) == 0x1808 || (i << 2) == 0x1D94 || (i << 2) == 0x1800 || (i << 2) == 0x17C8 || (i << 2) == 0x1E98 || ((i << 2) >= 0xB80 && (i << 2) < 0xC00) || ((i << 2) >= 0x1F00 && (i << 2) < 0x1F80)) continue; else if (k && state->reg[i] != before[i]) chip_method(*state, i << 2, begin.reg[i]);   // a second round: the registers as at the start, without what acts
            if (k) { memcpy(state->program, begin.program, sizeof begin.program); memcpy(state->constants, begin.constants, sizeof begin.constants); state->reg[0x1E9C >> 2] = begin.reg[0x1E9C >> 2]; }
            const Counts c0 = counts_now(); Counts apart{}; auto act = [&](u32 m, u32 x) { const bool other = counting && (m == 0xC40C || m == 0x104 || m == 0x6C || m == 0x1D70 || m == 0x1D74); Counts o0; if (other) o0 = counts_now(); struct End { bool on; Counts &from, &to; ~End() { if (!on) return; Counts c = counts_now(); to = { to.cpu + c.cpu - from.cpu, to.cycles + c.cycles - from.cycles, to.instructions + c.instructions - from.instructions, to.wall + c.wall - from.wall, to.system + c.system - from.system }; } } end{ other, o0, apart }; chip_method(*state, m, x); if (m == 0x68) chip_waited(*state); if (m == 0x104 || m == 0x6C || m == 0x1D70 || m == 0x1D74) { auto w = std::chrono::steady_clock::now(); chip_before_label(*state); label += since(w); } else if (m == 0x1800) { u64 v; chip_report(*state, x >> 24, v); } else if (m == 0xE920 || m == 0xE924) chip_flip(*state, shown); };
            if (together) for (size_t r = 0; r < queue.size();) {       // as run_queue in gcm.cpp
                u32 headers, i; if (const u32 n = chip_run(*state, (const u8*)&queue[r], (u32)std::min<size_t>((queue.size() - r) * 4, 0x2000), ~0u, headers, i)) { r += n / 4; if (!i) continue; }
                const u32 h = _byteswap_ulong(queue[r]), n = h >> 18 & 0x7FF, step = h & 0x40000000 ? 0 : 4; for (u32 at = (h & 0xFFFC) + i * step; i < n; i++, at += step) { const u32 k = chip_values(*state, at, step, (const u8*)&queue[r + 1 + i], n - i); i += k; at += k * step; if (i == n) break; act(at & 0xFFFC, _byteswap_ulong(queue[r + 1 + i])); } r += 1 + n;
            }
            else for (auto [m, x] : r->commands) {
                if (m == 0x1808 && x && chip_stats.draws >= only) break;
                if (m == 0x1808 && x && chip_stats.draws == program && !k) {
                    TextureKind kinds[kTextures]{}; for (u32 i = 0; i < kTextures; i++) { TextureInfo t{}; if (texture_info(*state, i, false, t)) { kinds[i] = t.kind; printf("texture %u: format %X, %s %X, %ux%ux%u, %u levels, %s, pitch %u, vulkan %d, control %X %X %X %X\n", i, t.chip_format, t.space == LOCAL ? "local" : "main", t.offset, t.width, t.height, t.depth, t.levels, t.linear ? "linear" : "swizzled", t.pitch, (int)t.format, (*state)(0x1A04 + i * 0x20), (*state)(0x1A08 + i * 0x20), (*state)(0x1A10 + i * 0x20), (*state)(0x1A14 + i * 0x20));
                        if (!out.empty()) { std::vector<TextureLevel> l; const std::vector<u8> d = decode_texture(*state, t, l); if (!l.empty()) if (FILE* f = fopen((out + "/texture" + std::to_string(i) + "_" + std::to_string(t.width) + "x" + std::to_string(t.height) + "x" + std::to_string(t.depth) + "_" + std::to_string(l[0].row_bytes) + ".raw").c_str(), "wb")) { fwrite(d.data() + l[0].at, 1, (size_t)l[0].row_bytes * l[0].rows * t.depth, f); fclose(f); } } } }
                    for (u32 pc = 0; pc < kProgram; pc++) if (const u32* w = state->program[pc]; (w[1] >> 27) >= 8 && (w[1] >> 27) <= 12 || (w[1] >> 27) >= 15 && (w[1] >> 27) <= 18) printf("jump at %u: kind %u, %08X %08X %08X %08X, target %u\n", pc, w[1] >> 27, w[0], w[1], w[2], w[3], (w[2] & 63) << 3 | w[3] >> 29);
                    printf("%s\n%s\n", translate_vertex(*state).glsl.c_str(), translate_fragment(*state, kinds).glsl.c_str());
                    { const FragmentShader& f = translate_fragment(*state, kinds); static float c[512][4]; fragment_constants(*state, f, c); for (size_t k = 0; k < f.constants.size(); k++) printf("c[%zu] = %g %g %g %g\n", k, c[k][0], c[k][1], c[k][2], c[k][3]); }
                    { const std::string g = translate_vertex(*state).glsl; for (u32 k = 0; k < 512; k++) if (g.find("c[" + std::to_string(k) + "].") != std::string::npos) { float v[4]; memcpy(v, state->constants[k], 16); printf("vertex c[%u] = %g %g %g %g\n", k, v[0], v[1], v[2], v[3]); } }
                }
                if (m == 0x100) { if ((x >> 16) == 0x6875) { in_name = true; word.clear(); } else if (!x) { if (!names.empty() && !in_name) names.pop_back(); } if (in_name && (x >> 16) != 0x6875) { bool end = false; for (int b = 24; b >= 0; b -= 8) { char ch = (char)(x >> b); if (!ch) { end = true; break; } word += isalnum((u8)ch) || ch == '-' ? ch : '.'; } if (end) { in_name = false; names.push_back(word); } } } else if (in_name) { in_name = false; names.push_back(word); }
                chip_method(*state, m, x); if (m == 0x68) chip_waited(*state); if (m == 0x104 || m == 0x6C || m == 0x1D70 || m == 0x1D74) { auto w = std::chrono::steady_clock::now(); chip_before_label(*state); label += since(w); } else if (m == 0x1800) { u64 v; chip_report(*state, x >> 24, v); if (!quiet) printf("report %X: %llu pixels\n", x & 0xFFFFFF, v); } else if (m == 0xE920 || m == 0xE924) chip_flip(*state, shown);
            }
            u64 number = submit(); if (counting) { Counts c = counts_now(); rounds.push_back({ c.cpu - c0.cpu - apart.cpu, c.cycles - c0.cycles - apart.cycles, c.instructions - c0.instructions - apart.instructions, c.wall - c0.wall - apart.wall, c.system - c0.system - apart.system }); } double recorded = since(t0) - label; wait_done(number); double ms = since(t0); if (ms < best) { best = ms; best_record = recorded; best_label = label; } last = chip_stats; if (!k) first = last;
        }
        if (counting) { tell_counts(frame_name); static Statistics z; const Statistics& y = statistics; const double n = loop; const MirrorStats& o = mirror_stats; printf("%s: MIRROR a round: %.0f pieces there, %.0f not, %.0f pages copied; %llu places\n", frame_name.c_str(), o.found / n, o.left / n, o.copied / n, o.places); printf("%s: WORK a round: %.0f passes, %.0f barriers, %.0f submits, %.0f transfers, %.0f loads, %.0f stores, %.0f textures sent, %.2f MB hashed, %.0f ring waits, memory asked %.0f times\n", frame_name.c_str(), (y.passes - z.passes) / n, (y.barriers - z.barriers) / n, (y.submits - z.submits) / n, (y.transfers - z.transfers) / n, (y.loads - z.loads) / n, (y.stores - z.stores) / n, (y.uploads - z.uploads) / n, (y.hashed - z.hashed) / n / 1048576, (y.ring_waits - z.ring_waits) / n, (y.asked - z.asked) / n); z = y; } const ChipStats& s = last; printf("%s: draws %llu skipped %llu lost %llu empty %llu clears %llu passes %llu blits %llu copies %llu by_cpu %llu inlines %llu queries %llu reports %llu waits %llu syncs %llu written_back %llu unknown %llu bad_shaders %llu\n", frame_name.c_str(), s.draws, s.skipped, s.lost, s.empty, s.clears, s.passes, s.blits, s.copies, s.by_cpu, s.inlines, s.queries, s.reports, s.waits, s.syncs, s.written_back, s.unknown, s.bad_shaders);
        printf("%s: first time: shaders %.1f million ticks, pipelines %.1f\n", frame_name.c_str(), first.translating / 1e6, first.making / 1e6);
        printf("%s: pipelines %llu binds %llu descriptors %llu texture_binds %llu vertex_keys %llu fragment_keys %llu vertices %.2f MB indices %.2f MB, best of %u: %.2f ms (recording %.2f, giving memory back %.2f)\n", frame_name.c_str(), s.pipelines, s.binds, s.descriptors, s.texture_binds, s.vertex_keys, s.fragment_keys, s.vertex_bytes / 1048576.0, s.index_bytes / 1048576.0, loop, best, best_record, best_label); said += (u32)(s.unknown + s.bad_shaders);
        if (!out.empty() && !screenshot({ LOCAL, r->screens[r->screen].offset, r->screens[r->screen].pitch, r->screens[r->screen].width, r->screens[r->screen].height }, (out + "/" + frame_name + ".png").c_str())) log("no picture of the screen of %s", frame_name.c_str()); fflush(stdout);
    }
    if (piece_file) { std::vector<u8> b(piece_bytes); state->memory->read(MAIN, piece, b.data(), piece_bytes); if (FILE* f = fopen(piece_file, "wb")) { fwrite(b.data(), 1, b.size(), f); fclose(f); } }
    chip_stop(); vkDestroyBuffer(device.device, buffer, nullptr); vkFreeMemory(device.device, memory, nullptr); device_stop(); return said ? 1 : 0;
}
