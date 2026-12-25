// Linux only: the runtime's windows.h turns printf into these
#include <cstdarg>
#include <cstdio>
int tmx_vsnprintf(char* t, unsigned long n, const char* f, va_list a) { return vsnprintf(t, n, f, a); }
int tmx_printf(const char* f, ...) { va_list a; va_start(a, f); int r = vprintf(f, a); va_end(a); return r; }
int tmx_snprintf(char* t, unsigned long n, const char* f, ...) { va_list a; va_start(a, f); int r = vsnprintf(t, n, f, a); va_end(a); return r; }
