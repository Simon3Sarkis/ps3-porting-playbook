// Intel XeSS 3: libxess.dll, which the player fetches. Only its functions' types are here (third_party/xess, Intel's headers); they are looked up when it is loaded
#include "upscale_inner.h"
#if __has_include("xess/xess_vk.h")
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Weverything"
#include "xess/xess_vk.h"
#pragma clang diagnostic pop
#pragma clang diagnostic ignored "-Wmissing-field-initializers"          // the makers' structures begin with their type, the rest is zero
#pragma clang diagnostic ignored "-Wsign-compare"
namespace tmx::rt::gpu::upscale {
#define ALL(X) X(xessVKGetRequiredDeviceExtensions) X(xessVKGetRequiredDeviceFeatures) X(xessVKCreateContext) X(xessVKInit) X(xessVKExecute) X(xessDestroyContext) X(xessGetVersion) X(xessSetLoggingCallback) X(xessIsOptimalDriver) X(xessGetOptimalInputResolution)
static struct {
#define X(n) decltype(&::n) n;
    ALL(X)
#undef X
} f; static HMODULE library;
static const char* load() {
    if (library) return nullptr; const std::wstring d = files_of(XESS); if (d.empty()) return "files"; library = LoadLibraryExW((d + L"libxess.dll").c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32); if (!library) { log("upscaling: Intel's file cannot be loaded (Windows error %lu)", GetLastError()); return "broken"; } bool ok = true;
#define X(n) ok &= (f.n = (decltype(f.n))(void*)GetProcAddress(library, #n)) != nullptr;
    ALL(X)
#undef X
    return ok ? nullptr : "broken";
}
static const char* suits() { return has_extension(VK_EXT_MUTABLE_DESCRIPTOR_TYPE_EXTENSION_NAME) ? nullptr : "card"; }      // the one thing it cannot do without
static bool ready;
static const char* wish(std::vector<const char*>& e, VkPhysicalDeviceFeatures2& chain) {
    ready = false; if (const char* w = load()) return w; uint32_t n = 0; const char* const* names = nullptr; if (f.xessVKGetRequiredDeviceExtensions(card.instance, card.physical, &n, &names) != XESS_RESULT_SUCCESS) return "driver"; void* all = &chain; if (f.xessVKGetRequiredDeviceFeatures(card.instance, card.physical, &all) != XESS_RESULT_SUCCESS || all != &chain) return "driver"; for (uint32_t i = 0; i < n; i++) want(e, names[i]); ready = true; return nullptr;
}
struct Context { xess_context_handle_t it; };
static const char* begin() { return ready ? nullptr : files_of(XESS).empty() ? "files" : "restart"; }
static void* make(const Work& w, Choice c) {
    static const xess_quality_settings_t kSteps[] = { XESS_QUALITY_SETTING_AA, XESS_QUALITY_SETTING_ULTRA_QUALITY_PLUS, XESS_QUALITY_SETTING_ULTRA_QUALITY, XESS_QUALITY_SETTING_QUALITY, XESS_QUALITY_SETTING_BALANCED, XESS_QUALITY_SETTING_PERFORMANCE, XESS_QUALITY_SETTING_ULTRA_PERFORMANCE };      // in the order of kXess (upscale.cpp)
    Context x{}; auto bad = [&](const char* what, xess_result_t r) { log("upscaling: XeSS, %s: %d", what, (int)r); if (x.it) f.xessDestroyContext(x.it); return (void*)nullptr; }; if (auto r = f.xessVKCreateContext(card.instance, card.physical, card.device, &x.it); r != XESS_RESULT_SUCCESS) { x.it = nullptr; return bad("the start", r); }
    f.xessSetLoggingCallback(x.it, XESS_LOGGING_LEVEL_WARNING, [](const char* t, xess_logging_level_t) { static u32 n; if (n++ < 20) log("upscaler: %.300s", t); }); xess_2d_t out{ w.out.w, w.out.h }, best{}, least{}, most{}; if (f.xessGetOptimalInputResolution(x.it, &out, kSteps[c.step], &best, &least, &most) == XESS_RESULT_SUCCESS && !w.view) log("upscaling: XeSS itself would take %ux%u for this step", best.x, best.y);
    xess_vk_init_params_t p{}; p.outputResolution = out; p.qualitySetting = kSteps[c.step]; p.initFlags = XESS_INIT_FLAG_ENABLE_AUTOEXPOSURE | XESS_INIT_FLAG_RESPONSIVE_PIXEL_MASK; if (auto r = f.xessVKInit(x.it, &p); r != XESS_RESULT_SUCCESS) return bad("the size", r);
    if (static bool told; !told) { told = true; xess_version_t v{}; f.xessGetVersion(&v); log("upscaling: XeSS %u.%u.%u%s", v.major, v.minor, v.patch, f.xessIsOptimalDriver(x.it) == XESS_RESULT_WARNING_OLD_DRIVER ? "; Intel recommends a newer driver" : ""); } return new Context(x);
}
static bool work_(void* it, const Work& w, bool forget) {
    auto view = [](const Picture& p) { return xess_vk_image_view_info{ p.view, p.image, { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 }, p.format, p.w, p.h }; }; xess_vk_execute_params_t p{}; p.colorTexture = view(w.colour); p.velocityTexture = view(w.moves); p.depthTexture = view(w.depth); p.responsivePixelMaskTexture = view(w.mask); p.outputTexture = view(w.out);
    p.jitterOffsetX = w.shake.x; p.jitterOffsetY = w.shake.y; p.exposureScale = 1; p.resetHistory = forget; p.inputWidth = w.colour.w; p.inputHeight = w.colour.h; if (auto r = f.xessVKExecute(((Context*)it)->it, w.cb, &p); r != XESS_RESULT_SUCCESS) { log("upscaling: XeSS refuses a picture (%d)", (int)r); return false; } return true;
}
static void end_(void* it) { f.xessDestroyContext(((Context*)it)->it); delete (Context*)it; }
static void stop_() { ready = false; if (library) FreeLibrary(library); library = nullptr; }
static const Door mine{ suits, [] { return !files_of(XESS).empty(); }, wish, begin, make, work_, end_, stop_ }; static const Enter in(XESS, mine);
}
#endif
