// The translated code and the program that runs it, seen from both sides. Translated game code must not be given away, so a release holds the runtime alone
// (compiled with TMX_SPLIT) and every player's PC makes the other half, tmx_code.dll, from the player's own copy (launcher/src/prepare.cpp). The two meet in one
// function, tmx_game_code: the runtime hands over its own functions and gets the tables. The DLL imports nothing, so no Windows or C library files are needed to
// link it. Without TMX_SPLIT everything is one program, as in tools/build_runtime.py.
// The DLL holds nothing but translated code: spu_run.cpp and the native versions of SPU programs (effects_*.cpp) are in the runtime, where they can use all of it.
// An `inline` variable of a header exists twice, once on each side; what both have to see is handed over below (lines, code, the native loops).
// The game says which parts there are (game.txt): one or more programs, of which one runs at a time, and any number of the system's libraries. build/made/parts.inc lists them (tools/game_file.py).
#pragma once
#include <tmx/spu.h>
namespace tmx {
struct CodeEntry { u32 at; Fn* f; }; struct ImportEntry { const char* library; u32 nid, slot; };
struct Part { const CodeEntry* code; u32 count, text, end, entry; const ImportEntry* imports; u32 import_count, first; const char* name; };      // the programs in the order of game.txt, then the libraries. first: the number of its first import, 0 for a program; name: as in game.txt
struct RuntimeSide {                                                  // what translated code calls; the order is part of kSplitVersion
    void (*bad_call)(Ppu&, u8*, u32, u32); void (*bad_instruction)(Ppu&, u32, u32); void (*trap)(Ppu&, u8*, u32); void (*import_call)(Ppu&, u8*, u32); void (*system_call)(Ppu&, u8*); u64 (*timebase)();
    bool (*store_conditional)(Ppu&, u8*, u32, u64, u32); void* (*jump_buffer)(Ppu&, u32); void (*long_jump)(Ppu&, u32);
    void (*spu_bad)(Spu&, u32, const char*); u32 (*spu_channel_count)(Spu&, u8*, u32); bool (*spu_event_due)(Spu&, bool); u32 (*spu_read_channel)(Spu&, u8*, u32); u32 (*spu_stop)(Spu&, u8*, u32, u32); void (*spu_write_channel)(Spu&, u8*, u32, u32);
    u32 (*spu_call_outside)(Spu&, u8*, u32, u32); u32 (*spu_odd)(Spu&, u8*, u32); u32 (*spu_interrupt)(Spu&, u32, bool); bool (*holds_all)(const V*, const spu::Need*, u32); void* const* loops; u64 loop_count;      // spu_run.cpp, and the game's native loops in the order of build/made/spu_natives.inc
#ifdef TMX_SPU_MFC
    void (*spu_command)(Spu&, u8*, u32);
#endif
    char* (*getenv)(const char*); void *setjmp, *memset, *memcpy, *memmove, *memcmp; f32 (*exp2f)(f32); f32 (*log2f)(f32); u32* lines; Fn** code; u32 code_begin, code_words;
    CodeState* states; void (*code_hook)(Ppu&, u8*, u32);                 // changes of the game that an option turns on (the game's patches.txt)
    u64 (*device_load)(Ppu&, u8*, u32, u32); void (*device_store)(Ppu&, u8*, u32, u64, u32);      // registers of raw SPUs (`device` in the same list)
};
struct CodeSide {
    u32 version, ppu_size, spu_size, program_size; const Part* parts; u32 part_count, program_count; const SpuProgram* const* spu_list; const u32* spu_of; u32 spu_count; void (*set_code)(Fn**, u32, u32);
    u32 (*spu_step)(Spu&, u8*, u32);
};      // spu_of: how many of the SPU programs belong to each program of the game, null if it has only one
#ifdef _WIN32
constexpr u32 kSplitVersion = 8;
#else
constexpr u32 kSplitVersion = 1000008;                                // the Linux half is compiled with other flags
#endif
constexpr u32 kFirstLibraryImport = 1000, kImportNumbers = 2048;      // below the first the imports of the program that runs, from it on those of the libraries (tools/game_file.py: FIRST_IMPORT)
const Part& part(u32 i); u32 part_count(); u32 program_count(); const u32* spu_counts();      // for the runtime, in both ways of building it
}
