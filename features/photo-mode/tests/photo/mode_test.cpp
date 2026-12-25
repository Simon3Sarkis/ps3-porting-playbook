// The photo mode without a game and without a card (runtime/src/photo.cpp): a pretended game stands still, hands come from the test, the panel is caught. What controller, keyboard and mouse do, what is changed for others and put back, when it opens and when not.
#include "photo.h"
#include "input.h"
#include "menu_book.h"
#include "menu_texts.h"
#include "pads.h"
#include "pause_self.h"
#include "upscale.h"
#include "window.h"
#include "../../launcher/overlay/panel.h"
#include <cstdio>
#include <set>
using namespace tmx; using namespace tmx::rt; namespace ov = tmx::ui::overlay; using photo::Eye;
static int checks, failed; static void check(bool ok, const char* what, int line) { checks++; if (!ok && failed++ < 30) printf("FAILED line %d: %s\n", line, what); }
#define CHECK(x) check(bool(x), #x, __LINE__)
// ---- the surroundings
static double clock_ = 100; static input::Hands now_; static input::Pictures set_ = input::PLAYSTATION; static bool taken, still_, shown; static ov::Panel seen; static int over = ov::PANEL_NOTHING, over_part, clicks, opened_card, hidden_game, backs, takes; static float over_share; static std::string reason; static photo::Wish wish; static std::vector<photo::Order> orders; static photo::News news; static int cancelled; static bool smoke = true; static float middle = 40;
namespace tmx::rt {
double seconds() { return clock_; } void log(const char*, ...) {} std::atomic<bool> sound_paused; void sound_click() { clicks++; } void (*pads_photo)(); void pads_hands(input::Hands& h) { h = now_; now_.dx = now_.dy = now_.wheel = 0; memset(now_.taps, 0, sizeof now_.taps); } void pads_take(bool on) { taken = on; }
static int notices; void notice(const std::string&, u32) { notices++; }
namespace gpu { HWND window() { return nullptr; } namespace upscale { std::atomic<bool> effects{ true }; } }
namespace photo {
void card_open(bool on) { opened_card = on; } void card_smoke(bool on) { smoke = on; } bool card_hdr() { return false; } std::wstring folder() { return L"Z:\\nowhere"; } void card_size(u32& w, u32& h) { w = 1920; h = 1080; } void card_order(const Order& o) { orders.push_back(o); } News card_news() { return news; } void card_cancel() { cancelled++; } void card_wish(const Wish& w) { wish = w; } float card_distance() { return middle; }
extern const Game game{ "Test Game", [] { return reason; }, [] { return still_; }, [](bool on) { still_ = on; hidden_game++; }, [] { takes++; }, [] { backs++; }, 70, 7 };
} }
namespace tmx::input { std::vector<int> keys_of(Target t, bool pad) { return t == T_PHOTO && !pad ? std::vector<int>{ VK_F3 } : std::vector<int>{}; } Pictures pictures() { return set_; } std::string key_name(int c) { return std::string(1, (char)c); } const char* label(Pictures, Input i) { static const char* const n[] = { "Select", "L3", "R3", "Start", "Up", "Right", "Down", "Left", "L2", "R2", "L1", "R1", "Triangle", "Circle", "Cross", "Square" }; return i < 16 ? n[i] : ""; } }
namespace tmx::ui::overlay { void panel(const Panel* p) { shown = p; if (p) seen = *p; } int panel_at(int, int, int& part, float* share) { part = over_part; if (share) *share = over_share; return over; } }
// ---- the test's own hands
static Eye own{ 0, 0, 10, 0, 0, 0, 0.9 }; static Eye eye; static photo::Step step_{ own, { { -500, -500, -50 }, { 500, 500, 500 } }, [](camera::P a, camera::P b, camera::Hit& h) { if (a.z < 0 || b.z >= 0) return false; const float t = a.z / (a.z - b.z); h = { t, a + (b - a) * t, { 0, 0, 1 } }; return true; } };
static void pictures(int n = 1, double dt = 1 / 30.) { for (int i = 0; i < n && photo::open(); i++) { clock_ += dt; eye = photo::step(step_); } }
static void tap(input::Input b) { now_.pad.press[b] = 255; pictures(2); now_.pad.press[b] = 0; pictures(2); } static void key(int k) { now_.key[k] = now_.taps[k] = true; pictures(2); now_.key[k] = false; pictures(2); }
static bool open_it() { photo::ask(true); for (int i = 0; i < 400 && !photo::open(); i++) Sleep(5); pictures(2); return photo::open(); } static std::string line(const char* label) { for (auto& l : seen.lines) if (l.label == label) return l.value; return "?"; } static void to(const char* label) { for (int i = 0; i < 30 && (seen.focus >= (int)seen.lines.size() || seen.lines[(size_t)seen.focus].label != label); i++) tap(input::DOWN); CHECK(seen.lines[(size_t)seen.focus].label == label); }
static void page(int p) { for (int i = 0; i < 6 && seen.tab != p; i++) tap(input::R1); CHECK(seen.tab == p); }
int main() {
    using namespace input; Colour mine; mine.contrast = .25f; { std::lock_guard l(colour::store.lock); colour::store.own = mine; } menus::speak_as("english");
    // when it opens and when not
    menus::Outside o; int other = 0; o.more = [&](const std::string& id, bool) { other++; menus::More m; m.title = id; return m; }; o.more_ok = [&](const std::string&) { other++; return std::string("x"); }; photo::into(o); CHECK(pads_photo); CHECK(o.more("report", true).title == "report" && o.more_ok("saves") == "x" && other == 2);
    reason = "Not in split screen."; { auto m = o.more("photo", true); CHECK(m.lines.size() == 1 && m.lines[0].fixed && m.lines[0].hint == "Not in split screen."); } CHECK(!open_it() && notices == 1); reason.clear(); gpu::upscale::effects = false; CHECK(!photo::why_not().empty()); gpu::upscale::effects = true; { auto m = o.more("photo", true); CHECK(!m.lines[0].fixed); }
    // from the match: it stands still first, and goes on when we leave. A button that is still held from before does nothing
    now_.pad.press[CROSS] = 255; still_ = false; CHECK(open_it()); CHECK(hidden_game == 1 && still_ && taken && opened_card && sound_paused && takes == 1); pictures(5); CHECK(eye == own); now_.pad.press[CROSS] = 0; pictures(3); CHECK(orders.empty() && photo::open() && !wish.own); CHECK(shown && seen.title == "PHOTO MODE" && seen.tabs.size() == 4 && !seen.keys); CHECK(seen.buttons.size() > 8);
    tap(CIRCLE); CHECK(!photo::open() && !taken && !opened_card && !shown && !sound_paused && backs == 1 && hidden_game == 2 && !still_);
    // from the pause menu: afterwards the pause is still there
    still_ = true; CHECK(open_it()); CHECK(hidden_game == 2); tap(CIRCLE); CHECK(!photo::open() && still_ && hidden_game == 2);
    // the camera with the controller: every way, on every page, nothing moves by itself
    CHECK(open_it()); const Eye start = eye; auto stick = [&](int i, float v) { now_.stick[i] = v; const Eye was = eye; pictures(10); now_.stick[i] = 0; pictures(1); return was; };
    for (int p = 0; p < 4; p++) { page(p); Eye w = stick(1, -1); CHECK(eye.x > w.x + 5 && fabs(eye.y - w.y) < .01); w = stick(0, 1); CHECK(eye.y < w.y - 5); w = stick(2, 1); CHECK(eye.yaw < w.yaw - .3); w = stick(2, -1); CHECK(fabs(eye.yaw - start.yaw) < .01); w = stick(3, -1); CHECK(eye.pitch > w.pitch + .2); stick(3, 1); now_.pad.press[R2] = 255; w = eye; pictures(10); now_.pad.press[R2] = 0; CHECK(eye.z > w.z + 5); now_.pad.press[L2] = 255; pictures(10); now_.pad.press[L2] = 0; tap(R3); CHECK(eye == start); w = eye; pictures(30); CHECK(eye == w); }
    now_.stick[1] = -1; Eye w = eye; pictures(10); const double normal = eye.x - w.x; now_.pad.press[L3] = 255; w = eye; pictures(10); CHECK(eye.x - w.x > normal * 3); now_.pad.press[L3] = 0; now_.stick[1] = -.3f; w = eye; pictures(10); CHECK(eye.x - w.x < normal * .15); now_.stick[1] = 0; tap(R3);
    now_.pad.press[L2] = 255; pictures(60); now_.pad.press[L2] = 0; CHECK(eye.z > 1 && eye.z < 1.5); page(0); to("THROUGH WALLS"); tap(RIGHT); CHECK(line("THROUGH WALLS") == "ON"); now_.pad.press[L2] = 255; pictures(60); now_.pad.press[L2] = 0; CHECK(eye.z < -40); tap(LEFT); tap(R3);
    // the values
    to("FIELD OF VIEW"); const double fov = eye.fov; tap(RIGHT); CHECK(eye.fov > fov); now_.pad.press[LEFT] = 255; pictures(60); now_.pad.press[LEFT] = 0; pictures(1); CHECK(eye.fov < fov * .7); to("ROLL"); tap(RIGHT); tap(RIGHT); CHECK(line("ROLL") == "2" && fabs(eye.roll - 2 * photo::kPi / 180) < 1e-6); to("BACK TO THE START"); tap(CROSS); CHECK(eye == start);
    CHECK(!wish.own && !wish.sharp); to("DEPTH OF FIELD"); tap(RIGHT); CHECK(wish.sharp && !wish.own); tap(RIGHT); CHECK(wish.own && !wish.sharp && wish.point); to("FOCUS"); CHECK(seen.marks.at[0] == .5f); tap(CROSS); CHECK(!wish.point && fabsf(wish.focus - 40) < .01f); middle = -1; tap(CROSS); CHECK(wish.focus == 3000); middle = 40; to("STRENGTH"); tap(RIGHT); CHECK(fabsf(wish.strength - .55f) < 1e-5);
    CHECK(colour::store.taken && colour::store.other == mine); page(1); to("EXPOSURE"); tap(RIGHT); CHECK(fabsf(colour::store.other.exposure - .1f) < 1e-6 && colour::store.own == mine); for (auto& l : { "CONTRAST", "HIGHLIGHTS", "SHADOWS", "SATURATION", "TEMPERATURE", "GAMMA", "BLACK LEVEL" }) { to(l); const Colour a = colour::store.other; tap(LEFT); CHECK(!(colour::store.other == a)); } to("LOOK"); std::set<std::string> looks; for (int i = 0; i < 7; i++) { looks.insert(line("LOOK")); tap(RIGHT); } CHECK(looks.size() == 7 && line("LOOK") == "ORIGINAL"); tap(RIGHT); CHECK(colour::store.photo[1] > .5f); to("GRAIN"); tap(RIGHT); CHECK(colour::store.photo[5] > 0); to("ALL COLOURS BACK"); tap(CROSS); CHECK(colour::store.other == mine); for (float x : colour::store.photo) CHECK(x == 0);
    page(2); to("MY VEHICLE"); tap(RIGHT); CHECK(photo::hides().mine && !photo::hides().others && line("MY VEHICLE") == "HIDDEN"); to("SMOKE AND FIRE"); tap(LEFT); CHECK(!smoke); tap(LEFT); CHECK(smoke);
    page(3); to("SHAPE"); tap(RIGHT); tap(RIGHT); tap(RIGHT); CHECK(fabsf(seen.marks.shape - 4 / 3.f) < 1e-5); CHECK(line("SIZE") == "1440 x 1080"); to("SIZE"); tap(RIGHT); CHECK(line("SIZE") == "2880 x 2160"); to("LINES IN THIRDS"); tap(RIGHT); CHECK(seen.marks.thirds);
    // a picture: ordered once, and nothing moves while it is taken; then the message
    tap(SQUARE); CHECK(orders.size() == 1 && orders[0].times == 2 && fabsf(orders[0].shape - 4 / 3.f) < 1e-5 && clicks == 1); news.work = photo::Work::TAKING; news.part = .5f; w = eye; now_.stick[1] = -1; pictures(20); now_.pad.press[SQUARE] = 255; pictures(3); now_.pad.press[SQUARE] = 0; now_.stick[1] = 0; CHECK(eye == w && orders.size() == 1); CHECK(seen.marks.note.find("50") != std::string::npos); CHECK(cancelled == 0 && seen.marks.note.find("stops it") != std::string::npos); now_.pad.press[CIRCLE] = 255; pictures(3); now_.pad.press[CIRCLE] = 0; CHECK(photo::open() && cancelled == 1); pictures(2);
    news = { photo::Work::FAILED, 0, "", 1, "The picture was stopped." }; pictures(2); CHECK(photo::open() && seen.marks.note == "The picture was stopped."); news.work = photo::Work::TAKING; pictures(2); tap(CIRCLE); CHECK(photo::open() && cancelled == 2);      // the next picture: again the first press only stops it
    news = { photo::Work::FAILED, 0, "", 2, "" }; pictures(2); CHECK(seen.marks.note == "The picture could not be saved."); news = { photo::Work::SAVED, 1, "C:\\x\\a.png", 3, "The HDR picture could not be saved." }; pictures(2); CHECK(seen.marks.note.find("a.png") != std::string::npos && seen.marks.note.find("HDR picture could not") != std::string::npos); news = { photo::Work::TAKING, .5f, "", 0 }; pictures(2);
     photo::ask(false); pictures(5); CHECK(photo::open()); news = {}; news.number = 0; pictures(1); CHECK(!photo::open()); still_ = true; CHECK(open_it());
    // whoever presses again leaves although the card has not answered; the key that opens it leaves at once
    news.work = photo::Work::TAKING; pictures(2); const int had = cancelled; tap(CIRCLE); CHECK(photo::open() && cancelled == had + 1); tap(CIRCLE); CHECK(!photo::open() && !taken && !opened_card); news = {}; still_ = true; CHECK(open_it()); news.work = photo::Work::TAKING; pictures(2); key(VK_F3); CHECK(!photo::open() && !opened_card && cancelled > had + 1); news = {}; still_ = true; CHECK(open_it()); page(3);
    news = { photo::Work::SAVED, 1, "C:\\Users\\Somebody\\Pictures\\Test Game\\Test Game 1.png", 1 }; pictures(2); CHECK(seen.marks.note.find("Test Game 1.png") != std::string::npos && seen.marks.note.find("Somebody") == std::string::npos); pictures(200); CHECK(seen.marks.note.empty());
    // hidden: only the marks; the d-pad zooms and leans then; circle brings the panel back first
    tap(TRIANGLE); CHECK(seen.hidden && shown); w = eye; tap(UP); CHECK(eye.fov < w.fov); tap(RIGHT); CHECK(eye.roll > w.roll); tap(CIRCLE); CHECK(photo::open() && !seen.hidden); tap(R3);
    // the keyboard: the same with keys, wherever they lie
    set_ = KEYBOARD; auto at = [](int scan) { return (int)MapVirtualKeyW((UINT)scan, MAPVK_VSC_TO_VK); }; pictures(2); CHECK(seen.keys); auto hold = [&](int k) { const Eye a = eye; now_.key[k] = true; pictures(10); now_.key[k] = false; pictures(1); return a; };
    w = hold(at(0x11)); CHECK(eye.x > w.x + 5); w = hold(at(0x1F)); CHECK(eye.x < w.x - 5); w = hold(at(0x1E)); CHECK(eye.y > w.y + 5); w = hold(at(0x20)); CHECK(eye.y < w.y - 5); w = hold(at(0x12)); CHECK(eye.z > w.z + 5); w = hold(at(0x10)); CHECK(eye.z < w.z - 5); key(at(0x13)); CHECK(eye == start); key(VK_NEXT); CHECK(seen.tab == 0); key(VK_PRIOR); CHECK(seen.tab == 3); key(VK_DOWN); key(VK_TAB); CHECK(seen.hidden); key(VK_TAB); CHECK(!seen.hidden); key(VK_SPACE); CHECK(orders.size() == 2);
    // the mouse: over the panel it chooses, beside it a held button turns the camera, the wheel zooms
    auto click = [&](int what, int part = 0, float share = 0) { over = what; over_part = part; over_share = share; now_.key[VK_LBUTTON] = now_.taps[VK_LBUTTON] = true; pictures(1); now_.key[VK_LBUTTON] = false; pictures(1); over = ov::PANEL_NOTHING; };
    w = eye; now_.dx = 200; pictures(1); CHECK(eye == w); now_.key[VK_RBUTTON] = true; now_.dx = 200; pictures(1); now_.key[VK_RBUTTON] = false; CHECK(eye.yaw < w.yaw - .2); now_.key[VK_LBUTTON] = true; over = ov::PANEL_NOTHING; w = eye; now_.dx = -200; pictures(1); now_.key[VK_LBUTTON] = false; pictures(1); CHECK(eye.yaw > w.yaw + .2); w = eye; now_.wheel = 2; pictures(1); CHECK(eye.fov < w.fov); w = eye; pictures(3); CHECK(eye == w);
    click(ov::PANEL_TAB + 0); CHECK(seen.tab == 0); click(1, 1); CHECK(seen.focus == 1 && line("ROLL") == "1"); click(1, -1); CHECK(line("ROLL") == "0"); click(0, 2, .5f); CHECK(fabs(eye.fov - 0.0) > 0 && atoi(line("FIELD OF VIEW").c_str()) >= 76 && atoi(line("FIELD OF VIEW").c_str()) <= 81); w = eye; click(ov::PANEL_ITSELF); CHECK(eye == w); click(7); CHECK(eye == start);
    // out again: nothing of it stays, and the next time begins anew (size, thirds and speed are remembered)
    page(1); to("LOOK"); tap(RIGHT); page(2); to("SMOKE AND FIRE"); tap(RIGHT); CHECK(!smoke && colour::store.photo[1] > 0); key(VK_ESCAPE); CHECK(!photo::open() && !colour::store.taken && colour::store.own == mine && smoke && !shown); for (float x : colour::store.photo) CHECK(x == 0); CHECK(!wish.on); still_ = true; CHECK(open_it()); CHECK(!photo::hides().mine && eye == own); page(3); CHECK(line("SIZE") == "3840 x 2160" && seen.marks.shape == 0 && seen.marks.thirds);
    key(VK_F3); CHECK(!photo::open()); still_ = true; CHECK(open_it());
    // somebody else ends the pause: we are gone at once, without touching anything
    const int touched = hidden_game; still_ = false; pictures(1); CHECK(!photo::open() && hidden_game == touched && !taken);
    // French and Spanish: every text has words of its own
    for (const char* t : { "french", "spanish" }) { menus::speak_as(t); still_ = true; CHECK(open_it()); for (int p = 0; p < 4; p++) { page(p); for (size_t i = 0; i < seen.lines.size(); i++) { tap(DOWN); CHECK(!seen.hint.empty()); for (unsigned char c : seen.hint) CHECK(c != '|'); } } CHECK(seen.title != "PHOTO MODE"); leave: tap(CIRCLE); if (photo::open()) goto leave; }
    printf("%d checks, %d failed\n", checks, failed); return failed != 0;
}
