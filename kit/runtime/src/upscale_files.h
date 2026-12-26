// The files of the makers' upscalers that are not in this program: what they are, where the maker offers them, and whether they are there and right
#pragma once
#include "upscale.h"
#include <span>
namespace tmx::rt::gpu::upscale {
struct Far { const char *name, *address; uint64_t bytes; const char* sha256; };      // address: behind https://raw.githubusercontent.com/, where GitHub keeps the files of the maker's own project, at the tag of the release
struct Pack { Maker maker; const char *title, *version, *folder, *owner; std::span<const Far> files; const char* licence; uint64_t bytes; const char* made = nullptr; };      // licence: the name of the file with the maker's licence, one of `files`: it is shown before anything else is fetched. made: a library that this PC makes out of them (upscale_build.cpp); its number is DLSS_CONNECT
extern bool (*finish)(const Pack&, const std::wstring& folder);        // makes it; upscale_build.cpp puts itself here. false: it cannot be made, the log says why
const Pack* pack(Maker);                                               // nullptr: nothing to fetch (FSR 3 is built in)
std::wstring upscaler_folder();                                        // the player's own folder for them, with a \ at the end
bool right(const std::wstring& file, const Far&);                      // is it there, of this length and with this checksum?
constexpr wchar_t kComing[] = L"not-complete.txt";                    // lies in the folder of a pack while its files are on their way. When the program ends meanwhile, the next one takes away what is there of it
constexpr wchar_t kGoing[] = L"remove-at-next-start.txt";              // lies in the folder of a pack whose files Windows still holds: the next start takes them away before anything is loaded
void remove_pack(const Pack&, const std::wstring& folder);             // only the files of the table, by name; the folder only when it is empty then
std::wstring folder_of(const Pack&);
bool make_up(const Pack&, const std::wstring& folder);                 // finish() and the checksum of what it made, which is looked at before each start
}
