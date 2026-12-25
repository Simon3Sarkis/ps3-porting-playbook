// Writes the icon in all sizes (tools and tests only): icon_tool OUT.ico [OUT.png 1024]
#include "art.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <windows.h>
using namespace tmx; using namespace tmx::ui;
int wmain(int n, wchar_t** a) {
    static const int sizes[] = { 16, 20, 24, 32, 40, 48, 64, 96, 128, 256 }; std::vector<std::string> data; CoInitializeEx(nullptr, COINIT_MULTITHREADED); wchar_t tmp[MAX_PATH]; for (int s : sizes) {
        Picture p = icon_picture(s); std::string d; if (s >= 96) { swprintf(tmp, MAX_PATH, L"%ls.%d.png", a[1], s); if (!save_png(tmp, p, true)) return 1; FILE* f = _wfopen(tmp, L"rb"); char b[4096]; for (size_t k; (k = fread(b, 1, sizeof b, f)) > 0;) d.append(b, k); fclose(f); _wremove(tmp); }
        else { BITMAPINFOHEADER h{ sizeof h, s, s * 2, 1, 32, BI_RGB }; d.assign((char*)&h, sizeof h); int mask = (s + 31) / 32 * 4; for (int y = s - 1; y >= 0; y--) for (int x = 0; x < s; x++) { u32 c = p.row(y)[x], al = c >> 24, o = al << 24; if (al) for (int k = 0; k < 24; k += 8) o |= std::min(255u, ((c >> k & 255) * 255 + al / 2) / al) << k; d.append((char*)&o, 4); } for (int y = s - 1; y >= 0; y--) { std::string m(mask, 0); for (int x = 0; x < s; x++) if (!(p.row(y)[x] >> 24)) m[x / 8] |= 0x80 >> (x & 7); d += m; } } data.push_back(d); }
    FILE* f = _wfopen(a[1], L"wb"); if (!f) return 1; u16 head[3] = { 0, 1, (u16)std::size(sizes) }; fwrite(head, 2, 3, f); u32 at = 6 + 16 * (u32)std::size(sizes); for (size_t i = 0; i < std::size(sizes); i++) { u8 e[16] = { (u8)sizes[i], (u8)sizes[i], 0, 0, 1, 0, 32, 0 }; u32 z = (u32)data[i].size(); memcpy(e + 8, &z, 4); memcpy(e + 12, &at, 4); fwrite(e, 1, 16, f); at += z; } for (auto& d : data) fwrite(d.data(), 1, d.size(), f); fclose(f); if (n > 2) save_png(a[2], icon_picture(1024), true); return 0;
}
