// See dlss_connect.h. Made on the player's PC: clang-cl -X (no system headers at all) with NVIDIA's headers, linked with NVIDIA's nvsdk_ngx_s.lib
#include "vulkan/vulkan.h"
#include "nvsdk_ngx_vk.h"
#include "nvsdk_ngx_helpers.h"
#include "nvsdk_ngx_helpers_vk.h"
#include "dlss_connect.h"
// ---- what a C runtime keeps in each library by itself. From the published layout of Windows programs
static const DlssLent* lent;
#ifdef _WIN32
extern "C" { void* dlss_lent[64]; int _fltused = 0x9875; DlssU64 __security_cookie; void* __guard_check_icall_fptr; int _tls_index; }
#define JUMP(n) __asm__(".globl " #n "\n" #n ":\n jmp qword ptr [rip + dlss_lent + 8*" DLSS_STR(__COUNTER__) "]\n");
#define DLSS_STR(x) DLSS_STR2(x)
#define DLSS_STR2(x) #x
DLSS_LENT(JUMP)
static void no_check(DlssU64) {}
#pragma section(".tls", read, write)
#pragma section(".tls$ZZZ", read, write)
#pragma section(".rdata$T", read)
#pragma section(".CRT$XCA", read)
#pragma section(".CRT$XCZ", read)
typedef void (*Fn)();
extern "C" {
__declspec(allocate(".tls")) char dlss_tls_first = 0; __declspec(allocate(".tls$ZZZ")) char dlss_tls_last = 0; __declspec(thread) int _Init_thread_epoch = (int)0x80000000;
struct DlssTls { void *first, *last, *index, *calls; unsigned zero, flags; }; __declspec(allocate(".rdata$T")) extern const DlssTls _tls_used = { &dlss_tls_first, &dlss_tls_last, &_tls_index, 0, 0, 0 };
__declspec(allocate(".CRT$XCA")) Fn dlss_first = 0; __declspec(allocate(".CRT$XCZ")) Fn dlss_last = 0; const void* dlss_no_table[4] = {};
__declspec(dllimport) void EnterCriticalSection(void*); __declspec(dllimport) void LeaveCriticalSection(void*); __declspec(dllimport) void InitializeCriticalSection(void*); __declspec(dllimport) void Sleep(unsigned long);
static DlssU64 lock[8]; static int epoch = (int)0x80000000; static Fn at_end[128]; static int ends;
// statics that are made at their first use, by several threads: 0 not yet, -1 somebody is at it, else done
void _Init_thread_header(int* p) { EnterCriticalSection(lock); while (*p == -1) { LeaveCriticalSection(lock); Sleep(1); EnterCriticalSection(lock); } if (*p == 0) *p = -1; else _Init_thread_epoch = epoch; LeaveCriticalSection(lock); }
void _Init_thread_footer(int* p) { EnterCriticalSection(lock); *p = ++epoch; _Init_thread_epoch = epoch; LeaveCriticalSection(lock); }
int atexit(Fn f) { if (ends == 128) return 1; at_end[ends++] = f; return 0; }
int dlss_start(void*, unsigned, void*) { return 1; }                   // nothing can be done before the program has lent its functions
}
#pragma comment(linker, "/alternatename:??_7type_info@@6B@=dlss_no_table")
#pragma comment(linker, "/include:_tls_used")
#pragma comment(linker, "/merge:.CRT=.rdata")
namespace std { [[noreturn]] void _Xbad_alloc() { lent->stop("no memory"); for (;;) Sleep(1000); } [[noreturn]] void _Xlength_error(const char* t) { lent->stop(t); for (;;) Sleep(1000); } }
extern "C" void* malloc(size_t); extern "C" void free(void*); void* operator new(size_t n) { void* p = malloc(n ? n : 1); if (!p) std::_Xbad_alloc(); return p; } void operator delete(void* p) noexcept { free(p); } void operator delete(void* p, size_t) noexcept { free(p); }
#else
extern "C" { __attribute__((visibility("hidden"))) void* __dso_handle = &__dso_handle; void* malloc(size_t); void free(void*); }      // the rest comes from the system: nothing to lend
#endif
// ---- DLSS
static const char* const kProject = "6a4d1c52-9f0e-4b57-8c3a-2f1b7e90d6a5";      // a name for this program, made by chance as NVIDIA's guide asks (5.2.1, custom engine)
static wchar_t folder[600], writes[600]; static const wchar_t* path[1] = { folder }; static NVSDK_NGX_FeatureCommonInfo common; static NVSDK_NGX_Parameter* abilities; static bool on, talks;
static void copy(wchar_t* to, const wchar_t* from) { int i = 0; for (; from[i] && i < 599; i++) to[i] = from[i]; to[i] = 0; }
static void NVSDK_CONV hear(const char* text, NVSDK_NGX_Logging_Level, NVSDK_NGX_Feature) { if (!text) return; const char* p = text; if (!talks) for (;; p++) { if (!*p) return; int i = 0; while ("Preset"[i] && p[i] == "Preset"[i]) i++; if (i == 6) break; } lent->log(text); }      // of everything it says only which preset it takes, and why
static unsigned extensions(void* instance, void* physical, const wchar_t* where, const wchar_t* may_write, int much, const char** names, unsigned most, unsigned* count) {
    copy(folder, where); copy(writes, may_write); common = {}; common.PathListInfo.Path = path; common.PathListInfo.Length = 1; talks = much != 0; common.LoggingInfo.LoggingCallback = hear; common.LoggingInfo.MinimumLoggingLevel = NVSDK_NGX_LOGGING_LEVEL_VERBOSE; common.LoggingInfo.DisableOtherLoggingSinks = true;      // nothing is written anywhere else
    NVSDK_NGX_FeatureDiscoveryInfo i{}; i.SDKVersion = NVSDK_NGX_Version_API; i.FeatureID = NVSDK_NGX_Feature_SuperSampling; i.Identifier.IdentifierType = NVSDK_NGX_Application_Identifier_Type_Project_Id; i.Identifier.v.ProjectDesc = { kProject, NVSDK_NGX_ENGINE_TYPE_CUSTOM, "1.0" }; i.ApplicationDataPath = writes; i.FeatureInfo = &common;
    unsigned n = 0; VkExtensionProperties* p = nullptr; *count = 0; const NVSDK_NGX_Result r = NVSDK_NGX_VULKAN_GetFeatureDeviceExtensionRequirements((VkInstance)instance, (VkPhysicalDevice)physical, &i, &n, &p); if (NVSDK_NGX_FAILED(r)) return (unsigned)r; for (unsigned k = 0; k < n && k < most; k++) names[(*count)++] = p[k].extensionName; return 0;
}
static unsigned start(void* instance, void* physical, void* device, void* instance_proc, void* device_proc, int* there, int* old_driver) {
    NVSDK_NGX_Result r = NVSDK_NGX_VULKAN_Init_with_ProjectID(kProject, NVSDK_NGX_ENGINE_TYPE_CUSTOM, "1.0", writes, (VkInstance)instance, (VkPhysicalDevice)physical, (VkDevice)device, (PFN_vkGetInstanceProcAddr)instance_proc, (PFN_vkGetDeviceProcAddr)device_proc, &common); if (NVSDK_NGX_FAILED(r)) return (unsigned)r; on = true;
    r = NVSDK_NGX_VULKAN_GetCapabilityParameters(&abilities); if (NVSDK_NGX_FAILED(r)) return (unsigned)r; NVSDK_NGX_Parameter_GetI(abilities, NVSDK_NGX_Parameter_SuperSampling_Available, there); NVSDK_NGX_Parameter_GetI(abilities, NVSDK_NGX_Parameter_SuperSampling_NeedsUpdatedDriver, old_driver); return 0;
}
struct Context { NVSDK_NGX_Handle* it; NVSDK_NGX_Parameter* values; };
static void* make(void* device, void* commands, unsigned step, unsigned preset, unsigned w, unsigned h, unsigned out_w, unsigned out_h, unsigned* would_w, unsigned* would_h, unsigned* wrong) {
    static const NVSDK_NGX_PerfQuality_Value kSteps[] = { NVSDK_NGX_PerfQuality_Value_DLAA, NVSDK_NGX_PerfQuality_Value_MaxQuality, NVSDK_NGX_PerfQuality_Value_Balanced, NVSDK_NGX_PerfQuality_Value_MaxPerf, NVSDK_NGX_PerfQuality_Value_UltraPerformance };       // in the order of kDlss (upscale.cpp)
    Context x{}; NVSDK_NGX_Result r = NVSDK_NGX_VULKAN_AllocateParameters(&x.values); if (NVSDK_NGX_FAILED(r)) { *wrong = (unsigned)r; return nullptr; } unsigned d[4]; float s; *would_w = *would_h = 0; if (step > 4) step = 1; NGX_DLSS_GET_OPTIMAL_SETTINGS(abilities, out_w, out_h, kSteps[step], would_w, would_h, &d[0], &d[1], &d[2], &d[3], &s);
    NVSDK_NGX_DLSS_Create_Params p{}; p.Feature.InWidth = w; p.Feature.InHeight = h; p.Feature.InTargetWidth = out_w; p.Feature.InTargetHeight = out_h; p.Feature.InPerfQualityValue = kSteps[step]; p.InFeatureCreateFlags = NVSDK_NGX_DLSS_Feature_Flags_IsHDR | NVSDK_NGX_DLSS_Feature_Flags_MVLowRes | NVSDK_NGX_DLSS_Feature_Flags_AutoExposure;
    static const char* const kHints[] = { NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_DLAA, NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_Quality, NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_Balanced, NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_Performance, NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_UltraPerformance }; if (preset) for (const char* k : kHints) NVSDK_NGX_Parameter_SetUI(x.values, k, preset);      // guide 3.12. 0: nothing is said, NVIDIA chooses
    r = NGX_VULKAN_CREATE_DLSS_EXT1((VkDevice)device, (VkCommandBuffer)commands, 1, 1, &x.it, x.values, &p); if (NVSDK_NGX_FAILED(r)) { *wrong = (unsigned)r; NVSDK_NGX_VULKAN_DestroyParameters(x.values); return nullptr; } *wrong = 0; Context* c = (Context*)malloc(sizeof x); *c = x; return c;
}
static NVSDK_NGX_Resource_VK view(const DlssPicture& p, bool written) { VkImageSubresourceRange a; a.aspectMask = 1; a.baseMipLevel = 0; a.levelCount = 1; a.baseArrayLayer = 0; a.layerCount = 1; return NVSDK_NGX_Create_ImageView_Resource_VK((VkImageView)p.view, (VkImage)p.image, a, (VkFormat)p.format, p.w, p.h, written); }
static unsigned work(void* it, const DlssWork* w) {
    Context& c = *(Context*)it; NVSDK_NGX_Resource_VK colour = view(w->colour, false), depth = view(w->depth, false), moves = view(w->moves, false), out = view(w->out, true);
    NVSDK_NGX_VK_DLSS_Eval_Params p{}; p.Feature.pInColor = &colour; p.Feature.pInOutput = &out; p.pInDepth = &depth; p.pInMotionVectors = &moves; p.InJitterOffsetX = w->shake_x; p.InJitterOffsetY = w->shake_y; p.InRenderSubrectDimensions = { w->colour.w, w->colour.h }; p.InReset = w->forget; p.InMVScaleX = p.InMVScaleY = 1; p.InFrameTimeDeltaInMsec = w->ms;      // no mask: NVIDIA says that today's models must not get one (3.15)
    const NVSDK_NGX_Result r = NGX_VULKAN_EVALUATE_DLSS_EXT((VkCommandBuffer)w->commands, c.it, c.values, &p); return NVSDK_NGX_FAILED(r) ? (unsigned)r : 0;
}
static void end(void* it) { Context* c = (Context*)it; NVSDK_NGX_VULKAN_ReleaseFeature(c->it); NVSDK_NGX_VULKAN_DestroyParameters(c->values); free(c); }
static void stop(void* device) { if (abilities) NVSDK_NGX_VULKAN_DestroyParameters(abilities); abilities = nullptr; if (on) NVSDK_NGX_VULKAN_Shutdown1((VkDevice)device); on = false;
#ifdef _WIN32
    while (ends > 0) at_end[--ends]();
#endif
}
#ifdef _WIN32
extern "C" __declspec(dllexport) const DlssPart* dlss_connect(const DlssLent* l) {
    static const DlssPart part = { sizeof(DlssPart), DLSS_CONNECT, extensions, start, make, work, end, stop }; static bool begun; if (!l || l->size != sizeof(DlssLent)) return nullptr; if (begun) return &part; begun = true;
#define ONE(n) +1
    for (int i = 0; i < 0 DLSS_LENT(ONE); i++) dlss_lent[i] = l->functions[i]; lent = l; __security_cookie = l->cookie; __guard_check_icall_fptr = (void*)no_check; InitializeCriticalSection(lock); for (Fn volatile* f = &dlss_first; f < &dlss_last; f++) if (*f) (*f)(); return &part;
}
#else
extern "C" __attribute__((visibility("default"))) const DlssPart* dlss_connect(const DlssLent* l) { static const DlssPart part = { sizeof(DlssPart), DLSS_CONNECT, extensions, start, make, work, end, stop }; if (!l || l->size != sizeof(DlssLent)) return nullptr; lent = l; return &part; }
#endif
