// Pipelines and the shaders in them: see pipes.h.
#include "pipes.h"
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <thread>
#include <unordered_set>
#include "rsx.h"
#pragma clang diagnostic ignored "-Wmissing-field-initializers"
namespace tmx::rt { void log(const char* format, ...); double seconds(); }
namespace tmx::rt::gpu {
PipeStats pipe_stats;
bool raw_program(const State& s, bool fragment, u64 code, std::vector<u8>& text);      // shaders.cpp: the program that is set now, as in a file
u64 bare_code(const u8* p, size_t bytes, bool fragment, size_t& length);      // shaders.cpp: vertex_code or fragment_code of the program that would begin at p in one of the game's files, and its length; 0: none can begin there
namespace {
#include "pictures.inc"                                               // kStates: the list that game.txt names (made by tools/shader_states.py), or an empty one. build/made, by tools/game_file.py: a list that is named and not there stops the build
struct Bytes { template <class T> size_t operator()(const T& k) const { const u64* p = (const u64*)&k; u64 h = 0x9E3779B97F4A7C15ull; for (size_t i = 0; i < sizeof k / 8; i++) { h = (h ^ p[i]) * 0xD6E8FEB86659FD93ull; h ^= h >> 32; } return (size_t)h; } };
using Clock = std::chrono::steady_clock;

// ---- what there is. `table` guards the maps; what they point to stays where it is
struct General { u64 code; const Program* program; u32 clip; std::mutex lock; std::atomic<VkPipeline> made{ VK_NULL_HANDLE }; std::atomic<bool> tried{ false }; FragmentShader info; };      // the library of one program
SRWLOCK table = SRWLOCK_INIT; struct Read { Read() { AcquireSRWLockShared(&table); } ~Read() { ReleaseSRWLockShared(&table); } }; struct Write { Write() { AcquireSRWLockExclusive(&table); } ~Write() { ReleaseSRWLockExclusive(&table); } };
std::unordered_map<u64, std::unique_ptr<VertexPart>> vertex_parts; std::unordered_map<u64, std::unique_ptr<FragmentPart>> fragment_parts; std::unordered_map<PipeKey, std::unique_ptr<Pipe>, Bytes> pipes;
std::unordered_map<u64, std::unique_ptr<General>> generals; std::vector<Program> programs; std::unordered_map<u64, const Program*> by_code[2];                       // programs by vertex_code, by fragment_code + control; filled before the threads start
std::vector<Program> met; std::unordered_set<u64> met_numbers; bool met_new;                          // programs that draws have used and that were in none of the game's files (packed ones, without a head): kept on this PC in "programs_met", so that the next start can prepare the learned states with them
std::vector<Recipe> recipes; std::unordered_set<Recipe, Bytes> known; std::vector<Recipe> learned; std::unordered_map<PipeKey, VkPipeline, Bytes> outputs;           // outputs: the end of linked pipelines, only the graphics thread uses it
VkPipeline inputs[3]; General nothing; FragmentPart* clear_fs; VertexPart* clear_vs; VkPipelineLayout clears; VkPipelineCache late_cache; VkFormat depth24; VkPhysicalDeviceFeatures can;
bool libraries, dynamic_raster, step_done, preparing; enum { AUTO, PLAIN, GENERAL } mode;                          // TMX_PIPES=plain: without general shaders; general: only those, unlisted: as if the list that goes with the port were empty; fixed: polygon mode and depth clamp are not dynamic; for tests
PFN_vkCmdSetPolygonModeEXT set_polygon; PFN_vkCmdSetDepthClampEnableEXT set_clamp;

// ---- threads
struct Place { State s; TextMemory text; };                           // where a program is put to be translated
std::vector<std::thread> pool; std::mutex work_lock; std::condition_variable work_there; std::deque<Pipe*> wanted; std::deque<std::function<void(Place&)>> jobs; size_t busy; std::atomic<bool> ending, saving, halted; u32 keep_threads; Clock::time_point began; bool filled; u64 saved_at, flips;
void low_priority() { SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL); }

// ---- modules
VkShaderModule module(Module& m) {                                    // by whichever thread comes first
    if (VkShaderModule x = m.made.load()) return x; std::lock_guard l(m.lock); if (VkShaderModule x = m.made.load()) return x; if (m.bad) return VK_NULL_HANDLE; std::string error; std::vector<u32> code = compile(m.glsl, m.vertex ? VK_SHADER_STAGE_VERTEX_BIT : VK_SHADER_STAGE_FRAGMENT_BIT, &error);
    if (code.empty()) { log("rsx: %s shader %016llX does not compile: %.300s", m.vertex ? "vertex" : "fragment", m.key, error.c_str()); chip_stats.bad_shaders++; m.bad = true; return VK_NULL_HANDLE; }
    VkShaderModuleCreateInfo i{ VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO }; i.codeSize = code.size() * 4; i.pCode = code.data(); VkShaderModule x = VK_NULL_HANDLE; if (vkCreateShaderModule(device.device, &i, nullptr, &x)) m.bad = true; m.made = x; m.glsl = {}; return x;
}
template <class Part, class Info> Part* part(std::unordered_map<u64, std::unique_ptr<Part>>& all, u64 key, bool vertex, const Info& info) {
    { Read r; if (auto i = all.find(key); i != all.end()) return i->second.get(); } auto p = std::make_unique<Part>(); p->info = info(); if constexpr (requires { p->text; }) p->text = p->info.glsl; p->module.glsl = std::move(p->info.glsl); p->info.glsl = {}; p->module.vertex = vertex; p->module.key = key;
    if (p->module.glsl.starts_with("#error")) { log("rsx: %s program %016llX: %.200s", vertex ? "vertex" : "fragment", key, p->module.glsl.c_str()); chip_stats.bad_shaders++; p->module.bad = true; } Write w; auto [i, fresh] = all.try_emplace(key); if (fresh) i->second = std::move(p); return i->second.get();
}

// ---- pipelines
VkBlendFactor blend_factor(u32 x) {
    switch (x) { case 0: return VK_BLEND_FACTOR_ZERO; case 1: return VK_BLEND_FACTOR_ONE; case 0x300: return VK_BLEND_FACTOR_SRC_COLOR; case 0x301: return VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR; case 0x302: return VK_BLEND_FACTOR_SRC_ALPHA; case 0x303: return VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    case 0x304: return VK_BLEND_FACTOR_DST_ALPHA; case 0x305: return VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA; case 0x306: return VK_BLEND_FACTOR_DST_COLOR; case 0x307: return VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR; case 0x308: return VK_BLEND_FACTOR_SRC_ALPHA_SATURATE;
    case 0x8001: return VK_BLEND_FACTOR_CONSTANT_COLOR; case 0x8002: return VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_COLOR; case 0x8003: return VK_BLEND_FACTOR_CONSTANT_ALPHA; case 0x8004: return VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_ALPHA; }
    static bool said; if (!said) { said = true; log("rsx: blend factor %X is not known", x); } return VK_BLEND_FACTOR_ONE;
}
VkBlendOp blend_op(u32 x) {
    switch (x) { case 0: case 0x8006: case 0xF006: case 0xF007: return VK_BLEND_OP_ADD; case 0x8007: return VK_BLEND_OP_MIN; case 0x8008: return VK_BLEND_OP_MAX; case 0x800A: return VK_BLEND_OP_SUBTRACT; case 0x800B: case 0xF005: return VK_BLEND_OP_REVERSE_SUBTRACT; }
    static bool said; if (!said) { said = true; log("rsx: blend equation %X is not known", x); } return VK_BLEND_OP_ADD;
}
const VkDynamicState kDynamic[] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_LINE_WIDTH, VK_DYNAMIC_STATE_DEPTH_BIAS, VK_DYNAMIC_STATE_BLEND_CONSTANTS, VK_DYNAMIC_STATE_DEPTH_BOUNDS, VK_DYNAMIC_STATE_STENCIL_COMPARE_MASK, VK_DYNAMIC_STATE_STENCIL_WRITE_MASK, VK_DYNAMIC_STATE_STENCIL_REFERENCE,
    VK_DYNAMIC_STATE_CULL_MODE, VK_DYNAMIC_STATE_FRONT_FACE, VK_DYNAMIC_STATE_PRIMITIVE_TOPOLOGY, VK_DYNAMIC_STATE_PRIMITIVE_RESTART_ENABLE, VK_DYNAMIC_STATE_DEPTH_TEST_ENABLE, VK_DYNAMIC_STATE_DEPTH_WRITE_ENABLE, VK_DYNAMIC_STATE_DEPTH_COMPARE_OP, VK_DYNAMIC_STATE_DEPTH_BOUNDS_TEST_ENABLE, VK_DYNAMIC_STATE_STENCIL_TEST_ENABLE, VK_DYNAMIC_STATE_STENCIL_OP, VK_DYNAMIC_STATE_DEPTH_BIAS_ENABLE,
    VK_DYNAMIC_STATE_POLYGON_MODE_EXT, VK_DYNAMIC_STATE_DEPTH_CLAMP_ENABLE_EXT };                      // the last two only in general parts
enum : u32 { INPUT = VK_GRAPHICS_PIPELINE_LIBRARY_VERTEX_INPUT_INTERFACE_BIT_EXT, BEFORE = VK_GRAPHICS_PIPELINE_LIBRARY_PRE_RASTERIZATION_SHADERS_BIT_EXT, PIXELS = VK_GRAPHICS_PIPELINE_LIBRARY_FRAGMENT_SHADER_BIT_EXT, OUTPUT = VK_GRAPHICS_PIPELINE_LIBRARY_FRAGMENT_OUTPUT_INTERFACE_BIT_EXT };
static bool says() { static const bool on = [] { const char* e = getenv("TMX_PIPE_SAYS"); return e && atoi(e); }(); return on; }
static void say_pipeline(VkPipeline p, u64 vertex, u64 fragment) {       // TMX_PIPE_SAYS=1: the driver's numbers for a finished pipeline, scratch memory of its programs above all
    static const auto parts = (PFN_vkGetPipelineExecutablePropertiesKHR)vkGetDeviceProcAddr(device.device, "vkGetPipelineExecutablePropertiesKHR"); static const auto numbers = (PFN_vkGetPipelineExecutableStatisticsKHR)vkGetDeviceProcAddr(device.device, "vkGetPipelineExecutableStatisticsKHR"); if (!parts || !numbers) return;
    VkPipelineInfoKHR i{ VK_STRUCTURE_TYPE_PIPELINE_INFO_KHR }; i.pipeline = p; u32 n = 0; parts(device.device, &i, &n, nullptr); std::vector<VkPipelineExecutablePropertiesKHR> e(n, { VK_STRUCTURE_TYPE_PIPELINE_EXECUTABLE_PROPERTIES_KHR }); parts(device.device, &i, &n, e.data());
    for (u32 k = 0; k < n; k++) { VkPipelineExecutableInfoKHR x{ VK_STRUCTURE_TYPE_PIPELINE_EXECUTABLE_INFO_KHR }; x.pipeline = p; x.executableIndex = k; u32 m = 0; numbers(device.device, &x, &m, nullptr); std::vector<VkPipelineExecutableStatisticKHR> v(m, { VK_STRUCTURE_TYPE_PIPELINE_EXECUTABLE_STATISTIC_KHR }); numbers(device.device, &x, &m, v.data());
        std::string s; for (auto& y : v) { char t[400]; snprintf(t, sizeof t, ", %s %.6g", y.name, y.format == VK_PIPELINE_EXECUTABLE_STATISTIC_FORMAT_FLOAT64_KHR ? y.value.f64 : y.format == VK_PIPELINE_EXECUTABLE_STATISTIC_FORMAT_BOOL32_KHR ? (double)y.value.b32 : (double)y.value.u64); s += t; } log("pipeline %016llX %016llX %s%s", vertex, fragment, e[k].name, s.c_str()); }
}
VkPipeline make_pipeline(const PipeKey& k, VkShaderModule vs, VkShaderModule fs, VkPipelineLayout layout, VkPipelineCache cache, u32 only = 0) {       // only: one part of a pipeline, a library
    VkPipelineShaderStageCreateInfo stage[2]; u32 stages = 0; for (int f = 0; f < 2; f++) if (VkShaderModule m = f ? fs : vs) { stage[stages] = { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO }; stage[stages].stage = f ? VK_SHADER_STAGE_FRAGMENT_BIT : VK_SHADER_STAGE_VERTEX_BIT; stage[stages].module = m; stage[stages++].pName = "main"; }
    VkPipelineVertexInputStateCreateInfo input{ VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO }; VkPipelineInputAssemblyStateCreateInfo assembly{ VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO }; assembly.topology = (VkPrimitiveTopology)k.topology;
    VkPipelineViewportStateCreateInfo view{ VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO }; view.viewportCount = view.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo raster{ VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO }; raster.polygonMode = (VkPolygonMode)k.polygon; raster.depthClampEnable = k.clamp; raster.lineWidth = 1;
    VkPipelineMultisampleStateCreateInfo multi{ VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO }; multi.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo depth{ VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO }; VkPipelineColorBlendAttachmentState a[8]{};
    for (u32 i = 0; i < k.targets; i++) {
        a[i].colorWriteMask = k.mask[i]; a[i].blendEnable = k.blend[i]; if (!k.blend[i]) continue;
        a[i].srcColorBlendFactor = blend_factor(k.factors & 0xFFFF); a[i].srcAlphaBlendFactor = blend_factor(k.factors >> 16); a[i].dstColorBlendFactor = blend_factor(k.factors2 & 0xFFFF); a[i].dstAlphaBlendFactor = blend_factor(k.factors2 >> 16); a[i].colorBlendOp = blend_op(k.equations & 0xFFFF); a[i].alphaBlendOp = blend_op(k.equations >> 16);
    }
    VkPipelineColorBlendStateCreateInfo blend{ VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO }; blend.attachmentCount = k.targets; blend.pAttachments = a; blend.logicOpEnable = k.logic >> 4; blend.logicOp = (VkLogicOp)(k.logic & 15);
    VkPipelineDynamicStateCreateInfo dynamic{ VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO }; dynamic.dynamicStateCount = (u32)std::size(kDynamic) - (only && dynamic_raster ? 0 : 2); dynamic.pDynamicStates = kDynamic;
    VkPipelineRenderingCreateInfo targets{ VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO }; if (!only || only == OUTPUT) { targets.colorAttachmentCount = k.targets; targets.pColorAttachmentFormats = (const VkFormat*)k.formats; targets.depthAttachmentFormat = (VkFormat)k.depth_format; targets.stencilAttachmentFormat = (VkFormat)k.stencil_format; }
    VkGraphicsPipelineLibraryCreateInfoEXT part{ VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_LIBRARY_CREATE_INFO_EXT }; part.flags = only; if (only) targets.pNext = &part; auto in = [&](u32 bit) { return !only || only == bit; };
    VkGraphicsPipelineCreateInfo i{ VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &targets }; i.flags = only ? VK_PIPELINE_CREATE_LIBRARY_BIT_KHR : says() ? VK_PIPELINE_CREATE_CAPTURE_STATISTICS_BIT_KHR : 0; i.stageCount = stages; i.pStages = stages ? stage : nullptr; i.pDynamicState = &dynamic; if (in(BEFORE) || in(PIXELS)) i.layout = layout;
    if (in(INPUT)) { i.pVertexInputState = &input; i.pInputAssemblyState = &assembly; } if (in(BEFORE)) { i.pViewportState = &view; i.pRasterizationState = &raster; } if (in(PIXELS)) i.pDepthStencilState = &depth; if (in(PIXELS) || in(OUTPUT)) i.pMultisampleState = &multi; if (in(OUTPUT)) i.pColorBlendState = &blend;
    VkPipeline p = VK_NULL_HANDLE; if (VkResult r = vkCreateGraphicsPipelines(device.device, cache, 1, &i, nullptr, &p)) { log("rsx: a pipeline cannot be made (%d), shaders %016llX %016llX%s", (int)r, k.vertex, k.fragment, only ? ", a general part" : ""); return VK_NULL_HANDLE; } if (!only && says()) say_pipeline(p, k.vertex, k.fragment); return p;
}
// The exact pipeline. false: somebody else makes it
bool make_exact(Pipe& p, VkPipelineCache cache) {
    u32 was = Pipe::NOTHING; if (!p.exact.compare_exchange_strong(was, Pipe::MAKING)) return false; VkShaderModule v = ending ? VK_NULL_HANDLE : module(p.vs->module), f = ending ? VK_NULL_HANDLE : module(p.fs->module); const bool enough = ending; VkPipeline x = v && f && !enough ? make_pipeline(p.key, v, f, p.key.vertex || p.key.fragment ? device.pipeline_layout : clears, cache) : VK_NULL_HANDLE;
    if (x) p.now.store(x, std::memory_order_release); p.exact = x ? Pipe::THERE : enough ? Pipe::NOTHING : Pipe::IMPOSSIBLE; p.exact.notify_all(); return true;
}
Pipe* entry(const PipeKey& k, VertexPart* vs, FragmentPart* fs) { { Read r; if (auto i = pipes.find(k); i != pipes.end()) return i->second.get(); } auto p = std::make_unique<Pipe>(); p->key = k; p->vs = vs; p->fs = fs; Write w; auto [i, fresh] = pipes.try_emplace(k); if (fresh) i->second = std::move(p); return i->second.get(); }

// ---- general parts
u64 mixed(u64 code, u64 more) { u64 h = (code ^ more * 0xD6E8FEB86659FD93ull) * 0xA0761D6478BD642Full; return h ^ h >> 32; }
u64 vertex_number(const State& s) { u32 a, u; return mixed(vertex_code(s, a, u), 1); } u64 fragment_number(const State& s) { u32 a, u; return mixed(fragment_code(s, u, a), 2 | (u64)(s(0x1D60) & 0x4E) << 8); }
VkPipeline general(General& g, bool vertex, const State& s, VkPipelineCache cache) {   // s: the program and its registers
    if (VkPipeline x = g.made.load()) return x; std::lock_guard l(g.lock); if (g.tried) return g.made; Module m; m.vertex = vertex; m.key = g.code; if (vertex) m.glsl = general_vertex(s).glsl; else { g.info = general_fragment(s); m.glsl = std::move(g.info.glsl); } PipeKey k{}; k.vertex = k.fragment = g.code; k.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    if (ending) return VK_NULL_HANDLE; if (VkShaderModule x = module(m)) { if (!ending) g.made = make_pipeline(k, vertex ? x : VK_NULL_HANDLE, vertex ? VK_NULL_HANDLE : x, device.pipeline_layout, cache, vertex ? BEFORE : PIXELS); vkDestroyShaderModule(device.device, x, nullptr); } g.tried = true; return g.made;
}
General* general_of(u64 number, const Program* p, u32 clip) { { Read r; if (auto i = generals.find(number); i != generals.end()) return i->second.get(); } auto g = std::make_unique<General>(); g->code = number; g->program = p; g->clip = clip; Write w; auto [i, fresh] = generals.try_emplace(number); if (fresh) i->second = std::move(g); return i->second.get(); }
General* there(u64 number) { Read r; auto i = generals.find(number); return i == generals.end() ? nullptr : i->second.get(); }
// A pipeline at once, out of parts that exist. false: some do not
bool link(Pipe& p, const State& s, std::span<const TextureKind, kTextures> kinds) {
    if (!libraries || (!p.key.vertex && !p.key.fragment) || s(0x1FF8) || s(0x142C) || s(0x8CC) || s(0x368) == 0x1D00 || (s(0x1808) == 1 && s(0x1EE8) & 1) || p.vs->info.textures || (!dynamic_raster && (p.key.polygon || p.key.clamp))) return false; Ticks t{ (u64&)pipe_stats.linking };
    const FragmentShader& f = p.fs->info; bool empty = !f.colours && !f.writes_depth && !f.discards; u64 vn = mixed(vertex_number(s), s(0x1478)), fn = empty ? 0 : fragment_number(s); General *v = there(vn), *g = empty ? &nothing : there(fn);
    if (mode == GENERAL) { if (!v) v = general_of(vn, nullptr, s(0x1478)); if (!g) g = general_of(fn, nullptr, 0); } if (!v || !g) return false; if ((!v->made || !g->made) && !step_done && mode != GENERAL) return false;       // never made on this PC: the exact one costs no more
    VkPipeline parts[4]{ inputs[p.key.topology == VK_PRIMITIVE_TOPOLOGY_POINT_LIST ? 0 : p.key.topology == VK_PRIMITIVE_TOPOLOGY_LINE_LIST ? 1 : 2], general(*v, true, s, device.cache), general(*g, false, s, device.cache) }; if (!parts[1] || !parts[2] || (!empty && !general_fits(g->info, kinds))) return false;
    PipeKey k = p.key; k.vertex = k.fragment = 0; k.topology = k.polygon = k.clamp = 0; auto [o, fresh] = outputs.try_emplace(k); if (fresh) o->second = make_pipeline(k, VK_NULL_HANDLE, VK_NULL_HANDLE, VK_NULL_HANDLE, VK_NULL_HANDLE, OUTPUT); if (!(parts[3] = o->second)) return false;
    VkPipelineLibraryCreateInfoKHR l{ VK_STRUCTURE_TYPE_PIPELINE_LIBRARY_CREATE_INFO_KHR }; l.libraryCount = 4; l.pLibraries = parts; VkGraphicsPipelineCreateInfo i{ VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &l }; i.layout = device.pipeline_layout; if (vkCreateGraphicsPipelines(device.device, VK_NULL_HANDLE, 1, &i, nullptr, &p.linked)) { p.linked = VK_NULL_HANDLE; return false; }
    VkPipeline none = VK_NULL_HANDLE; p.now.compare_exchange_strong(none, p.linked); pipe_stats.linked++; return true;
}

// ---- the list
static std::atomic<u32> no_vertex, no_fragment, no_key, not_possible;     // why a state of the list was not made
void prepare_recipe(const Recipe& r, Place& w, VkPipelineCache cache) {
    PipeKey k; TextureKind kinds[kTextures]; const Program *v = nullptr, *f = nullptr; if (r.vertex || r.fragment) { auto i = by_code[0].find(r.vertex), j = by_code[1].find(mixed(r.fragment, r.control)); if (i == by_code[0].end() || j == by_code[1].end()) { (i == by_code[0].end() ? no_vertex : no_fragment)++; return; } v = i->second; f = j->second; }
    if (!key_of(r, v, f, w.s, w.text.text, kinds, k)) { no_key++; return; } std::span<const TextureKind, kTextures> all(kinds); Pipe* p = v ? entry(k, part(vertex_parts, k.vertex, true, [&] { return translate_vertex(w.s); }), part(fragment_parts, k.fragment, false, [&] { return translate_fragment(w.s, all); })) : entry(k, clear_vs, clear_fs); make_exact(*p, cache); if (p->exact != Pipe::IMPOSSIBLE) pipe_stats.prepared++; else not_possible++;          // two states may be one pipeline
}
void prepare_general(General& g, Place& w, VkPipelineCache cache) { place_program(w.s, *g.program, w.text.text); general_registers(w.s, *g.program, g.clip); if (general(g, !g.program->fragment, w.s, cache)) pipe_stats.prepared++; }
u32 clip_outputs(const Program& p) { for (size_t i = 0; i < p.text.size(); i += 16) { const u8* w = &p.text[i]; u32 d = (u32)w[12] << 24 | w[13] << 16 | w[14] << 8 | w[15]; if ((d >> 2 & 31) == 5 && d >> 13 & 0xE) return 1; } return 0; }          // writes a distance to the first user clip plane
std::vector<std::string> program_files, folders;
void number_programs(Place& s) {
    Write w; by_code[0].clear(); by_code[1].clear();
    for (const Program& p : programs) { place_program(s.s, p, s.text.text); if (p.fragment) s.s.reg[0x1D60 >> 2] = p.control(); u32 a, u; if (p.fragment) by_code[1].try_emplace(mixed(fragment_code(s.s, u, a), p.control() & 0x4E), &p); else by_code[0].try_emplace(vertex_code(s.s, a, u), &p); }
}
// Some games keep their programs without Cg's head, so nothing says where one begins. The states name them by their numbers: whatever is still missing is looked for at every place of the game's own programs where one could begin
// A game that packs its files can say where they lie (kPlaces, made by tools/program_places.py): those places are looked at first, and nothing is searched if they have everything.
// (as the whole search takes seconds, what was in none of the files is noted and not looked for again until the files change). `step` is asked while it goes on and may say false: stop; then nothing is kept
void save_met(); bool programs_added; size_t own_programs;                               // own_programs: how many of `programs` are the game's files'; behind them lie those met in play
bool find_bare(u32 threads, const std::function<bool()>& step, const std::unordered_set<u64> (&kept)[2], bool late) {      // kept: numbers of programs met in play before: they are there, whatever the game's files say. late: somebody plays already, `programs` stays as it is: what is found counts as met in play and is there at the next start
    std::unordered_set<u64> vertex; std::unordered_map<u64, std::vector<u32>> fragment; for (const Recipe& r : recipes) { if (r.vertex && !by_code[0].count(r.vertex) && !kept[0].count(r.vertex)) vertex.insert(r.vertex); if (const u64 x = mixed(r.fragment, r.control); r.fragment && !by_code[1].count(x) && !kept[1].count(x)) { auto& v = fragment[r.fragment]; if (std::find(v.begin(), v.end(), r.control) == v.end()) v.push_back(r.control); } }
    const size_t all = vertex.size() + fragment.size(); if (!all || program_files.empty()) return false; auto t = Clock::now(); std::vector<std::vector<u8>> files; u64 mark = mixed(0x42415245 ^ std::size(kPlaces), 0x504C4143); std::atomic<bool> stop{ false };
    for (auto& name : program_files) { const std::filesystem::path path((const char8_t*)name.c_str()); std::error_code e; mark = mixed(mark ^ std::filesystem::file_size(path, e), mark >> 7); mark = mixed(mark ^ (u64)std::filesystem::last_write_time(path, e).time_since_epoch().count(), mark >> 7); }
    std::unordered_set<u64> gone; std::vector<u32> w; if (stored("missing", w) && w.size() >= 2 && ((u64)w[1] << 32 | w[0]) == mark) for (size_t k = 2; k + 1 < w.size(); k += 2) gone.insert((u64)w[k + 1] << 32 | w[k]);
    auto note = [](u64 code, bool f) { return mixed(code, f ? 2 : 1); }; bool fresh = false; for (u64 x : vertex) fresh |= !gone.count(note(x, false)); for (auto& [x, c] : fragment) fresh |= !gone.count(note(x, true)); if (!fresh) return false;
    struct Hit { size_t file, at, bytes; u64 code; bool fragment; }; std::vector<Hit> hits; std::unordered_set<u64> placed; if (kPlaces[0].file) {
        std::unordered_map<std::string, std::vector<u32>> places; for (auto& p : kPlaces) places[p.file].push_back(p.at); for (auto& [name, v] : places) std::sort(v.begin(), v.end()); std::string now; std::vector<u8> d; constexpr size_t kMost = 1024 * 16;
        auto look = [&] { if (now.empty()) return; for (u32 at : places[now]) { size_t n; if (at + 16 <= d.size()) for (int f = 0; f < 2; f++) if (u64 code = bare_code(&d[at], std::min(d.size() - at, kMost), f, n); code && (f ? fragment.count(code) != 0 : vertex.count(code) != 0) && placed.insert(note(code, f)).second) { files.emplace_back(d.begin() + at, d.begin() + (ptrdiff_t)(at + n)); hits.push_back({ files.size() - 1, 0, n, code, f != 0 }); break; } } now.clear(); d.clear(); };
        for (auto& a : archives_below(folders)) { std::string why; if (!read_archive(a, [&](const std::string& n) { return places.count(n) != 0; }, [&](const std::string& n, u64, const u8* p, size_t k) { if (n != now) { look(); now = n; } if (d.size() < places[n].back() + kMost) d.insert(d.end(), p, p + k); if (step && !step()) stop = true; return !stop && !ending; }, &why)) log("shaders: %s", why.c_str()); if (stop || ending) return false; look(); if (placed.size() == all) break; }
    }
    const size_t from_places = files.size(); if (placed.size() < all) for (auto& name : program_files) if (FILE* f = _wfopen(std::filesystem::path((const char8_t*)name.c_str()).c_str(), L"rb")) { auto& d = files.emplace_back(); _fseeki64(f, 0, SEEK_END); d.resize((size_t)_ftelli64(f)); _fseeki64(f, 0, SEEK_SET); d.resize(fread(d.data(), 1, d.size(), f)); fclose(f); }
    std::mutex lock; std::atomic<size_t> next{ 0 }; std::vector<std::pair<size_t, size_t>> pieces; const size_t PIECE = 1 << 18; for (size_t f = from_places; f < files.size(); f++) for (size_t at = 0; at < files[f].size(); at += PIECE) pieces.push_back({ f, at });
    auto search = [&] { SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL); for (size_t k; !stop && !ending && (k = next++) < pieces.size();) {
        auto& d = files[pieces[k].first]; size_t n; for (size_t at = pieces[k].second, to = std::min(at + PIECE, d.size()); at < to && at + 16 <= d.size(); at += 4) for (int f = 0; f < 2; f++) if (u64 code = bare_code(&d[at], d.size() - at, f, n); code && (f ? fragment.count(code) != 0 : vertex.count(code) != 0)) { std::lock_guard l(lock); hits.push_back({ pieces[k].first, at, n, code, f != 0 }); } } };
    std::vector<std::thread> pool; for (u32 i = 0; i < std::max(1u, threads); i++) pool.emplace_back(search); while (next < pieces.size() && !stop && !ending) { Sleep(20); if (step && !step()) stop = true; } for (auto& x : pool) x.join(); if (stop || ending) return false;
    std::sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) { return a.file != b.file ? a.file < b.file : a.at != b.at ? a.at < b.at : a.fragment < b.fragment; }); std::vector<Program> found;      // always the same order, whichever thread was quicker
    for (auto& h : hits) { const u8* from = &files[h.file][h.at]; Program p{}; p.fragment = h.fragment; p.head[10] = (u8)h.fragment; p.text.assign(from, from + h.bytes); if (!h.fragment) { if (vertex.erase(h.code)) found.push_back(p); } else if (auto i = fragment.find(h.code); i != fragment.end()) { for (u32 c : i->second) { for (int b = 0; b < 4; b++) p.head[24 + b] = (u8)(c >> (24 - b * 8)); found.push_back(p); } fragment.erase(i); } }
    w = { (u32)mark, (u32)(mark >> 32) }; auto keep = [&](u64 x) { w.push_back((u32)x); w.push_back((u32)(x >> 32)); }; for (u64 x : vertex) keep(note(x, false)); for (auto& [x, c] : fragment) keep(note(x, true)); store("missing", w);
    log("shaders: %zu of %zu programs that the states name were found without a head (%zu of them at the places that the list names), %.0f ms", all - vertex.size() - fragment.size(), all, placed.size(), std::chrono::duration<double>(Clock::now() - t).count() * 1000); if (found.empty()) return false;
    if (late) { { Write l; for (auto& p : found) met.push_back(std::move(p)); met_new = true; } save_met(); return false; }
    programs.insert(programs.end(), found.begin(), found.end()); store("programs", pack_programs(programs)); return programs_added = true;
}
void fill(u32 threads = 2, const std::function<bool()>& step = {}) {                                                         // the list and the programs become work
    if (mode == PLAIN) { std::lock_guard l(work_lock); filled = true; work_there.notify_all(); return; } auto s = std::make_unique<Place>(); s->s.memory = &s->text;
    // Those met in play before are numbered first: looking for them in the game's files took 11 seconds at the next start, and a game that waits for its shaders (TMX_PIPES_WAIT) showed a black window that long (29 December 2026)
    std::vector<Program> old; if (std::vector<u32> w; stored("programs_met", w)) old = unpack_programs(w); std::unordered_set<u64> kept[2]; if (!old.empty()) { const auto had = (ptrdiff_t)programs.size(); programs.insert(programs.end(), old.begin(), old.end()); number_programs(*s); for (int f = 0; f < 2; f++) for (auto& [x, p] : by_code[f]) kept[f].insert(x); programs.erase(programs.begin() + had, programs.end()); }
    number_programs(*s); const bool late = step_done; if (!late && find_bare(threads, step, kept, false)) number_programs(*s);
    own_programs = programs.size(); { if (!old.empty()) { { Write l; const size_t had = met.size(); for (auto& p : old) { programs.push_back(p); met.push_back(std::move(p)); } std::rotate(met.begin(), met.begin() + (ptrdiff_t)had, met.end()); } number_programs(*s); log("shaders: %zu programs more, met in play before", met.size()); } }
    std::deque<std::function<void(Place&)>> all; if (mode != GENERAL) for (const Recipe& r : recipes) all.push_back([&r](Place& w) { prepare_recipe(r, w, device.cache); });
    if (libraries) for (int f = 0; f < 2; f++) for (auto& [code, p] : by_code[f]) for (u32 clip = 0; clip <= (f ? 0 : clip_outputs(*p)); clip++) { place_program(s->s, *p, s->text.text); general_registers(s->s, *p, clip); General* g = general_of(f ? fragment_number(s->s) : mixed(vertex_number(s->s), clip), p, clip); all.push_back([g](Place& w) { prepare_general(*g, w, device.cache); }); }
    { std::lock_guard l(work_lock); for (auto& x : all) jobs.push_back(std::move(x)); filled = true; } work_there.notify_all();
    if (late) find_bare(threads, step, kept, true);      // the setup has prepared everything known: that comes first, the search goes on behind the game
}

// ---- keeping. The step's results are one file; what a game adds is a second, small one, so that a game never writes many megabytes
std::vector<u32> bytes_to_words(const std::vector<u8>& b, size_t n) { std::vector<u32> w(1 + (n + 3) / 4); w[0] = (u32)n; memcpy(&w[1], b.data(), n); return w; }
bool save(VkPipelineCache cache, const char* name) {
    size_t n = 0; if (vkGetPipelineCacheData(device.device, cache, &n, nullptr) || !n) return false; std::vector<u8> d(n + n / 8 + 65536); n = d.size(); if (vkGetPipelineCacheData(device.device, cache, &n, d.data()) < 0) return false; if (!store(name, bytes_to_words(d, n))) return false; pipe_stats.saved++; pipe_stats.bytes = n; return true;     // others may still be adding
}
void save_learned() {                                                 // what another program has written there meanwhile stays: two of them may run at once (tests), and each knows only its own
    std::vector<u32> w; { Read r; if (learned.empty()) return; } const u32 n = (u32)(sizeof(Recipe) / 4); if (stored("learned", w) && w[0] == n) { Write l; for (size_t at = 1; at + n <= w.size(); at += n) { Recipe r; memcpy(&r, &w[at], sizeof r); if (known.insert(r).second) learned.push_back(r); } }
    w.assign(1, n); { Read r; w.resize(1 + learned.size() * n); memcpy(&w[1], learned.data(), learned.size() * sizeof(Recipe)); } store("learned", w); save_met();
}
void save_met() {      // the search behind the game and a play may both have something to keep
    static std::mutex one; std::lock_guard g(one); { Read r; if (!met_new) return; } std::vector<u32> w; std::vector<Program> there; if (stored("programs_met", w)) there = unpack_programs(w); { Write l; auto same = [](const Program& a, const Program& b) { return a.fragment == b.fragment && a.text == b.text && !memcmp(a.head, b.head, sizeof a.head); }; for (auto& p : there) if (std::none_of(met.begin(), met.end(), [&](const Program& x) { return same(x, p); })) met.push_back(std::move(p)); w = pack_programs(met); met_new = false; } store("programs_met", w);
}
VkPipelineCache load(const char* name, bool& kept) {                  // kept: there was something
    std::vector<u32> w; VkPipelineCacheCreateInfo i{ VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO }; if (stored(name, w) && w[0] <= (w.size() - 1) * 4) { i.initialDataSize = w[0]; i.pInitialData = &w[1]; }                    // the driver looks itself whether it is its own
    kept = i.initialDataSize != 0; VkPipelineCache c = VK_NULL_HANDLE; if (vkCreatePipelineCache(device.device, &i, nullptr, &c)) { i.initialDataSize = 0; kept = false; vkCreatePipelineCache(device.device, &i, nullptr, &c); } return c;
}
VkPipelineCache cache_for_draws() { return step_done && late_cache ? late_cache : device.cache; }
void save_now() { if (saving.exchange(true)) return; save_learned(); step_done ? save(late_cache, "pipelines_late") : save(device.cache, "pipelines"); saving = false; }

// Was the step done with this card, driver, list and translator? The translator's mark: what it makes of some of the programs
std::vector<u32> stamp() {
    u64 h = 0x54584D53; auto add = [&](u64 x) { h = mixed(h ^ x, h >> 7); }; for (auto& r : kStates) for (u32 x : r) add(x); auto w = std::make_unique<Place>(); w->s.memory = &w->text; TextureKind none[kTextures]{};
    for (size_t i = 0; i < programs.size(); i += 23) { const Program& p = programs[i]; place_program(w->s, p, w->text.text); general_registers(w->s, p, 0); w->s.reg[0x220 >> 2] = 1; for (int g = 0; g < 2; g++) add(std::hash<std::string>()(p.fragment ? g ? general_fragment(w->s).glsl : translate_fragment(w->s, none).glsl : g ? general_vertex(w->s).glsl : translate_vertex(w->s).glsl)); }
    const auto& q = device.properties; std::vector<u32> r{ 2 /* the layout of what shaders read (surfaces.cpp): the driver keeps its results by it */, q.vendorID, q.deviceID, q.driverVersion, q.apiVersion, 0, 0, 0, 0, (u32)h, (u32)(h >> 32), (u32)programs.size(), (u32)libraries | dynamic_raster << 1, (u32)depth24 }; memcpy(&r[5], q.pipelineCacheUUID, 16); return r;
}
bool read_programs() { std::vector<u32> w; if (!programs.empty()) return true; if (!stored("programs", w)) return false; programs = unpack_programs(w); return !programs.empty(); }
void look() {                                                         // what can this card do, and which way was asked for
    VkPhysicalDeviceFeatures2 f{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2 }; vkGetPhysicalDeviceFeatures2(device.physical, &f); can = f.features; VkFormatProperties q; vkGetPhysicalDeviceFormatProperties(device.physical, VK_FORMAT_D24_UNORM_S8_UINT, &q); depth24 = q.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT && !getenv("TMX_DEPTH32") ? VK_FORMAT_D24_UNORM_S8_UINT : VK_FORMAT_D32_SFLOAT_S8_UINT;
    const char* m = getenv("TMX_PIPES"); mode = !m ? AUTO : !strcmp(m, "plain") ? PLAIN : !strcmp(m, "general") ? GENERAL : AUTO; libraries = device.libraries && mode != PLAIN; set_polygon = (PFN_vkCmdSetPolygonModeEXT)vkGetDeviceProcAddr(device.device, "vkCmdSetPolygonModeEXT"); set_clamp = (PFN_vkCmdSetDepthClampEnableEXT)vkGetDeviceProcAddr(device.device, "vkCmdSetDepthClampEnableEXT"); dynamic_raster = libraries && device.dynamic_raster && set_polygon && set_clamp && !(m && !strcmp(m, "fixed"));
}
void begin() {                                                        // what the step and the game both need
    const char* m = getenv("TMX_PIPES"); look(); for (const char* name : { "pipelines", "pipelines_late" }) { bool kept; VkPipelineCache c = load(name, kept); if (!c) continue; if (kept) vkMergePipelineCaches(device.device, device.cache, 1, &c); if (name[9]) late_cache = c; else vkDestroyPipelineCache(device.device, c, nullptr); } prepare_drawings();
    VkPushConstantRange p{ VK_SHADER_STAGE_FRAGMENT_BIT, 0, 16 }; VkPipelineLayoutCreateInfo l{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO }; l.pushConstantRangeCount = 1; l.pPushConstantRanges = &p; vkCreatePipelineLayout(device.device, &l, nullptr, &clears);
    auto fixed = [](Module& x, bool vertex, const char* text) { x.vertex = vertex; x.key = 0; x.glsl = text; }; clear_vs = new VertexPart{}; clear_fs = new FragmentPart{}; fixed(clear_vs->module, true, "#version 450\nvoid main() { gl_Position = vec4(gl_VertexIndex == 1 ? 3 : -1, gl_VertexIndex == 2 ? 3 : -1, 0, 1); }\n");
    fixed(clear_fs->module, false, "#version 450\nlayout(push_constant) uniform P { vec4 c; }; layout(location = 0) out vec4 o0; layout(location = 1) out vec4 o1; layout(location = 2) out vec4 o2; layout(location = 3) out vec4 o3;\nvoid main() { o0 = o1 = o2 = o3 = c; }\n");
    if (libraries) { const VkPrimitiveTopology t[3] = { VK_PRIMITIVE_TOPOLOGY_POINT_LIST, VK_PRIMITIVE_TOPOLOGY_LINE_LIST, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST }; for (int i = 0; i < 3; i++) { PipeKey k{}; k.topology = t[i]; inputs[i] = make_pipeline(k, VK_NULL_HANDLE, VK_NULL_HANDLE, VK_NULL_HANDLE, device.cache, INPUT); }
        Module x; fixed(x, false, "#version 450\nvoid main() {}\n"); PipeKey k{}; if (VkShaderModule s = module(x)) { nothing.made = make_pipeline(k, VK_NULL_HANDLE, s, device.pipeline_layout, device.cache, PIXELS); vkDestroyShaderModule(device.device, s, nullptr); } nothing.tried = true; }
    auto take = [](const Recipe& r) { if (known.insert(r).second) recipes.push_back(r); return true; }; if (!m || strcmp(m, "unlisted")) for (auto& r : kStates) { Recipe x{}; memcpy(&x, r, sizeof r); if (x.targets || x.depth_format) take(x); }
    std::vector<u32> w; if (stored("learned", w) && w[0] == sizeof(Recipe) / 4) for (size_t at = 1; at + w[0] <= w.size(); at += w[0]) { Recipe x; memcpy(&x, &w[at], sizeof x); if (!known.count(x)) { take(x); learned.push_back(x); } }
}
void work(bool stays) {
    low_priority(); auto w = std::make_unique<Place>(); w->s.memory = &w->text;
    for (;;) {
        Pipe* p = nullptr; std::function<void(Place&)> job; { std::unique_lock l(work_lock); work_there.wait(l, [&] { return ending || !wanted.empty() || !jobs.empty() || (filled && !stays); }); if (ending) return; if (!wanted.empty()) { p = wanted.front(); wanted.pop_front(); } else if (!jobs.empty()) { job = std::move(jobs.front()); jobs.pop_front(); } else return; busy++; }
        if (p) { if (make_exact(*p, cache_for_draws()) && p->now != p->linked) pipe_stats.swapped++; } else job(*w);
        bool last; { std::lock_guard l(work_lock); last = !--busy && filled && jobs.empty() && !pipe_stats.ready_after; if (last) pipe_stats.ready_after = std::chrono::duration<double>(Clock::now() - began).count(); }
        if (last && !ending && !preparing) { if (no_vertex + no_fragment + no_key + not_possible) log("shaders: of %zu states these are not ready and will be made while somebody plays: no vertex program %u, no fragment program %u, no key %u, impossible %u", recipes.size(), no_vertex.load(), no_fragment.load(), no_key.load(), not_possible.load()); log("shaders: %llu of %zu pipelines and general parts are ready, %.2f s after the start%s", pipe_stats.prepared.load(), recipes.size() + generals.size(), pipe_stats.ready_after, step_done ? "" : " (they were not prepared before)"); if ((!step_done || programs_added) && !programs.empty() && libraries) { if (save(device.cache, "pipelines")) store("ready", stamp()); } }
        work_there.notify_all();
    }
}
}

// ---- the interface
void general_registers(State& s, const Program& p, u32 clip) {        // as games mostly leave them; whatever else is a value in general shaders
    s.reg[0x1EA0 >> 2] = s.reg[0x1FF8 >> 2] = 0; s.reg[0x1478 >> 2] = clip; if (p.fragment) s.reg[0x1D60 >> 2] = p.control(); for (u32 m : { 0x142Cu, 0x368u, 0x8CCu, 0x1EE8u, 0x1808u, 0x1FECu, 0x1FF4u, 0x220u, 0x304u, 0x308u }) s.reg[m >> 2] = 0;
}
Recipe recipe_of(const PipeKey& k, const State& s, std::span<const TextureKind, kTextures> kinds) {
    Recipe r; memset(&r, 0, sizeof r); memcpy(r.formats, k.formats, sizeof(PipeKey) - 16); if (r.depth_format == VK_FORMAT_D32_SFLOAT_S8_UINT) { r.depth_format = VK_FORMAT_D24_UNORM_S8_UINT; if (r.stencil_format) r.stencil_format = r.depth_format; } if (!k.vertex && !k.fragment) return r;      // the same on every card
    u32 attributes, vertex_units, units, in; r.vertex = vertex_code(s, attributes, vertex_units); r.fragment = fragment_code(s, units, in); r.clip = s(0x1478); r.branches = s(0x1FF8); r.outputs = s(0x1FF4); r.control = s(0x1D60) & 0x4E; r.curve = curve_of(s); r.results = s(0x220); r.alpha = s(0x304) ? s(0x308) | 0x10000 : 0;
    if (in & 6) { r.two_sided = s(0x142C) != 0; r.flat = s(0x368) == 0x1D00; } if (in & 8) r.fog = s(0x8CC); if (in & 0x3FF0) { r.sprite = s(0x1808) == 1 ? s(0x1EE8) : 0; for (u32 a = 4; a < 14; a++) if (in >> a & 1) { u32 c = s(0xB40 + (a - 4) * 4); r.coordinates |= (c & 1) << (a - 4) | (c >> 4 & 1) << (a + 12); } }
    for (u32 i = 0; i < kAttributes; i++) if (attributes >> i & 1) { u32 f = s(0x1740 + i * 4); r.attribute[i] = (u16)((f >> 4 & 15 ? f & 0xFF : 0) | (f >> 16 ? 0x100 : 0)); } for (u32 u = 0; u < kTextures; u++) if (units >> u & 1) r.kind[u] = (u8)(0x80 | (u32)kinds[u].type | kinds[u].compare << 3 | kinds[u].is_signed << 4 | kinds[u].gamma << 5); return r;
}
bool key_of(const Recipe& r, const Program* v, const Program* f, State& s, u8* text, TextureKind (&kinds)[kTextures], PipeKey& k) {
    memset(&k, 0, sizeof k); memcpy(k.formats, r.formats, sizeof(PipeKey) - 16); if (k.depth_format == VK_FORMAT_D24_UNORM_S8_UINT) { k.depth_format = depth24; if (k.stencil_format) k.stencil_format = depth24; } if ((k.polygon && !can.fillModeNonSolid) || (k.clamp && !can.depthClamp) || (k.logic && !can.logicOp)) return false; if (!r.vertex && !r.fragment) return true; if (!v || !f) return false;
    place_program(s, *v, text); place_program(s, *f, text); auto set = [&](u32 m, u32 x) { s.reg[m >> 2] = x; }; set(0x1EA0, 0); set(0x1478, r.clip); set(0x1FF8, r.branches); set(0x1FF4, r.outputs); set(0x1D60, r.control); set(0x1FEC, r.curve); set(0x208, 8); set(0x220, r.results); set(0x304, r.alpha != 0); set(0x308, r.alpha & 0xFFFF);
    set(0x142C, r.two_sided); set(0x368, r.flat ? 0x1D00 : 0); set(0x8CC, r.fog); set(0x1EE8, r.sprite); set(0x1808, r.sprite ? 1 : 0); for (u32 a = 0; a < 10; a++) set(0xB40 + a * 4, (r.coordinates >> a & 1) | (r.coordinates >> (a + 16) & 1) << 4); for (u32 i = 0; i < kAttributes; i++) set(0x1740 + i * 4, (r.attribute[i] & 0xFF) | (r.attribute[i] >> 8) << 16);
    for (u32 u = 0; u < kTextures; u++) { u8 x = r.kind[u]; kinds[u] = x ? TextureKind{ (VkImageViewType)(x & 7), (x & 8) != 0, (x & 16) != 0, (x & 32) != 0 } : TextureKind{ VK_IMAGE_VIEW_TYPE_2D }; } k.vertex = vertex_key(s); k.fragment = fragment_key(s, std::span<const TextureKind, kTextures>(kinds)); return true;
}
// Only the thread of the draws asks here, mostly for what it had a moment ago
template <class Part> struct Near { struct { u64 key; Part* part; } at[512]; template <class Find> Part* operator()(u64 key, const Find& find) { auto& n = at[key >> 55]; if (n.key != key || !n.part) n = { key, find() }; return n.part; } }; static Near<VertexPart> near_vertex; static Near<FragmentPart> near_fragment;
VertexPart* vertex_part(const State& s, u64 key) { return near_vertex(key, [&] { return part(vertex_parts, key, true, [&] { pipe_stats.translated++; return translate_vertex(s); }); }); }
FragmentPart* fragment_part(const State& s, std::span<const TextureKind, kTextures> k, u64 key) { return near_fragment(key, [&] { return part(fragment_parts, key, false, [&] { pipe_stats.translated++; return translate_fragment(s, k); }); }); }
static void meet(const Recipe& r, const State& s) {                   // a state that is new here: are its programs known? If not they are kept
    for (int f = 0; f < 2; f++) { const u64 code = f ? r.fragment : r.vertex; if (!code) continue; const u64 number = f ? mixed(code, r.control) : code, note = mixed(number, f ? 2 : 1); { Read l; if (by_code[f].count(number) || met_numbers.count(note)) continue; }
        Program p{}; p.fragment = f != 0; p.head[10] = (u8)f; if (f) for (int b = 0; b < 4; b++) p.head[24 + b] = (u8)(r.control >> (24 - b * 8)); const bool got = raw_program(s, f != 0, code, p.text) && !p.text.empty(); Write l; met_numbers.insert(note); if (got) { met.push_back(std::move(p)); met_new = true; } }
}
// TMX_LATE_TELL=1 (tests): a pipeline that a draw needs and that is not there: is its state in the list, and if not, in which bytes does it differ from the nearest one with the same two programs
static void late_tell(const Recipe& r, const Pipe& p) {
    static const bool on = getenv("TMX_LATE_TELL") != nullptr; if (!on || p.now || (!r.vertex && !r.fragment)) return;
    Read l; if (known.count(r)) { log("late: state %016llX %016llX is in the list, pipeline %s", r.vertex, r.fragment, p.exact == Pipe::NOTHING ? "not made" : p.exact == Pipe::MAKING ? "being made" : "impossible"); return; }
    const Recipe* best = nullptr; int least = 1000; u32 v = 0, f = 0; for (auto& x : recipes) { v += x.vertex == r.vertex; f += x.fragment == r.fragment; if (x.vertex != r.vertex || x.fragment != r.fragment) continue; int n = 0; for (size_t i = 0; i < sizeof r / 4; i++) n += ((const u32*)&x)[i] != ((const u32*)&r)[i]; if (n < least) least = n, best = &x; }
    std::string t; if (best) for (size_t i = 0; i < sizeof r / 4; i++) if (((const u32*)best)[i] != ((const u32*)&r)[i]) { char b[48]; snprintf(b, sizeof b, " word %zu %X->%X", i, ((const u32*)best)[i], ((const u32*)&r)[i]); t += b; } log("late: state %016llX %016llX is not in the list (%u with this vertex program, %u with this fragment program)%s%s", r.vertex, r.fragment, v, f, best ? ", nearest:" : ", never together", t.c_str());
}
// The list knows a game's scene in 8 bits. Behind scene_place (gpu.h) it lies in floats while HDR or a colour is wanted: the same states once more with that target, made behind the game as soon as it is wanted for the first time
static std::deque<Recipe> in_floats_too; static std::atomic<bool> floats_asked;
void pipes_in_floats() {
    if (scene_place == ~0u || mode == PLAIN || floats_asked.exchange(true)) return; std::vector<const Recipe*> now; { Write l; for (const Recipe& r : recipes) if (r.vertex && r.fragment && r.formats[0] == VK_FORMAT_B8G8R8A8_UNORM && !r.formats[1]) { Recipe x = r; x.formats[0] = VK_FORMAT_R16G16B16A16_SFLOAT; x.curve |= 0x10000; if (known.count(x)) continue; in_floats_too.push_back(x); now.push_back(&in_floats_too.back()); } }
    { std::lock_guard l(work_lock); for (const Recipe* r : now) jobs.push_back([r](Place& w) { prepare_recipe(*r, w, cache_for_draws()); }); } work_there.notify_all(); if (!now.empty()) log("shaders: %zu states once more for a scene in floats", now.size());
}
static Pipe* learnt(Pipe* p, const Recipe& r) { p->asked = true; Write w; if (known.insert(r).second) { learned.push_back(r); pipe_stats.learned++; } return p; }
static Pipe* at_once(Pipe* p) {                                       // the draw waits
    if (p->now || p->exact == Pipe::IMPOSSIBLE || ending) return p; Ticks t{ chip_stats.making }; if (make_exact(*p, cache_for_draws())) { pipe_stats.late++; chip_stats.pipelines++; } else p->exact.wait(Pipe::MAKING); return p;
}
Pipe* pipe_of(const PipeKey& k, const State& s, std::span<const TextureKind, kTextures> kinds, VertexPart* vs, FragmentPart* fs) {
    Pipe* p = entry(k, vs, fs); if (!p->asked) { const Recipe r = recipe_of(k, s, kinds); late_tell(r, *p); meet(r, s); learnt(p, r); } if (p->now) return p;
    if (p->exact != Pipe::IMPOSSIBLE && link(*p, s, kinds)) { if (mode != GENERAL && p->exact == Pipe::NOTHING) { std::lock_guard l(work_lock); wanted.push_back(p); work_there.notify_one(); } return p; } return at_once(p);
}
Pipe* clear_pipe(PipeKey k) { k.vertex = k.fragment = 0; Pipe* p = entry(k, clear_vs, clear_fs); if (!p->asked) { static const TextureKind none[kTextures]{}; static const State empty{}; learnt(p, recipe_of(k, empty, none)); } return at_once(p); }
VkPipelineLayout clear_layout() { return clears; }
void bind_pipe(VkCommandBuffer b, const Pipe& p, VkPipeline now) { vkCmdBindPipeline(b, VK_PIPELINE_BIND_POINT_GRAPHICS, now); if (now == p.linked && dynamic_raster) { set_polygon(b, (VkPolygonMode)p.key.polygon); set_clamp(b, p.key.clamp); } }

static u64 made_by_draws() { return pipe_stats.late + pipe_stats.swapped + pipe_stats.learned; }
void pipes_files(const std::vector<std::string>& own, const std::vector<std::string>& where) { program_files = own; folders = where; }
u32 pipes_listed() { u32 n = 0; for (auto& r : kStates) for (u32 x : r) if (x) { n++; break; } return n; }
bool pipes_ready() { if (!clears) look(); std::vector<u32> w; return store_has("pipelines") && read_programs() && stored("ready", w) && w == stamp(); }
void pipes_start() {
    saved_at = made_by_draws(); began = Clock::now(); filled = false; ending = false; if (halted) ending = true; pipe_stats.ready_after = 0; programs_added = false; begin(); step_done = mode != PLAIN && pipes_ready(); u32 cores = std::max(2u, std::thread::hardware_concurrency()), n = std::clamp(cores / (step_done ? 2 : 4), 2u, 16u); keep_threads = std::min(n, 3u); double t = std::chrono::duration<double>(Clock::now() - began).count();
    log("shaders: %zu states in the list, %zu learned here, %zu programs; %s%s; %.0f ms", recipes.size(), learned.size(), programs.size(), step_done ? "prepared" : "not prepared", libraries ? dynamic_raster ? ", general parts" : ", general parts (fixed polygon mode)" : ", no general parts", t * 1000);
    pool.emplace_back([] { low_priority(); if (mode != PLAIN && !read_programs() && !program_files.empty()) { Found f = find_programs(program_files, folders, 2, [](u64, u64) { return !ending; }); if (!ending) { programs = std::move(f.programs); if (!programs.empty()) store("programs", pack_programs(programs)); } } if (!ending) fill(); });       // the step was left out: do it now, behind the game
    for (u32 i = 0; i < n; i++) pool.emplace_back(work, i < keep_threads); if (getenv("TMX_PIPES_WAIT")) { std::unique_lock l(work_lock); work_there.wait(l, [] { return ending || (filled && jobs.empty() && !busy); }); }
}
void pipes_halt() { halted = true; SetPriorityClass(GetCurrentProcess(), ABOVE_NORMAL_PRIORITY_CLASS); { std::lock_guard l(work_lock); ending = true; } work_there.notify_all(); }      // the threads here have a low priority: on a busy PC the last pipelines would take seconds
static void finish() {
    { std::lock_guard l(work_lock); ending = true; work_there.notify_all(); } for (auto& t : pool) t.join(); pool.clear();
}
std::atomic<u32> stop_steps{ 0 };
static void drop() {
    VkDevice d = device.device; for (auto& [k, p] : pipes) { stop_steps++; if (p->now != p->linked) vkDestroyPipeline(d, p->now, nullptr); vkDestroyPipeline(d, p->linked, nullptr); } for (auto& [k, p] : outputs) vkDestroyPipeline(d, p, nullptr); for (auto& [k, g] : generals) stop_steps++, vkDestroyPipeline(d, g->made, nullptr); for (VkPipeline& p : inputs) { vkDestroyPipeline(d, p, nullptr); p = VK_NULL_HANDLE; } vkDestroyPipeline(d, nothing.made, nullptr); nothing.made = VK_NULL_HANDLE; nothing.tried = false;
    for (auto& [k, v] : vertex_parts) vkDestroyShaderModule(d, v->module.made, nullptr); for (auto& [k, f] : fragment_parts) vkDestroyShaderModule(d, f->module.made, nullptr); vkDestroyShaderModule(d, clear_vs->module.made, nullptr); vkDestroyShaderModule(d, clear_fs->module.made, nullptr); delete clear_vs; delete clear_fs; vkDestroyPipelineLayout(d, clears, nullptr); vkDestroyPipelineCache(d, late_cache, nullptr); late_cache = VK_NULL_HANDLE;
    near_vertex = {}; near_fragment = {}; pipes.clear(); outputs.clear(); generals.clear(); vertex_parts.clear(); fragment_parts.clear(); programs.clear(); in_floats_too.clear(); floats_asked = false; met.clear(); met_numbers.clear(); met_new = false; by_code[0].clear(); by_code[1].clear(); recipes.clear(); known.clear(); learned.clear(); wanted.clear(); jobs.clear();
}
void pipes_stop() { if (!clears) return; finish(); log("shaders: %llu prepared; %llu pipelines were made while a draw waited, %llu joined out of general parts and %llu of them replaced; %llu programs translated for draws, %llu states learned", pipe_stats.prepared.load(), pipe_stats.late.load(), pipe_stats.linked.load(), pipe_stats.swapped.load(), pipe_stats.translated.load(), pipe_stats.learned.load()); if (made_by_draws() != saved_at) save_now(); drop(); clears = VK_NULL_HANDLE; halted = false; }
// TMX_PIPE_TRACE=FILE: a line for every picture: its number, how long after the one before (ms), how much of that a draw waited for pipelines, for translating programs, for joining general parts (ms), pipelines made meanwhile, joined, exact ones that took over
static void trace() {
    static FILE* f = [] { const char* n = getenv("TMX_PIPE_TRACE"); return n ? fopen(n, "w") : nullptr; }(); if (!f) return; static struct { Clock::time_point t; u64 ticks, making, translating, linking, late, linked, swapped; } b; static const Clock::time_point t0 = Clock::now(); static const u64 x0 = __rdtsc();
    decltype(b) n{ Clock::now(), __rdtsc(), chip_stats.making, chip_stats.translating, pipe_stats.linking, pipe_stats.late, pipe_stats.linked, pipe_stats.swapped }; double all = std::chrono::duration<double, std::milli>(n.t - t0).count(), k = all > 0 ? (n.ticks - x0) / all : 1;
    if (b.ticks) { fprintf(f, "%llu %.2f %.2f %.2f %.2f %llu %llu %llu\n", chip_stats.frames, std::chrono::duration<double, std::milli>(n.t - b.t).count(), (n.making - b.making) / k, (n.translating - b.translating) / k, (n.linking - b.linking) / k, n.late - b.late, n.linked - b.linked, n.swapped - b.swapped); fflush(f); } b = n;
}
void pipes_flip() {
    trace(); if (++flips % 300 || made_by_draws() == saved_at || saving) return; std::lock_guard l(work_lock); if (!filled || !jobs.empty() || !wanted.empty()) return; saved_at = made_by_draws(); jobs.push_back([](Place&) { save_now(); }); work_there.notify_one();
}
bool pipes_prepare(u32 threads, const std::function<bool(u32, u32)>& step, std::string* trouble) {
    began = Clock::now(); ending = filled = false; preparing = true; pipe_stats.ready_after = 0; begin(); step_done = false; Found f = find_programs(program_files, folders, threads, [&](u64, u64) { return step(0, 0); }); if (!step(0, 0)) { drop(); clears = VK_NULL_HANDLE; return false; }
    for (auto& t : f.trouble) log("shaders: %s", t.c_str());
    programs = std::move(f.programs); if (!programs.empty()) store("programs", pack_programs(programs)); bool on = true; fill(threads, [&] { return on = on && step(0, 0); }); if (!on) { drop(); clears = VK_NULL_HANDLE; return false; } if (programs.empty()) { if (trouble) *trouble = "No shaders were found in the game's files."; drop(); clears = VK_NULL_HANDLE; return false; }
    u32 all = (u32)jobs.size(), done = 0; bool go = step(0, all); for (u32 i = 0; i < threads; i++) pool.emplace_back(work, false); Clock::time_point saved = Clock::now(); auto pause = std::chrono::milliseconds(700);
    while (go && done < all) { Sleep(50); { std::lock_guard l(work_lock); done = all - (u32)(jobs.size() + busy); } go = step(done, all); if (done < all && Clock::now() - saved > pause) { auto t = Clock::now(); save(device.cache, "pipelines"); saved = Clock::now(); pause = std::max(pause, std::chrono::duration_cast<std::chrono::milliseconds>((saved - t) * 12)); } }          // stopped or killed in between: the next time goes on from the last file. The file grows, so the pauses do too: writing never takes more than a twelfth of the time
    finish(); programs.erase(programs.begin() + (ptrdiff_t)std::min(own_programs, programs.size()), programs.end()); if (save(device.cache, "pipelines") && go) store("ready", stamp());      // the mark is compared at a start, before those met in play are added: with them in it the step was never done
    drop(); clears = VK_NULL_HANDLE; return go;
}
}
