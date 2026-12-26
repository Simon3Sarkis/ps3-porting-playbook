// Frames recorded from the running game (TMX_CAPTURE, see runtime/src/gcm.cpp): registers and memory as the chip had them, and every command of one frame.
// Memory was saved at the END of the frame. What the queue itself writes into memory (inline transfers, used to patch fragment constants) is repeated here in order,
// so programs are right at every draw; memory that the CPU or an SPU rewrote during the frame has its last value.
#pragma once
#include "gpu.h"
#include <cstdio>
#include <cstring>
#include <functional>
#ifdef __linux__
namespace tmx::host { bool written_runs(void* at, size_t size, const std::function<void(unsigned from, unsigned to)>& tell); }
#endif
namespace tmx::rt::gpu {
inline bool watch(u8* base, u32 all, u32 offset, u32 size, std::vector<u32>& pages) {      // for Memory::written; base comes from VirtualAlloc with MEM_WRITE_WATCH
    u64 a = offset & ~0xFFFu, end = std::min<u64>(((u64)offset + size + 0xFFF) & ~0xFFFull, all); static void* list[4096]; if (a < end) for (ULONG_PTR k = 4096; k == 4096;) { DWORD page; if (GetWriteWatch(WRITE_WATCH_FLAG_RESET, base + a, end - a, list, &k, &page)) return false; for (ULONG_PTR i = 0; i < k; i++) pages.push_back((u32)(((u8*)list[i] - base) >> 12)); } return true;
}
struct RecordedMemory : Memory {
    u8* base[2]; std::vector<bool> mapped[2] = { std::vector<bool>(256), std::vector<bool>(512) };
    RecordedMemory() { for (u32 i = 0; i < 2; i++) base[i] = (u8*)VirtualAlloc(nullptr, 0x20000000, MEM_RESERVE | MEM_COMMIT | MEM_WRITE_WATCH, PAGE_READWRITE); for (u32 p = 0; p < 0x0F900000; p += 4096) *(volatile u8*)(base[0] + p) = 0; } ~RecordedMemory() { for (u8* b : base) VirtualFree(b, 0, MEM_RELEASE); }
    u8* at(Space s, u32 offset, u32 size) override { return s > MAIN || (u64)offset + size > (s ? 0x20000000u : 0x0F900000u) ? nullptr : base[s] + offset; }   // parts that were all zero are not in the file and read as zero
    bool read(Space s, u32 offset, void* to, u32 size) override { u8* p = at(s, offset, size); if (p) memcpy(to, p, size); else memset(to, 0, size); return p; }
    bool write(Space s, u32 offset, const void* from, u32 size) override { u8* p = at(s, offset, size); if (p) memcpy(p, from, size); return p; }
    bool written(Space s, u32 offset, u32 size, std::vector<u32>& pages) override { return watch(base[s], s ? 0x20000000 : 0x0F900000, offset, size, pages); }
#ifdef __linux__
    bool written_runs(Space s, u32 offset, u32 size, std::vector<std::pair<u32, u32>>& runs) override { return host::written_runs(base[s] + offset, size, [&](u32 from, u32 to) { runs.push_back({ (offset + from) >> 12, (offset + to) >> 12 }); }); }
#endif
};
struct Recording {
    RecordedMemory memory; State state{}; std::vector<std::pair<u32, u32>> commands; u32 screen; struct { u32 offset, pitch, width, height; } screens[8];
    bool load(const char* name) {
        FILE* f = fopen(name, "rb"); if (!f) return false; u32 h[4], p[3]; bool ok = fread(h, 1, 16, f) == 16 && h[0] == 0x46584D54 && h[1] == 1; if (!ok) { fclose(f); return false; }
        commands.resize(h[2]); screen = h[3]; ok = fread(state.reg, 1, sizeof state.reg, f) && fread(state.program, 1, 512 * 16, f) && fread(state.constants, 1, sizeof state.constants, f) && fread(commands.data(), 8, commands.size(), f) == commands.size() && fread(screens, 1, sizeof screens, f);
        while (ok && (ok = fread(p, 1, 12, f) == 12) && p[0] != ~0u) { memory.mapped[p[0]][p[1] >> 20] = true; ok = fread(memory.base[p[0]] + p[1], 1, p[2], f) == p[2]; } if (ok) (void)!fread(state.program[512], 1, sizeof state.program - 512 * 16, f); fclose(f); state.memory = &memory; return ok;
    }
    // Calls `each` before every command (state: before it). For parts that are tested without rsx.cpp: `draw` is called at the end of every begin/end pair.
    struct Draw { u32 number, primitive; bool with_indices; std::vector<Primitive> parts; std::vector<u32> inline_data, inline_indices; };
    void play(const std::function<void(State&, const Draw&)>& draw, const std::function<void(State&, u32, u32)>& each = {}) {
        Draw d{}; for (auto [m, x] : commands) {
            if (each) each(state, m, x);
            if (m == 0x1808) { if (x) { u32 n = d.number; d = {}; d.number = n; d.primitive = x; } else { draw(state, d); d.number++; } }
            else if (m == 0x1814 || m == 0x1824) { d.with_indices = m == 0x1824; d.parts.push_back({ x & 0xFFFFFF, (x >> 24) + 1 }); }
            else if (m == 0x1818) d.inline_data.push_back(x); else if (m == 0x180C) { d.inline_indices.push_back(x & 0xFFFF); d.inline_indices.push_back(x >> 16); } else if (m == 0x1810) d.inline_indices.push_back(x);
            else if (m >= 0xA400 && m < 0xC000) { u32 at = state(0xA304), word = (m - 0xA400) >> 2, place = state(0x630C) + (at >> 16) * (state(0x6304) >> 16) + (at & 0xFFFF) * 4 + word * 4; u32 v = _byteswap_ulong(x); memory.write(state(0x6188) == 0xFEED0001 ? MAIN : LOCAL, place, &v, 4); }
            state.set(m, x);
        }
    }
};
}
