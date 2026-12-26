// The way into AMD's FSR 3 that is built in (upscale_fsr3.cpp). The same structures as the functions of AMD's own files have (third_party/fsr3/api/include/ffx_api.h, upscalers/include/ffx_upscale.h); 0: right
#pragma once
#include <cstdint>
namespace tmx::rt::gpu::upscale { uint32_t fsr3_create(void** context, void* desc), fsr3_destroy(void** context), fsr3_query(void** context, void* desc), fsr3_dispatch(void** context, const void* desc); }
