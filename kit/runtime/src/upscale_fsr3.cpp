// AMD FSR 3.1.6, the upscaler, built in: AMD's own files under MIT, unchanged (third_party/fsr3, made by make_fsr3.py), as one unit. Only the four functions that upscale.cpp calls get out of here
#define FFX_BACKEND_VK
#define FFX_UPSCALER
#if defined(__clang__)
#pragma clang diagnostic ignored "-Weverything"
#endif
#include "vk.h"
#include <algorithm>
#include "fsr3/made/miniz.h"
#ifndef _WIN32
#include <windows.h>
#include "fsr3/api/internal/ffx_internal_types.h"
#undef FFX_SDK_DEFAULT_CONTEXT_SIZE                                    // AMD's number of words for a context counts on letters of 2 bytes in the names; Linux has 4
#define FFX_SDK_DEFAULT_CONTEXT_SIZE (1024 * 256)
#endif
#include "fsr3/api/internal/ffx_assert.cpp"
#include "fsr3/api/internal/ffx_message.cpp"
#include "fsr3/api/internal/ffx_object_management.cpp"
#include "fsr3/backend/vk/ffx_vk.cpp"
#include "fsr3/backend/vk/ffx_backends_vk.cpp"
#include "fsr3/upscalers/fsr3/internal/ffx_fsr3upscaler.cpp"
#include "fsr3/upscalers/fsr3/internal/ffx_fsr3upscaler_shaderblobs.cpp"
#include "fsr3/upscalers/fsr3/internal/ffx_provider_fsr3upscale.cpp"
#include "upscale_fsr3.h"
namespace tmx::rt::gpu::upscale {
uint32_t fsr3_create(void** context, void* desc) { Allocator a{ nullptr }; return ffxProvider_FSR3Upscale::GetInstance().CreateContext(context, (ffxCreateContextDescHeader*)desc, a); }
uint32_t fsr3_destroy(void** context) { Allocator a{ nullptr }; return ffxProvider_FSR3Upscale::GetInstance().DestroyContext(context, a); }
uint32_t fsr3_query(void** context, void* desc) { return ffxProvider_FSR3Upscale::GetInstance().Query(context, (ffxQueryDescHeader*)desc); }
uint32_t fsr3_dispatch(void** context, const void* desc) { return ffxProvider_FSR3Upscale::GetInstance().Dispatch(context, (const ffxDispatchDescHeader*)desc); }
}
