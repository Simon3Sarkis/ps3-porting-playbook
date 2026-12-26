// How the setup window looks for a game that brings its own look (launcher/look/look.h with TMX_LOOK_SETUP and make_setup_look): see src/skin.cpp, which paints it, and shared/ui/native_setup.h, which places it
#pragma once
#include <rex/ui/overlay/pause_menu_style.h>
#include <cstdint>
namespace tmx::ui {
struct SetupLook {
    rex::ui::pause_menu::Shapes ground, screen, button, button_lit, shine, pressed, track, bar;      // ground: the whole window; screen: on it, the part with the contents. button_lit: chosen, and the main button; shine, pressed: laid over it
    float width = 700, margin = 60, above = 40, below = 36, reach = 0, font_size = 1; bool capitals = true;      // see Skin
    uint32_t text, text2, off, head, head2, link, line, on_button, on_main, success, caution, error;             // 0xRRGGBB
};
}
