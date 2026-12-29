// Makes the connector for DLSS on the player's PC, out of our own source (connect/, inside this program) and the files that the player has fetched from NVIDIA, with the compiler that lies beside the game (tools/llvm). Takes about a second.
#include "upscale_files.h"
#include "upscale_inner.h"
#include "connect/dlss_connect.h"
#include <cstring>
#ifndef _WIN32
#include <csignal>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#endif
#pragma clang diagnostic ignored "-Wc23-extensions"
namespace tmx::rt::gpu::upscale {
static const char kSource[] = {
#embed "connect/dlss_connect.cpp"
}, kHeader[] = {
#embed "connect/dlss_connect.h"
}, kVulkan[] = {
#embed "connect/vulkan_small.h"
};
#ifdef _WIN32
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
#else
// The same on Linux: clang and lld of the setup (setup/llvm, beside PORT_SETUP; TMX_LLVM for developers). NVIDIA's library for Linux was made with the usual C++ library of Linux (libstdc++.so.6), which every PC with their driver has; it is named by an empty one of that name, so nothing for developers has to be there
static bool run(const std::string& llvm, std::vector<std::string> a, const std::string& in, const std::string& says) {      // unseen, half a minute at most
    std::vector<char*> v; for (auto& s : a) v.push_back(s.data()); v.push_back(nullptr); std::string lib = "LD_LIBRARY_PATH=" + llvm + "/lib", path = "PATH=/usr/bin:/bin", temp = "TMPDIR=" + in; char* e[] = { lib.data(), path.data(), temp.data(), nullptr }; const pid_t c = fork();
    if (!c) { const int o = open(says.c_str(), O_WRONLY | O_CREAT | O_APPEND, 0644), n = open("/dev/null", O_RDONLY); dup2(n, 0); dup2(o, 1); dup2(o, 2); if (chdir(in.c_str())) _exit(126); execve(v[0], v.data(), e); _exit(127); }
    if (c < 0) return false; int r = 0; for (int i = 0; i < 3000; i++) { if (waitpid(c, &r, WNOHANG) == c) return WIFEXITED(r) && !WEXITSTATUS(r); usleep(10000); } kill(c, SIGKILL); waitpid(c, &r, 0); return false;
}
static bool make_it(const Pack& p, const std::wstring& d_) {
    if (p.maker != DLSS) return true; char t[4096]; WideCharToMultiByte(CP_UTF8, 0, d_.c_str(), -1, t, sizeof t, nullptr, nullptr); std::string d = t; for (char& c : d) if (c == '\\') c = '/'; std::string llvm = getenv("TMX_LLVM") ? getenv("TMX_LLVM") : ""; if (const char* s = getenv("PORT_SETUP"); llvm.empty() && s) { llvm = s; const size_t k = llvm.rfind('/'); llvm = k == llvm.npos ? "" : llvm.substr(0, k) + "/llvm"; }
    if (llvm.empty() || access((llvm + "/bin/clang").c_str(), X_OK)) { log("upscaling: the compiler of the setup (setup/llvm) is not there, so the connector for DLSS cannot be made"); return false; } const std::string b = d + "build", says = b + "/says.txt"; std::string own; if (DIR* x = opendir((llvm + "/lib/clang").c_str())) { while (dirent* f = readdir(x)) if (f->d_name[0] != '.') own = llvm + "/lib/clang/" + f->d_name + "/include"; closedir(x); }
    mkdir(b.c_str(), 0755); mkdir((b + "/vulkan").c_str(), 0755); const struct { const char* n; const char* t; size_t k; } kFiles[] = { { "/dlss_connect.cpp", kSource, sizeof kSource }, { "/dlss_connect.h", kHeader, sizeof kHeader }, { "/vulkan/vulkan.h", kVulkan, sizeof kVulkan }, { "/wchar.h", "", 0 }, { "/string.h", "", 0 }, { "/nothing.cpp", "", 0 } };
    unlink(says.c_str()); bool ok = true; for (auto& x : kFiles) { FILE* f = fopen((b + x.n).c_str(), "wb"); ok = ok && f && fwrite(x.t, 1, x.k, f) == x.k; if (f) ok = !fclose(f) && ok; }
    const auto compile = [&](const char* n) { return run(llvm, { llvm + "/bin/clang", "--driver-mode=g++", "--target=x86_64-unknown-linux-gnu", "-std=c++20", "-O1", "-fPIC", "-fvisibility=hidden", "-nostdinc", "-fno-exceptions", "-fno-rtti", "-fno-stack-protector", "-w", "-I.", "-I..", "-isystem", own, "-c", n }, b, says); }; const std::string lld = llvm + "/bin/lld";
    ok = ok && compile("dlss_connect.cpp") && compile("nothing.cpp") && run(llvm, { lld, "-flavor", "gnu", "-shared", "-soname", "libstdc++.so.6", "-o", "usual.so", "nothing.o" }, b, says) && run(llvm, { lld, "-flavor", "gnu", "-shared", "-Bsymbolic", "--gc-sections", "--exclude-libs", "ALL", "-z", "now", "-soname", "dlss_connect.so", "-o", "new.so", "dlss_connect.o", "../libnvsdk_ngx.a", "--no-as-needed", "usual.so" }, b, says) && !rename((b + "/new.so").c_str(), (d + p.made).c_str());
    if (!ok) { char w[700] = {}; if (FILE* o = fopen(says.c_str(), "rb")) { w[fread(w, 1, sizeof w - 1, o)] = 0; fclose(o); } log("upscaling: the connector for DLSS cannot be made: %s", w); } else log("upscaling: the connector for DLSS is made");
    for (auto& x : kFiles) unlink((b + x.n).c_str()); for (const char* x : { "/says.txt", "/dlss_connect.o", "/nothing.o", "/usual.so", "/new.so" }) unlink((b + x).c_str()); rmdir((b + "/vulkan").c_str()); rmdir(b.c_str()); return ok;
}
#endif
static const bool told = (finish = make_it, true);
}
