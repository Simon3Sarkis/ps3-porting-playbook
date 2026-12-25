// What stands in the game's window before the game: at a normal start the sign on black, with work to do its name, bar and time.   stage_test EMPTY_FOLDER      (pictures of all of them are written there, to be looked at)
#include "../src/stage.h"
#include "../src/raster.h"
#include <chrono>
#include <cstdio>
#include <filesystem>
using namespace tmx; using namespace tmx::ui;
static int checks, failed; static void check(bool ok, const char* what, int line, double v = 0) { checks++; if (!ok) { failed++; printf("FAILED line %d: %s   (%g)\n", line, what, v); } }
#define CHECK(x) check(bool(x), #x, __LINE__)
static double now() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
static int red(const Picture& p, int x0, int x1, int y0, int y1) { int n = 0; for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) { u32 c = p.row(y)[x]; n += (int)(c >> 16 & 255) > 110 && (int)(c >> 8 & 255) < 70 && (int)(c & 255) < 70; } return n; }
int main(int n, char** a) {
    if (n < 2) return 2; std::filesystem::path t = a[1]; std::filesystem::create_directories(t); auto save = [&](const char* name, const Picture& p) { save_png((t / name).wstring(), p); };
    { StagePainter s; double b = now(); const Picture& p = s.paint({}, 3840, 2160); double ms = now() - b; check(ms < 400, "the first picture of a normal start is quick", __LINE__, ms); int lit = 0, outside = 0; for (int y = 0; y < p.height; y++) for (int x = 0; x < p.width; x++) if (p.row(y)[x] & 0xFFFFFF) { lit++; outside += std::abs(x - 1920) > 280 || std::abs(y - 1080) > 280; } CHECK(lit > 20000 && !outside && p.row(0)[0] == 0xFF000000); save("start.png", p); }
    Scene w; w.title = "Preparing the game for this version of the port"; w.step = "Compiling the game's program"; w.detail = "game_017.cpp"; w.hint = "It can be stopped: it goes on from there next time"; w.left = 95;
    { StagePainter s; int before = -1; for (double d : { 0.0, 0.25, 0.5, 1.0 }) { w.done = d; const Picture& p = s.paint(w, 1920, 1080); int r = red(p, 0, 1920, 600, 860); check(r > before + (d ? 1000 : 0), "the bar grows", __LINE__, r); before = r; if (d == 0.5) save("work.png", p); }
      double b = now(); for (int i = 0; i < 10; i++) s.paint(w, 1920, 1080); double ms = (now() - b) / 10; check(ms < 60, "a picture while the compilers work is cheap", __LINE__, ms); Scene e = w; e.error = "The compiler stopped with an error in game_017.cpp. The drive is full, or a virus scanner holds the file. What happened is in F:\\Games\\Twisted Metal\\data\\logs\\setup.txt"; e.hint = "Enter: try again     Esc: close"; save("error.png", s.paint(e, 1920, 1080)); }
    for (auto [x, y] : { std::pair{ 64, 64 }, { 320, 180 }, { 640, 480 }, { 1280, 720 }, { 3440, 1440 }, { 3840, 2160 }, { 1080, 1920 } }) { StagePainter s; w.done = 0.42; const Picture& p = s.paint(w, x, y); CHECK(p.width == x && p.height == y && (p.row(0)[0] >> 24) == 255); save((std::to_string(x) + "x" + std::to_string(y) + ".png").c_str(), p); s.paint({}, y, x); }
    CHECK(time_left(3) == "a few seconds left" && time_left(41) == "about 50 seconds left" && time_left(70) == "about a minute left" && time_left(185) == "about 3 minutes left" && time_left(-1).empty()); { LeftClock c; CHECK(c.look(0, 0) == -1); int l = 0; for (int i = 1; i <= 50; i++) l = c.look(i, i / 200.0); check(l == 150, "time left at an even speed", __LINE__, l); check(c.look(51, 0.1) == -1, "it begins again when the work does", __LINE__); }
    printf("%d checks, %d failed\n", checks, failed); return failed != 0;
}
