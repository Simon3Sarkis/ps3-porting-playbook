// From one program of the game to another. On the console sys_game_process_exitspawn ends a program for good; the next one begins in empty memory and finds a block of data from the old one at the top of its first stack.
// Here it is the same, with processes: a game of several programs has a small process that plays nothing (supervise). It starts the program that is wanted as a child, waits for its end, and if the child
// has handed over, starts the next one. So nothing of the old program can be left anywhere: no thread, no lock, no memory. The small process stays from the first moment to the last; Steam and everybody who waits for the game knows only it.
//   TMX_HANDOVER = the file for the block (its presence makes a process a child), TMX_ROUND = the number of the child, TMX_STARTED = the time at which the first one began, for the times of the log and of tests
#include "game_file.h"
#include "handover.h"
#include "rt.h"
namespace tmx::rt {
static const u32 MARK = 0x4F584D54;                                   // "TMXO", then { number of the program, bytes of the block }, the block
static std::wstring wide(const std::string& s) { std::wstring w(MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0), 0); MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), (int)w.size()); return w; }
static const char* child() { const char* f = getenv("TMX_HANDOVER"); return f && *f ? f : nullptr; }
static bool read(const std::string& file, u32& next, std::vector<u8>& block) {
    FILE* f = _wfopen(wide(file).c_str(), L"rb"); if (!f) return false; u32 h[3]{}; bool ok = fread(h, 4, 3, f) == 3 && h[0] == MARK && h[1] < game_file().programs.size() && h[2] < 1u << 20; if (ok) { next = h[1]; block.resize(h[2]); ok = fread(block.data(), 1, h[2], f) == h[2]; } fclose(f); return ok;
}
std::vector<u8> handed_over() { u32 n; std::vector<u8> b; const char* f = child(); if (!f || !read(f, n, b)) b.clear(); if (f) DeleteFileW(wide(f).c_str()); return b; }
void hand_over(const std::string& path, const void* data, u32 size) {
    const auto& all = game_file().programs; u32 n = 0; while (n < all.size() && all[n].start != path) n++; if (n == all.size()) stop("the game wants to start %s, which is none of its programs in game.txt", path.c_str());
    const char* file = child(); if (!file) finish(0, "the game handed over to another program, and nobody is there to start it"); FILE* f = _wfopen(wide(file).c_str(), L"wb"); const u32 h[3] = { MARK, n, size }; bool ok = f && fwrite(h, 4, 3, f) == 3 && fwrite(data, 1, size, f) == size; if (f) ok &= !fclose(f); if (!ok) stop("the next program of the game cannot be started: %s cannot be written", file);
    log("the game goes on with its program %s, %u bytes are handed over", all[n].name.c_str(), size); finish(HANDED_OVER, "the game goes on with another program");
}
int supervise(const std::string& folder) {
    if (game_file().programs.size() < 2 || child()) return -1; wchar_t exe[1024]; if (!GetModuleFileNameW(nullptr, exe, 1024)) return -1;
    char full[1024]; if (!GetFullPathNameA(folder.c_str(), sizeof full, full, nullptr)) return -1; std::string file = std::string(full) + "/handover-" + std::to_string(GetCurrentProcessId()) + ".bin"; for (char& c : file) if (c == '\\') c = '/'; for (size_t i = file.find('/', 3); i != file.npos; i = file.find('/', i + 1)) CreateDirectoryW(wide(file.substr(0, i)).c_str(), nullptr); DeleteFileW(wide(file).c_str());
    HANDLE job = CreateJobObjectW(nullptr, nullptr); JOBOBJECT_EXTENDED_LIMIT_INFORMATION limit{}; limit.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE | JOB_OBJECT_LIMIT_SILENT_BREAKAWAY_OK; if (job) SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limit, sizeof limit);      // who ends this process ends the game; what the game itself starts (a web page) lives on
    SetEnvironmentVariableW(L"TMX_HANDOVER", wide(file).c_str()); SetEnvironmentVariableW(L"TMX_STARTED", std::to_wstring(micros()).c_str());
    for (u32 round = 1;; round++) {
        SetEnvironmentVariableW(L"TMX_ROUND", std::to_wstring(round).c_str()); std::wstring line = GetCommandLineW(); STARTUPINFOW s{}; GetStartupInfoW(&s); PROCESS_INFORMATION p{};
        if (!CreateProcessW(exe, line.data(), nullptr, nullptr, TRUE, CREATE_SUSPENDED, nullptr, nullptr, &s, &p)) { if (round > 1) return 1; SetEnvironmentVariableW(L"TMX_HANDOVER", nullptr); return -1; }      // then this process plays itself, until the first change
        if (job) AssignProcessToJobObject(job, p.hProcess); AllowSetForegroundWindow(p.dwProcessId); ResumeThread(p.hThread); CloseHandle(p.hThread); DWORD code = 1; WaitForSingleObject(p.hProcess, INFINITE); GetExitCodeProcess(p.hProcess, &code); CloseHandle(p.hProcess); u32 next = 0; std::vector<u8> block;
        if (code != HANDED_OVER || !read(file, next, block)) { DeleteFileW(wide(file).c_str()); return code == HANDED_OVER ? 1 : (int)(code & 0x7FFFFFFF); } SetEnvironmentVariableW(L"TMX_PROGRAM", wide(game_file().programs[next].name).c_str());
    }
}
}
