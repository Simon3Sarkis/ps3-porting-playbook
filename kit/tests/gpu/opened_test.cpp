// A game whose files the search cannot read shows its programs when it opens them (program_opened): their first draw must not wait, and the next start must know them.
//     opened_test STORE first     an empty store: the programs are opened, then drawn
//     opened_test STORE again     the same store: drawn at once, nothing is opened
//     opened_test STORE step      the same store: the step before the first start is known as done, and doing it once more works. Nothing of all this is in a file of the game
//     opened_test STORE undrawn   an empty store: opened, never drawn, kept all the same
#include "assembler.h"
#include "pipes.h"
#include "rsx.h"
#include <chrono>
#include <cstdarg>
#include <thread>
namespace tmx::rt { void log(const char* f, ...) { va_list a; va_start(a, f); printf("    log: "); vprintf(f, a); va_end(a); printf("\n"); fflush(stdout); }
[[noreturn]] void stop(const char* f, ...) { va_list a; va_start(a, f); printf("    STOPPED: "); vprintf(f, a); va_end(a); printf("\n"); fflush(stdout); TerminateProcess(GetCurrentProcess(), 3); abort(); } }
using namespace tmx::rt; using namespace tmx::rt::gpu;
static int failed; static void need(bool right, const char* what) { printf("%s %s\n", right ? "right" : "WRONG", what); fflush(stdout); failed += !right; }
static std::vector<u8> head(bool fragment, u32 bytes, u8 flags) { std::vector<u8> h(32); memcpy(h.data(), "CGB", 4); h[8] = (u8)(bytes >> 8); h[9] = (u8)bytes; h[10] = fragment; h[11] = flags; return h; }
static std::vector<u8> vertex(const char* text, u8 flags) { auto w = vertex_program(text); auto r = head(false, (u32)w.size() * 16, flags); for (auto& i : w) for (u32 x : i) for (int s = 24; s >= 0; s -= 8) r.push_back((u8)(x >> s)); return r; }
static std::vector<u8> fragment(const char* text, u8 flags) { auto t = fragment_program(text); auto r = head(true, (u32)t.size(), flags); r.insert(r.end(), t.begin(), t.end()); return r; }
template <class F> static bool soon(const F& f) { for (int i = 0; i < 1000; i++) { if (f()) return true; std::this_thread::sleep_for(std::chrono::milliseconds(10)); } return false; }
static Pipe* draw(const std::vector<u8>& v, const std::vector<u8>& f, u32 blend) {       // what a draw with these two asks for
    static auto text = std::make_unique<tmx::rt::gpu::TextMemory>(); static auto s = std::make_unique<State>(); memset((void*)s.get(), 0, sizeof(State)); s->memory = text.get(); Program p; if (!program_from(v.data(), p)) return nullptr; place_program(*s, p, text->text); if (!program_from(f.data(), p)) return nullptr; place_program(*s, p, text->text);
    s->reg[0x1D60 >> 2] = p.control(); s->reg[0x220 >> 2] = 1; s->reg[0x208 >> 2] = 8; s->reg[0x1FF4 >> 2] = 0x3FFFFF; for (u32 i = 0; i < 16; i++) s->reg[(0x1740 >> 2) + i] = 0x42; TextureKind none[kTextures]; for (auto& k : none) k = { VK_IMAGE_VIEW_TYPE_2D }; std::span<const TextureKind, kTextures> kinds(none);
    PipeKey k; memset(&k, 0, sizeof k); k.vertex = vertex_key(*s); k.fragment = fragment_key(*s, kinds); k.formats[0] = VK_FORMAT_B8G8R8A8_UNORM; k.targets = 1; k.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST; k.mask[0] = 15; k.blend[0] = (u8)blend; if (blend) k.factors = k.factors2 = 1 | 1 << 16;
    return pipe_of(k, *s, kinds, vertex_part(*s, k.vertex), fragment_part(*s, kinds, k.fragment));
}
static void end() { need(!validation_messages, "the validation layer has nothing to say"); device_stop(); printf("%d wrong\n", failed); fflush(stdout); TerminateProcess(GetCurrentProcess(), failed ? 1 : 0); }
int main(int n, char** a) {
    if (n < 3) return 2; const bool again = !strcmp(a[2], "again"), step = !strcmp(a[2], "step"), undrawn = !strcmp(a[2], "undrawn"); shader_store(a[1]); Settings set; set.window = false; set.vsync = false; set.check = true;
    if (step) {
        if (!device_start(set)) return 2; if (device.libraries) need(pipes_ready(), "a start that prepared everything counts as the step"); std::string why; need(pipes_prepare(2, [](u32, u32) { return true; }, &why) && why.empty(), "the step works with opened programs alone"); need(pipes_ready(), "and is known as done afterwards");
        end(); return 0;
    }
    static State s{}; static tmx::rt::gpu::TextMemory none; s.memory = &none; chip_start(s, set); if (!device.device) return 2;
    const auto v = vertex("MOV o0, v0; MOV o1, v3", 2), f = fragment("MOV R0, f1", 2), f2 = fragment("MUL R0, f1, f1", 7), other = fragment("ADD R0, f1, f1", 3); auto late = [] { return pipe_stats.late.load(); };
    if (undrawn) { program_opened(v.data()); need(soon([] { return pipe_stats.taken == 1; }), "one program is opened, nothing is drawn"); chip_stop(); need(store_has("programs_met"), "it is kept"); end(); return 0; }
    if (!again) {
        auto broken = v; broken[0] = 'X'; program_opened(broken.data()); auto odd = f; odd[9] = 8; program_opened(odd.data()); need(pipe_stats.opened == 0, "what is no program is not taken");
        for (int i = 0; i < 3; i++) for (auto* p : { &v, &f, &f2 }) program_opened(p->data()); need(pipe_stats.opened == 3, "three programs, opened three times each, count once each"); need(soon([] { return pipe_stats.taken == 3; }), "all three are new");
        if (!device.libraries) puts("this card has no general parts: a first draw waits here as it did"); else {
            need(soon([] { return pipe_stats.prepared >= 3; }), "their general parts are made without a draw"); u64 was = late(); Pipe* p = draw(v, f, 0); need(p && p->now && late() == was && pipe_stats.linked == 1, "the first draw of an opened program does not wait"); p = draw(v, f2, 0); need(p && p->now && late() == was, "nor does that of the other");
            p = draw(v, other, 0); need(p && p->now && late() == was + 1, "a program that was never opened waits, as before (the test can tell)"); need(soon([] { return pipe_stats.swapped >= 2; }), "the exact pipelines come later"); }
    } else {
        need(soon([] { return pipe_stats.ready_after > 0; }), "the start's work is done"); if (device.libraries) need(soon([] { return store_has("ready"); }), "and written down"); Pipe* p = draw(v, f, 0); need(p && p->now && p->now != p->linked && late() == 0, "what was drawn the last time is there exactly"); if (device.libraries) { p = draw(v, f2, 1); need(p && p->now && late() == 0, "an opened program in a new state does not wait"); }
    }
    chip_stop(); end(); return 0;
}
