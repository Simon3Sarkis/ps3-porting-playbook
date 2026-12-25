// The runtime's half of parts.h. Without TMX_SPLIT the tables are linked in; with it they come from tmx_code.dll beside the program, or from TMX_CODE.
#ifdef TMX_SPLIT
#include "parts.h"
#else
#include "parts_all.h"
#endif
#include "game_file.h"
#include "rt.h"
#include <cmath>
#include <iterator>
namespace tmx {
#ifndef TMX_SPLIT
static const AllParts& all() { static const AllParts a = all_parts(); return a; }
const Part& part(u32 i) { return all().part[i]; } u32 part_count() { return all().count; } u32 program_count() { return all().programs; } const u32* spu_counts() { return spu_of_all(); }
void code_table_changed() {}
#else
extern "C" int _setjmp(jmp_buf); const SpuProgram* const* kSpuList; u32 kSpuProgramCount;
static const CodeSide& code() {
    static const CodeSide* const s = [] {
        wchar_t at[1024]; DWORD n = GetEnvironmentVariableW(L"TMX_CODE", at, 1024); if (!n || n >= 1024) { GetModuleFileNameW(nullptr, at, 1024); wchar_t* e = wcsrchr(at, L'\\'); wcscpy_s(e ? e + 1 : at, 32, L"tmx_code.dll"); }
        HMODULE d = LoadLibraryW(at); if (!d) rt::stop("tmx_code.dll is missing or damaged (error %lu). It is made from your copy of the game: choose Repair, or start \"%s.exe\" with --repair.", GetLastError(), game_file().program.c_str());
        static void* const loops[] = {                                // the game's native loops in the order in which tmx_code.dll takes them; filled now, not when the program starts: they put themselves in at that time
#define LOOP(name, ...) (void*)name,
#include "spu_natives.inc"
#undef LOOP
            nullptr };
        auto f = (const CodeSide * (*)(const RuntimeSide*, u32))(void*)GetProcAddress(d, "tmx_game_code"); static RuntimeSide r{ bad_call, bad_instruction, trap, import_call, system_call, timebase, store_conditional, jump_buffer, long_jump,
            spu_bad, spu_channel_count, spu_event_due, spu_read_channel, spu_stop, spu_write_channel, spu_call_outside, spu_odd, spu_interrupt, spu::holds_all, loops, std::size(loops) - 1,
#ifdef TMX_SPU_MFC
            spu_command,
#endif
            ::getenv, (void*)_setjmp, (void*)memset, (void*)memcpy, (void*)memmove, (void*)memcmp, ::exp2f, ::log2f, g_line, nullptr, 0, 0, &code_own, code_hook, device_load, device_store };
        const CodeSide* c = f ? f(&r, kSplitVersion) : nullptr; if (!c || c->version != kSplitVersion || c->ppu_size != sizeof(Ppu) || c->spu_size != sizeof(Spu) || c->program_size != sizeof(SpuProgram)) rt::stop("tmx_code.dll belongs to another version of the port: choose Repair, or start \"%s.exe\" with --repair.", game_file().program.c_str()); return c;
    }(); return *s;
}
const Part& part(u32 i) { if (!kSpuList) { kSpuList = code().spu_list; kSpuProgramCount = code().spu_count; } return code().parts[i]; } u32 part_count() { return code().part_count; } u32 program_count() { return code().program_count; } const u32* spu_counts() { return code().spu_of; }
void code_table_changed() { code().set_code(g_code, g_code_begin, g_code_words); }                 // translated code looks into the runtime's table of functions through a pointer of its own
u32 spu_step(Spu& c, u8* ls, u32 pc) { return code().spu_step(c, ls, pc); }
#endif
}
