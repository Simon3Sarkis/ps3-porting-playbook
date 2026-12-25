// FSR 3, built in: is there a shader for every answer that a card can give? AMD's code chooses by three things that the card says: numbers of 16 bits, groups of 64, and a table for the filter (only when a card has groups of 32 AND of 64). No card is needed.
// This file takes in the whole of AMD's code as upscale_fsr3.cpp does. variants_test SMALLEST LARGEST: only what a card with these groups asks for
#include "../../runtime/src/upscale_fsr3.cpp"
#include <cstdio>
namespace tmx::rt { void log(const char*, ...) {} }
static bool whole(const FfxShaderBlob& b) { const auto list = [](uint32_t n, const void* a, const void* c, const void* d, const void* e) { return !n || (a && c && d && e); };
    return b.data && b.size > 100 && b.cbvCount + b.srvTextureCount + b.uavTextureCount && list(b.cbvCount, b.boundConstantBufferNames, b.boundConstantBuffers, b.boundConstantBufferCounts, b.boundConstantBufferSpaces) && list(b.srvTextureCount, b.boundSRVTextureNames, b.boundSRVTextures, b.boundSRVTextureCounts, b.boundSRVTextureSpaces) && list(b.uavTextureCount, b.boundUAVTextureNames, b.boundUAVTextures, b.boundUAVTextureCounts, b.boundUAVTextureSpaces); }
int main() {
    static const struct { const char* cards; uint32_t low, high; } kCards[] = { { "groups of 32 only (NVIDIA)", 32, 32 }, { "32 to 64 (Radeon RX 5000 and newer, Steam Deck)", 32, 64 }, { "64 only (older Radeon)", 64, 64 }, { "8 to 32 (Intel)", 8, 32 }, { "16 to 32 (Intel)", 16, 32 }, { "4 to 64", 4, 64 }, { "says nothing", 0, 0 } };
    int bad = 0; std::vector<const void*> seen; size_t bytes = 0;
    for (auto& c : kCards) for (int half = 0; half < 2; half++) for (int model66 = 0; model66 < 2; model66++) {
        const bool both = c.low == 32 && c.high == 64; int missing = 0;      // as in ffx_fsr3upscaler.cpp, createPipelineStates
        for (int p = 0; p < FFX_FSR3UPSCALER_PASS_COUNT; p++) { if (p == FFX_FSR3UPSCALER_PASS_TCR_AUTOGENERATE) continue; /* AMD: no longer supported, and never asked for */ FfxShaderBlob b{}; const FfxErrorCode e = fsr3UpscalerGetPermutationBlobByIndex((FfxFsr3UpscalerPass)p, getPipelinePermutationFlags(FFX_FSR3UPSCALER_ENABLE_HIGH_DYNAMIC_RANGE | FFX_FSR3UPSCALER_ENABLE_AUTO_EXPOSURE, (FfxFsr3UpscalerPass)p, half, both && model66, both), &b);
            if (e != FFX_OK || !whole(b)) { missing++; printf("  MISSING: pass %d, 16 bits %d, table %d, groups of 64 %d (error %d, %u bytes)\n", p, half, both, both && model66, (int)e, b.size); } else if (std::find(seen.begin(), seen.end(), (const void*)b.data) == seen.end()) { seen.push_back(b.data); bytes += b.size; } }
        printf("%-48s 16 bits %-3s newest shaders %-3s: %s\n", c.cards, half ? "yes" : "no", model66 ? "yes" : "no", missing ? "MISSING" : "all there"); bad += missing;
    }
    printf("variants: %d missing; %zu different shaders are used, %zu bytes\n", bad, seen.size(), bytes); return bad != 0;
}
