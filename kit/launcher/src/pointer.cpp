// The port's own mouse pointer and the files inside the program (launcher.rc): used by the launcher and in the game's own menus.
#include "pointer.h"
#include "raster.h"
#include "../overlay/cursor.h"
#include <map>
namespace tmx::ui {
std::string resource(int id) { HMODULE m = GetModuleHandleW(nullptr); HRSRC r = FindResourceW(m, MAKEINTRESOURCEW(id), RT_RCDATA); return r ? std::string((const char*)LockResource(LoadResource(m, r)), SizeofResource(m, r)) : std::string(); }
HCURSOR menu_cursor(float height, bool pressed) {
    static std::map<std::pair<int, bool>, HCURSOR> made; auto& c = made[{ (int)height, pressed }]; if (c) return c; auto style = make_menu_cursor(); if (style.normal.empty()) return c = LoadCursorW(nullptr, IDC_ARROW); if (style.pressed.empty()) style.pressed = style.normal; auto i = rex::ui::RenderMenuCursor(pressed ? style.pressed : style.normal, height); if (i.width <= 0) return LoadCursorW(nullptr, IDC_ARROW);
    BITMAPV5HEADER h{}; h.bV5Size = sizeof h; h.bV5Width = i.width; h.bV5Height = -i.height; h.bV5Planes = 1; h.bV5BitCount = 32; h.bV5Compression = BI_BITFIELDS; h.bV5RedMask = 0xFF0000; h.bV5GreenMask = 0xFF00; h.bV5BlueMask = 0xFF; h.bV5AlphaMask = 0xFF000000; void* bits = nullptr; HDC dc = GetDC(nullptr); HBITMAP colour = CreateDIBSection(dc, (BITMAPINFO*)&h, DIB_RGB_COLORS, &bits, nullptr, 0), mask = CreateBitmap(i.width, i.height, 1, 1, nullptr); ReleaseDC(nullptr, dc);
    for (int n = 0; n < i.width * i.height; n++) { auto* p = &i.rgba[n * 4]; ((u32*)bits)[n] = p[2] | p[1] << 8 | p[0] << 16 | (u32)p[3] << 24; } ICONINFO ii{ FALSE, (DWORD)i.hot_x, (DWORD)i.hot_y, mask, colour }; c = CreateIconIndirect(&ii); DeleteObject(colour); DeleteObject(mask); return c;
}
}
