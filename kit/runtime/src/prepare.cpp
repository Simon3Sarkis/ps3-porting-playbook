// The step before the first start: all shaders and pipelines of the game are made from the player's own copy, so that no picture has to wait for one.
//   tmx [EBOOT.elf] --build_shaders=true [--shader_build_progress_file=FILE] [--shader_build_threads=N]
//     FILE always holds one line, "DONE ALL": how many of how many are made ("0 0" while the game's files are read), and a second one, the seconds that are probably left (-1: not known yet)
//     Ends with 0: all done and written; 1: something is wrong, the last line of the output says what in words for the player; 2: stopped (Ctrl+C or a closed console). It may also simply be killed: what is made stays, the next time goes on from there
//     The launcher may say the same with variables: TMX_BUILD_SHADERS=1, TMX_SHADER_PROGRESS=FILE, TMX_CHECK_SHADERS=1
//     TMX_SHADER_STOP=NAME: ends with 2 as soon as the event of this name is set; what is being made is finished and written first
//   tmx [EBOOT.elf] --check_shaders=true        ends with 0: nothing to do, 3: the step is needed (never done, or another graphics card, driver or version of the port)
#include "game_file.h"
#include "rt.h"
#include "pipes.h"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <thread>
namespace tmx::rt {
static std::atomic<bool> stopped; static BOOL WINAPI stop_it(DWORD) { stopped = true; Sleep(8000); return TRUE; }          // the console is about to go: what is made is written first
static void write_progress(const std::string& file, u32 done, u32 all, int left) {      // a new file under the old name, so that nobody reads half of one
    if (file.empty()) return; std::string part = file + ".part"; auto wide = [](const std::string& s) { std::wstring w(MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0), 0); MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), (int)w.size()); return w; };
    if (FILE* f = _wfopen(wide(part).c_str(), L"wb")) { fprintf(f, "%u %u\n%d\n", done, all, left); fclose(f); for (int i = 0; i < 10 && !MoveFileExW(wide(part).c_str(), wide(file).c_str(), MOVEFILE_REPLACE_EXISTING); i++) Sleep(2); }
}
int prepare_shaders(int argc, char** argv) {                          // -1: not asked for, the game starts
    bool build = false, check = false; std::string file; std::vector<std::string> programs = game_file().program_files(); u32 threads = std::max(1u, std::thread::hardware_concurrency());
    auto value = [](const char* a, const char* name) -> const char* { size_t n = strlen(name); return !strncmp(a, name, n) ? a[n] == '=' ? a + n + 1 : a[n] ? nullptr : "true" : nullptr; }; auto yes = [](const char* v) { return !strcmp(v, "true") || !strcmp(v, "1"); };
    for (int i = 1; i < argc; i++) { if (const char* v = value(argv[i], "--build_shaders")) build = yes(v); else if (const char* c = value(argv[i], "--check_shaders")) check = yes(c); else if (const char* p = value(argv[i], "--shader_build_progress_file")) file = p; else if (const char* t = value(argv[i], "--shader_build_threads")) threads = std::clamp(atoi(t), 1, 256); else if (argv[i][0] != '-') programs = { argv[i] }; }
    if (const char* v = getenv("TMX_BUILD_SHADERS")) build |= yes(v); if (const char* v = getenv("TMX_CHECK_SHADERS")) check |= yes(v); if (const char* v = getenv("TMX_SHADER_PROGRESS")) if (file.empty()) file = v;
    if (!build && !check) return -1; SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS); SetConsoleCtrlHandler(stop_it, TRUE); if (const char* n = getenv("TMX_SHADER_STOP")) if (HANDLE e = OpenEventA(SYNCHRONIZE, FALSE, n)) CloseHandle(CreateThread(nullptr, 0, [](void* e) -> DWORD { WaitForSingleObject(e, INFINITE); SetPriorityClass(GetCurrentProcess(), ABOVE_NORMAL_PRIORITY_CLASS); stopped = true; return 0; }, e, 0, nullptr)); CreateDirectoryA("build", nullptr); CreateDirectoryA("build/run", nullptr); auto bad = [](const char* why) { log("%s", why); return 1; };
    const char* folder = getenv("TMX_SHADER_STORE"); gpu::shader_store(folder ? folder : "build/run/shaders"); if (std::string e = gpu::shader_trouble(); !e.empty()) return bad(e.c_str());
    gpu::Settings s; s.window = false; s.check = getenv("TMX_VK_CHECK") && atoi(getenv("TMX_VK_CHECK")); if (!gpu::device_start(s)) return bad("The graphics card or its driver cannot be used: Vulkan 1.3 is needed. A newer driver may help."); gpu::pipes_files(programs, shader_folders());
    if (check) { bool ready = gpu::pipes_ready(); log("shaders: %s", ready ? "ready" : "have to be prepared"); gpu::device_stop(); return ready ? 0 : 3; }
    auto unwritable = [&] { log("The shaders cannot be kept: nothing can be written to the folder %s. Is the disk full, or is the folder protected?", folder ? folder : "build/run/shaders"); return 1; }; if (!gpu::store_works()) { gpu::device_stop(); return unwritable(); }
    log("Reading the game's shaders"); write_progress(file, 0, 0, -1); using Clock = std::chrono::steady_clock; auto begin = Clock::now(), wrote = begin; u32 percent = ~0u; std::string trouble; struct Mark { Clock::time_point t; u32 done; }; std::deque<Mark> marks;
    bool ok = gpu::pipes_prepare(threads, [&](u32 done, u32 all) {
        auto now = Clock::now(); if (!all) return !stopped; marks.push_back({ now, done }); while (marks.size() > 2 && now - marks.front().t > std::chrono::seconds(6)) marks.pop_front(); double t = std::chrono::duration<double>(now - marks.front().t).count(); int left = t > 1 && done > marks.front().done ? (int)((all - done) * t / (done - marks.front().done) + 0.5) : done == all ? 0 : -1;      // from the speed of the last seconds
        if (done == all || now - wrote >= std::chrono::milliseconds(50)) { write_progress(file, done, all, left); wrote = now; } if (u32 p = done * 100 / all; p != percent && (p % 5 == 0 || percent == ~0u)) { percent = p; left < 0 ? log("%u of %u compiled, %u%%", done, all, p) : log("%u of %u compiled, %u%%, about %d seconds left", done, all, p, left); } return !stopped; }, &trouble);
    log("shaders: %llu made in %.1f s, %u threads, %.1f MB kept", gpu::pipe_stats.prepared.load(), std::chrono::duration<double>(Clock::now() - begin).count(), threads, gpu::pipe_stats.bytes / 1048576.0); bool kept = !ok || gpu::pipes_ready(); u32 messages = gpu::validation_messages; gpu::device_stop(); if (messages) log("Vulkan's validation layer has %u messages", messages);
    if (!kept && gpu::store_works()) return bad("The shaders are made, but another program (a virus scanner?) held one of their files, so they are looked at again at the next start.");      // nothing is wrong with the folder
    if (!kept) return unwritable(); if (ok) { log("Ready: the shaders are built for this PC"); return 0; } if (!trouble.empty()) return bad(trouble.c_str()); log("Stopped. The next time goes on from here"); return 2;
}
}
