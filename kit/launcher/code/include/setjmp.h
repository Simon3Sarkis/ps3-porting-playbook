#pragma once
typedef struct __declspec(align(16)) { unsigned __int64 part[2]; } _JBTYPE; typedef _JBTYPE jmp_buf[16];      // as Windows' own on x64: 256 bytes
#ifdef __cplusplus
extern "C"
#endif
int __cdecl _setjmp(jmp_buf) __attribute__((returns_twice));
#define setjmp _setjmp
