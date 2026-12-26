// The files inside the program (launcher/launcher.rc on Windows)
#include "host.h"
#include "../../launcher/src/resources.h"
#define FILE_IN(name, path) __asm__(".section .rodata\n.balign 16\n" #name "_begin:\n.incbin \"" path "\"\n" #name "_end:\n.byte 0\n.text\n"); extern "C" __attribute__((visibility("hidden"))) const char name##_begin[], name##_end[];
FILE_IN(tmx_font, TMX_FONT_FILE)
FILE_IN(tmx_licences, TMX_LICENCES_FILE)      // both from build_linux.py: the game's own or the kit's
static const struct Res { int id; const char *a, *b; } all[] = { { ID_FONT_TITLE, tmx_font_begin, tmx_font_end }, { ID_LICENCES, tmx_licences_begin, tmx_licences_end } };
HRSRC FindResourceW(HMODULE, LPCWSTR id, LPCWSTR) { for (auto& r : all) if (r.id == (int)(size_t)id) return (HRSRC)&r; return nullptr; }
HGLOBAL LoadResource(HMODULE, HRSRC r) { return (HGLOBAL)r; }
LPVOID LockResource(HGLOBAL r) { return r ? (LPVOID)((const Res*)r)->a : nullptr; }
DWORD SizeofResource(HMODULE, HRSRC r) { return r ? (DWORD)(((const Res*)r)->b - ((const Res*)r)->a) : 0; }
HANDLE LoadImageW(HINSTANCE, LPCWSTR, UINT, int, int, UINT) { return nullptr; }   // the icon: Steam shows its own
