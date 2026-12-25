// Made by make_fsr3.py out of AMD's shaders (MIT, see LICENSE.txt beside this folder): do not edit.
#pragma once
#include <stdint.h>
typedef struct FfxMadeInfo { uint32_t blobSize; const unsigned char* blobData; const char* entryName; uint32_t numConstantBuffers, numSRVTextures, numUAVTextures, numSRVBuffers, numUAVBuffers, numSamplers, numRTAccelerationStructures;
    const char** constantBufferNames; const uint32_t* constantBufferBindings; const uint32_t* constantBufferCounts; const uint32_t* constantBufferSpaces;
    const char** srvTextureNames; const uint32_t* srvTextureBindings; const uint32_t* srvTextureCounts; const uint32_t* srvTextureSpaces;
    const char** uavTextureNames; const uint32_t* uavTextureBindings; const uint32_t* uavTextureCounts; const uint32_t* uavTextureSpaces;
    const char** srvBufferNames; const uint32_t* srvBufferBindings; const uint32_t* srvBufferCounts; const uint32_t* srvBufferSpaces;
    const char** uavBufferNames; const uint32_t* uavBufferBindings; const uint32_t* uavBufferCounts; const uint32_t* uavBufferSpaces;
    const char** samplerNames; const uint32_t* samplerBindings; const uint32_t* samplerCounts; const uint32_t* samplerSpaces;
    const char** rtAccelerationStructureNames; const uint32_t* rtAccelerationStructureBindings; const uint32_t* rtAccelerationStructureCounts; const uint32_t* rtAccelerationStructureSpaces;
} FfxMadeInfo;
static const uint32_t kFfxOnes[32] = { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 }, kFfxZeros[32] = { 0 };
