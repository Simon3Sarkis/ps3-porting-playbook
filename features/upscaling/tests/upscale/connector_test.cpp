// The connector for DLSS, without a card: made on this PC by the program's own code (upscale_build.cpp), loaded, and asked for its table. connector_test CASE; the folder comes by TMX_UPSCALERS, the compiler by TMX_LLVM (run.py --connector)
#include "../../runtime/src/upscale_fetch.h"
#include "../../runtime/src/upscale_inner.h"
#include "../../runtime/src/connect/dlss_connect.h"
#include <cstdarg>
#include <cstdio>
#include <string>
namespace tmx::rt { void log(const char* f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); printf("\n"); } }
using namespace tmx::rt::gpu::upscale; extern "C" void* const dlss_lent_table[]; extern "C" uintptr_t __security_cookie;
static int count(const std::wstring& d) { WIN32_FIND_DATAW f; int n = 0; if (HANDLE h = FindFirstFileW((d + L"*").c_str(), &f); h != INVALID_HANDLE_VALUE) { do n += !(f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY); while (FindNextFileW(h, &f)); FindClose(h); } return n; }
int main(int n, char**) {
    const std::wstring d = files_of(DLSS); printf("files %s\n", d.empty() ? "no" : "yes"); if (d.empty()) return 0; HMODULE m = LoadLibraryW((d + L"dlss_connect-2.dll").c_str()); if (!m) { printf("not loaded, Windows error %lu\n", GetLastError()); return 0; }
    static DlssLent lent{ sizeof(DlssLent), dlss_lent_table, __security_cookie, [](const char* t) { printf("%s", t); }, [](const char* t) { printf("stop %s\n", t); exit(5); } }; auto f = (DlssConnect)(void*)GetProcAddress(m, "dlss_connect"); lent.size++; const bool other = f(&lent) == nullptr; lent.size--; const DlssPart* p = f(&lent);
    int there = 0; HMODULE x; for (const char* n : { "vcruntime140.dll", "msvcp140.dll", "ucrtbase.dll" }) there += GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, n, &x) && strcmp(n, "ucrtbase.dll"); printf("connector %s, another version refused %s, Visual C++ libraries needed %d\n", p && p->size == sizeof(DlssPart) && p->version == DLSS_CONNECT && f(&lent) == p ? "right" : "WRONG", other ? "yes" : "NO", there);
    if (n > 1) { const int all = count(d); const bool a = take_away(DLSS) && here(DLSS) == Here::GOING, whole = count(d) == all + 1, b = keep_it(DLSS) && here(DLSS) == Here::READY && count(d) == all, c = take_away(DLSS) && here(DLSS) == Here::GOING && !take_away(DLSS); printf("in use: goes later %d, nothing missing yet %d, kept after all %d, goes later again %d\n", a, whole, b, c); }
    return 0;
}
