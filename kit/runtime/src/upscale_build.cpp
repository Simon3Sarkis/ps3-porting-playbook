// Makes the connector for DLSS on the player's PC, out of our own source (connect/, inside this program) and the files that the player has fetched from NVIDIA, with the compiler that lies beside the game (tools/llvm). Takes about a second.
#include "upscale_files.h"
#include "upscale_inner.h"
#include "connect/dlss_connect.h"
#include <cstring>
#pragma clang diagnostic ignored "-Wc23-extensions"
namespace tmx::rt::gpu::upscale {
static const char kSource[] = {
#embed "connect/dlss_connect.cpp"
}, kHeader[] = {
#embed "connect/dlss_connect.h"
}, kVulkan[] = {
#embed "connect/vulkan_small.h"
};
// the functions of Windows that the connector uses: lists for the linker
static const char kKernel[] = "LIBRARY kernel32.dll\nEXPORTS\nAllocConsole\nCloseHandle\nCreateDirectoryW\nCreateFileW\nCreateProcessA\nCreateProcessW\nDeleteCriticalSection\nEnterCriticalSection\nFreeLibrary\nGetConsoleWindow\nGetCurrentProcessId\nGetFileAttributesW\nGetFullPathNameW\nGetLastError\nGetModuleFileNameA\nGetModuleFileNameW\nGetModuleHandleExA\nGetModuleHandleW\nGetProcAddress\nGetStdHandle\n"
    "GetSystemDirectoryW\nInitializeCriticalSection\nLeaveCriticalSection\nLoadLibraryExW\nLoadLibraryW\nLocalAlloc\nLocalFree\nOutputDebugStringA\nSetConsoleTitleA\nSetLastError\nSleep\nVerSetConditionMask\nVerifyVersionInfoW\nWriteConsoleA\n";
static const char kUser[] = "LIBRARY user32.dll\nEXPORTS\nGetWindowThreadProcessId\n", kAdvapi[] = "LIBRARY advapi32.dll\nEXPORTS\nRegCloseKey\nRegOpenKeyExW\nRegQueryValueExW\n";
static bool is_file(const std::wstring& f) { const DWORD a = GetFileAttributesW(f.c_str()); return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY); }
static bool put(const std::wstring& f, const char* t, size_t n) { HANDLE h = CreateFileW(f.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr); if (h == INVALID_HANDLE_VALUE) return false; DWORD k = 0; const bool ok = !n || (WriteFile(h, t, (DWORD)n, &k, nullptr) && k == n); CloseHandle(h); return ok; }
static std::wstring compiler() {                                       // the folder with bin/clang-cl.exe: bin/tools/llvm of the port, seen from the program; TMX_LLVM for developers
    wchar_t b[1024]; if (const DWORD n = GetEnvironmentVariableW(L"TMX_LLVM", b, 1024); n && n < 1024) return b; const DWORD n = GetModuleFileNameW(nullptr, b, 1024); std::wstring d(b, n < 1024 ? n : 0); for (int i = 0; i < 3; i++) { const size_t k = d.rfind(L'\\'); if (k == d.npos) break; d.resize(k); for (const wchar_t* w : { L"\\tools\\llvm", L"\\bin\\tools\\llvm" }) if (is_file(d + w + L"\\bin\\clang-cl.exe")) return d + w; } return L"";
}
static bool run(const std::wstring& command, const std::wstring& in, const std::wstring& says) {      // unseen, half a minute at most
    SECURITY_ATTRIBUTES a{ sizeof a, nullptr, TRUE }; HANDLE out = CreateFileW(says.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, &a, OPEN_ALWAYS, 0, nullptr), none = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ, &a, OPEN_EXISTING, 0, nullptr); STARTUPINFOW s{}; s.cb = sizeof s; s.dwFlags = STARTF_USESTDHANDLES; s.hStdInput = none; s.hStdOutput = s.hStdError = out; PROCESS_INFORMATION p{}; std::wstring c = command; DWORD code = 1;
    if (CreateProcessW(nullptr, c.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, in.c_str(), &s, &p)) { if (WaitForSingleObject(p.hProcess, 30000) == WAIT_OBJECT_0) GetExitCodeProcess(p.hProcess, &code); else TerminateProcess(p.hProcess, 1), WaitForSingleObject(p.hProcess, 5000); CloseHandle(p.hThread); CloseHandle(p.hProcess); } else log("upscaling: the compiler cannot be started (Windows error %lu)", GetLastError()); CloseHandle(out); CloseHandle(none); return code == 0;
}
static bool make_it(const Pack& p, const std::wstring& d) {
    if (p.maker != DLSS) return true; const std::string m = p.made; const std::wstring made = d + std::wstring(m.begin(), m.end()), llvm = compiler(), b = d + L"build"; if (llvm.empty()) { log("upscaling: the compiler of the port (tools/llvm) is not there, so the connector for DLSS cannot be made"); return false; }
    WIN32_FIND_DATAW f; std::wstring own; if (HANDLE h = FindFirstFileW((llvm + L"\\lib\\clang\\*").c_str(), &f); h != INVALID_HANDLE_VALUE) { do if (f.cFileName[0] != L'.') own = llvm + L"\\lib\\clang\\" + f.cFileName + L"\\include"; while (FindNextFileW(h, &f)); FindClose(h); }
    CreateDirectoryW(b.c_str(), nullptr); CreateDirectoryW((b + L"\\vulkan").c_str(), nullptr); const struct { const wchar_t* n; const char* t; size_t k; } kFiles[] = { { L"\\dlss_connect.cpp", kSource, sizeof kSource }, { L"\\dlss_connect.h", kHeader, sizeof kHeader }, { L"\\vulkan\\vulkan.h", kVulkan, sizeof kVulkan }, { L"\\wchar.h", "", 0 }, { L"\\string.h", "", 0 }, { L"\\kernel32.def", kKernel, sizeof kKernel - 1 }, { L"\\user32.def", kUser, sizeof kUser - 1 }, { L"\\advapi32.def", kAdvapi, sizeof kAdvapi - 1 } };
    const std::wstring says = b + L"\\says.txt", bin = L"\"" + llvm + L"\\bin\\"; DeleteFileW(says.c_str()); bool ok = true; for (auto& x : kFiles) ok = ok && put(b + x.n, x.t, x.k);
    ok = ok && run(bin + L"clang-cl.exe\" -nologo -std:c++20 -O1 -GS- -GR- -Zc:threadSafeInit- -X -w -I. -I.. -imsvc \"" + own + L"\" -c dlss_connect.cpp -Fodlss_connect.obj", b, says); for (const wchar_t* l : { L"kernel32", L"user32", L"advapi32" }) ok = ok && run(bin + L"lld-link.exe\" /lib -nologo -machine:x64 -def:" + l + L".def -out:" + l + L".lib", b, says);
    ok = ok && run(bin + L"lld-link.exe\" -nologo -dll -entry:dlss_start -nodefaultlib -noimplib -opt:ref -out:new.dll dlss_connect.obj ..\\nvsdk_ngx_s.lib kernel32.lib user32.lib advapi32.lib", b, says) && MoveFileExW((b + L"\\new.dll").c_str(), made.c_str(), MOVEFILE_REPLACE_EXISTING);
    if (!ok) { char t[700] = {}; if (FILE* o = _wfopen(says.c_str(), L"rb")) { t[fread(t, 1, sizeof t - 1, o)] = 0; fclose(o); } log("upscaling: the connector for DLSS cannot be made: %s", t); } else log("upscaling: the connector for DLSS is made");
    for (auto& x : kFiles) DeleteFileW((b + x.n).c_str()); for (const wchar_t* x : { L"\\says.txt", L"\\dlss_connect.obj", L"\\new.dll", L"\\kernel32.lib", L"\\user32.lib", L"\\advapi32.lib" }) DeleteFileW((b + x).c_str()); RemoveDirectoryW((b + L"\\vulkan").c_str()); RemoveDirectoryW(b.c_str()); return ok;
}
static const bool told = (finish = make_it, true);
}
