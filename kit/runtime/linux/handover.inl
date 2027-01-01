// From one program of the game to another on Linux, included by handover.cpp: the process starts itself anew (execve) with the same number, so whoever waits for the game (Steam) sees no end, and as on the console nothing of the old program is left.
// The surroundings are those the player's start gave, because the settings have been written into ours since, and a setting that the player has changed meanwhile would lose against them; only what belongs to the change is added
#include <fstream>
#include <iterator>
#include <linux/close_range.h>
#include <sys/syscall.h>
#include <unistd.h>
void place_as_at_first();                                              // linux/threads.cpp
namespace tmx::rt {
static const u32 MARK = 0x4F584D54; static std::string all_of(const char* f) { std::ifstream i(f, std::ios::binary); return { std::istreambuf_iterator<char>(i), {} }; }
static std::vector<std::string> words(const std::string& s) { std::vector<std::string> v; for (size_t a = 0; a < s.size(); a += strlen(&s[a]) + 1) v.push_back(&s[a]); return v; }      // "one\0two\0"
static const std::string first_args = all_of("/proc/self/cmdline"), first_around = all_of("/proc/self/environ");      // both as this process was started
static std::vector<std::pair<std::string, std::string>> added; static bool going_on;
int supervise(const std::string&) { if (!getenv("TMX_STARTED")) setenv("TMX_STARTED", std::to_string(micros()).c_str(), 1); return -1; }      // this process plays itself, one program after the other
std::vector<u8> handed_over() {
    std::vector<u8> b; const char* f = getenv("TMX_HANDOVER"); if (!f || !*f) return b; if (FILE* i = fopen(f, "rb")) { u32 h[3]{}; if (fread(h, 4, 3, i) == 3 && h[0] == MARK && h[2] < 1u << 20) { b.resize(h[2]); if (fread(b.data(), 1, h[2], i) != h[2]) b.clear(); } fclose(i); } remove(f); return b;
}
void again(bool from_the_start) {                                     // comes back only if it does not work. from_the_start: the game's first program, as the player started it
    std::vector<std::string> a = words(first_args), e = words(first_around); auto drop = [&](const std::string& n) { std::erase_if(e, [&](auto& x) { return x.starts_with(n + "="); }); }; if (from_the_start) { for (auto n : { "TMX_HANDOVER", "TMX_ROUND", "TMX_STARTED", "TMX_PROGRAM", "TMX_EXTRAS_NOW" }) drop(n); if (const char* l = getenv("TMX_LOG"); l && *l) { std::string was = l; if (was.ends_with(".txt")) was.resize(was.size() - 4); rename(l, (was + ".before.txt").c_str()); } }
    else for (auto& [n, v] : added) drop(n), e.push_back(n + "=" + v); static char exe[4096]; const ssize_t n = readlink("/proc/self/exe", exe, sizeof exe - 1); if (n <= 0 || a.empty()) return; exe[n] = 0; auto list = [](std::vector<std::string>& v) { std::vector<char*> p; for (auto& s : v) p.push_back(s.data()); p.push_back(nullptr); return p; };
    fflush(nullptr); if (syscall(SYS_close_range, 3u, ~0u, CLOSE_RANGE_CLOEXEC)) for (int i = 3; i < 1024; i++) close(i); place_as_at_first(); execve(exe, list(a).data(), list(e).data()); perror("the game cannot go on with its next program");
}
void next_program(int code) { if (code == HANDED_OVER && going_on) again(false); }      // finish(), when all is quiet
void hand_over(const std::string& path, const void* data, u32 size) {
    const auto& all = game_file().programs; u32 n = 0; while (n < all.size() && all[n].start != path) n++; if (n == all.size()) stop("the game wants to start %s, which is none of its programs in game.txt", path.c_str());
    const char *old = getenv("TMX_ROUND"), *tmp = getenv("XDG_RUNTIME_DIR"); const std::string file = std::string(tmp && *tmp ? tmp : "/tmp") + "/tmx-handover-" + std::to_string(getpid()) + ".bin"; FILE* f = fopen(file.c_str(), "wb"); const u32 h[3] = { MARK, n, size }; bool ok = f && fwrite(h, 4, 3, f) == 3 && fwrite(data, 1, size, f) == size; if (f) ok &= !fclose(f); if (!ok) stop("the next program of the game cannot be started: %s cannot be written", file.c_str());
    if (gpu::window_asked()) finish(0, "the window was closed while the game changed to another program"); const char* since = getenv("TMX_STARTED");
    added = { { "TMX_HANDOVER", file }, { "TMX_ROUND", std::to_string((old && *old ? atoi(old) : 1) + 1) }, { "TMX_STARTED", since ? since : "" }, { "TMX_PROGRAM", all[n].name } }; if (const char* x = getenv("TMX_EXTRAS_NOW")) added.push_back({ "TMX_EXTRAS_NOW", x }); going_on = true;      // tricks.cpp: all programs of one start have the same answer
    log("the game goes on with its program %s, %u bytes are handed over", all[n].name.c_str(), size); finish(HANDED_OVER, "the game goes on with another program");
}
}
