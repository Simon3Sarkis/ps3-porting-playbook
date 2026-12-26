// What launcher/src/bring_saves.cpp needs of launcher/src/sources.cpp, for the Steam Deck: there is no RPCS3 to look for, a saved game comes from the PC version by way of the add-on (from_pc/)
#include "../../launcher/src/sources.h"
#include "../src/game_file.h"
#include <cstring>
namespace tmx::ui {
std::wstring program_name() { return fs::u8path(game_file().program).wstring(); }
std::string utf8(const fs::path& p) { const std::u8string s = p.u8string(); return std::string(s.begin(), s.end()); }
fs::path find_rpcs3(const std::vector<fs::path>&) { return {}; }
fs::path rpcs3_drive(const fs::path&, const char*) { return {}; }
static uint64_t le(const char* p, int n) { uint64_t x = 0; for (int i = n; i-- > 0;) x = x << 8 | (unsigned char)p[i]; return x; }
std::map<std::string, std::string> read_sfo(const std::string& b) {
    std::map<std::string, std::string> r; if (b.size() < 20 || memcmp(b.data(), "\0PSF", 4)) return r; uint32_t keys = le(&b[8], 4), data = le(&b[12], 4), n = le(&b[16], 4);
    for (uint32_t i = 0; i < n && 20 + 16 * (size_t)i + 16 <= b.size(); i++) { const char* e = &b[20 + 16 * i]; uint64_t k = (uint64_t)keys + le(e, 2), v = (uint64_t)data + le(e + 12, 4), len = le(e + 4, 4); if (k >= b.size() || v + len > b.size()) continue; std::string name(b.c_str() + k, strnlen(&b[k], b.size() - k)); r[name] = le(e + 2, 2) == 0x404 && len == 4 ? std::to_string(le(&b[v], 4)) : std::string(&b[v], strnlen(&b[v], len)); } return r;
}
}
