// The part of <windows.h> that the port's sources use, for Linux (Steam Deck). Only names, types and numbers; the functions are in ../*.cpp, one file per area.
// The sources stay the same for both systems: this folder is on the include path of the Linux build only, so nothing here can touch the Windows build.
#pragma once
#include <intrin.h>
#include <cerrno>
#include <csetjmp>
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <string>
#include <malloc.h>
#include <strings.h>

#define WINAPI
#define CALLBACK
#define APIENTRY
#define WINAPIV
#define CONST const
#define _In_
#define _Out_
#define __stdcall
typedef void VOID, *PVOID, *LPVOID; typedef const void* LPCVOID;
typedef int BOOL, INT, LONG, *PLONG, HRESULT; typedef unsigned int DWORD, UINT, ULONG, *PULONG, *LPDWORD, *PDWORD, *PUINT, UINT32, DWORD32; typedef unsigned short WORD, USHORT, *PWORD, ATOM; typedef unsigned char BYTE, *PBYTE, *LPBYTE, UCHAR, BOOLEAN, *PUCHAR;
typedef char CHAR, *LPSTR, *PSTR, CCHAR; typedef const char *LPCSTR, *PCSTR; typedef wchar_t WCHAR, *LPWSTR, *PWSTR; typedef const wchar_t *LPCWSTR, *PCWSTR; typedef short SHORT; typedef float FLOAT;
typedef long long LONGLONG, LONG64, INT64, INT_PTR, LONG_PTR, SSIZE_T, LRESULT, LPARAM; typedef unsigned long long ULONGLONG, ULONG64, UINT64, DWORD64, DWORDLONG, UINT_PTR, ULONG_PTR, DWORD_PTR, *PDWORD_PTR, *PULONG_PTR, WPARAM, KAFFINITY; typedef size_t SIZE_T, *PSIZE_T; typedef ULONG_PTR* PULONG_PTR_;
typedef void* HANDLE; typedef HANDLE *PHANDLE, *LPHANDLE;
#define TMX_HANDLE(n) struct n##__ { int unused; }; typedef n##__* n
TMX_HANDLE(HWND); TMX_HANDLE(HDC); TMX_HANDLE(HINSTANCE); TMX_HANDLE(HICON); TMX_HANDLE(HBRUSH); TMX_HANDLE(HMENU); TMX_HANDLE(HMONITOR); TMX_HANDLE(HKL); TMX_HANDLE(HRAWINPUT); TMX_HANDLE(DPI_AWARENESS_CONTEXT);
typedef HINSTANCE HMODULE; typedef HICON HCURSOR; typedef void *HGDIOBJ, *HFONT, *HBITMAP; typedef HINSTANCE HGLOBAL; typedef DWORD COLORREF;
typedef int (*FARPROC)();
#define TRUE 1
#define FALSE 0
#define INFINITE 0xFFFFFFFFu
#define MAX_PATH 260
#define INVALID_HANDLE_VALUE ((HANDLE)(intptr_t)-1)
#define MAXDWORD 0xFFFFFFFFu
#define LOWORD(x) ((WORD)((DWORD_PTR)(x) & 0xFFFF))
#define HIWORD(x) ((WORD)((DWORD_PTR)(x) >> 16 & 0xFFFF))
#define LOBYTE(x) ((BYTE)((DWORD_PTR)(x) & 0xFF))
#define HIBYTE(x) ((BYTE)((DWORD_PTR)(x) >> 8 & 0xFF))
#define MAKELONG(a, b) ((LONG)((WORD)(a) | (DWORD)(WORD)(b) << 16))
#define MAKELPARAM(a, b) ((LPARAM)(DWORD)MAKELONG(a, b))
#define UNREFERENCED_PARAMETER(x) (void)(x)
#define ARRAYSIZE(a) (sizeof(a) / sizeof((a)[0]))
#define _countof(a) (sizeof(a) / sizeof((a)[0]))
#define _TRUNCATE ((size_t)-1)
#define _JBTYPE __jmp_buf_tag
#define S_OK 0
#define S_FALSE 1
#define E_FAIL ((HRESULT)0x80004005)
#define SUCCEEDED(x) ((HRESULT)(x) >= 0)
#define FAILED(x) ((HRESULT)(x) < 0)

typedef union { struct { DWORD LowPart; LONG HighPart; }; struct { DWORD LowPart; LONG HighPart; } u; LONGLONG QuadPart; } LARGE_INTEGER, *PLARGE_INTEGER;
typedef union { struct { DWORD LowPart, HighPart; }; struct { DWORD LowPart, HighPart; } u; ULONGLONG QuadPart; } ULARGE_INTEGER, *PULARGE_INTEGER;
typedef struct { DWORD dwLowDateTime, dwHighDateTime; } FILETIME, *PFILETIME, *LPFILETIME;
typedef struct { WORD wYear, wMonth, wDayOfWeek, wDay, wHour, wMinute, wSecond, wMilliseconds; } SYSTEMTIME, *LPSYSTEMTIME;
typedef struct { DWORD Data1; WORD Data2, Data3; BYTE Data4[8]; } GUID, IID, CLSID;
typedef struct { DWORD nLength; LPVOID lpSecurityDescriptor; BOOL bInheritHandle; } SECURITY_ATTRIBUTES, *LPSECURITY_ATTRIBUTES;
typedef struct { ULONG_PTR Internal, InternalHigh; union { struct { DWORD Offset, OffsetHigh; }; PVOID Pointer; }; HANDLE hEvent; } OVERLAPPED, *LPOVERLAPPED;
typedef struct tagRECT { LONG left, top, right, bottom; } RECT, *LPRECT, *PRECT; typedef const RECT* LPCRECT;
typedef struct tagPOINT { LONG x, y; } POINT, *LPPOINT; typedef struct tagSIZE { LONG cx, cy; } SIZE, *LPSIZE;

extern "C++" {
DWORD GetLastError(); void SetLastError(DWORD e);
#define ERROR_SUCCESS 0u
#define ERROR_FILE_NOT_FOUND 2u
#define ERROR_PATH_NOT_FOUND 3u
#define ERROR_TOO_MANY_OPEN_FILES 4u
#define ERROR_ACCESS_DENIED 5u
#define ERROR_INVALID_HANDLE 6u
#define ERROR_NOT_ENOUGH_MEMORY 8u
#define ERROR_NO_MORE_FILES 18u
#define ERROR_WRITE_PROTECT 19u
#define ERROR_SHARING_VIOLATION 32u
#define ERROR_LOCK_VIOLATION 33u
#define ERROR_HANDLE_EOF 38u
#define ERROR_HANDLE_DISK_FULL 39u
#define ERROR_FILE_EXISTS 80u
#define ERROR_INVALID_PARAMETER 87u
#define ERROR_DISK_FULL 112u
#define ERROR_INVALID_NAME 123u
#define ERROR_DIR_NOT_EMPTY 145u
#define ERROR_ALREADY_EXISTS 183u
#define ERROR_FILENAME_EXCED_RANGE 206u
#define ERROR_DIRECTORY 267u
#define ERROR_NOT_SUPPORTED 50u
#define ERROR_TIMEOUT 1460u

// ==== locks, conditions, waits (locks.cpp)
typedef struct { volatile unsigned state; unsigned waiting; } SRWLOCK, *PSRWLOCK; typedef struct { volatile unsigned turn; volatile unsigned sleepers; } CONDITION_VARIABLE, *PCONDITION_VARIABLE;
#define SRWLOCK_INIT { 0, 0 }
#define CONDITION_VARIABLE_INIT { 0, 0 }
#define CONDITION_VARIABLE_LOCKMODE_SHARED 1
inline void InitializeSRWLock(SRWLOCK* l) { l->state = 0; l->waiting = 0; } inline void InitializeConditionVariable(CONDITION_VARIABLE* c) { c->turn = 0; c->sleepers = 0; }
void AcquireSRWLockExclusive(SRWLOCK*); void ReleaseSRWLockExclusive(SRWLOCK*); BOOLEAN TryAcquireSRWLockExclusive(SRWLOCK*); void AcquireSRWLockShared(SRWLOCK*); void ReleaseSRWLockShared(SRWLOCK*); BOOLEAN TryAcquireSRWLockShared(SRWLOCK*);
BOOL SleepConditionVariableSRW(CONDITION_VARIABLE*, SRWLOCK*, DWORD ms, ULONG flags); void WakeConditionVariable(CONDITION_VARIABLE*); void WakeAllConditionVariable(CONDITION_VARIABLE*);
BOOL WaitOnAddress(volatile void* at, PVOID compare, SIZE_T size, DWORD ms); void WakeByAddressAll(PVOID at); void WakeByAddressSingle(PVOID at); void FlushProcessWriteBuffers();
#define WAIT_OBJECT_0 0u
#define WAIT_ABANDONED 0x80u
#define WAIT_TIMEOUT 258u
#define WAIT_FAILED 0xFFFFFFFFu
#define EVENT_MODIFY_STATE 2
#define SYNCHRONIZE 0x100000
#define TIMER_ALL_ACCESS 0x1F0003
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 2
#define CREATE_WAITABLE_TIMER_MANUAL_RESET 1
HANDLE CreateEventW(SECURITY_ATTRIBUTES*, BOOL manual, BOOL set, LPCWSTR name); HANDLE CreateEventA(SECURITY_ATTRIBUTES*, BOOL manual, BOOL set, LPCSTR name); HANDLE OpenEventA(DWORD, BOOL, LPCSTR); BOOL SetEvent(HANDLE); BOOL ResetEvent(HANDLE);
DWORD WaitForSingleObject(HANDLE, DWORD ms); DWORD WaitForMultipleObjects(DWORD n, const HANDLE*, BOOL all, DWORD ms); BOOL CloseHandle(HANDLE);
HANDLE CreateWaitableTimerExW(SECURITY_ATTRIBUTES*, LPCWSTR, DWORD flags, DWORD access); BOOL SetWaitableTimerEx(HANDLE, const LARGE_INTEGER* due, LONG period, void*, void*, void*, ULONG); BOOL SetWaitableTimer(HANDLE, const LARGE_INTEGER* due, LONG period, void*, void*, BOOL);
#define InterlockedCompareExchange(p, x, c) _InterlockedCompareExchange((volatile int*)(p), (int)(x), (int)(c))
#define InterlockedExchange(p, x) _InterlockedExchange((volatile int*)(p), (int)(x))
#define InterlockedIncrement(p) _InterlockedIncrement((volatile int*)(p))
#define InterlockedDecrement(p) _InterlockedDecrement((volatile int*)(p))
#define InterlockedExchangeAdd(p, x) _InterlockedExchangeAdd((volatile int*)(p), (int)(x))
#define InterlockedCompareExchange64(p, x, c) ((LONG64)__sync_val_compare_and_swap((volatile long long*)(p), (long long)(c), (long long)(x)))
#define InterlockedExchange64(p, x) ((LONG64)__atomic_exchange_n((volatile long long*)(p), (long long)(x), __ATOMIC_SEQ_CST))
__attribute__((target("cx16"))) inline unsigned char InterlockedCompareExchange128(volatile LONG64* to, LONG64 high, LONG64 low, LONG64* compare) { unsigned char ok; __asm__ volatile("lock cmpxchg16b %1\n\tsetz %0" : "=q"(ok), "+m"(*(volatile __int128*)to), "+a"(compare[0]), "+d"(compare[1]) : "b"(low), "c"(high) : "cc", "memory"); return ok; }
#define MemoryBarrier() _mm_mfence()
#define YieldProcessor() _mm_pause()

// ==== threads and process (threads.cpp)
typedef DWORD (*LPTHREAD_START_ROUTINE)(LPVOID);
#define CREATE_SUSPENDED 4
#define STACK_SIZE_PARAM_IS_A_RESERVATION 0x10000
#define THREAD_PRIORITY_IDLE (-15)
#define THREAD_PRIORITY_LOWEST (-2)
#define STD_ERROR_HANDLE ((DWORD)-12)
#define FILE_TYPE_UNKNOWN 0
#define THREAD_PRIORITY_BELOW_NORMAL (-1)
#define THREAD_PRIORITY_NORMAL 0
#define THREAD_PRIORITY_ABOVE_NORMAL 1
#define THREAD_PRIORITY_HIGHEST 2
#define THREAD_PRIORITY_TIME_CRITICAL 15
#define THREAD_QUERY_INFORMATION 0x40
#define THREAD_QUERY_LIMITED_INFORMATION 0x800
#define IDLE_PRIORITY_CLASS 0x40
#define BELOW_NORMAL_PRIORITY_CLASS 0x4000
#define NORMAL_PRIORITY_CLASS 0x20
#define ABOVE_NORMAL_PRIORITY_CLASS 0x8000
#define HIGH_PRIORITY_CLASS 0x80
#define STILL_ACTIVE 259u
#define ALL_PROCESSOR_GROUPS 0xFFFF
HANDLE CreateThread(SECURITY_ATTRIBUTES*, SIZE_T stack, LPTHREAD_START_ROUTINE, LPVOID, DWORD flags, DWORD* id); DWORD ResumeThread(HANDLE); [[noreturn]] void ExitThread(DWORD code); HANDLE GetCurrentThread(); DWORD GetCurrentThreadId(); DWORD GetThreadId(HANDLE); HRESULT SetThreadDescription(HANDLE, LPCWSTR); BOOL SetThreadPriority(HANDLE, int);
inline HANDLE GetStdHandle(DWORD) { return (HANDLE)1; } inline DWORD GetFileType(HANDLE) { return 1; } BOOL SwitchToThread(); void Sleep(DWORD ms); HANDLE GetCurrentProcess(); DWORD GetCurrentProcessId(); [[noreturn]] void ExitProcess(UINT); BOOL TerminateProcess(HANDLE, UINT); BOOL SetPriorityClass(HANDLE, DWORD); BOOL SetThreadStackGuarantee(ULONG*); BOOL GetExitCodeThread(HANDLE, DWORD*);
BOOL GetProcessAffinityMask(HANDLE, PDWORD_PTR own, PDWORD_PTR all); DWORD GetActiveProcessorCount(WORD); BOOL GetProcessDefaultCpuSets(HANDLE, PULONG, ULONG, PULONG); BOOL SetThreadSelectedCpuSets(HANDLE, const ULONG*, ULONG);
enum { CpuSetInformation = 0 }; typedef struct { DWORD Size; int Type; struct { DWORD Id; WORD Group; BYTE LogicalProcessorIndex, CoreIndex, LastLevelCacheIndex, NumaNodeIndex, EfficiencyClass; union { BYTE AllFlags; struct { BYTE Parked : 1, Allocated : 1, AllocatedToTargetProcess : 1, RealTime : 1, ReservedFlags : 4; }; }; DWORD Reserved; DWORD64 AllocationTag; } CpuSet; } SYSTEM_CPU_SET_INFORMATION, *PSYSTEM_CPU_SET_INFORMATION;
BOOL GetSystemCpuSetInformation(PSYSTEM_CPU_SET_INFORMATION, ULONG, PULONG, HANDLE, ULONG);
enum { ProcessPowerThrottling = 4 }; typedef struct { ULONG Version, ControlMask, StateMask; } PROCESS_POWER_THROTTLING_STATE;
#define PROCESS_POWER_THROTTLING_CURRENT_VERSION 1
#define PROCESS_POWER_THROTTLING_EXECUTION_SPEED 1
#define PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION 4
inline BOOL SetProcessInformation(HANDLE, int, void*, DWORD) { return TRUE; }
#define ES_CONTINUOUS 0x80000000u
#define ES_SYSTEM_REQUIRED 1u
#define ES_DISPLAY_REQUIRED 2u
inline DWORD SetThreadExecutionState(DWORD) { return ES_CONTINUOUS; }
typedef BOOL (*PHANDLER_ROUTINE)(DWORD); BOOL SetConsoleCtrlHandler(PHANDLER_ROUTINE, BOOL);
#define CTRL_C_EVENT 0
#define CTRL_BREAK_EVENT 1
#define CTRL_CLOSE_EVENT 2

// ==== clocks (clocks.cpp)
BOOL GetProcessTimes(HANDLE, FILETIME* made, FILETIME* ended, FILETIME* kernel, FILETIME* user); BOOL QueryPerformanceCounter(LARGE_INTEGER*); BOOL QueryPerformanceFrequency(LARGE_INTEGER*); ULONGLONG GetTickCount64(); DWORD GetTickCount(); void GetSystemTimePreciseAsFileTime(FILETIME*); void GetSystemTimeAsFileTime(FILETIME*); void GetLocalTime(SYSTEMTIME*); void GetSystemTime(SYSTEMTIME*); BOOL SystemTimeToTzSpecificLocalTime(const void* zone, const SYSTEMTIME* world, SYSTEMTIME* here); BOOL QueryThreadCycleTime(HANDLE, unsigned long long*); BOOL FileTimeToSystemTime(const FILETIME*, SYSTEMTIME*); BOOL SystemTimeToFileTime(const SYSTEMTIME*, FILETIME*); BOOL FileTimeToLocalFileTime(const FILETIME*, FILETIME*);
typedef struct { LONG Bias; WCHAR StandardName[32]; SYSTEMTIME StandardDate; LONG StandardBias; WCHAR DaylightName[32]; SYSTEMTIME DaylightDate; LONG DaylightBias; } TIME_ZONE_INFORMATION; DWORD GetTimeZoneInformation(TIME_ZONE_INFORMATION*);
#define TIME_ZONE_ID_UNKNOWN 0u
#define TIME_ZONE_ID_STANDARD 1u
#define TIME_ZONE_ID_DAYLIGHT 2u
#define TIME_ZONE_ID_INVALID 0xFFFFFFFFu

// ==== memory (memory.cpp)
#define MEM_COMMIT 0x1000
#define MEM_RESERVE 0x2000
#define MEM_DECOMMIT 0x4000
#define MEM_RELEASE 0x8000
#define MEM_FREE 0x10000
#define MEM_TOP_DOWN 0x100000
#define MEM_WRITE_WATCH 0x200000
#define PAGE_NOACCESS 1
#define PAGE_READONLY 2
#define PAGE_READWRITE 4
#define PAGE_EXECUTE_READ 0x20
#define PAGE_GUARD 0x100
#define PAGE_WRITECOPY 8
#define PAGE_EXECUTE_READWRITE 0x40
#define WRITE_WATCH_FLAG_RESET 1
typedef struct { PVOID BaseAddress, AllocationBase; DWORD AllocationProtect; SIZE_T RegionSize; DWORD State, Protect, Type; } MEMORY_BASIC_INFORMATION;
LPVOID VirtualAlloc(LPVOID, SIZE_T, DWORD type, DWORD protect); BOOL VirtualFree(LPVOID, SIZE_T, DWORD); BOOL VirtualProtect(LPVOID, SIZE_T, DWORD, DWORD* old); SIZE_T VirtualQuery(LPCVOID, MEMORY_BASIC_INFORMATION*, SIZE_T); BOOL ReadProcessMemory(HANDLE, LPCVOID from, LPVOID to, SIZE_T, SIZE_T* done); UINT GetWriteWatch(DWORD flags, PVOID at, SIZE_T, PVOID* pages, ULONG_PTR* count, DWORD* page);
inline BOOL GetProcessWorkingSetSize(HANDLE, SIZE_T* a, SIZE_T* b) { *a = *b = 0; return TRUE; } inline BOOL SetProcessWorkingSetSize(HANDLE, SIZE_T, SIZE_T) { return TRUE; } BOOL VirtualLock(LPVOID, SIZE_T);

// ==== files (files.cpp): names may use either slash, and capital letters do not matter, as on Windows
#define GENERIC_READ 0x80000000u
#define GENERIC_WRITE 0x40000000u
#define FILE_APPEND_DATA 4u
#define FILE_READ_ATTRIBUTES 0x80u
#define FILE_WRITE_ATTRIBUTES 0x100u
#define DELETE 0x10000u
#define FILE_SHARE_READ 1
#define FILE_SHARE_WRITE 2
#define FILE_SHARE_DELETE 4
#define CREATE_NEW 1
#define CREATE_ALWAYS 2
#define OPEN_EXISTING 3
#define OPEN_ALWAYS 4
#define TRUNCATE_EXISTING 5
#define FILE_ATTRIBUTE_READONLY 1u
#define FILE_ATTRIBUTE_HIDDEN 2u
#define FILE_ATTRIBUTE_SYSTEM 4u
#define FILE_ATTRIBUTE_DIRECTORY 0x10u
#define FILE_ATTRIBUTE_NORMAL 0x80u
#define FILE_ATTRIBUTE_TEMPORARY 0x100u
#define FILE_ATTRIBUTE_REPARSE_POINT 0x400u
#define INVALID_FILE_ATTRIBUTES 0xFFFFFFFFu
#define FILE_FLAG_BACKUP_SEMANTICS 0x02000000u
#define FILE_FLAG_SEQUENTIAL_SCAN 0x08000000u
#define FILE_FLAG_RANDOM_ACCESS 0x10000000u
#define FILE_FLAG_WRITE_THROUGH 0x80000000u
#define FILE_BEGIN 0
#define FILE_CURRENT 1
#define FILE_END 2
#define MOVEFILE_REPLACE_EXISTING 1
#define MOVEFILE_COPY_ALLOWED 2
#define MOVEFILE_WRITE_THROUGH 8
#define FILE_MAP_READ 4
#define INVALID_FILE_SIZE 0xFFFFFFFFu
typedef struct { DWORD dwFileAttributes; FILETIME ftCreationTime, ftLastAccessTime, ftLastWriteTime; DWORD nFileSizeHigh, nFileSizeLow, dwReserved0, dwReserved1; WCHAR cFileName[MAX_PATH]; WCHAR cAlternateFileName[14]; } WIN32_FIND_DATAW;
typedef struct { DWORD dwFileAttributes; FILETIME ftCreationTime, ftLastAccessTime, ftLastWriteTime; DWORD nFileSizeHigh, nFileSizeLow; } WIN32_FILE_ATTRIBUTE_DATA;
typedef struct { DWORD dwFileAttributes; FILETIME ftCreationTime, ftLastAccessTime, ftLastWriteTime; DWORD dwVolumeSerialNumber, nFileSizeHigh, nFileSizeLow, nNumberOfLinks, nFileIndexHigh, nFileIndexLow; } BY_HANDLE_FILE_INFORMATION;
enum GET_FILEEX_INFO_LEVELS { GetFileExInfoStandard }; enum FILE_INFO_BY_HANDLE_CLASS { FileBasicInfo, FileStandardInfo, FileNameInfo, FileRenameInfo, FileDispositionInfo, FileAllocationInfo, FileEndOfFileInfo }; typedef struct { LARGE_INTEGER EndOfFile; } FILE_END_OF_FILE_INFO;
HANDLE CreateFileW(LPCWSTR, DWORD access, DWORD share, SECURITY_ATTRIBUTES*, DWORD how, DWORD flags, HANDLE); HANDLE CreateFileA(LPCSTR, DWORD access, DWORD share, SECURITY_ATTRIBUTES*, DWORD how, DWORD flags, HANDLE); BOOL ReadFile(HANDLE, LPVOID, DWORD, DWORD* done, OVERLAPPED*); BOOL WriteFile(HANDLE, LPCVOID, DWORD, DWORD* done, OVERLAPPED*); BOOL FlushFileBuffers(HANDLE);
BOOL GetFileSizeEx(HANDLE, LARGE_INTEGER*); BOOL SetFilePointerEx(HANDLE, LARGE_INTEGER, LARGE_INTEGER*, DWORD); BOOL SetEndOfFile(HANDLE); BOOL SetFileTime(HANDLE, const FILETIME* made, const FILETIME* read, const FILETIME* written); BOOL GetFileTime(HANDLE, FILETIME*, FILETIME*, FILETIME*); BOOL GetFileInformationByHandle(HANDLE, BY_HANDLE_FILE_INFORMATION*); BOOL SetFileInformationByHandle(HANDLE, FILE_INFO_BY_HANDLE_CLASS, LPVOID, DWORD);
DWORD GetFileAttributesW(LPCWSTR); DWORD GetFileAttributesA(LPCSTR); BOOL SetFileAttributesW(LPCWSTR, DWORD); BOOL GetFileAttributesExW(LPCWSTR, GET_FILEEX_INFO_LEVELS, LPVOID); HANDLE FindFirstFileW(LPCWSTR, WIN32_FIND_DATAW*); BOOL FindNextFileW(HANDLE, WIN32_FIND_DATAW*); BOOL FindClose(HANDLE);
BOOL CreateDirectoryW(LPCWSTR, SECURITY_ATTRIBUTES*); BOOL CreateDirectoryA(LPCSTR, SECURITY_ATTRIBUTES*); BOOL RemoveDirectoryW(LPCWSTR); BOOL DeleteFileW(LPCWSTR); BOOL DeleteFileA(LPCSTR); BOOL MoveFileExW(LPCWSTR, LPCWSTR, DWORD); BOOL MoveFileA(LPCSTR, LPCSTR); BOOL MoveFileExA(LPCSTR, LPCSTR, DWORD); BOOL CopyFileW(LPCWSTR, LPCWSTR, BOOL not_over);
BOOL GetDiskFreeSpaceExW(LPCWSTR, ULARGE_INTEGER* mine, ULARGE_INTEGER* all, ULARGE_INTEGER* free); BOOL GetDiskFreeSpaceExA(LPCSTR, ULARGE_INTEGER*, ULARGE_INTEGER*, ULARGE_INTEGER*); HANDLE CreateFileMappingW(HANDLE, SECURITY_ATTRIBUTES*, DWORD protect, DWORD high, DWORD low, LPCWSTR); LPVOID MapViewOfFile(HANDLE, DWORD access, DWORD high, DWORD low, SIZE_T); BOOL UnmapViewOfFile(LPCVOID);
DWORD GetFullPathNameW(LPCWSTR, DWORD, LPWSTR, LPWSTR*); DWORD GetModuleFileNameW(HMODULE, LPWSTR, DWORD); DWORD GetModuleFileNameA(HMODULE, LPSTR, DWORD); DWORD GetCurrentDirectoryW(DWORD, LPWSTR); BOOL SetCurrentDirectoryW(LPCWSTR);
FILE* _wfopen(const wchar_t*, const wchar_t*); int _wremove(const wchar_t*);
std::wstring tmx_wide(const char*);                                    // std::filesystem's paths are char here, wchar_t there: the same calls take both
inline FILE* _wfopen(const char* p, const wchar_t* m) { return _wfopen(tmx_wide(p).c_str(), m); } inline DWORD GetFileAttributesW(LPCSTR p) { return GetFileAttributesA(p); } inline BOOL GetFileAttributesExW(LPCSTR p, GET_FILEEX_INFO_LEVELS l, LPVOID to) { return GetFileAttributesExW(tmx_wide(p).c_str(), l, to); } inline BOOL DeleteFileW(LPCSTR p) { return DeleteFileA(p); } inline BOOL CreateDirectoryW(LPCSTR p, SECURITY_ATTRIBUTES* s) { return CreateDirectoryA(p, s); }
inline BOOL MoveFileExW(LPCWSTR a, LPCSTR b, DWORD how) { return MoveFileExW(a, tmx_wide(b).c_str(), how); } inline BOOL MoveFileExW(LPCSTR a, LPCSTR b, DWORD how) { return MoveFileExA(a, b, how); } inline BOOL CopyFileW(LPCSTR a, LPCSTR b, BOOL n) { return CopyFileW(tmx_wide(a).c_str(), tmx_wide(b).c_str(), n); } inline HANDLE CreateFileW(LPCSTR p, DWORD a, DWORD s, SECURITY_ATTRIBUTES* x, DWORD h, DWORD f, HANDLE t) { return CreateFileA(p, a, s, x, h, f, t); }
inline bool IsReparseTagNameSurrogate(DWORD tag) { return tag & 0x20000000; }
#define _fseeki64 fseeko
#define _ftelli64 ftello

// ==== programs that are loaded at run time (text.cpp)
#define LOAD_WITH_ALTERED_SEARCH_PATH 8
#define LOAD_LIBRARY_SEARCH_SYSTEM32 0x800
#define LOAD_LIBRARY_AS_DATAFILE 2
#define LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR 0x100
#define LOAD_LIBRARY_SEARCH_DEFAULT_DIRS 0x1000
HMODULE LoadLibraryExW(LPCWSTR, HANDLE, DWORD); HMODULE LoadLibraryW(LPCWSTR); FARPROC GetProcAddress(HMODULE, LPCSTR); BOOL FreeLibrary(HMODULE); HMODULE GetModuleHandleW(LPCWSTR);

// ==== text and environment (text.cpp)
#define CP_ACP 0
#define CP_UTF8 65001
#define MB_ERR_INVALID_CHARS 8
#define WC_ERR_INVALID_CHARS 0x80
int MultiByteToWideChar(UINT page, DWORD flags, LPCSTR, int, LPWSTR, int); int WideCharToMultiByte(UINT page, DWORD flags, LPCWSTR, int, LPSTR, int, LPCSTR, BOOL*); DWORD CharUpperBuffW(LPWSTR, DWORD); LPWSTR CharUpperW(LPWSTR); DWORD CharLowerBuffW(LPWSTR, DWORD); LPWSTR CharLowerW(LPWSTR);
DWORD GetEnvironmentVariableW(LPCWSTR, LPWSTR, DWORD); DWORD GetEnvironmentVariableA(LPCSTR, LPSTR, DWORD); BOOL SetEnvironmentVariableA(LPCSTR, LPCSTR); BOOL IsZoomed(HWND); BOOL SetEnvironmentVariableW(LPCWSTR, LPCWSTR); const wchar_t* _wgetenv(const wchar_t*); int _wputenv_s(const wchar_t*, const wchar_t*); inline int _putenv_s(const char* n, const char* v) { return *v ? setenv(n, v, 1) : unsetenv(n); }
typedef WORD LANGID; LANGID GetUserDefaultUILanguage(); int MulDiv(int a, int b, int c);
#define PRIMARYLANGID(x) ((WORD)(x) & 0x3FF)
inline int _wcsicmp(const wchar_t* a, const wchar_t* b) { return wcscasecmp(a, b); } inline int _wcsicmp(const char* a, const wchar_t* b) { return wcscasecmp(tmx_wide(a).c_str(), b); } inline int _wcsicmp(const wchar_t* a, const char* b) { return wcscasecmp(a, tmx_wide(b).c_str()); } inline int _wcsicmp(const char* a, const char* b) { return strcasecmp(a, b); }
#define _wcsnicmp wcsncasecmp
#define _strdup strdup
#define _wcsdup wcsdup
int tmx_format(wchar_t* to, size_t n, const wchar_t* format, ...); template <size_t N, class... T> int swprintf_s(wchar_t (&to)[N], const wchar_t* f, T... x) { return tmx_format(to, N, f, x...); } template <class... T> int swprintf_s(wchar_t* to, size_t n, const wchar_t* f, T... x) { return tmx_format(to, n, f, x...); }
template <size_t N, class... T> int sprintf_s(char (&to)[N], const char* f, T... x) { return snprintf(to, N, f, x...); }
inline int strncpy_s(char* to, size_t n, const char* from, size_t most) { size_t k = strnlen(from, most < n - 1 ? most : n - 1); memcpy(to, from, k); to[k] = 0; return 0; } template <size_t N> int strncpy_s(char (&to)[N], const char* from, size_t most) { return strncpy_s(to, N, from, most); }
inline int strcpy_s(char* to, size_t n, const char* from) { return strncpy_s(to, n, from, (size_t)-1); }
inline int wcsncpy_s(wchar_t* to, size_t n, const wchar_t* from, size_t most) { size_t k = wcsnlen(from, most < n - 1 ? most : n - 1); wmemcpy(to, from, k); to[k] = 0; return 0; } inline int wcscpy_s(wchar_t* to, size_t n, const wchar_t* from) { return wcsncpy_s(to, n, from, (size_t)-1); } inline int _wtoi(const wchar_t* s) { return (int)wcstol(s, nullptr, 10); }
template <size_t N> int wcsncpy_s(wchar_t (&to)[N], const wchar_t* from, size_t most) { return wcsncpy_s(to, N, from, most); } template <size_t N> int wcscpy_s(wchar_t (&to)[N], const wchar_t* from) { return wcsncpy_s(to, N, from, _TRUNCATE); } template <size_t N> int strcpy_s(char (&to)[N], const char* from) { return strncpy_s(to, N, from, _TRUNCATE); }
}
// "%ld", "%lu", "%08lX" mean four bytes in sources written for Windows and eight here: printing would show rubbish above, and sscanf would write over its neighbour. These translate the text first
extern "C++" { int tmx_vsnprintf(char*, size_t, const char*, va_list); int tmx_snprintf(char*, size_t, const char*, ...); int tmx_fprintf(FILE*, const char*, ...); int tmx_vfprintf(FILE*, const char*, va_list); int tmx_printf(const char*, ...); int tmx_sscanf(const char*, const char*, ...); }
#ifndef TMX_HOST
#define vsnprintf tmx_vsnprintf
#define snprintf tmx_snprintf
#define fprintf tmx_fprintf
#define vfprintf tmx_vfprintf
#define printf tmx_printf
#define sscanf tmx_sscanf
#endif
inline BOOL SetThreadSelectedCpuSets(HANDLE h, const unsigned long* id, ULONG n) { ULONG v[1024]; for (ULONG i = 0; i < n && i < 1024; i++) v[i] = (ULONG)id[i]; return SetThreadSelectedCpuSets(h, v, n); }
inline HANDLE AvSetMmThreadCharacteristicsW(LPCWSTR, DWORD*) { SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL); return (HANDLE)1; }
#define strtok_s strtok_r
#ifndef TMX_NO_WINDOWS
#include "tmx_window.h"
#endif
#define ERROR_NOACCESS 998u
#define LANG_ENGLISH 9
#define LANG_FRENCH 0x0C
#define LANG_SPANISH 0x0A
#define COINIT_MULTITHREADED 0
#define COINIT_APARTMENTTHREADED 2
inline HRESULT CoInitializeEx(void*, DWORD) { return S_OK; }
inline void CoUninitialize() {}
// the other programs' files that came with the graphics card: only asked for on Windows, where overlays hang themselves in
inline BOOL K32EnumProcessModules(HANDLE, HMODULE*, DWORD, DWORD* n) { *n = 0; return TRUE; }
inline UINT GetWindowsDirectoryW(LPWSTR w, UINT) { *w = 0; return 0; }
#ifndef WA_CLICKACTIVE
#define WA_CLICKACTIVE 2
#endif
#include <ctime>
typedef long long __time64_t; inline __time64_t _time64(__time64_t* t) { const time_t x = time(nullptr); if (t) *t = x; return x; } inline int _localtime64_s(std::tm* m, const __time64_t* t) { const time_t x = (time_t)*t; return localtime_r(&x, m) ? 0 : 22; }
