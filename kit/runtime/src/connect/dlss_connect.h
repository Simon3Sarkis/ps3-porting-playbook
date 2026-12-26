// Between this port and NVIDIA DLSS. This file and dlss_connect.cpp may be used by anybody for anything, without any warranty (0BSD); nothing of NVIDIA's is in them.
// Why: NVIDIA's small library that starts DLSS may not be a part of this program. So the player's own PC, with files the player has fetched from NVIDIA under NVIDIA's licence, makes a small library of its own out of dlss_connect.cpp (upscale_build.cpp),
// and the program loads that. Only plain types here: the two sides are made by different compilers' runs with different headers
#pragma once
typedef unsigned long long DlssU64;
#define DLSS_CONNECT 2                                                 // counts up whenever something here changes: the player's PC makes its library again then
// What NVIDIA's library wants of the C runtime. The program lends its own, so the player's PC needs no Visual Studio. By their linker names
#define DLSS_LENT(X) X(_CxxThrowException) X(__CxxFrameHandler3) X(__GSHandlerCheck) X(__GSHandlerCheck_EH) X(__security_check_cookie) X(__std_exception_copy) X(__std_exception_destroy) X(__acrt_iob_func) X(__stdio_common_vfprintf) X(__stdio_common_vfprintf_s) X(__stdio_common_vsprintf_s) \
    X(__stdio_common_vswprintf_s) X(_invalid_parameter_noinfo_noreturn) X(_invoke_watson) X(_localtime64_s) X(_set_invalid_parameter_handler) X(_strnicmp) X(_time64) X(_wcsdup) X(_wcsicmp) X(_wcsnicmp) X(_wfsopen) X(atoi) X(fclose) X(fflush) X(fputs) X(free) X(getenv) X(isalpha) X(isdigit) X(malloc) X(mbsrtowcs) X(memcmp) \
    X(memcpy) X(memmove) X(memset) X(strftime) X(strlen) X(strncmp) X(strstr) X(wcscat_s) X(wcscpy_s) X(wcslen) X(wcsncat_s) X(wcsncpy_s) X(wcsrchr) X(wcsstr) X(wcstok)
struct DlssLent { unsigned size; void* const* functions; DlssU64 cookie; void (*log)(const char*); void (*stop)(const char*); };      // functions: in the order of DLSS_LENT. cookie: the program's own for its checks of the stack. stop: something that cannot go on
struct DlssPicture { void *view, *image; int format; unsigned w, h; };
struct DlssWork { void* commands; DlssPicture colour, depth, moves, out; float shake_x, shake_y, ms; int forget; };
struct DlssPart {                                                      // all numbers that come back: 0 = right, else NVIDIA's own number
    unsigned size, version; unsigned (*extensions)(void* instance, void* physical, const wchar_t* folder, const wchar_t* writes, int much, const char** names, unsigned most, unsigned* count);
    unsigned (*start)(void* instance, void* physical, void* device, void* instance_proc, void* device_proc, int* there, int* old_driver); void* (*make)(void* device, void* commands, unsigned step, unsigned preset, unsigned w, unsigned h, unsigned out_w, unsigned out_h, unsigned* would_w, unsigned* would_h, unsigned* wrong);
    unsigned (*work)(void*, const DlssWork*); void (*end)(void*); void (*stop)(void* device);
};
typedef const DlssPart* (*DlssConnect)(const DlssLent*);               // the one function of the library, "dlss_connect". nullptr: the two do not fit
