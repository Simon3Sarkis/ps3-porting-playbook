// The step as the player runs it (prepare.cpp's own function), without the game around it: step_test [--build_shaders=true ...], TMX_SHADER_STORE, TMX_DISC and TMX_UPDATE as in the game
#include "rt.h"
#include <cstdarg>
namespace tmx::rt { Paths paths; void log(const char* f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); puts(""); fflush(stdout); } void stop(const char* f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); puts(""); exit(3); } int prepare_shaders(int argc, char** argv); }
int main(int n, char** v) { int r = tmx::rt::prepare_shaders(n, v); fflush(stdout); TerminateProcess(GetCurrentProcess(), (UINT)r); }
