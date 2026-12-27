// tape_test.py: plays the game and the PC around runtime/src/tape.cpp. tape_try FILE: "at port b2 b3 b4 b5 b6 b7 b18 b19", "at m port right down", "at open NAME", "at look port" (the game asks and prints what it gets)
#include "tape.h"
#include <cstdarg>
#include <cstdio>
#include <cstring>
static double now; namespace tmx::rt { double seconds() { return now; } void log(const char* f, ...) { va_list a; va_start(a, f); printf("log "); vprintf(f, a); printf("\n"); va_end(a); } }
using namespace tmx; int main(int, char** v) {
    FILE* f = fopen(v[1], "rb"); char l[300], n[200]; if (!f) return 3; printf("clock %llu\n", (unsigned long long)rt::tape_clock());
    while (fgets(l, sizeof l, f)) { u32 p, x[8]; float r = 0, d = 0; u16 b[24]{};
        if (sscanf(l, "%lf open %199s", &now, n) == 2) rt::tape_file(n);
        else if (sscanf(l, "%lf m %u %f %f", &now, &p, &r, &d) == 4) { rt::tape_mouse(p, r, d); printf("%.3f mouse %.2f %.2f\n", now, r, d); }
        else if (sscanf(l, "%lf %u %x %x %x %x %x %x %x %x", &now, &p, x, x + 1, x + 2, x + 3, x + 4, x + 5, x + 6, x + 7) == 10) { for (int i = 0; i < 6; i++) b[2 + i] = (u16)x[i]; b[18] = (u16)x[6]; b[19] = (u16)x[7]; rt::tape_port(p, b); printf("%.3f pad", now); for (int i = 2; i < 20; i++) printf(" %X", b[i]); printf("\n"); } }
    return 0; }
