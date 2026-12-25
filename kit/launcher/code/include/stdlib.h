#pragma once
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
unsigned short __cdecl _byteswap_ushort(unsigned short); unsigned long __cdecl _byteswap_ulong(unsigned long); unsigned __int64 __cdecl _byteswap_uint64(unsigned __int64);     // the compiler knows them
char* __cdecl getenv(const char*);                                    // the runtime's
void* __cdecl malloc(size_t); void __cdecl free(void*); void* __cdecl _aligned_malloc(size_t, size_t); void __cdecl _aligned_free(void*);      // only named by the compiler's own headers
#ifdef __cplusplus
}
#endif
