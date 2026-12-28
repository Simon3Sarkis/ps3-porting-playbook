// The end of a program that has shown pictures in its window, on the real card: everything is given back and the program ends by itself with 0.
// It asks for device_stop(true), as gcm.cpp does. The full device_stop() crashed here inside vkDestroyDevice on an Intel Arc B390 (Windows, igvk64.dll), without a word from the validation layer, every time once a window had shown pictures, but not in 14 runs in Windows's standby with the screen off. So "right" here does not prove that a driver is free of it; case 9 of gone_test checks the way out itself.
//   end_test [full]       full: device_stop() with the device too, to see whether a driver still does that
#include "surfaces.cpp"
#include "recording.h"
#include <cstdarg>
namespace tmx::rt { void log(const char* f, ...) { va_list a; va_start(a, f); printf("  "); vprintf(f, a); va_end(a); printf("\n"); } [[noreturn]] void stop(const char* f, ...) { va_list a; va_start(a, f); printf("STOPPED: "); vprintf(f, a); va_end(a); printf("\n"); TerminateProcess(GetCurrentProcess(), 3); for (;;) {} } }
using namespace tmx::rt::gpu; static RecordedMemory mem;
int main(int n, char** v) {
    setvbuf(stdout, nullptr, _IONBF, 0); const bool full = n > 1 && !strcmp(v[1], "full"); Settings s; s.window_width = 640; s.window_height = 360; s.check = true; if (!device_start(s)) { printf("no device\n"); return 2; } memory = &mem;
    for (int i = 0; i < 60; i++) show({ LOCAL, 0x100000, 5120, 1280, 720 }); const u64 shown_ = statistics.presents; printf("%llu pictures shown, now the end\n", shown_); device_stop(!full);
    const bool right = shown_ && !statistics.images && !statistics.blocks && !statistics.bytes && !validation_messages; printf("%s: left over %llu images, %llu blocks, %u messages of the validation layer\n", right ? "right" : "WRONG", statistics.images, statistics.blocks, validation_messages); return !right;
}
