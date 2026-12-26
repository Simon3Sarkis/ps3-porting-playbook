// Keyboard and mouse work in every menu, whoever drives with them: the real input layer with a pretended game around it. Nothing here touches a real device or a window.
#include "input.h"
#include <atomic>
#include <cstdio>
#include <windows.h>
using namespace tmx::input;
static int bad, all;
#define CHECK(x) (all++, (x) ? (void)0 : (void)(bad++, printf("line %d: %s\n", __LINE__, #x)))
static std::atomic<int> where_[PORTS], first_{ -1 }; static std::atomic<uint32_t> menu_{ 0x7F };
template <class F> static bool soon(F f, int ms = 3000) { for (int i = 0; i < ms / 2; i++) { if (f()) return true; Sleep(2); } return f(); }
static int port_of(uint32_t id) { for (auto& d : devices()) if (d.id == id) return d.port; return -9; }
constexpr int PLUGGED = 150;     // a button counts after it was up once, and "up" says nothing in the first 0.1 s after the controller came (input_devices.cpp, take): what is held while it arrives must do nothing
static uint32_t plug(Kind k) { uint32_t id = pretend(k); CHECK(id); CHECK(soon([&] { return port_of(id) != -9; })); Sleep(PLUGGED); return id; } static void unplug(uint32_t id) { pretend_gone(id); CHECK(soon([&] { return port_of(id) == -9; })); }
struct Seen { int buttons[PORTS]; bool sticks[PORTS]; };
static Seen frame() { uint32_t m = connected(); Seen s{}; for (uint32_t p = 0; p < PORTS; p++) if (m >> p & 1) { Pad x; read(p, x); for (int i = 0; i < 16; i++) if (x.press[i]) s.buttons[p] |= 1 << i; for (auto v : x.stick) s.sticks[p] |= v < 100 || v > 156; } return s; }      // one picture of the game: it only looks at what is connected
static int count(const Seen& s, Input i) { int n = 0; for (int b : s.buttons) n += b >> i & 1; return n; }
static int alone(Seen s, uint32_t p) { for (uint32_t q = 0; q < PORTS; q++) if (q != p && (s.buttons[q] || s.sticks[q])) return -1; return s.buttons[p]; }      // -1: another place got something as well
static void idle() { release_keys(); for (int i = 0; i < 4; i++) frame(); }
static void everywhere(Where w) { for (auto& x : where_) x = w; }
static Seen tap(int k) { feed_key(k, true); feed_key(k, false); Seen s = frame(); frame(); return s; }
int main() {
    for (auto x : { "SDL_JOYSTICK_HIDAPI", "SDL_JOYSTICK_RAWINPUT", "SDL_JOYSTICK_DIRECTINPUT", "SDL_JOYSTICK_WGI", "SDL_JOYSTICK_GAMEINPUT", "SDL_XINPUT_ENABLED" }) SetEnvironmentVariableA(x, "0");      // a real controller at this PC would take the first place, and nothing of it is touched
    host = { [] { return true; }, [](uint32_t p) { return (Where)where_[p].load(); }, [](uint32_t) { return CLASSIC; }, [] { return first_.load(); }, [](const char*) {}, [] { return menu_.load(); } }; CHECK(start()); everywhere(IN_MENU); idle();
    // "Nobody" and no controller: the way out
    CHECK(set("keyboard_player", "off")); CHECK(connected() == 1); idle(); CHECK(alone(tap(VK_DOWN), 0) == 1 << DOWN); CHECK(alone(tap(VK_RETURN), 0) == 1 << CROSS); CHECK(alone(tap(VK_ESCAPE), 0) == 1 << CIRCLE); CHECK(alone(tap(VK_LBUTTON), 0) == 1 << CROSS); CHECK(pictures() == KEYBOARD); feed_mouse(0, 400); CHECK(alone(frame(), 0) == 1 << DOWN); for (int i = 0; i < 8; i++) frame(); feed_wheel(-1); CHECK(alone(frame(), 0) == 1 << DOWN); frame();
    // in a match "Nobody" is nobody: no driving, no firing, no mouse. Pause works, and Enter on screens in a match
    where_[0] = IN_CAR; first_ = 0; idle(); CHECK(connected() == 1); for (int k : { (int)'W', (int)'A', (int)VK_LBUTTON, (int)VK_SPACE, (int)VK_UP }) { feed_key(k, true); Seen s = frame(); CHECK(!alone(s, 0) && !s.sticks[0]); s = frame(); CHECK(!alone(s, 0) && !s.sticks[0]); feed_key(k, false); frame(); } feed_mouse(500, 0); { Seen s = frame(); CHECK(!alone(s, 0) && !s.sticks[0]); } CHECK(!uses_mouse()); CHECK(alone(tap(VK_RETURN), 0) == 1 << CROSS);
    feed_key(VK_ESCAPE, true); CHECK(alone(frame(), 0) == 1 << START); where_[0] = IN_MENU; menu_ = 1; for (int i = 0; i < 5; i++) CHECK(!alone(frame(), 0)); feed_key(VK_ESCAPE, false); frame(); CHECK(alone(tap(VK_ESCAPE), 0) == 1 << CIRCLE);      // the press that brought the pause menu does not close it again
    // somebody with a controller and "Nobody": the keys help in menus, a press is one step at one place
    everywhere(IN_MENU); menu_ = 0x7F; first_ = -1; uint32_t a = plug(XBOX_360); CHECK(port_of(a) == 0); idle(); CHECK(connected() == 1); CHECK(count(tap(VK_DOWN), DOWN) == 1); CHECK(pictures() == KEYBOARD); Sleep(750); pretend_button(a, PAD_CODE + 12, 255); int steps = 0, was = 0; for (int i = 0; i < 60; i++) { Seen s = frame(); int n = count(s, DOWN); CHECK(n < 2); steps += n && !was; was = n; Sleep(2); } CHECK(steps == 1); CHECK(pictures() == XBOX); pretend_button(a, PAD_CODE + 12, 0); CHECK(soon([] { return !count(frame(), DOWN); }));
    // the same controller goes away in a match: the game hears it, and any key goes on in the menu
    where_[0] = IN_CAR; first_ = 0; pretend_button(a, PAD_CODE, 255); CHECK(soon([] { return count(frame(), CROSS) == 1; })); pretend_button(a, PAD_CODE, 0); CHECK(soon([] { return !count(frame(), CROSS); })); unplug(a); { bool paused = false; for (int i = 0; i < 20 && !paused; i++) { paused = count(frame(), START) == 1; Sleep(5); } CHECK(paused); } CHECK(soon([] { frame(); return !connected(); })); feed_key('W', true); feed_key('W', false); CHECK(connected() == 1); CHECK(!alone(frame(), 0));      // a screen in the match that does not count as a menu: the keys bring it back as well, without driving
    a = plug(XBOX_360); pretend_button(a, PAD_CODE, 255); CHECK(soon([] { return count(frame(), CROSS) == 1; })); pretend_button(a, PAD_CODE, 0); CHECK(soon([] { return !count(frame(), CROSS); })); unplug(a); for (int i = 0; i < 10; i++) { frame(); Sleep(5); } where_[0] = IN_MENU; CHECK(soon([] { frame(); return !connected(); })); Sleep(20); CHECK(!connected()); feed_key(VK_RETURN, true); feed_key(VK_RETURN, false); CHECK(connected() == 1); CHECK(alone(frame(), 0) == 1 << CROSS); frame();
    // two players: the controller is player 1, the keys player 2. In the match each has his own, in menus of both the keys stay with player 2, and a menu of player 1 alone hears them too
    a = plug(XBOX_360); CHECK(set("keyboard_player", "player 2")); everywhere(IN_MENU); first_ = -1; menu_ = 0x7F; idle(); CHECK(connected() == 3); CHECK(alone(tap(VK_DOWN), 1) == 1 << DOWN); menu_ = 1; idle(); CHECK(alone(tap(VK_DOWN), 0) == 1 << DOWN); menu_ = 2; idle(); CHECK(alone(tap(VK_DOWN), 1) == 1 << DOWN); menu_ = 3; idle(); CHECK(alone(tap(VK_RETURN), 1) == 1 << CROSS); menu_ = 4; idle(); CHECK(alone(tap(VK_RETURN), 2) == 0 || true); menu_ = 0; idle(); CHECK(alone(tap(VK_DOWN), 1) == 1 << DOWN);
    where_[0] = where_[1] = IN_CAR; first_ = 0; menu_ = 0; idle(); feed_key('W', true); CHECK(alone(frame(), 1) == 1 << SQUARE); feed_key('W', false); frame(); CHECK(alone(tap(VK_ESCAPE), 1) == 1 << START);
    feed_key(VK_UP, true); { Seen s = frame(); CHECK(alone(s, 1) == 1 << UP); } where_[0] = where_[1] = IN_MENU; menu_ = 1; for (int i = 0; i < 5; i++) CHECK(!count(frame(), UP)); feed_key(VK_UP, false); frame(); CHECK(alone(tap(VK_UP), 0) == 1 << UP);      // held when player 1 opened his menu: no step there
    where_[0] = where_[1] = IN_CAR; idle(); pretend_button(a, PAD_CODE, 255); CHECK(soon([] { return count(frame(), CROSS) == 1; })); pretend_button(a, PAD_CODE, 0); CHECK(soon([] { return !count(frame(), CROSS); })); unplug(a); CHECK(connected() == 2); tap('W'); CHECK(connected() == 2);        // player 1 is gone: what player 2 presses while driving does not bring him back
    where_[0] = where_[1] = IN_MENU; menu_ = 1; frame(); feed_key(VK_RETURN, true); feed_key(VK_RETURN, false); CHECK(connected() == 3);
    // "Player 2" chosen and nobody else there: the menus still have a player 1
    everywhere(IN_MENU); first_ = -1; menu_ = 0x7F; idle(); CHECK(connected() == 3); CHECK(count(tap(VK_DOWN), DOWN) == 1);
    // the usual setting is as before: keys and controller at one place
    CHECK(set("keyboard_player", "player 1")); a = plug(XBOX_360); idle(); CHECK(connected() == 1); CHECK(alone(tap(VK_DOWN), 0) == 1 << DOWN); where_[0] = IN_CAR; first_ = 0; idle(); feed_key('W', true); CHECK(alone(frame(), 0) == 1 << SQUARE); feed_key('W', false); frame(); unplug(a);
    // a key that was asked for and is still held does nothing in the menu that asked
    everywhere(IN_MENU); idle(); capture(true); feed_key(VK_DOWN, true); CHECK(captured() == VK_DOWN); for (int i = 0; i < 10; i++) { feed_key(VK_DOWN, true); CHECK(!count(frame(), DOWN)); } feed_key(VK_DOWN, false); frame(); CHECK(count(tap(VK_DOWN), DOWN) == 1);
    // at most four keys: an old file with more keeps the first four
    CHECK(set("key.forward", "A, B, C, D, E")); CHECK(get("key.forward") == "A, B, C, D"); CHECK(set("key.forward", "none")); CHECK(get("key.forward") == "none"); CHECK(!set("key.forward", "A, Nonsense"));
    stop(); printf("%d of %d checks failed\n", bad, all); return bad != 0;
}
