// The port asks Vulkan for a window of Windows; here it gets one of X11. Three functions differ, everything else goes straight to the driver
#include "host.h"
#include "window.h"
#include <dlfcn.h>
#include <vector>
#include <xcb/xcb.h>
#define VK_NO_PROTOTYPES
#define VK_USE_PLATFORM_WIN32_KHR
#include <vulkan/vulkan.h>
typedef struct { VkStructureType sType; const void* pNext; VkFlags flags; xcb_connection_t* connection; xcb_window_t window; } XcbSurface; typedef VkResult (VKAPI_PTR *MakeXcbSurface)(VkInstance, const XcbSurface*, const VkAllocationCallbacks*, VkSurfaceKHR*);
static PFN_vkGetInstanceProcAddr real; static PFN_vkCreateInstance make_instance;
static VKAPI_ATTR VkResult VKAPI_CALL surface(VkInstance i, const VkWin32SurfaceCreateInfoKHR* s, const VkAllocationCallbacks* a, VkSurfaceKHR* out) { auto f = (MakeXcbSurface)real(i, "vkCreateXcbSurfaceKHR"); auto* c = tmx_window_connection(); if (!f || !c) return VK_ERROR_EXTENSION_NOT_PRESENT; XcbSurface x{ (VkStructureType)1000005000, nullptr, 0, c, tmx_window_id(s->hwnd) }; return f(i, &x, a, out); }
static VKAPI_ATTR VkResult VKAPI_CALL instance(const VkInstanceCreateInfo* c, const VkAllocationCallbacks* a, VkInstance* out) { VkInstanceCreateInfo n = *c; std::vector<const char*> e(c->ppEnabledExtensionNames, c->ppEnabledExtensionNames + c->enabledExtensionCount); for (auto& s : e) if (!strcmp(s, VK_KHR_WIN32_SURFACE_EXTENSION_NAME)) s = "VK_KHR_xcb_surface"; n.ppEnabledExtensionNames = e.data(); return make_instance(&n, a, out); }
static VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL ask(VkInstance i, const char* n) { if (!strcmp(n, "vkCreateWin32SurfaceKHR")) return (PFN_vkVoidFunction)surface; if (!strcmp(n, "vkCreateInstance")) { make_instance = (PFN_vkCreateInstance)real(i, n); return (PFN_vkVoidFunction)instance; } return real(i, n); }
FARPROC tmx_vulkan(void* m, const char* n) { if (strcmp(n, "vkGetInstanceProcAddr")) return nullptr; real = (PFN_vkGetInstanceProcAddr)dlsym(m, n); return real ? (FARPROC)ask : nullptr; }
