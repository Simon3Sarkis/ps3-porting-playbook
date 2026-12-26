// The look of the Configuration program (config/) and of the performance overlay: black going into dried blood, sheet metal with torn edges, off-white block capitals, the focus a torn
// strip of red paint. Everything is made from polygons in this file; nothing of the game is in it. Same form as the style files of our other ports.
#pragma once
// A game brings a look of its own with the folder launcher/look (PLAYER_STANDARD.md, 3.10): look.h with the same names as below, colours.h for the messages (runtime/src/player.cpp), title.ttf for the lettering and its licence
#ifdef TMX_OWN_LOOK                                                  // launcher/build.py, when the folder is there
#include <launcher/look/look.h>
#else
#include <rex/ui/overlay/pause_menu_style.h>
#include <rex/ui/overlay/perf_overlay.h>
#include <cstdint>
#include <vector>
namespace tmx::ui {
struct Chance { uint32_t s; float operator()() { s = s * 1664525u + 1013904223u; return float(s >> 8) / 16777216.0f; } };
// A strip torn out by hand: long shallow waves above and below, splinters at both ends. `bite`: how deep the tears go
inline std::vector<rex::ui::pause_menu::Point> torn(uint32_t seed, float out, float bite, float ends) {
    using namespace rex::ui::pause_menu; Chance r{ seed * 7919u + 3u }; std::vector<Point> p; const int n = 15;
    for (int i = 0; i <= n; i++) p.push_back({ At((float)i / n, i == 0 ? -out : i == n ? out : 0), Near(-out + bite * (i % 3 == 1 ? r() : 0.35f * r())) });
    for (int i = 0; i < 4; i++) p.push_back({ Far(out + (i % 2 ? -ends * (0.3f + 0.7f * r()) : ends * 0.35f * r())), At(0.16f + 0.22f * i) });
    for (int i = n; i >= 0; i--) p.push_back({ At((float)i / n, i == 0 ? -out : i == n ? out : 0), Far(out - bite * (i % 4 == 2 ? r() : 0.35f * r())) });
    for (int i = 3; i >= 0; i--) p.push_back({ Near(-out + (i % 2 ? ends * (0.3f + 0.7f * r()) : -ends * 0.35f * r())), At(0.16f + 0.22f * i) });
    return p;
}
// A piece of sheet metal: straight edges, cut corners, a few dents
inline std::vector<rex::ui::pause_menu::Point> sheet(uint32_t seed, float out, float cut) {
    using namespace rex::ui::pause_menu; Chance r{ seed * 104729u + 11u }; std::vector<Point> p{ { Near(cut - out), Near(-out) } }; auto side = [&](int which, int n) { for (int i = 1; i < n; i++) { float at = (i + 0.6f * (r() - 0.5f)) / n, in = (r() < 0.25f ? 5.0f * r() : 1.2f * r()) - out; if (which >= 2) at = 1 - at; p.push_back(which == 0 ? Point{ At(at), Near(in) } : which == 1 ? Point{ Far(-in), At(at) } : which == 2 ? Point{ At(at), Far(-in) } : Point{ Near(in), At(at) }); } };
    side(0, 9); p.push_back({ Far(out), Near(-out) }); side(1, 7); p.push_back({ Far(out), Far(out - cut) }); p.push_back({ Far(out - cut), Far(out) }); side(2, 9); p.push_back({ Near(-out), Far(out) }); side(3, 7); p.push_back({ Near(-out), Near(cut - out) }); return p;
}
inline constexpr uint32_t kGround = 0xFF120C0B, kNote = 0xFFE2ECF2;       // behind the window of the Configuration program; its line about unsaved changes (0xAABBGGRR)
inline rex::ui::PauseMenuStyle make_pause_style() {
    using namespace rex::ui::pause_menu; PauseMenuStyle s; s.uppercase = true; auto& l = s.layout; l.row_height = 62; l.row_gap = 5; l.row_padding = 34; l.title_top = 78; l.title_height = 86; l.rows_top = 226; l.panel_top = 196; l.panel_gap = 66; l.panel_padding = 40; l.setting_gap = 4; l.footer_bottom = 34; l.focused_shift = 10;
    constexpr Color bone = 0xF2ECE2FF, dim = 0xB9B0A6FF, black = 0x000000E0, hot = 0xFF4A2CFF;
    s.title = { 58, bone, black, 3, 4 }; s.row = { 26, 0xDED6CAFF, black, 2, 2 }; s.row_focused = { 29, 0xFFFFFFFF, 0x1A0000FF, 2, 3 }; s.row_open = { 26, 0xFFC9B4FF, black, 2, 2 }; s.panel_title = { 31, bone, black, 2, 2 }; s.help = { 19, 0xE2DACFFF, black, 1, 1 };
    s.tab = { 18, dim, black, 1, 1 }; s.tab_open = { 19, 0xFFFFFFFF, black, 1, 2 }; s.setting = { 19, 0xDED6CAFF, black, 1, 1 }; s.setting_focused = { 19, 0xFFFFFFFF, 0x1A0000FF, 1, 2 }; s.value = { 18, 0xDED6CAFF, black, 1, 1 }; s.value_focused = { 18, 0xFFFFFFFF, 0x1A0000FF, 1, 2 }; s.restart = { 11, 0xE59A54FF }; s.restart_focused = { 11, 0xFFE0C0FF, 0x1A0000FF, 1, 1 };
    s.box_title = { 32, bone, black, 2, 2 }; s.box_text = { 19, 0xE2DACFFF, black, 1, 1 }; s.button = { 22, 0xDED6CAFF, black, 1, 1 }; s.button_focused = { 23, 0xFFFFFFFF, 0x1A0000FF, 1, 2 }; s.footer = { 17, 0xE2DACFFF, black, 1, 1 };
    s.scrim = { Fill({}, Down(0x07040498, 0x140404C4)), Radial({ { -0.3f, 0, true }, { -0.2f, 0, true }, { 0.5f, 0, true }, { 1.2f, 0, true } }, 0x6A100A68), Radial({ { 0.55f, 0, true }, { 0.5f, 0, true }, { 1.4f, 0, true }, { 1.5f, 0, true } }, 0x5A1C0A54), Fill({ WindowNear(), WindowNear(), WindowFar(), { 0.30f, 0, true } }, Down(0x000000B8, 0x00000000)) };
    s.title_part = { Polygon({ { Near(-4), Far(2) }, { Near(130), Far(-1) }, { Near(330), Far(3) }, { Near(520), Far(0) }, { Near(560), Far(5) }, { Near(400), Far(8) }, { Near(210), Far(6) }, { Near(60), Far(9) }, { Near(-10), Far(7) } }, Across(0xB4181AFF, 0x5A0E0EFF)), Stroke({ { Near(590), Far(4) }, { Near(650), Far(1) } }, Flat(0x8A1414C0), 3, 0.9f) };
    const auto metal = [](uint32_t seed, float out) { return Shapes{ Polygon(sheet(seed, out + 6, 24), Flat(0x00000098)), Polygon(sheet(seed, out, 20), Down(0x6B5A4EFF, 0x2A211DFF)), Polygon(sheet(seed, out - 2.5f, 19), Down(0x2B2522F6, 0x141110F8)), Specks(sheet(seed, out - 8, 24), Down(0x7A3A1A50, 0x54260E70), 70, 15, seed + 1), Specks(sheet(seed, out - 8, 24), Down(0x00000070, 0x00000090), 90, 10, seed + 2), Stroke({ { Far(-190), Near(14 - out) }, { Far(-120), Near(19 - out) }, { Far(-34), Near(15 - out) } }, Flat(0xC9B8A830), 2, 0.9f), Stroke({ { Near(26), Far(out - 40) }, { Near(60), Far(out - 22) }, { Near(150), Far(out - 17) } }, Flat(0xC9B8A824), 2, 0.9f) }; };
    s.column = metal(3, 26); s.help_panel = metal(5, 0); s.settings_panel = metal(8, 0); s.box = metal(12, 0); s.box_scrim = { Fill({}, Flat(0x000000B4)) };
    const auto paint = [](uint32_t seed, float bite, float ends) { return Shapes{ Polygon(torn(seed, 7, bite, ends), Flat(0x00000090)), Polygon(torn(seed, 3, bite, ends), Across(0x5E0A0CFF, 0x3A0808FF)), Polygon(torn(seed + 1, 0, bite, ends), Across(0xCE1D1CFF, 0x8E1413FF)), Specks(torn(seed + 1, -6, bite, ends), Across(0x4A0808A0, 0x2A060690), 26, 9, seed), Specks(torn(seed + 1, -6, bite, ends), Across(0xFF8A7048, 0xFF8A7020), 14, 6, seed + 9) }; };
    s.row_focused_part = paint(21, 9, 22); s.row_part = { Fill({ Near(26), Far(1), Far(-26), Far(2) }, Across(0xF2ECE226, 0xF2ECE206)) }; s.row_open_part = { Polygon(torn(33, 0, 9, 22), Across(0x5E1412FF, 0x3A0E0EFF)) };
    s.tabs_part = { Fill({ Near(0), Far(-1), Far(0), Far(1) }, Across(0x8A6A54C0, 0x4A352830)) }; s.tab_open_part = { Polygon({ { Near(2), Far(-5) }, { At(0.4f), Far(-3) }, { Far(-6), Far(-6) }, { Far(0), Far(0) }, { At(0.6f), Far(2) }, { Near(0), Far(1) } }, Across(0xD8201EFF, 0x981614FF)) };
    s.setting_part = { Fill({}, Across(0x00000058, 0x00000038)) }; s.setting_focused_part = { Polygon(torn(41, 1, 5, 9), Across(0xC21C1AF4, 0x801211F0)) }; s.settings_help = { Fill({}, Flat(0x00000070)) };
    s.button_part = { Polygon(sheet(51, 0, 9), Down(0x6B5A4EFF, 0x3A2E28FF)), Polygon(sheet(51, -2, 8), Down(0x3A322DFF, 0x241E1BFF)) }; s.button_focused_part = paint(61, 6, 10); s.footer_part = { Fill({ WindowNear(), Near(-22), WindowFar(), WindowFar() }, Down(0x00000000, 0x000000C0)) };
    s.arrow = 0xB9B0A690; s.arrow_focused = 0xFFFFFFFF; s.track = 0xF2ECE224; s.track_focused = 0x00000068; s.mark = 0xC4302AFF; s.mark_focused = 0xFFE6D6FF; s.scroll_track = 0x00000080; s.scroll_thumb = 0xB8241FFF; s.key_fill = 0xDED6CAFF; s.key_edge = 0x5A4A40FF; s.key_text = 0x1A1412FF; s.pad_fill = 0x171313FF; s.pad_edge = 0xB9A89880; (void)hot; return s;
}
inline rex::ui::perf_overlay::Theme make_perf_theme() {
    rex::ui::perf_overlay::Theme t; t.box = 0x0E0B0AD0; t.border = 0xB41C1AFF; t.text = 0xF2ECE2FF; t.label = 0xC0B4A8FF; t.graph_line = 0xF2ECE2FF; t.graph_fill = 0xB41C1A60; t.graph_target = 0xF2ECE250; t.graph_spike = 0xFF6A30FF; t.text_size = 24; t.small_text_size = 18; t.border_width = 1.5f; t.uppercase = true; t.corner = 0; return t;
}
}
#endif
