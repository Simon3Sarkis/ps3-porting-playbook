// Between upscale.cpp and the makers' own doors (upscale_amd.cpp, upscale_dlss.cpp, upscale_xess.cpp)
#pragma once
#include "upscale.h"
#include <vector>
namespace tmx::rt { void log(const char* format, ...); }
namespace tmx::rt::gpu::upscale {
struct Card { VkInstance instance; VkPhysicalDevice physical; VkDevice device; VkPhysicalDeviceProperties properties; }; extern Card card;
struct Door {
    const char* (*suits)();                                            // is it a card for this maker at all, as far as one can know without the maker's files? nullptr, or a word of why_not()
    bool (*there)();                                                   // its files are there and right; null: it needs none
    const char* (*wish)(std::vector<const char*>& extensions, VkPhysicalDeviceFeatures2& chain);      // before the device is made, with the files there: what the maker wants switched on. May be null
    const char* (*begin)();                                            // the device is there
    void* (*make)(const Work&, Choice);                                // for one view of this size; its commands go into Work::cb. nullptr: it failed (said in the log)
    bool (*work)(void*, const Work&, bool forget);
    void (*end)(void*);                                                // the card is done with it
    void (*stop)();
};
extern std::atomic<uint32_t> truth;                                   // model_now(): the letter, + 256 when it is forced
uint32_t preset_told(const std::string& line, const char* quality);    // the same out of a line of NVIDIA's log; 0: it says nothing about this quality, "(Perf)"
struct Enter { Enter(Maker, const Door&); };                           // each door enters itself at the start of the program, so upscale.cpp stands alone where there is none (tests of the renderer)
extern const char* (*files_now)(Maker);                                // upscale_fetch.cpp: what has become of its files since the start: "restart" (they came), "files" (they were taken away), "going" (they go at the next start), nullptr: nothing
void want(std::vector<const char*>& extensions, const char* name);     // once each
bool has_extension(const char* name);
std::wstring files_of(Maker);                                          // upscale_files.cpp: the folder with this maker's files, checked, with a \ at the end; empty: they are not there
}
