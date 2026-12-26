// The window that covers the change from one program of the game to the next (handover.cpp has it and says why). For the new program: where it is, and the word that its own window is there
#pragma once
#define NOMINMAX
#include <windows.h>
#include <cstdio>
#include <cstdlib>
namespace tmx::rt {
constexpr UINT kCurtainNew = WM_APP + 1;                              // to the curtain: the new window is there (wParam)
inline HWND curtain_there() { const char* e = getenv("TMX_CURTAIN"); unsigned long long a, b, h = 0; return e && sscanf(e, "%llu,%llu,%llu", &a, &b, &h) == 3 && IsWindow((HWND)h) ? (HWND)h : nullptr; }
inline bool curtain_away() { const char* e = getenv("TMX_CURTAIN"); unsigned long long a, b, h; int away = 0; return e && sscanf(e, "%llu,%llu,%llu,%d", &a, &b, &h, &away) == 4 && away; }      // the player had put the old window away (minimised): the new one comes the same way
inline void curtain_up(HWND mine) { if (HWND h = curtain_there()) PostMessageW(h, kCurtainNew, (WPARAM)mine, 0); }
inline void window_calm(HWND h) {                                     // it neither grows out of the desktop nor shrinks into it
    static const auto set = (HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD))(void*)GetProcAddress(LoadLibraryW(L"dwmapi.dll"), "DwmSetWindowAttribute"); BOOL yes = TRUE; if (set) set(h, 3 /* DWMWA_TRANSITIONS_FORCEDISABLED */, &yes, sizeof yes);
}
}
