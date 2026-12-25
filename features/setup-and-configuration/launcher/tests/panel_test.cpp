// The small window at the side (overlay/panel.h): pictures of it in several sizes, where its lines, arrows, bars, tabs, buttons and its empty rectangle lie, and that nothing is left when it is gone.   panel_test PICTURES_FOLDER [PICTURE OF THE GAME]
#include "overlay/overlay.h"
#include "overlay/panel.h"
#include <chrono>
#include <cstdio>
#include <thread>
#include <rex/ui/virtual_key.h>
using namespace tmx; using namespace tmx::ui; namespace ov = tmx::ui::overlay;
#include "src/options.h"
static int checks, failed; static void check(bool ok, const char* what, int line) { checks++; if (!ok) { failed++; printf("FAILED line %d: %s\n", line, what); } }
#define CHECK(x) check(bool(x), #x, __LINE__)
static std::string pictures; static Picture back; static ov::View seen;
static Picture shot(int w, int h, const char* name) {
    u64 was = seen.number; for (int i = 0; i < 300; i++) { ov::View v; bool any = ov::cover((u32)w, (u32)h, v); if (any && v.number != was && i > 2) { seen = v; break; } if (!any && i > 100) { seen = {}; break; } Sleep(5); } Sleep(60); ov::View v; bool any = ov::cover((u32)w, (u32)h, v); seen = any ? v : ov::View{};
    Picture p = back.px.empty() ? Picture(w, h, 0xFF606870) : scaled(back, w, h); if (any) for (u32 y = 0; y + 1 < v.height; y++) for (u32 x = 0; x < v.width; x++) { u32 s = v.pixels[(size_t)(y + 1) * v.width + x], &d = p.row(v.y + (int)y)[v.x + (int)x]; u32 a = 255 - (s >> 24), q = 0; for (int b = 0; b < 32; b += 8) q |= std::min(255u, (s >> b & 255) + ((d >> b & 255) * a + 127) / 255) << b; d = q; } if (name) save_png(widen(pictures + "/" + name + ".png"), p); return p;
}
int main(int n, char** a) {
    pictures = n > 1 ? a[1] : "."; CreateDirectoryA(pictures.c_str(), nullptr); if (n > 2) load_picture(widen(a[2]), back); ov::Host h{ [] { return 60.0; } }; ov::start(h); int part; float share;
    Picture nothing = shot(1280, 720, nullptr); CHECK(!seen.pixels); CHECK(ov::panel_at(100, 600, part) == ov::PANEL_NOTHING);
    ov::Panel p; p.title = "PHOTO MODE"; p.tabs = { "CAMERA", "COLOUR", "SCENE", "FRAME" }; p.wide = 0.46f; p.corner = 2; p.focus = 3; p.hint = "How far away the picture is sharp. Point at something and press the button, or change it here.";
    p.lines = { { "FIELD OF VIEW", "62", 0.4f, true }, { "ROLL", "-12", 0.45f, true }, { "DEPTH OF FIELD", "ON", -1, true }, { "FOCUS DISTANCE", "84", 0.3f, true }, { "STRENGTH", "5", 0.5f, true, true }, { "BACK TO THE START", "" } };
    p.buttons = { { "Left stick", "" }, { "Right stick", "Fly" }, { "L2", "" }, { "R2", "Sink, rise" }, { "Cross", "Focus here" }, { "Square", "Take the picture" }, { "Triangle", "Hide" }, { "Circle", "Back" } }; p.marks.thirds = true; p.marks.at[0] = p.marks.at[1] = 0.5f;
    ov::panel(&p); for (auto [w, t] : { std::pair{ 1920, 1080 }, { 1280, 800 }, { 3440, 1440 }, { 1024, 768 } }) { char m[40]; snprintf(m, sizeof m, "photo_%dx%d", w, t); shot(w, t, m); CHECK(seen.pixels);
        int hits[6][4]{}, tabs = 0, buttons = 0, itself = 0; bool shares = true; for (int y = 0; y < t; y += 3) for (int x = 0; x < w; x += 3) { share = -1; int i = ov::panel_at(x, y, part, &share); if (i >= 0 && i < 6) hits[i][part + 1]++; tabs |= i >= 100 && i < 200 ? 1 << (i - 100) : 0; buttons |= i >= 200 && i < 300 ? 1 << (i - 200) : 0; itself += i == ov::PANEL_ITSELF; if (part == 2 && i >= 0 && i < 6) shares &= share >= 0 && share <= 1; }
        CHECK(tabs == 15); CHECK(buttons == 0b11111010 - 0 || buttons == 0b11111010); CHECK(itself > 50); CHECK(shares); for (int i = 0; i < 6; i++) CHECK(hits[i][1] > 20); for (int i : { 0, 1, 3, 4 }) CHECK(hits[i][0] > 5 && hits[i][2] > 5 && hits[i][3] > 10); CHECK(hits[2][0] > 5 && hits[2][3] == 0); CHECK(hits[5][0] == 0 && hits[5][2] == 0); CHECK(ov::panel_at(3, 3, part) == ov::PANEL_NOTHING); RECT r; CHECK(!ov::panel_field(r)); }
    ov::Panel c; c.title = "\xC3\x89TALONNAGE HDR"; c.field = 0.5f; c.corner = 0; c.lines = { { "LUMINOSIT\xC3\x89 MAXIMALE DE L'\xC3\x89" "CRAN", "1000 nits", 0.6f, true }, { "LUMINOSIT\xC3\x89 DE LA SC\xC3\x88NE", "200 nits", 0.3f, true } }; c.hint = "Montez la valeur jusqu'\xC3\xA0 ce que le signe disparaisse presque dans le champ blanc, puis revenez d'un pas en arri\xC3\xA8re."; c.buttons = { { "Esc", "Retour" }, { "Enter", "Valider" } };
    ov::panel(&c); Picture f = shot(1920, 1080, "calibration"); RECT r{}; CHECK(ov::panel_field(r) && r.right - r.left > 400 && r.bottom - r.top > 200); bool dark = true; for (LONG y = r.top; y < r.bottom && dark; y++) for (LONG x = r.left; x < r.right; x++) dark &= (f.row(y)[x] & 0xFFFFFF) == 0; CHECK(dark); CHECK(ov::panel_at(r.left + 5, r.top + 5, part) == ov::PANEL_ITSELF);
    for (int i = 0; i < 40; i++) c.lines.push_back({ "LINE " + std::to_string(i), "1", 0.5f, true }); c.focus = 39; ov::panel(&c); shot(1280, 720, "many"); bool found = false; for (int y = 0; y < 720; y += 3) for (int x = 0; x < 640; x += 3) found |= ov::panel_at(x, y, part) == 39; CHECK(found);      // the focus is among those that are shown
    p.hidden = true; p.marks.shape = 9 / 16.f; p.marks.note = "Saved: C:\\Users\\Player\\Pictures\\Twisted Metal\\2026-12-25 07.30.00.png"; ov::panel(&p); shot(1920, 1080, "marks"); CHECK(seen.pixels); CHECK(ov::panel_at(1600, 540, part) == ov::PANEL_NOTHING); p.marks.flash = 1; ov::panel(&p); Picture w = shot(640, 360, nullptr); CHECK((w.row(5)[5] & 0xFFFFFF) == 0xFFFFFF);
    ov::panel(&p); ov::performance(1); shot(1280, 720, "with_numbers"); ov::performance(0); ov::panel(nullptr); Picture last = shot(1280, 720, nullptr); CHECK(last.px == nothing.px); CHECK(!ov::panel_field(r));
    std::thread other([&] { for (int i = 0; i < 300; i++) { p.focus = i % 6; ov::panel(i % 7 ? &p : nullptr); Sleep(1); } }); for (int i = 0; i < 300; i++) { ov::View v; ov::cover(1280, 720 + i % 3, v); ov::panel_at(i, i, part); Sleep(1); } other.join(); ov::stop(); ov::panel(&p); ov::panel(nullptr);
    printf("%d checks, %d failed\n", checks, failed); return failed != 0;
}
