// The vertex and fragment programs in the player's own game files, found without running the game. No Vulkan, nothing of the game's memory.
//
// Every program lies in the files as Sony's compiler wrote it, behind a head of 32 bytes that begins with "CGB": in the .ngp part of the archives (.psarc, zlib) and in the EBOOT itself.
// Games of the first years have the older head of 32 bytes that begins with the number of a profile (0x1B5B, 0x1B5C), then the parameters, then the text; it is taken as if it were the newer one.
// The game copies them into memory it shares with the graphics chip and only writes constants into the text of fragment programs; which places those are can be seen in the program.
#pragma once
#include <functional>
#include <string>
#include <vector>
#include "gpu.h"
namespace tmx::rt::gpu {
struct Program {
    bool fragment; u8 head[32]; std::vector<u8> text;                 // as in the file: big-endian; fragment programs with the halves of their words exchanged
    u32 inputs() const { return (u32)head[12] << 24 | head[13] << 16 | head[14] << 8 | head[15]; }                    // fragment: what it reads, in the bits of register 0x1FF4
    u32 control() const { return (u32)head[24] << 24 | head[25] << 16 | head[26] << 8 | head[27]; }                   // fragment: register 0x1D60; the number of registers is in it only if the program had the older head
};
struct Found { std::vector<Program> programs; u32 files = 0, archives = 0; std::vector<std::string> trouble; };       // trouble: files that could not be read, for the log
// All different programs of the game: `own` are the decrypted programs of the game (all of them, whichever runs), every .psarc below `folders` is looked through. Uses `threads` threads. `step` is told how far it is (bytes) and may say false: stop
Found find_programs(const std::vector<std::string>& own, const std::vector<std::string>& folders, u32 threads, const std::function<bool(u64 done, u64 all)>& step = {});
void programs_in(const u8* data, size_t bytes, std::vector<Program>& to);                   // those inside a piece of memory
bool inflate(const u8* from, size_t bytes, u8* to, size_t room);                            // zlib's format; false: damaged, or not exactly `room` bytes
bool read_archive(const std::string& file, const std::function<bool(const std::string& name)>& wanted, const std::function<bool(const std::string& name, u64 at, const u8* data, size_t bytes)>& take, std::string* trouble = nullptr);   // PSARC, a block at a time
struct ProgramPlace { const char* file; unsigned at; };               // where a program without a head lies: a file in one of the archives, and the byte in it (unpacked)
std::vector<std::string> archives_below(const std::vector<std::string>& folders);           // every .psarc there, sorted by name
void pipes_files(const std::vector<std::string>& own, const std::vector<std::string>& folders);     // pipes.cpp: where the player's copy lies
u32 pipes_listed();                                                   // pipes.cpp: how many pipelines the list of the game has
// What was found, in one file, so that the archives are read once. It holds the game's own code: it stays on the player's PC like the game itself
std::vector<u32> pack_programs(const std::vector<Program>&); std::vector<Program> unpack_programs(const std::vector<u32>&);
// Puts a program into a chip that has nothing else, as the game would: its registers then say what the shader depends on. `text` must have 16 KB and stay
void place_program(State& s, const Program& p, u8* text);
struct TextMemory final : Memory {                                    // graphics memory that holds nothing but one fragment program
    alignas(16) u8 text[1024 * 16 + 64]{}; u8* at(Space s, u32 offset, u32 size) override { return s == LOCAL && offset + (u64)size <= sizeof text ? text + offset : nullptr; }
    bool read(Space, u32, void* to, u32 size) override { memset(to, 0, size); return false; } bool write(Space, u32, const void*, u32) override { return false; }
};
}
