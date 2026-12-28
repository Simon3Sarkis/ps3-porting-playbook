// For the program that plays recorded frames and for tests; the game itself needs gpu.h only.
#pragma once
#include "gpu.h"
namespace tmx::rt::gpu {
struct ChipStats {
    u64 carried, frames, draws, skipped, lost, empty, clears, passes, pipelines, binds, descriptors, blits, copies, by_cpu, inlines, queries, reports, waits, syncs, written_back, vertex_keys, fragment_keys, texture_binds, vertex_bytes, index_bytes, early, unknown, bad_shaders, translating, making;   // lost: a target, shader or vertices were missing; by_cpu: transfers done in memory; translating, making: ticks of the processor's clock spent on shaders and on pipelines seen for the first time
};
extern ChipStats chip_stats;
struct Ticks { u64& to; u64 since = __rdtsc(); ~Ticks() { to += __rdtsc() - since; } };
extern void (*chip_watch)(u32 what, const Bound&);                    // 0 after a draw, 1 after a clear, 2 a pass is over
}
