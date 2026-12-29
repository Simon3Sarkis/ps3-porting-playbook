// What the Windows version has and Linux does not: Intel's XeSS, of which Intel offers files for Windows only (SDK 3.0.2, December 2026). The line stays in the menu, grey, with the reason. FSR 3 and DLSS are the same sources as on Windows; FSR 4 says "linux" itself (upscale_amd.cpp)
#include "../src/upscale_inner.h"
namespace tmx::rt::gpu::upscale { static const Door xess{ [] { return "linux"; }, nullptr, nullptr, [] { return "linux"; }, nullptr, nullptr, nullptr, nullptr }; static const Enter in(XESS, xess); }
