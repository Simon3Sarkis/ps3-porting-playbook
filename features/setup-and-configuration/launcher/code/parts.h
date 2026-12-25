// The translated code and the program that runs it, seen from both sides. Translated game code must not be given away, so a release holds the runtime alone
// (compiled with TMX_SPLIT) and every player's PC makes the other half, tmx_code.dll, from the player's own copy (launcher/src/prepare.cpp). The two meet in one
// function, tmx_game_code: the runtime hands over its own functions and gets the tables. The DLL imports nothing, so no Windows or C library files are needed to
// link it. Without TMX_SPLIT everything is one program, as in tools/build_runtime.py.
// The DLL holds nothing but translated code: spu_run.cpp and the native versions of SPU programs (effects_*.cpp) are in the runtime, where they can use all of it.
// An `inline` variable of a header exists twice, once on each side; what both have to see is handed over below (lines, code, spu_cull).
#pragma once
#include <tmx/spu.h>
#include <tmx/spu_functions.h>
inline void* spu_cull;                                                // stands in while spu.h has none: a name of tmx is found before this one
namespace tmx {
struct CodeEntry { u32 at; Fn* f; }; struct ImportEntry { const char* library; u32 nid, slot; };
struct Part { const CodeEntry* code; u32 count, text, end, entry; const ImportEntry* imports; u32 import_count; };      // 0 the game, 1 libsre, 2 libspurs_jq
struct RuntimeSide {                                                  // what translated code calls; the order is part of kSplitVersion
    void (*bad_call)(Ppu&, u8*, u32, u32); void (*bad_instruction)(Ppu&, u32, u32); void (*trap)(Ppu&, u8*, u32); void (*import_call)(Ppu&, u8*, u32); void (*system_call)(Ppu&, u8*); u64 (*timebase)();
    bool (*store_conditional)(Ppu&, u8*, u32, u64, u32); void* (*jump_buffer)(Ppu&, u32); void (*long_jump)(Ppu&, u32);
    void (*spu_bad)(Spu&, u32, const char*); u32 (*spu_channel_count)(Spu&, u8*, u32); bool (*spu_event_due)(Spu&, bool); u32 (*spu_read_channel)(Spu&, u8*, u32); u32 (*spu_stop)(Spu&, u8*, u32, u32); void (*spu_write_channel)(Spu&, u8*, u32, u32);
    u32 (*spu_call_outside)(Spu&, u8*, u32, u32); u32 (*spu_odd)(Spu&, u8*, u32); u32 (*spu_interrupt)(Spu&, u32, bool); bool (*holds_all)(const V*, const spu::Need*, u32); void* spu_cull;      // spu_run.cpp, and the native loop of program 01
    SpuFunctions functions;                                           // native versions of functions of the sound engine and of the geometry program
#ifdef TMX_SPU_MFC
    void (*spu_command)(Spu&, u8*, u32);
#endif
    char* (*getenv)(const char*); void *setjmp, *memset, *memcpy, *memmove, *memcmp; f32 (*exp2f)(f32); f32 (*log2f)(f32); u32* lines; Fn** code; u32 code_begin, code_words;
    CodeState* states; void (*code_hook)(Ppu&, u8*, u32);                 // changes of the game that an option turns on (tools/ppu/patches.txt)
};
struct CodeSide {
    u32 version, ppu_size, spu_size, program_size; Part parts[3]; const SpuProgram* const* spu_list; u32 spu_count; void (*set_code)(Fn**, u32, u32);
    u32 (*spu_step)(Spu&, u8*, u32); SpuFunctions functions;          // as they arrived, for split_test
};
constexpr u32 kSplitVersion = 8;
const Part& part(u32 i);                                              // for the runtime, in both ways of building it
}
