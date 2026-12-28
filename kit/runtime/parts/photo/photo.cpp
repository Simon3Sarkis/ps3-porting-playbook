// The photo mode, see photo.h: when it opens and closes, what the hands do, the panel with its values. It asks the game only through `game`, and changes nothing the player has set: colours are laid over (colour.h), everything else belongs to this file.
#include "photo.h"
#include "dialogs.h"
#include "input.h"
#include "menu_book.h"
#include "menu_texts.h"
#include "pads.h"
#include "pause_self.h"
#include "rt.h"
#include "upscale.h"
#include "window.h"
#include "../../launcher/overlay/panel.h"
#ifdef _WIN32
#include <shellapi.h>
#endif
#include <mutex>
#include <thread>
namespace tmx::rt { void sound_click(); void pads_hands(input::Hands&); }      // audio.cpp, pads.cpp
namespace tmx::rt::photo {
using std::string; using menus::tr; using menus::filled; namespace ov = ui::overlay;
enum State { SHUT, OPENING, OPEN }; static std::atomic<int> state; static std::atomic<bool> leave_; static bool from_play;
// ---- what can be changed
struct Style { const char* name; float v[8]; };                        // for shaders/photo_look.glsl: grey, warm (+) or cold (-), faded, hard; dark corners, grain, scratches, -
static const Style kStyles[] = { { "ORIGINAL", {} }, { "WARM", { 0, .8f, 0, .1f } }, { "COLD", { .1f, -.8f, 0, .15f } }, { "BLACK AND WHITE", { 1, 0, 0, .25f } }, { "OLD FILM", { .85f, .9f, .6f, .2f, .5f, .5f, 1 } }, { "FADED", { .25f, .2f, 1, 0 } }, { "HARD", { .35f, -.15f, 0, .8f } } };
static const struct { const char* name; float shape; } kShapes[] = { { "WHOLE PICTURE", 0 }, { "16:9", 16 / 9.f }, { "21:9", 64 / 27.f }, { "4:3", 4 / 3.f }, { "1:1", 1 }, { "4:5", .8f }, { "9:16", 9 / 16.f } };
static const u32 kTimes[] = { 1, 2, 4 }; static const struct { const char* name; double k; } kPaces[] = { { "SLOW", .2 }, { "NORMAL", 1 }, { "FAST", 4 } };
enum Page { CAMERA, COLOUR, SCENE, FRAME, PAGES }; static const char* const kPages[] = { "CAMERA", "COLOUR", "SCENE", "FRAME" };
enum Id { FOV, ROLL, UNSHARP, FOCUS, STRENGTH, PACE, UPSIDE, WALLS, BACK_TO_START, FIRST_COLOUR, LAST_COLOUR = FIRST_COLOUR + (int)std::size(colour::kParts) - 1, STYLE, CORNERS, GRAIN, COLOURS_BACK, MINE, OTHERS, SMOKE, SIGNS, SHAPE, THIRDS, SIZE, LIGHT, TAKE, FOLDER, LEAVE };
bool (*upside_kept)(int);
static struct Now {
    Eye eye, start; int page = CAMERA, focus[PAGES]{}; int unsharp = 0; float distance = 0, strength = .5f; int pace = 1; bool upside = false, walls = false; Colour colour; int style = 0; float corners = 0, grain = 0; Hide hide; int shape = 0; bool thirds = false; int times = 0; bool light = true;      // unsharp: 0 as in the game, 1 off, 2 ours. distance 0: whatever is in the middle
    bool hidden = false; double at = 0, flash_at = -9, note_until = -9, mark_until = -9; string note; u32 news = 0; bool told_first = false, stopped = false;
} n;
static double fov_shown(double v) { return 2 * atan(tan(v / 2) * 16 / 9) * 180 / kPi; } static double fov_from(double d) { return 2 * atan(tan(d * kPi / 360) * 9 / 16); }      // from side to side of a 16:9 picture, in degrees, as such numbers are known
static string capitals(string s) { for (size_t i = 0; i < s.size(); i++) { u8 c = (u8)s[i]; if (c >= 'a' && c <= 'z') s[i] = (char)(c - 32); else if (c == 0xC3 && i + 1 < s.size() && (u8)s[i + 1] >= 0xA0 && (u8)s[i + 1] != 0xB7) i++, s[i] = (char)((u8)s[i] - 32); } return s; }
static string word(const char* s) { return capitals(tr(s)); }
struct Row { int id; const char* label; string value; float bar = -1; bool chooses = true; const char* hint = ""; bool grey = false; };
static string per_cent(float v) { const int i = (int)lround(v * 100); return (i > 0 ? "+" : "") + std::to_string(i); }
static string size_text() { u32 w, h; card_size(w, h); if (const float a = kShapes[n.shape].shape; a > 0) { if (a < (float)w / h) w = (u32)lround(h * a); else h = (u32)lround(w / a); } const u32 k = kTimes[n.times]; return std::to_string(w * k) + " x " + std::to_string(h * k); }
static std::vector<Row> rows_of(int page) {
    std::vector<Row> v; auto on = [](bool x) { return word(x ? "On" : "Off"); }; char t[40]; switch (page) {
    case CAMERA: {
        v.push_back({ FOV, "FIELD OF VIEW", std::to_string((int)lround(fov_shown(n.eye.fov))), (float)((fov_shown(n.eye.fov) - 7) / 143), true, "How much the camera sees. Small: near and flat. Large: wide." }); v.push_back({ ROLL, "ROLL", std::to_string((int)lround(n.eye.roll * 180 / kPi)), (float)(n.eye.roll / (2 * kPi) + .5), true, "Leans the camera to one side." });
        v.push_back({ UNSHARP, "DEPTH OF FIELD", word(n.unsharp == 0 ? "As in the game" : n.unsharp == 1 ? "Off" : "On"), -1, true, "On: only one distance is sharp, as with a camera." }); const bool off = n.unsharp != 2; const float d = card_distance(); snprintf(t, sizeof t, "%.0f m", (n.distance > 0 ? n.distance : std::max(d, 0.f)) * .3);
        v.push_back({ FOCUS, "FOCUS", n.distance > 0 ? string(t) : word("Middle") + (d > 0 ? string(" ") + t : ""), n.distance > 0 ? (float)(std::log(n.distance / 3) / std::log(1000.)) : 0, true, "What is sharp. Middle: always what the middle of the picture shows. Or aim at something and press the button for it: the distance stays.", off }); v.push_back({ STRENGTH, "STRENGTH", std::to_string((int)lround(n.strength * 100)), n.strength, true, "How unsharp everything else becomes.", off });
        v.push_back({ PACE, "SPEED", word(kPaces[n.pace].name), -1, true, "How fast the camera flies." }); v.push_back({ UPSIDE, "INVERT MOUSE", on(n.upside), -1, true, "Mouse up and down reversed, only in the photo mode." }); if (game.rays) v.push_back({ WALLS, "THROUGH WALLS", on(n.walls), -1, true, "On: the camera flies through walls and ground." }); v.push_back({ BACK_TO_START, "BACK TO THE START", "", -1, false, "The camera goes back to where it was at the beginning." }); break; }
    case COLOUR: {
        static const char* const labels[] = { "EXPOSURE", "CONTRAST", "HIGHLIGHTS", "SHADOWS", "SATURATION", "TEMPERATURE", "GAMMA", "BLACK LEVEL" }; static const char* const hints[] = { "How much light the picture gets.", "The difference between bright and dark.", "Only the bright parts.", "Only the dark parts.", "How strong the colours are.", "Left: colder, bluer. Right: warmer.", "The middle tones.", "How dark black is." };
        v.push_back({ STYLE, "LOOK", word(kStyles[n.style].name), -1, true, "Ready looks. The values below still count." }); for (size_t i = 0; i < std::size(colour::kParts); i++) { const auto& p = colour::kParts[i]; const float x = n.colour.*p.at; snprintf(t, sizeof t, "%+.1f", x); v.push_back({ FIRST_COLOUR + (int)i, labels[i], p.most > 1 ? x == 0 ? "0" : t : per_cent(x), x / (2 * p.most) + .5f, true, hints[i] }); }
        v.push_back({ CORNERS, "DARK CORNERS", std::to_string((int)lround(n.corners * 100)), n.corners, true, "Makes the corners of the picture darker." }); v.push_back({ GRAIN, "GRAIN", std::to_string((int)lround(n.grain * 100)), n.grain, true, "Fine grain, as on film." }); v.push_back({ COLOURS_BACK, "ALL COLOURS BACK", "", -1, false, "Everything on this page as it was at the beginning." }); break; }
    case SCENE:
        if (game.hides & 1) v.push_back({ MINE, game.mine, word(n.hide.mine ? "Hidden" : "Shown"), -1, true, game.mine_hint }); if (game.hides & 2) v.push_back({ OTHERS, game.others, word(n.hide.others ? "Hidden" : "Shown"), -1, true, game.others_hint }); if (game.hides & 4) v.push_back({ SMOKE, "SMOKE AND FIRE", word(n.hide.smoke ? "Hidden" : "Shown"), -1, true, "Smoke, fire, dust and sparks." }); if (game.hides & 8) v.push_back({ SIGNS, "SIGNS OF THE GAME", word(n.hide.signs ? "Hidden" : "Shown"), -1, true, "Health, weapons and what else the game shows over the picture. They are in the picture too, then." }); break;
    default:
        v.push_back({ SHAPE, "SHAPE", word(kShapes[n.shape].name), -1, true, "What is dark at the sides is not in the picture." }); v.push_back({ THIRDS, "LINES IN THIRDS", on(n.thirds), -1, true, "Helps to compose the picture. The lines are not in it." }); v.push_back({ SIZE, "SIZE", size_text(), -1, true, "Larger than the screen: two or four times as wide and as high. A larger picture takes a few seconds." });
        if (card_hdr()) v.push_back({ LIGHT, "ALSO IN HDR", n.times == 2 ? word("Not at this size") : on(n.light), -1, n.times < 2, "A second file with all the light of the picture, for programs and displays with HDR.", n.times == 2 });
        v.push_back({ TAKE, "TAKE THE PICTURE", "", -1, false, "Saves the picture in the folder \"%1\" of your pictures. Panel, lines and signs are not in it." }); v.push_back({ FOLDER, "OPEN THE FOLDER", "", -1, false, "Shows your saved pictures." }); v.push_back({ LEAVE, "LEAVE THE PHOTO MODE", "", -1, false, "The game goes on exactly where it stood." }); break;
    } return v;
}
static void say(const string& s, double seconds_) { n.note = s; n.note_until = seconds() + seconds_; }
static void focus_here() { const float d = card_distance(); if (d == 0) return; n.distance = d < 0 ? 3000 : std::clamp(d, 3.f, 3000.f); n.unsharp = 2; n.mark_until = seconds() + 1.5; }
static void take() { if (const Work w = card_news().work; w == Work::TAKING || w == Work::SAVING) return; card_order({ kTimes[n.times], kShapes[n.shape].shape, n.light && n.times < 2 && card_hdr() }); n.flash_at = seconds(); sound_click(); }
static void open_folder() { const std::wstring f = folder(); if (GetFileAttributesW(f.c_str()) == INVALID_FILE_ATTRIBUTES) return say(tr("There is no picture yet."), 3); if (GetEnvironmentVariableW(L"TMX_HIDDEN_WINDOW", nullptr, 0)) return; std::thread([f] { (void)CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED); ShellExecuteW(nullptr, L"open", f.c_str(), nullptr, nullptr, SW_SHOWNORMAL); CoUninitialize(); }).detach(); }
template <class T> static T walk(T x, double by, T low, T high) { return (T)std::clamp((double)x + by, (double)low, (double)high); } static int turn(int i, int by, int all) { return (i + by % all + all) % all; }
static void change(int id, int by, float share = -1) {                 // share: the bar was clicked there, 0 .. 1
    const bool put = share >= 0; if (id >= FIRST_COLOUR && id <= LAST_COLOUR) { const auto& p = colour::kParts[id - FIRST_COLOUR]; float& x = n.colour.*p.at; const float step = p.most > 1 ? .1f : .05f; x = put ? (share * 2 - 1) * p.most : walk(x, by * step, -p.most, p.most); x = roundf(x / step) * step; if (fabsf(x) < step / 2) x = 0; return; }
    auto parts = [&](float& x) { x = roundf((put ? share : walk(x, by * .05, 0.f, 1.f)) * 20) / 20; }; switch (id) {
    case FOV: n.eye.fov = fov_from(std::clamp(put ? 7 + share * 143. : round(fov_shown(n.eye.fov)) + by * 2, 7., 150.)); break; case ROLL: { double d = put ? (share - .5) * 360 : round(n.eye.roll * 180 / kPi) + by; n.eye.roll = std::clamp(fabs(d) < .6 ? 0 : d, -180., 180.) * kPi / 180; break; }
    case UNSHARP: n.unsharp = turn(n.unsharp, by, 3); break; case FOCUS: if (put) n.distance = share < .02f ? 0 : (float)(3 * pow(1000, share)); else if (n.distance <= 0) { if (by > 0) n.distance = 3; } else n.distance = n.distance <= 3 && by < 0 ? 0 : (float)std::clamp(n.distance * pow(1.06, by), 3., 3000.); if (n.unsharp != 2) n.unsharp = 2; n.mark_until = seconds() + 1.5; break; case STRENGTH: parts(n.strength); break;
    case PACE: n.pace = std::clamp(n.pace + by, 0, 2); break; case UPSIDE: n.upside = !n.upside; if (upside_kept) upside_kept(n.upside); break; case WALLS: n.walls = !n.walls; break; case STYLE: n.style = turn(n.style, by, (int)std::size(kStyles)); break; case CORNERS: parts(n.corners); break; case GRAIN: parts(n.grain); break;
    case MINE: n.hide.mine = !n.hide.mine; break; case OTHERS: n.hide.others = !n.hide.others; break; case SMOKE: n.hide.smoke = !n.hide.smoke; break; case SIGNS: n.hide.signs = !n.hide.signs; break; case SHAPE: n.shape = turn(n.shape, by, (int)std::size(kShapes)); break; case THIRDS: n.thirds = !n.thirds; break; case SIZE: n.times = std::clamp(n.times + by, 0, 2); break; case LIGHT: n.light = !n.light; break; default: break; }
}
static bool action(int id) { switch (id) { case BACK_TO_START: n.eye = n.start; return true; case COLOURS_BACK: n.colour = colour_now(); n.style = 0; n.corners = n.grain = 0; return true; case TAKE: take(); return true; case FOLDER: open_folder(); return true; case LEAVE: leave_ = true; return true; default: return false; } }
// ---- the hands
static int place(int scan) { const UINT v = MapVirtualKeyW((UINT)scan, MAPVK_VSC_TO_VK); return v ? (int)v : 0; }      // the key that lies there, whatever is printed on it: W A S D on an American keyboard, Z Q S D on a French one
static struct { int w, a, s, d, q, e, r, f, h; } keys; static void find_keys() { keys = { place(0x11), place(0x1E), place(0x1F), place(0x20), place(0x10), place(0x12), place(0x13), place(0x21), place(0x23) }; }
struct Press { bool was = false; double since = 0, next = 0; int operator()(bool now, double t) { if (!now) { was = false; return 0; } if (!was) { was = true; since = t; next = t + .35; return 1; } if (t < next) return 0; next = t + .06; return t - since > 1.5 ? 4 : t - since > .8 ? 2 : 1; } };      // held: again and again, and faster
static struct { Press up, down, left, right, l1, r1, cross, square, triangle, circle, r3, click, again; int grabbed = -1; bool looks = false, waits = true; double since = 0; } press; static bool once(Press& p, bool now, double t) { const bool was = p.was; p(now, t); return now && !was; }
static void hands(const Step& s, double dt, double t) {
    input::Hands h; pads_hands(h); const auto& b = h.pad.press; auto key = [&](int c) { return c > 0 && c < input::CODES_KEYS && (h.key[c] || h.taps[c]); }; auto stick = [&](int i) { const double v = h.stick[i]; return v * fabs(v); }; auto two = [&](int c, int d) { return (double)key(d) - key(c); };
    if (press.waits) { bool any = false; for (u8 x : b) any |= x != 0; for (bool x : h.key) any |= x; if (any && t - press.since < 2) return; press.waits = false; } const News w = card_news(); if (w.work == Work::TAKING) {             // the picture that is being taken must not move; but it can always be stopped, and who presses again leaves
        bool again = false; for (int c : input::keys_of(input::T_PHOTO)) again |= key(c); if (once(press.again, again, t)) card_cancel(), n.stopped = leave_ = true; if (once(press.circle, b[input::CIRCLE] || b[input::START] || key(VK_ESCAPE), t)) { if (n.stopped) leave_ = true; card_cancel(); n.stopped = true; } return; } n.stopped = false;
    auto rows = rows_of(n.page); int& f = n.focus[n.page]; f = std::clamp(f, 0, std::max((int)rows.size() - 1, 0)); const int id = rows.empty() ? -1 : rows[(size_t)f].id;
    // the mouse: over the panel it points, beside it (or with the panel away) it turns the camera
    int part = 0; float share = -1; const int over = n.hidden ? ov::PANEL_NOTHING : ov::panel_at(h.x, h.y, part, &share); const bool left = key(VK_LBUTTON), right = key(VK_RBUTTON), clicked = once(press.click, left, t);
    if (clicked && over != ov::PANEL_NOTHING) {
        if (over >= 0 && over < (int)rows.size()) { f = over; const Row& r = rows[(size_t)over]; if (part == 2) press.grabbed = r.id; if (!r.chooses) action(r.id); else change(r.id, part == -1 ? -1 : 1, part == 2 ? share : -1); if (r.chooses && part == 0) {} } else if (over >= ov::PANEL_TAB && over < ov::PANEL_BUTTON) n.page = std::clamp(over - ov::PANEL_TAB, 0, PAGES - 1); }
    else if (press.grabbed >= 0) { if (!left) press.grabbed = -1; else if (h.dx && over >= 0 && over < (int)rows.size() && part == 2 && rows[(size_t)over].id == press.grabbed) change(press.grabbed, 0, share); }
    if (clicked && over == ov::PANEL_NOTHING) press.looks = true; if (!left) press.looks = false; const bool looks = n.hidden || press.looks || right;
    Hands m; m.right = stick(0) + two(keys.a, keys.d); m.ahead = -stick(1) - two(keys.w, keys.s); m.up = (b[input::R2] - b[input::L2]) / 255. + two(keys.q, keys.e); m.turn = stick(2) * 2.2; m.tilt = -stick(3) * 1.7; if (looks && dt > 0 && (h.dx || h.dy)) { m.turn += h.dx * .0022 / dt; m.tilt -= h.dy * (n.upside ? -.0022 : .0022) / dt; } if (h.wheel) m.zoom = h.wheel * .07 / std::max(dt, .001);
    const bool pad_up = b[input::UP], pad_down = b[input::DOWN], pad_left = b[input::LEFT], pad_right = b[input::RIGHT]; if (n.hidden) { m.zoom += (double)pad_up - pad_down; m.roll += (double)pad_right - pad_left; }
    for (double* v : { &m.right, &m.ahead, &m.up }) *v = std::clamp(*v, -1., 1.); n.walls |= !game.rays; const double pace = game.speed * kPaces[n.pace].k * (b[input::L3] || key(VK_SHIFT) || key(VK_LSHIFT) ? 4 : key(VK_CONTROL) || key(VK_LCONTROL) ? .2 : 1); move(n.eye, m, dt, pace, s.box, n.walls, s.ray);
    // the panel
    const int all = (int)rows.size(); if (!n.hidden && all) {
        if (int k = press.up(pad_up || key(VK_UP), t)) f = turn(f, -std::min(k, 1), all); if (int k = press.down(pad_down || key(VK_DOWN), t)) f = turn(f, std::min(k, 1), all); if (int k = press.left(pad_left || key(VK_LEFT), t)) change(id, -k); if (int k = press.right(pad_right || key(VK_RIGHT), t)) change(id, k); }
    if (!n.hidden) { if (once(press.l1, b[input::L1] || key(VK_PRIOR), t)) n.page = turn(n.page, -1, PAGES); if (once(press.r1, b[input::R1] || key(VK_NEXT), t)) n.page = turn(n.page, 1, PAGES); }
    if (const bool enter = key(VK_RETURN); once(press.cross, b[input::CROSS] || enter || key(keys.f), t)) { if (n.hidden || key(keys.f) || !action(id)) focus_here(); }
    if (once(press.square, b[input::SQUARE] || key(VK_SPACE), t)) take(); if (once(press.triangle, b[input::TRIANGLE] || key(VK_TAB) || key(keys.h), t)) n.hidden = !n.hidden; if (once(press.r3, b[input::R3] || key(keys.r), t)) n.eye = n.start; bool again = false; for (int c : input::keys_of(input::T_PHOTO)) again |= key(c); if (once(press.again, again, t)) leave_ = true;      // the key that opens it closes it too
    if (once(press.circle, b[input::CIRCLE] || b[input::START] || key(VK_ESCAPE), t)) { if (n.hidden) n.hidden = false; else leave_ = true; }
}
// ---- the panel
static std::vector<std::pair<string, string>> buttons() {
    using B = std::vector<std::pair<string, string>>; const auto p = input::pictures(); const auto rows = rows_of(n.page); const int id = rows.empty() ? -1 : rows[(size_t)std::clamp(n.focus[n.page], 0, (int)rows.size() - 1)].id; const string cross = tr(id == BACK_TO_START || id == COLOURS_BACK || id == TAKE || id == FOLDER || id == LEAVE ? "Choose" : "Focus here");
    if (p == input::KEYBOARD) { auto k = [](int c) { return input::key_name(c); }; return B{ { k(keys.w), "" }, { k(keys.a), "" }, { k(keys.s), "" }, { k(keys.d), tr("Fly") }, { tr("Mouse"), tr("Look: hold a button") }, { k(keys.q), "" }, { k(keys.e), tr("Down, up") }, { k(VK_LSHIFT), tr("Fast") }, { tr("Enter"), cross }, { k(VK_SPACE), tr("Take the picture") }, { "Tab", tr("Hide") }, { k(keys.r), tr("To the start") }, { "Esc", tr("Leave") } }; }
    auto l = [&](input::Input i) { return string(input::label(p, i)); }; return B{ { "Left stick", tr("Fly") }, { "Right stick", tr("Look") }, { l(input::L2), "" }, { l(input::R2), tr("Down, up") }, { l(input::L1), "" }, { l(input::R1), tr("Page") }, { l(input::CROSS), cross }, { l(input::SQUARE), tr("Take the picture") }, { l(input::TRIANGLE), tr("Hide") }, { l(input::L3), tr("Fast") }, { l(input::R3), tr("To the start") }, { l(input::CIRCLE), tr("Leave") } };
}
static void show(double t) {
    ov::Panel p; p.title = capitals(tr("PHOTO MODE")); p.corner = 1; p.wide = .47f; p.hidden = n.hidden; for (auto x : kPages) p.tabs.push_back(capitals(tr(x))); p.tab = n.page; const auto rows = rows_of(n.page); p.focus = std::clamp(n.focus[n.page], 0, std::max((int)rows.size() - 1, 0)); for (auto& r : rows) p.lines.push_back({ capitals(tr(r.label)), r.value, r.bar < 0 ? -1 : std::clamp(r.bar, 0.f, 1.f), r.chooses, r.grey }); if (!rows.empty()) p.hint = filled(tr(rows[(size_t)p.focus].hint), game.name); p.buttons = buttons(); p.keys = input::pictures() == input::KEYBOARD;
    const News w = card_news(); auto& m = p.marks; if (w.number != n.news) { n.news = w.number; if (w.work == Work::SAVED) { const size_t cut = w.file.find_last_of("\\/"); say(filled(tr("Saved in your pictures, folder \"%1\": %2"), game.name, w.file.substr(cut == string::npos ? 0 : cut + 1)) + (w.more.empty() ? "" : ". " + tr(w.more)), w.more.empty() ? 5 : 8); } else say(tr(w.more.empty() ? "The picture could not be saved." : w.more), 6); }
    if (w.work == Work::TAKING) m.note = filled(tr("The picture is being taken: %1 %"), std::to_string((int)(w.part * 100))) + ". " + filled(tr("%1 stops it."), input::pictures() == input::KEYBOARD ? "Esc" : input::label(input::pictures(), input::CIRCLE)); else if (w.work == Work::SAVING) m.note = tr("The picture is being saved ..."); else if (t < n.note_until) m.note = n.note;
    if (HWND h = gpu::window()) { RECT r{}; GetClientRect(h, &r); u32 W, H; card_size(W, H); if (r.right > 0 && r.bottom > 0) { const float a = (float)W / H, b = (float)r.right / r.bottom; if (a < b * .999f) m.area[0] = (1 - a / b) / 2, m.area[2] = 1 - m.area[0]; else if (a > b * 1.001f) m.area[1] = (1 - b / a) / 2, m.area[3] = 1 - m.area[1]; } }
    m.shape = kShapes[n.shape].shape; m.thirds = n.thirds; m.flash = (float)std::max(0., .8 - (t - n.flash_at) * 3.2); if (t < n.mark_until || (!n.hidden && n.unsharp == 2 && n.page == CAMERA && (p.focus == 3 || p.focus == 4))) m.at[0] = m.at[1] = .5f;
    // only when something is different: drawing it takes the processor some milliseconds
    string key; auto add = [&](const string& s) { key += s; key += '\1'; }; add(p.hint); for (auto& l : p.lines) add(l.label), add(l.value), add(std::to_string((int)(l.bar * 500)) + (l.grey ? "g" : "")); for (auto& b : p.buttons) add(b.first), add(b.second); add(std::to_string(p.tab) + "," + std::to_string(p.focus) + (p.hidden ? "h" : "") + (p.keys ? "k" : "") + (m.thirds ? "t" : "") + std::to_string(m.shape) + "," + std::to_string(m.at[0]) + "," + std::to_string(m.flash) + "," + std::to_string(m.area[0]) + "," + std::to_string(m.area[1])); add(m.note); static string was; static u32 had; if (key == was && had == n.news + 1) return; was = key; had = n.news + 1; ov::panel(&p);
}
// ---- from picture to picture
static void begin(const Step& s, double t) { Now keep = n; n = {}; n.thirds = keep.thirds; n.pace = keep.pace; n.upside = upside_kept ? upside_kept(-1) : keep.upside; n.times = keep.times; n.light = keep.light; n.news = card_news().number; n.eye = n.start = s.own; n.colour = colour_now(); n.at = t; press = {}; press.since = t; find_keys(); input::Hands h; pads_hands(h); }      // the last: what was moved before is not for us
static bool fresh; static std::mutex stepping; static std::atomic<u32> flips; static std::atomic<double> stepped;      // flips: pictures shown since the game last asked for the camera
static void shut() { leave_ = false; ov::panel(nullptr); colour_override(nullptr); const float none[8]{}; photo_look_set(none); card_open(false); card_wish({}); card_smoke(true); state = SHUT; if (covers) covers(false); game.back(); pads_take(false); sound_paused = false; if (from_play && game.still()) game.stand(false); log("photo: the game goes on"); }
Eye step(const Step& s) {
    std::lock_guard l(stepping); if (state != OPEN) return s.own; const double t = seconds(); flips = 0; stepped = t; sound_paused = true; if (fresh) fresh = false, begin(s, t); const double dt = std::clamp(t - n.at, 0., .1); n.at = t; hands(s, dt, t);
    if ((leave_ && (n.stopped || card_news().work != Work::TAKING)) || !game.still()) { shut(); return s.own; }
    card_smoke(!n.hide.smoke); colour_override(&n.colour); float v[8]; memcpy(v, kStyles[n.style].v, sizeof v); v[4] = std::min(v[4] + n.corners, 1.f); v[5] = std::min(v[5] + n.grain, 1.f); photo_look_set(v);
    card_wish({ true, n.unsharp == 1, n.unsharp == 2, n.strength, n.distance, (float)n.eye.fov, n.distance <= 0 }); show(t); return n.eye;
}
// Each picture that is shown, on the thread of the graphics commands. A game that has changed to something without a camera (its pause menu came in the same moment) never asks step() again, and nobody could leave: so the photo mode ends by itself
void shown() {
    if (state != OPEN || ++flips < 20 || seconds() - stepped < .5) return; std::unique_lock l(stepping, std::try_to_lock); if (!l || state != OPEN || flips < 20) return; log("photo: the game shows no camera any more"); shut();
}
Hide hides() { return n.hide; } bool open() { return state == OPEN; }
string why_not() { if (state != SHUT) return "The photo mode is open."; if (!gpu::upscale::effects) return "The photo mode needs \"Effects: graphics card\"."; return game.why_not(); }
void ask(bool on) {
    if (!on) { leave_ = true; return; } int shut = SHUT; if (string w = why_not(); !w.empty()) { log("photo: not now: %s", w.c_str()); notice(tr(w)); return; } if (!state.compare_exchange_strong(shut, OPENING)) return; leave_ = false;
    std::thread([] { from_play = !game.still(); if (from_play) { sound_paused = true; game.stand(true); } for (int i = 0; i < 300 && !game.still(); i++) Sleep(5); if (!game.still()) { if (from_play) game.stand(false); /* a wish that is only noted would stop the game later */ sound_paused = false; state = SHUT; log("photo: the game does not stand still here"); return; } pads_take(true); if (covers) covers(true); game.take(); fresh = true; flips = 0; stepped = seconds(); card_open(true); state = OPEN; log("photo: open, %s", from_play ? "from the match" : "from the pause menu"); }).detach();
}
void into(menus::Outside& o) {                                         // the page behind the tab PHOTO MODE of the pause menu: one line that opens it, grey with its reason
    pads_photo = [] { ask(true); }; using namespace menus; auto more = o.more; o.more = [more](const string& id, bool match) { if (id != "photo") return more ? more(id, match) : More{}; More p; p.title = "PHOTO MODE"; const string w = why_not(); p.lines.push_back({ "photo:go", "OPEN THE PHOTO MODE", "", !w.empty(), w.empty() ? tr("The match stands still. Fly anywhere with the camera, change colours and sharpness, and take pictures.") : tr(w) }); return p; };
    auto ok = o.more_ok; o.more_ok = [ok](const string& id) { if (!id.starts_with("photo")) return ok ? ok(id) : string(); if (id == "photo:go") ask(true); return string(); };
}
}
