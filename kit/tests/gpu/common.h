// What the tests of shaders.cpp share: programs from files, texture kinds from the registers, a validator (libSPIRV-Tools-shared.dll of MSYS2, only for tests), threads.
#pragma once
#include "recording.h"
#include <atomic>
#include <filesystem>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>
using namespace tmx::rt::gpu;
struct Validator {
    void* (*create)(int); int (*validate)(void*, const u32*, size_t, void**); void (*free_text)(void*); void* context = nullptr;
    Validator() { const wchar_t* at = _wgetenv(L"PORT_SHADER_TOOLS"); SetDllDirectoryW(at); HMODULE m = at ? LoadLibraryW((std::wstring(at) + L"/libSPIRV-Tools-shared.dll").c_str()) : nullptr; SetDllDirectoryW(nullptr); if (!m) { printf("no validator\n"); exit(2); }
        create = (void* (*)(int))(void*)GetProcAddress(m, "spvContextCreate"); validate = (int (*)(void*, const u32*, size_t, void**))(void*)GetProcAddress(m, "spvValidateBinary"); free_text = (void (*)(void*))(void*)GetProcAddress(m, "spvDiagnosticDestroy"); context = create(25); }     // SPV_ENV_VULKAN_1_3
    std::string check(const std::vector<u32>& w) const { struct Diagnostic { size_t position[3]; char* error; bool text; }* d = nullptr; int r = validate(context, w.data(), w.size(), (void**)&d); std::string s; if (r) s = d && d->error ? d->error : "invalid"; if (d) free_text(d); return s; }
};
inline std::vector<u8> read_file(const std::filesystem::path& p) { std::vector<u8> b(std::filesystem::file_size(p)); FILE* f = _wfopen(p.c_str(), L"rb"); fread(b.data(), 1, b.size(), f); fclose(f); return b; }
struct TextMemory : Memory { std::vector<u8> bytes = std::vector<u8>(0x10000); u8* at(Space, u32 o, u32 n) override { return (u64)o + n <= bytes.size() ? &bytes[o] : nullptr; } bool read(Space s, u32 o, void* to, u32 n) override { memset(to, 0, n); u8* p = at(s, o, n); if (p) memcpy(to, p, n); return p; } bool write(Space s, u32 o, const void* f, u32 n) override { u8* p = at(s, o, n); if (p) memcpy(p, f, n); return p; } };
struct Bench {                                                        // a state with one program in it
    TextMemory memory; std::unique_ptr<State> s = std::make_unique<State>(); std::array<TextureKind, 16> kinds{};
    Bench() { memset(s.get(), 0, sizeof *s); s->memory = &memory; set(0x1FF4, 0x3FF03F); set(0x220, 0x1F); set(0x1D60, 0x2000400); set(0x8E4, 0x101); set(0x1FF0, 0xFFFF); set(0x8CC, 0x2601); for (u32 i = 0; i < 16; i++) set(0x1740 + i * 4, 0x2042); for (auto& k : kinds) k = { VK_IMAGE_VIEW_TYPE_2D, false, false, false }; }
    void set(u32 m, u32 v) { s->reg[m >> 2] = v; }
    void vertex(const void* p, size_t n) { memset(s->program, 0, sizeof s->program); memcpy(s->program, p, n); }
    void fragment(const void* p, size_t n) { std::fill(memory.bytes.begin(), memory.bytes.end(), (u8)0); memcpy(&memory.bytes[0x100], p, n); }
};
inline void texture_kinds(const State& s, std::array<TextureKind, 16>& k) {      // the test's own idea of what decode.cpp will say
    for (u32 u = 0; u < 16; u++) { k[u] = { VK_IMAGE_VIEW_TYPE_2D, false, false, false }; if (!(s(0x1A0C + u * 32) >> 31)) continue; u32 f = s(0x1A04 + u * 32), d = f >> 4 & 15, c = f >> 8 & 0x9F, z = s(0x1A08 + u * 32) >> 28;
        k[u].type = f >> 2 & 1 ? VK_IMAGE_VIEW_TYPE_CUBE : d == 1 ? VK_IMAGE_VIEW_TYPE_1D : d == 3 ? VK_IMAGE_VIEW_TYPE_3D : VK_IMAGE_VIEW_TYPE_2D; k[u].compare = c >= 0x90 && c <= 0x93 && z && z != 7; }
}
template <class F> void parallel(size_t n, const F& f, int threads = 8) { std::atomic<size_t> next{ 0 }; std::vector<std::thread> t; for (int i = 0; i < threads; i++) t.emplace_back([&] { for (size_t k; (k = next++) < n;) f(k); }); for (auto& x : t) x.join(); }
