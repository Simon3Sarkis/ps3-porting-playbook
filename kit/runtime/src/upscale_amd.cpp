// AMD: FSR 3.1.6 (built in, upscale_fsr3.cpp) and FSR 4 (AMD's signed files, which bring FSR 3 along too). Both speak ffx_api.h
#include "upscale_inner.h"
#include "upscale_fsr3.h"
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Weverything"
#include "fsr3/api/include/ffx_api.h"
#include "fsr3/api/include/vk/ffx_api_vk.h"
#include "fsr3/upscalers/include/ffx_upscale.h"
#pragma clang diagnostic pop
#include <cstring>
#pragma clang diagnostic ignored "-Wmissing-field-initializers"          // the makers' structures begin with their type, the rest is zero
#pragma clang diagnostic ignored "-Wsign-compare"
namespace tmx::rt::gpu::upscale {
using u64 = uint64_t;
struct Calls { u32 (*create)(void**, void*); u32 (*destroy)(void**); u32 (*query)(void**, void*); u32 (*dispatch)(void**, const void*); };
static const Calls kOwn{ fsr3_create, fsr3_destroy, fsr3_query, fsr3_dispatch };
static HMODULE library; static PfnFfxCreateContext create_; static PfnFfxDestroyContext destroy_; static PfnFfxQuery query_; static PfnFfxDispatch dispatch_; static u64 version4;      // AMD's number for the FSR 4 that suits this card
static const Calls kTheirs{ [](void** c, void* d) { return (u32)create_(c, (ffxCreateContextDescHeader*)d, nullptr); }, [](void** c) { return (u32)destroy_(c, nullptr); }, [](void** c, void* d) { return (u32)query_(c, (ffxQueryDescHeader*)d); }, [](void** c, const void* d) { return (u32)dispatch_(c, (const ffxDispatchDescHeader*)d); } };
struct Context { void* it; const Calls* calls; };
static void told(uint32_t type, const wchar_t* text) { char t[300]; size_t i = 0; for (; text && text[i] && i < sizeof t - 1; i++) t[i] = text[i] < 128 ? (char)text[i] : '?'; t[i] = 0; static u32 n; if (n++ < 20) log("upscaler, %s: %s", type ? "warning" : "error", t); }
static VkDeviceContext here() { return { card.device, card.physical, (PFN_vkGetDeviceProcAddr)vkGetInstanceProcAddr(card.instance, "vkGetDeviceProcAddr") }; }
static FfxApiResource resource(const Picture& p, bool written) {
    FfxApiResource r{}; r.resource = (void*)p.image; r.description.type = FFX_API_RESOURCE_TYPE_TEXTURE2D; r.description.format = ffxApiGetSurfaceFormatVK(p.format); r.description.width = p.w; r.description.height = p.h; r.description.depth = 1; r.description.mipCount = 1; r.description.usage = written ? FFX_API_RESOURCE_USAGE_UAV : FFX_API_RESOURCE_USAGE_READ_ONLY; r.state = written ? FFX_API_RESOURCE_STATE_UNORDERED_ACCESS : FFX_API_RESOURCE_STATE_COMPUTE_READ; return r;
}
static void* make(const Work& w, Choice c) {
    const bool four = c.maker == FSR4; const Calls& k = four ? kTheirs : kOwn; ffxCreateContextDescUpscaleVersion v{}; v.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE_VERSION; v.version = FFX_UPSCALER_VERSION; ffxOverrideVersion o{}; o.header.type = FFX_API_DESC_TYPE_OVERRIDE_VERSION; o.header.pNext = &v.header; o.versionId = version4;
    ffxCreateBackendVKDesc b{}; b.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_BACKEND_VK; b.header.pNext = four ? &o.header : nullptr; b.deviceContext = here(); ffxCreateContextDescUpscale d{}; d.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE; d.header.pNext = &b.header; d.flags = FFX_UPSCALE_ENABLE_HIGH_DYNAMIC_RANGE | FFX_UPSCALE_ENABLE_AUTO_EXPOSURE; d.maxRenderSize = { w.colour.w, w.colour.h }; d.maxUpscaleSize = { w.out.w, w.out.h }; d.fpMessage = told;
    Context x{ nullptr, &k }; if (const u32 e = k.create(&x.it, &d)) { log("upscaling: AMD's upscaler does not start (%u)", e); return nullptr; } return new Context(x);
}
static bool work_(void* it, const Work& w, bool forget) {
    Context& c = *(Context*)it; ffxDispatchDescUpscale d{}; d.header.type = FFX_API_DISPATCH_DESC_TYPE_UPSCALE; d.commandList = w.cb; d.color = resource(w.colour, false); d.depth = resource(w.depth, false); d.motionVectors = resource(w.moves, false); d.reactive = resource(w.mask, false); d.output = resource(w.out, true);
    d.jitterOffset = { w.shake.x, w.shake.y }; d.motionVectorScale = { 1, 1 }; d.renderSize = { w.colour.w, w.colour.h }; d.upscaleSize = { w.out.w, w.out.h }; d.frameTimeDelta = w.ms; d.preExposure = 1; d.reset = forget; d.cameraNear = w.near_; d.cameraFar = w.far_; d.cameraFovAngleVertical = w.angle; d.viewSpaceToMetersFactor = 0.3048f;      // a unit of the game is about a foot
    if (const u32 e = c.calls->dispatch(&c.it, &d)) { log("upscaling: AMD's upscaler refuses a picture (%u)", e); return false; } return true;
}
static void end_(void* it) { Context* c = (Context*)it; c->calls->destroy(&c->it); delete c; }
// ---- FSR 4
static const char* suits4() {
#ifndef _WIN32
    return "linux";                                                    // AMD offers FSR 4 as files for Windows only (SDK 2.4.0, December 2026)
#endif
    return card.properties.vendorID == 0x1002 && has_extension(VK_KHR_RAY_QUERY_EXTENSION_NAME) ? nullptr : "card"; }      // Radeon from the RX 6000 on: the first with ray tracing. Which of them FSR 4 really takes is said by AMD's own files (begin4)
static VkPhysicalDeviceCooperativeMatrixFeaturesKHR matrix{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_COOPERATIVE_MATRIX_FEATURES_KHR };
#ifdef VK_EXT_SHADER_FLOAT_8_EXTENSION_NAME
static VkPhysicalDeviceShaderFloat8FeaturesEXT eight{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_FLOAT8_FEATURES_EXT };
#endif
static const char* wish4(std::vector<const char*>& e, VkPhysicalDeviceFeatures2& chain) {      // what its shaders for the RX 9000 use, where the card has it
    auto add = [&](auto& f, const char* name) { if (!has_extension(name)) return; f.pNext = nullptr; VkPhysicalDeviceFeatures2 q{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2 }; q.pNext = &f; vkGetPhysicalDeviceFeatures2(card.physical, &q); want(e, name); f.pNext = chain.pNext; chain.pNext = &f; };
    add(matrix, VK_KHR_COOPERATIVE_MATRIX_EXTENSION_NAME); matrix.cooperativeMatrixRobustBufferAccess = VK_FALSE;
#ifdef VK_EXT_SHADER_FLOAT_8_EXTENSION_NAME
    add(eight, VK_EXT_SHADER_FLOAT_8_EXTENSION_NAME);
#endif
    return nullptr;
}
static const char* begin4() {
    const std::wstring f = files_of(FSR4); if (f.empty()) return "files"; library = LoadLibraryExW((f + L"amd_fidelityfx_loader_vk.dll").c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32); if (!library) { log("upscaling: AMD's files cannot be loaded (Windows error %lu)", GetLastError()); return "broken"; }
    create_ = (PfnFfxCreateContext)(void*)GetProcAddress(library, "ffxCreateContext"); destroy_ = (PfnFfxDestroyContext)(void*)GetProcAddress(library, "ffxDestroyContext"); query_ = (PfnFfxQuery)(void*)GetProcAddress(library, "ffxQuery"); dispatch_ = (PfnFfxDispatch)(void*)GetProcAddress(library, "ffxDispatch"); if (!create_ || !destroy_ || !query_ || !dispatch_) return "broken";
    // AMD's files say themselves which versions can run on this card: those for other cards are left out of the list
    VkDeviceContext h = here(); u64 n = 0; ffxQueryDescGetVersions q{}; q.header.type = FFX_API_QUERY_DESC_TYPE_GET_VERSIONS; q.createDescType = FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE; q.device = &h; q.outputCount = &n; if (query_(nullptr, &q.header) || !n) return "offer"; std::vector<u64> ids(n); std::vector<const char*> names(n); q.versionIds = ids.data(); q.versionNames = names.data(); if (query_(nullptr, &q.header)) return "offer";
    version4 = 0; std::string all; for (u64 i = 0; i < n; i++) { all += std::string(i ? ", " : "") + (names[i] ? names[i] : "?"); if (!version4 && names[i] && names[i][0] == '4') version4 = ids[i]; } log("upscaling: AMD's files offer for this card: %s", all.c_str()); return version4 ? nullptr : "offer";
}
static void stop4() { if (library) FreeLibrary(library); library = nullptr; version4 = 0; }
static const Door fsr3{ [] { return (const char*)nullptr; }, nullptr, nullptr, [] { return (const char*)nullptr; }, make, work_, end_, nullptr }, fsr4{ suits4, [] { return !files_of(FSR4).empty(); }, wish4, begin4, make, work_, end_, stop4 }; static const Enter in3(FSR3, fsr3), in4(FSR4, fsr4);
}
