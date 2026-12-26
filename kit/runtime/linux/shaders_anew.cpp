// "Prepare shaders again" on the Steam Deck: the menu leaves the wish in the player's folder and starts the game once more (deck.cpp); here, before anything else, all shaders are made anew, with a window that says how far it is. Then the program begins
// from the start, in the same process, so that Steam sees no end. On Windows the launcher does this.
#include "host.h"
#include "../src/game_file.h"
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fcntl.h>
#include <fstream>
#include <linux/joystick.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <vector>
namespace fs = std::filesystem; using std::string;
extern char** environ;
static std::vector<string> words, first;                               // as the program was started
static std::vector<char*> list(std::vector<string>& v) { std::vector<char*> p; for (auto& s : v) p.push_back(s.data()); p.push_back(nullptr); return p; }
static string given(const char* name, const char* otherwise) { const char* e = getenv(name); return e && *e ? e : otherwise; }
static fs::path user() { return given("TMX_USER", "user"); }
[[noreturn]] static void start(std::vector<string> args, std::vector<string> env) { auto a = list(args), e = list(env); signal(SIGPIPE, SIG_DFL); execve("/proc/self/exe", a.data(), e.data()); fprintf(stderr, "the program does not start again: %s\n", strerror(errno)); _exit(6); }
static const char* in_language(const char* en, const char* fr, const char* es) {
    string l = given("TMX_LANGUAGE", ""); if (l.empty()) { std::ifstream f(user() / "settings.ini"); bool game = false; for (string s; std::getline(f, s);) { if (!s.empty() && s[0] == '[') game = s.starts_with("[game]"); else if (game && s.starts_with("language")) if (size_t k = s.find('='); k != s.npos) { l = s.substr(k + 1, s.find(';', k) - k - 1); std::erase(l, ' '); std::erase(l, '\r'); } } }
    if (l.empty() || l == "auto") { l = given("LC_ALL", given("LC_MESSAGES", given("LANG", "").c_str()).c_str()); l = l.starts_with("fr") ? "french" : l.starts_with("es") ? "spanish" : ""; } return l == "french" ? fr : l == "spanish" ? es : en;
}
static pid_t run(std::vector<string> args, std::vector<string>* env, int* to) {      // a program beside this one, which ends with it. to: what is written there it reads
    int p[2] = { -1, -1 }; if (to && pipe2(p, O_CLOEXEC)) return -1; auto a = list(args); pid_t c = fork(); if (!c) { prctl(PR_SET_PDEATHSIG, SIGTERM); if (to) dup2(p[0], 0); if (env) { auto e = list(*env); int n = open("/dev/null", O_WRONLY); dup2(n, 1); dup2(n, 2); execve("/proc/self/exe", a.data(), e.data()); } else execvp(a[0], a.data()); _exit(127); }
    if (to) { close(p[0]); *to = p[1]; } return c;
}
static void anew() {
    std::error_code e; if (!fs::remove(user() / "shaders_again", e)) return; const fs::path store = given("TMX_SHADER_STORE", "build/run/shaders"), seen = user() / "shaders_made.txt"; int gone = 0; for (auto& f : fs::directory_iterator(store, e)) if (std::error_code x; f.is_regular_file(x) && !f.is_symlink(x)) gone += fs::remove(f.path(), x);      // only the files in it, no folder and nothing behind a link
    fprintf(stderr, "shaders: %d old files are gone, all are made anew\n", gone); auto env = first; std::erase_if(env, [](auto& s) { return s.starts_with("TMX_LOG=") || s.starts_with("TMX_SECONDS="); }); env.push_back("TMX_LOG=" + (user() / "shaders_log.txt").string()); env.push_back("TMX_NO_DIALOG=1"); fs::remove(seen, e);
    const pid_t work = run({ words.empty() ? "tmx" : words[0], "--build_shaders=true", "--shader_build_progress_file=" + seen.string() }, &env, nullptr); if (work < 0) return; signal(SIGPIPE, SIG_IGN); int to = -1; pid_t shown = -1;
    if (!getenv("TMX_HIDDEN_WINDOW") && !getenv("TMX_NO_DIALOG") && (getenv("DISPLAY") || getenv("WAYLAND_DISPLAY"))) shown = run({ "zenity", "--progress", "--title=" + tmx::game_file().title, string("--text=") + in_language("Reading the game's shaders", "Lecture des shaders du jeu", "Leyendo los shaders del juego"), string("--cancel-label=") + in_language("Play now", "Jouer maintenant", "Jugar ya"), "--width=720", "--auto-close" }, nullptr, &to);
    int pads[4]; for (int i = 0; i < 4; i++) pads[i] = open(("/dev/input/js" + std::to_string(i)).c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC); int code = 0; bool stopped = false; unsigned last = ~0u;
    for (;; usleep(100000)) {
        if (waitpid(work, &code, WNOHANG) == work) break; if (int how = 0; shown > 0 && waitpid(shown, &how, WNOHANG) == shown) { shown = -1; stopped = WIFEXITED(how) && WEXITSTATUS(how) == 1; }      // 1: its button or its window was closed. Everything else: there is no zenity, or it does not work here; then it goes on without a window
        for (int f : pads) for (js_event x; f >= 0 && read(f, &x, sizeof x) == sizeof x;) if (x.type == JS_EVENT_BUTTON && x.number == 1 && x.value) stopped = true;      // B, as the kernel counts the buttons of the Deck and of an Xbox controller
        if (stopped) { kill(work, SIGTERM); waitpid(work, &code, 0); break; }      // what is made stays, the rest is made while playing
        unsigned done = 0, all = 0; int left = -1; if (std::ifstream f(seen); f >> done >> all) f >> left; if (to >= 0 && all && done != last) { last = done; char b[400]; int n = snprintf(b, sizeof b, "%u\n# %s: %u / %u%s\n", std::min(done * 100 / all, 99u), in_language("Preparing the shaders", "Préparation des shaders", "Preparando los shaders"), done, all, ""); if (left > 0 && n > 0) n += snprintf(b + n - 1, sizeof b - (size_t)n, in_language("   about %d s   (B: play now)\n", "   environ %d s   (B : jouer maintenant)\n", "   unos %d s   (B: jugar ya)\n"), left) - 1; if (write(to, b, (size_t)n) < 0) to = -1; }
    }
    if (to >= 0) { (void)!write(to, "100\n", 4); close(to); } if (shown > 0) { kill(shown, SIGTERM); waitpid(shown, nullptr, 0); } fs::remove(seen, e); fprintf(stderr, "shaders: %s\n", stopped ? "stopped by the player" : WIFEXITED(code) && !WEXITSTATUS(code) ? "all are made" : "the step ended early, the rest is made while playing"); start(words, first);      // begins anew: nothing of this step stays in the program
}
namespace tmx::host { void shaders_anew(int n, char** v) { words.assign(v, v + n); for (char** e = environ; *e; e++) first.push_back(*e); for (auto& w : words) if (w.starts_with("--build_shaders") || w.starts_with("--check_shaders")) return; if (getenv("TMX_BUILD_SHADERS") || getenv("TMX_CHECK_SHADERS")) return; anew(); } }      // the step itself never begins a step
