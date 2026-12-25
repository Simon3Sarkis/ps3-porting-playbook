// Vulkan's functions, taken from vulkan-1.dll.
#include "vk.h"
#include <psapi.h>
#include <algorithm>
#include <string>
#include <vector>
namespace tmx::rt { void log(const char* format, ...); }
#define X(n) PFN_##n n;
PFN_vkGetInstanceProcAddr vkGetInstanceProcAddr; TMX_VK_GLOBAL(X) TMX_VK_INSTANCE(X) TMX_VK_DEVICE(X)
#undef X
namespace tmx::rt::gpu {
// Overlays and recorders of other programs hang themselves into every program that uses the card: their files come with the instance and the device. Their names go into the log, because they are part of every fault and every
// measurement. Not told: what was there before, the files of Windows (the driver's lie there too) and those beside the program. Names only: a folder may hold the player's name
static std::vector<HMODULE> files_before;
static std::vector<HMODULE> files_loaded() { std::vector<HMODULE> v(1024); DWORD n = 0; if (!K32EnumProcessModules(GetCurrentProcess(), v.data(), (DWORD)(v.size() * sizeof(HMODULE)), &n)) n = 0; v.resize(std::min(v.size(), n / sizeof(HMODULE))); return v; }
static void tell_guests() {
    wchar_t windows[MAX_PATH]{}, own[MAX_PATH]{}, f[MAX_PATH]; GetWindowsDirectoryW(windows, MAX_PATH); GetModuleFileNameW(nullptr, own, MAX_PATH - 1); if (wchar_t* e = wcsrchr(own, L'\\')) e[1] = 0; std::string names;
    for (HMODULE m : files_loaded()) {
        if (std::find(files_before.begin(), files_before.end(), m) != files_before.end() || !GetModuleFileNameW(m, f, MAX_PATH) || !_wcsnicmp(f, windows, wcslen(windows)) || !_wcsnicmp(f, own, wcslen(own))) continue;
        const wchar_t* n = wcsrchr(f, L'\\'); if (!names.empty()) names += ", "; for (n = n ? n + 1 : f; *n; n++) names += *n < 128 ? (char)*n : '?';
    }
    if (!names.empty()) log("graphics: other programs' files came with the card (overlays, recorders): %s", names.c_str());
}
bool vk_load() {
    files_before = files_loaded();
    HMODULE d = LoadLibraryExW(L"vulkan-1.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32); if (!d) return false; vkGetInstanceProcAddr = (PFN_vkGetInstanceProcAddr)(void*)GetProcAddress(d, "vkGetInstanceProcAddr"); if (!vkGetInstanceProcAddr) return false;
#define X(n) n = (PFN_##n)vkGetInstanceProcAddr(nullptr, #n);
    TMX_VK_GLOBAL(X)
#undef X
    return vkCreateInstance != nullptr;
}
void vk_load_instance(VkInstance i) {
#define X(n) n = (PFN_##n)vkGetInstanceProcAddr(i, #n);
    TMX_VK_INSTANCE(X)
#undef X
}
void vk_load_device(VkDevice d) {
#define X(n) n = (PFN_##n)vkGetDeviceProcAddr(d, #n);
    TMX_VK_DEVICE(X)
#undef X
    tell_guests();
}
}
