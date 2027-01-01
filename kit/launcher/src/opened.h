// Program files of a PlayStation 3 game that are unlocked already. Three kinds need no key and no RPCS3: an ELF file, a "debug" SELF (the maker's own kind, never encrypted), and what another tool has made of a locked one.
// Nothing here opens a locked file, and nothing looks for a key. Knows no game and nothing of the rest of the setup, so that a port with a setup of its own can take the two files as they are.
#pragma once
#include <cstdint>
#include <string>
namespace tmx::ui::opened {
enum class Head { ELF, DEBUG, LOCKED, NONE };                         // ELF: unlocked; DEBUG: an ELF in an unencrypted wrapper; LOCKED: a SELF that needs a key; NONE: no program at all (or the whole disc is still encrypted)
Head head_of(const void* first, size_t bytes);                        // of the first 32 bytes of a file
inline bool is_open(Head h) { return h == Head::ELF || h == Head::DEBUG; }
constexpr size_t kMost = 64u << 20;                                   // no program of the console is longer
bool unwrap(std::string& file);                                       // a debug SELF becomes the ELF in it, an ELF stays. false: neither, or it is damaged
// Tools write the same program with other tables, other gaps and more behind the end. What counts is what the console would have in its memory: that is taken out of `elf` and laid into the file as RPCS3 makes it, so that
// everything behind it can go by one sum. frame: the tables of that file (tools/program_frame.py), numbers only; empty: the tables of `elf` itself are good enough. "" = it is another program (patched, another version) or none
std::string laid(const std::string& elf, const std::string& frame);
// All of it. right(bytes): has the file the sum that the port was made from? true: `file` is that file now. false: it is open, but another program; file is then unwrapped
template <class Right> bool as_made(std::string& file, const std::string& frame, const Right& right) {
    if (right(file)) return true; if (!unwrap(file)) return false; if (right(file)) return true;
    for (const std::string& f : { std::string(), frame }) if (std::string t = laid(file, f); !t.empty() && right(t)) { file = std::move(t); return true; } return false; }
}
