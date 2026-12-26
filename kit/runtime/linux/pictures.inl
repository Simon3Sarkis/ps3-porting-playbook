// Pictures in files on Linux, included by raster.cpp: PNG written without compression (only tests and TMX_STAGE_SHOT write any); reading is only needed by the set-up, which runs on the PC
#include <cstdio>
bool save_png(const std::wstring& path, const Picture& p, bool alpha) {
    if (p.px.empty()) return false; int n = alpha ? 4 : 3; std::string raw; raw.reserve((size_t)(p.width * n + 1) * p.height);
    for (int y = 0; y < p.height; y++) { raw += '\0'; const u32* s = p.row(y); for (int x = 0; x < p.width; x++) { u32 v = s[x], a = v >> 24; for (int c : { 16, 8, 0 }) { u32 k = v >> c & 255; if (alpha && a && a < 255) k = std::min(255u, (k * 255 + a / 2) / a); raw += (char)k; } if (alpha) raw += (char)a; } }
    auto be = [](u32 v) { char b[4] = { (char)(v >> 24), (char)(v >> 16), (char)(v >> 8), (char)v }; return std::string(b, 4); }; auto crc = [](const std::string& s) { u32 c = ~0u; for (unsigned char k : s) { c ^= k; for (int i = 0; i < 8; i++) c = c >> 1 ^ (c & 1 ? 0xEDB88320 : 0); } return ~c; };
    std::string z = "\x78\x01"; for (size_t i = 0; i < raw.size();) { size_t k = std::min<size_t>(65535, raw.size() - i); z += (char)(i + k == raw.size()); z += (char)(k & 255); z += (char)(k >> 8); z += (char)(~k & 255); z += (char)(~k >> 8 & 255); z.append(raw, i, k); i += k; } u32 a = 1, b = 0; for (unsigned char k : raw) { a = (a + k) % 65521; b = (b + a) % 65521; } z += be(b << 16 | a);
    auto chunk = [&](const char* name, const std::string& d) { std::string t = name + d; return be((u32)d.size()) + t + be(crc(t)); }; std::string f = std::string("\x89PNG\r\n\x1a\n", 8) + chunk("IHDR", be((u32)p.width) + be((u32)p.height) + std::string({ 8, (char)(alpha ? 6 : 2), 0, 0, 0 })) + chunk("IDAT", z) + chunk("IEND", "");
    FILE* o = _wfopen(path.c_str(), L"wb"); if (!o) return false; bool ok = fwrite(f.data(), 1, f.size(), o) == f.size(); return !fclose(o) && ok;
}
bool load_picture(const std::wstring&, Picture&) { return false; }
