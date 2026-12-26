// What the sources use of Microsoft's <intrin.h>, for clang on Linux (built with -fms-extensions, which brings _Interlocked..., _BitScan..., _rotl... as the compiler's own)
#pragma once
#include <immintrin.h>
#ifdef __cplusplus
#include <cstddef>
#include <cstdlib>
#include <strings.h>
#endif
#include <x86intrin.h>
#include <cpuid.h>
#undef __cpuid
#define _byteswap_ushort __builtin_bswap16
#define _byteswap_ulong __builtin_bswap32
#define _byteswap_uint64 __builtin_bswap64
#define _ReadWriteBarrier() __asm__ volatile("" : : : "memory")
#define __unaligned
#ifdef __cplusplus
static __inline__ __attribute__((always_inline)) void tmx_cpuid(int r[4], int leaf, int sub) { unsigned a, b, c, d; __cpuid_count(leaf, sub, a, b, c, d); r[0] = (int)a; r[1] = (int)b; r[2] = (int)c; r[3] = (int)d; }
#define __cpuid(r, leaf) tmx_cpuid(r, (int)(leaf), 0)
#undef __cpuidex
#define __cpuidex(r, leaf, sub) tmx_cpuid(r, (int)(leaf), (int)(sub))
static __inline__ __attribute__((always_inline)) unsigned long long tmx_umul128(unsigned long long a, unsigned long long b, unsigned long long* high) { unsigned __int128 x = (unsigned __int128)a * b; *high = (unsigned long long)(x >> 64); return (unsigned long long)x; }
#define _umul128 tmx_umul128
inline void* _aligned_malloc(size_t n, size_t a) { void* p = nullptr; return posix_memalign(&p, a < sizeof(void*) ? sizeof(void*) : a, n ? n : 1) ? nullptr : p; } inline void _aligned_free(void* p) { free(p); }
#endif
#define _stricmp strcasecmp
#define _strnicmp strncasecmp
