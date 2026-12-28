// Pipelines and the shaders in them, made so that no picture waits for one.
//
// Three things together:
//   1. The step before the first start (prepare.cpp) and, quicker, every start of the game make all pipelines of a list: `states.inc` (collected by playing; numbers of programs and values of registers, nothing
//      of the game) and what this PC has learned since. The driver's results are kept in the store, so a start only reads them.
//   2. Something that is not in the list: the draw gets a pipeline at once that is put together from general shaders (gpu.h), of which one exists for every program of the game (VK_EXT_graphics_pipeline_library).
//      Threads in the background make the exact one meanwhile, the draw takes it when it is there, and it is learned for the next time.
//   3. Where the driver has no such libraries, or the step was never run, the exact pipeline is made at the draw, as before. That picture is late, once.
#pragma once
#include <atomic>
#include <functional>
#include <mutex>
#include "gpu.h"
#include "moves.h"
#include "programs.h"
namespace tmx::rt::gpu {
struct PipeKey {                                                      // everything a pipeline is made of; no padding, compared byte by byte
    u64 vertex, fragment; u32 formats[kTargets], depth_format, stencil_format, targets; u32 topology, polygon, clamp, logic, factors, factors2, equations; u8 blend[kTargets], mask[kTargets];
    bool operator==(const PipeKey& o) const { return !memcmp(this, &o, sizeof o); }
};
static_assert(sizeof(PipeKey) == 16 + 14 * 4 + 8);
struct Recipe {                                                       // the same without the shaders' text: numbers of the game's programs (vertex_code, fragment_code; both 0: a clear with a mask) and the registers their shaders depend on. May be given away
    u64 vertex, fragment; u32 clip, branches, outputs, control, curve, results, alpha, two_sided, flat, fog, sprite, coordinates; u16 attribute[kAttributes]; u8 kind[kTextures];
    u32 formats[kTargets], depth_format, stencil_format, targets, topology, polygon, clamp, logic, factors, factors2, equations; u8 blend[kTargets], mask[kTargets];
    bool operator==(const Recipe& o) const { return !memcmp(this, &o, sizeof o); }
};
static_assert(sizeof(Recipe) == 176 && sizeof(Recipe) % 8 == 0);
struct Module { std::string glsl; bool vertex; u64 key; std::mutex lock; std::atomic<VkShaderModule> made{ VK_NULL_HANDLE }; std::atomic<bool> bad{ false }; };
struct VertexPart { VertexShader info; Module module; std::vector<Span> reads; VertexPlace place; std::string text; bool way_asked = false; };      // text: the GLSL again, for up_scene.inc      // reads: vertex_constants of a program with this text
 struct FragmentPart { FragmentShader info; Module module; };
struct Pipe {
    PipeKey key; VertexPart* vs; FragmentPart* fs; std::atomic<VkPipeline> now{ VK_NULL_HANDLE }; VkPipeline linked = VK_NULL_HANDLE;                  // now: what a draw binds. linked: put together from general parts
    enum : u32 { NOTHING, MAKING, THERE, IMPOSSIBLE }; std::atomic<u32> exact{ NOTHING }; bool asked = false;
};
struct PipeStats { std::atomic<u64> prepared, linked, swapped, late, translated, learned, saved, bytes, opened, taken; std::atomic<u64> linking; double ready_after; };        // linked: draws' new pipelines out of general parts, late: made while a draw waited, translated: programs that a draw had to translate; opened: different programs that the game gave to program_opened, taken: those of them that nobody knew; linking: ticks
extern PipeStats pipe_stats;

void pipes_start();                                                   // after device_start: reads what is kept, starts the threads
void pipes_stop();                                                    // before device_stop
void pipes_halt();                                                    // any thread, at once: nothing new is begun from now on, the program is about to end. What is being made is finished, a draw whose pipeline is not there is left out. pipes_stop waits for the threads
void program_opened(const u8* head);                                  // any thread of the game, at any time: it opens a program with Cg's head (cellGcmCgbRead or what the game has instead), head: where that lies. For games whose files the search cannot read. Everything the program needs is then made in the background, and it is kept for the next start
void pipes_flip();                                                    // now and then something is written to the disk, by a thread
VertexPart* vertex_part(const State&, u64 key); FragmentPart* fragment_part(const State&, std::span<const TextureKind, kTextures>, u64 key);           // never null; module.bad: cannot be used
Pipe* pipe_of(const PipeKey&, const State&, std::span<const TextureKind, kTextures>, VertexPart*, FragmentPart*);                                         // never null; now is null when it is impossible
void bind_pipe(VkCommandBuffer, const Pipe&, VkPipeline now);
Pipe* clear_pipe(PipeKey); VkPipelineLayout clear_layout();           // the triangle for clears with a mask: 16 bytes of push constants, the colour

// The step. `step` is told what is done of how much and may say false: then the rest stays for the next time. false: not complete
bool pipes_prepare(u32 threads, const std::function<bool(u32 done, u32 all)>& step, std::string* trouble);
bool pipes_ready();                                                   // was the step done here for this card, driver, list and translator? After device_start and shader_store
void prepare_drawings();                                              // surfaces.cpp: the pipelines of its own drawings
// Tests
void general_registers(State&, const Program&, u32 clip);            // everything a general shader would keep in its text gets one value, whatever the registers held before
Recipe recipe_of(const PipeKey&, const State&, std::span<const TextureKind, kTextures>); bool key_of(const Recipe&, const Program* vertex, const Program* fragment, State& s, u8* text, TextureKind (&kinds)[kTextures], PipeKey& k);
}
