// The window of HDR's calibration with the real pages and settings, without the game:  menu_calibration_test FOLDER    (writes settings.ini there). Takes six seconds: the window goes by itself after one
#include "menu_calibration.h"
#include "menu_texts.h"
#include "hdr.h"
#include "input.h"
#include "pads.h"
#include "../../launcher/overlay/panel.h"
#include "../../launcher/src/pc_settings.h"
#include "options.h"
#include <cstdio>
#include <vector>
using namespace tmx; using namespace tmx::rt::menus; namespace hdr = tmx::rt::hdr; static int bad, all;
#define CHECK(x) (all++, (x) ? (void)0 : (void)(bad++, printf("line %d: %s\n", __LINE__, #x)))
static std::atomic<int> panels, taken;                                // how often a panel was shown, and taken away
static std::atomic<bool> there; static std::vector<std::string> values;      // what stands at the right of the lines
namespace tmx::ui::overlay { void panel(const Panel* p) { if (p) { values.clear(); for (auto& l : p->lines) values.push_back(l.value); } there = p != nullptr; (p ? panels : taken)++; } bool panel_field(RECT&) { return false; } int panel_at(int, int, int& part, float*) { part = 0; return there ? 1 : PANEL_NOTHING; } }
namespace tmx::rt { void log(const char*, ...) {} void pads_send(PadInput) {} }
namespace tmx::input { Pictures pictures() { return PLAYSTATION; } const char* label(Pictures, Input) { return "x"; } int prompt_key(Input, Where, Scheme) { return 0; } int prompt_key(Input, uint32_t) { return 0; } std::string key_name(int) { return ""; } }
static void frames(Book* b, int ms) { for (int i = 0; i < ms; i += 20) { if (b) { calibration_frame(b->view().away); b->tick(i / 1000.); } Sleep(20); } }
static bool gone() { return !there && !hdr::bare && !hdr::pattern; } static bool is_there() { return there && hdr::bare; }
static int find(const Book& b, const char* label) { auto& l = b.view().lines; for (size_t i = 0; i < l.size(); i++) if (l[i].label == label) return (int)i; return -1; }
static void to_page(Book& b) { b.open(true); b.point(find(b, "DISPLAY")); b.press(Press::OK); } static void to_window(Book& b) { to_page(b); const int i = find(b, "HDR CALIBRATION"); CHECK(i > 0); b.point(i); CHECK(b.press(Press::OK) == Did::OPENED && b.view().away); }
static void display(bool on, bool able, uint32_t number) { std::lock_guard l(hdr::seen.lock); hdr::seen.now = { true, on, able, 1000, 400, 0, 200, number }; }
int main(int n, char** a) {
    if (n < 2) return 2; setvbuf(stdout, nullptr, _IONBF, 0); speak(ENGLISH); const std::string ini = std::string(a[1]) + "/settings.ini"; DeleteFileA(ini.c_str()); wchar_t w[512]; MultiByteToWideChar(CP_UTF8, 0, ini.c_str(), -1, w, 512); pc::start(w); pc::on_change([](const std::string&, const std::string& name, const std::string& v) { hdr::set(name, v); }); pc::set_value("gpu_effects", "gpu"); pc::save(); display(true, true, 1);
    Outside o; calibration_into(o); Book b(std::move(o)); pc::set_value("hdr", "1"); pc::save(); CHECK(hdr::wish.on && !pc::unsaved());
    // nothing changed, and the menu is closed by its own ways
    to_window(b); CHECK(is_there()); frames(&b, 300); CHECK(is_there()); CHECK(b.leave_all() == Did::LEFT && gone()); to_window(b); CHECK(is_there()); b.press(Press::BACK); CHECK(gone() && !b.view().away); to_window(b); b.open(true); CHECK(gone());
    // every value in the player's language, not only the names of the lines
    to_window(b); speak(FRENCH); calibration_draw(); CHECK(values.size() == 5 && values[1] == "200 (standard)" && values[3] == "Telles quelles" && values[4] == "Moyen"); speak(SPANISH); calibration_draw(); CHECK(values.size() == 5 && values[1] == "200 (est\xC3\xA1ndar)" && values[3] == "Como son" && values[4] == "Medio"); speak(ENGLISH); calibration_draw(); CHECK(values[3] == "As they are"); b.press(Press::BACK); CHECK(gone());
    // it stays for as long as the menu is drawn, also longer than a second
    to_window(b); frames(&b, 1500); CHECK(is_there() && b.view().away);
    // nobody draws the menu any more: the match has ended, the controller is gone. The mouse is free again, and the window comes back with the menu, at the line where it was
    b.press(Press::DOWN); const int before = hdr::pattern; frames(nullptr, 500); CHECK(is_there()); CHECK(calibration_message(WM_LBUTTONDOWN, 0)); calibration_message(WM_LBUTTONUP, 0); frames(nullptr, 1000); CHECK(gone()); CHECK(!calibration_message(WM_LBUTTONDOWN, 0) && !calibration_message(WM_MOUSEMOVE, 0)); calibration_draw(); CHECK(gone());
    frames(&b, 60); CHECK(is_there() && hdr::pattern == before); CHECK(b.press(Press::DOWN) == Did::MOVED && there && !hdr::bare); b.press(Press::UP);      // signs and menus are to be seen where their brightness is chosen
    // the photo mode takes its place at once, and is not disturbed: its panel is not taken away
    calibration_covered(true); CHECK(gone()); int t = taken, p = panels; for (int i = 0; i < 65; i++) { calibration_frame(true); Sleep(20); } calibration_draw(); CHECK(taken == t && panels == p && !hdr::bare); there = true; CHECK(!calibration_message(WM_LBUTTONDOWN, 0) && !calibration_message(WM_MOUSEMOVE, 0) && !calibration_message(WM_LBUTTONUP, 0)); there = false; /* its panel, its mouse */ calibration_covered(false); CHECK(gone()); frames(&b, 60); CHECK(is_there());
    // the menu was left while it was away: it does not come back
    calibration_covered(true); b.let_go(); calibration_covered(false); frames(nullptr, 40); CHECK(gone()); calibration_frame(true); CHECK(gone()); b.open(true); frames(&b, 40); CHECK(gone());
    // opened while another window is there: later
    calibration_covered(true); to_window(b); CHECK(gone()); calibration_covered(false); frames(&b, 40); CHECK(is_there()); b.let_go(); CHECK(gone());
    // the driver refuses. An "on" that was kept stays, dark, with the reason; nothing asks to be saved
    hdr::refused = 2; to_page(b); const int row = find(b, "HDR"); b.point(row); frames(&b, 40); CHECK(pc::value("hdr") == "1" && !pc::unsaved() && b.view().lines[(size_t)row].fixed && b.view().hint.find("driver") != std::string::npos && find(b, "HDR CALIBRATION") < 0);
    // an "on" that nobody has kept goes back, and APPLY has nothing to do
    hdr::refused = 0; pc::set_value("hdr", "0"); pc::save(); to_page(b); b.point(row); CHECK(b.press(Press::RIGHT) == Did::CHANGED && pc::value("hdr") == "1" && b.view().apply); frames(&b, 100); CHECK(pc::value("hdr") == "1" && hdr::wish.on); hdr::refused = 2; frames(&b, 60); CHECK(pc::value("hdr") == "0" && !hdr::wish.on && !pc::unsaved() && !b.view().apply && b.view().lines[(size_t)row].fixed && b.view().hint.find("driver") != std::string::npos); CHECK(b.press(Press::RIGHT) == Did::NOTHING && pc::value("hdr") == "0");
    // the same when Windows says only afterwards that there is no HDR; and another display may again
    display(true, true, 2); frames(&b, 40); b.press(Press::UP); b.press(Press::DOWN); CHECK(b.press(Press::RIGHT) == Did::CHANGED); display(false, false, 3); frames(&b, 60); CHECK(pc::value("hdr") == "0" && b.view().hint.find("no HDR") != std::string::npos); { std::string f; ui::read_file(w, f); CHECK(f.find("hdr = 1") == std::string::npos && f.find("hdr=1") == std::string::npos); }
    printf("%d of %d checks failed\n", bad, all); fflush(stdout); TerminateProcess(GetCurrentProcess(), bad != 0);
}
