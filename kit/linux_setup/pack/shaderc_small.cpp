// The eleven functions of shaderc's C interface that our ports use, made of glslang alone (its own source, see licences). For a Linux that has no libshaderc_shared.so.1; where there is one, that one is used.
// As the ports ask for it: GLSL, vertex or fragment, Vulkan 1.3, SPIR-V 1.6, no optimiser.
#include <glslang/Public/ShaderLang.h>
#include <SPIRV/GlslangToSpv.h>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#define OUT extern "C" __attribute__((visibility("default")))
namespace {
struct Options { uint32_t vulkan = 1u << 22 | 3u << 12, spirv = 0x010600; };
struct Result { std::vector<unsigned> words; std::string error; int status = 0; };
TBuiltInResource limits() {
    TBuiltInResource r{}; int* v = (int*)&r; for (size_t i = 0; i < offsetof(TBuiltInResource, limits) / sizeof(int); i++) v[i] = 4096;      // the ports' shaders stay far below what Vulkan guarantees; the card's driver has the last word
    r.maxLights = 32; r.maxClipPlanes = 6; r.maxTextureUnits = 32; r.maxTextureCoords = 32; r.maxDrawBuffers = 32; r.minProgramTexelOffset = -8; r.maxProgramTexelOffset = 7; r.maxClipDistances = 8; r.maxCullDistances = 8; r.maxCombinedClipAndCullDistances = 8; r.maxSamples = 4; r.maxViewports = 16;
    auto& l = r.limits; l.nonInductiveForLoops = l.whileLoops = l.doWhileLoops = l.generalUniformIndexing = l.generalAttributeMatrixVectorIndexing = l.generalVaryingIndexing = l.generalSamplerIndexing = l.generalVariableIndexing = l.generalConstantMatrixVectorIndexing = true; return r;
}
}
OUT void* shaderc_compiler_initialize() { static bool ok = glslang::InitializeProcess(); static int one; return ok ? &one : nullptr; }
OUT void* shaderc_compile_options_initialize() { return new Options; }
OUT void shaderc_compile_options_set_optimization_level(void*, int) {}
OUT void shaderc_compile_options_set_target_env(void* o, int, uint32_t v) { ((Options*)o)->vulkan = v; }
OUT void shaderc_compile_options_set_target_spirv(void* o, int v) { ((Options*)o)->spirv = (uint32_t)v; }
OUT void* shaderc_compile_into_spv(void*, const char* text, size_t size, int kind, const char* name, const char* entry, void* options) {
    static const TBuiltInResource kLimits = limits(); const Options o = options ? *(Options*)options : Options(); auto* r = new Result; const EShLanguage stage = kind == 0 ? EShLangVertex : EShLangFragment; if (kind > 1) { r->status = 1; r->error = "only vertex and fragment shaders"; return r; }
    glslang::TShader s(stage); const int length = (int)size; s.setStringsWithLengthsAndNames(&text, &length, &name, 1); s.setEntryPoint(entry); s.setEnvInput(glslang::EShSourceGlsl, stage, glslang::EShClientVulkan, 100); s.setEnvClient(glslang::EShClientVulkan, (glslang::EShTargetClientVersion)o.vulkan); s.setEnvTarget(glslang::EShTargetSpv, (glslang::EShTargetLanguageVersion)(o.spirv));
    const EShMessages m = (EShMessages)(EShMsgSpvRules | EShMsgVulkanRules); glslang::TProgram p; bool ok = s.parse(&kLimits, 110, false, m); if (ok) { p.addShader(&s); ok = p.link(m); } if (!ok) { r->status = 2; r->error = std::string(s.getInfoLog()) + p.getInfoLog(); return r; }
    glslang::SpvOptions so; so.disableOptimizer = true; so.generateDebugInfo = false; glslang::GlslangToSpv(*p.getIntermediate(stage), r->words, &so); if (r->words.empty()) { r->status = 3; r->error = "nothing came out"; } return r;
}
OUT void shaderc_result_release(void* r) { delete (Result*)r; }
OUT size_t shaderc_result_get_length(void* r) { return ((Result*)r)->words.size() * 4; }
OUT int shaderc_result_get_compilation_status(void* r) { return ((Result*)r)->status; }
OUT const char* shaderc_result_get_bytes(void* r) { return (const char*)((Result*)r)->words.data(); }
OUT const char* shaderc_result_get_error_message(void* r) { return ((Result*)r)->error.c_str(); }
