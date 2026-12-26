// The menu cursor. Every game brings its own (PLAYER_STANDARD.md, 3.10): launcher/look/cursor.h with make_menu_cursor(), drawn from code. A game without one gets Windows' plain arrow, never another game's: the person the port is for found one in the wrong game (26 December 2026).
#pragma once
#include <rex/ui/menu_cursor.h>
#if defined(TMX_OWN_CURSOR)                                          // launcher/build.py, when the file is there
#include <launcher/look/cursor.h>
#elif !defined(TMX_KIT_LOOK)
namespace tmx::ui { inline rex::ui::MenuCursorStyle make_menu_cursor() { return {}; } }
#else                                                                 // the game whose look the kit's is (launcher/look/owner_said_yes.txt): a bent, sharpened piece of sheet metal with a blood-red edge
namespace tmx::ui {
inline rex::ui::MenuCursorStyle make_menu_cursor() {
    using Layer = rex::ui::MenuCursorLayer; using Points = std::vector<std::array<float, 2>>;
    const Points blade = { { 0, 0 }, { 0.02f, 0.40f }, { 0.055f, 0.43f }, { 0.03f, 0.80f }, { 0.17f, 0.665f }, { 0.235f, 0.70f }, { 0.37f, 1.0f }, { 0.505f, 0.925f }, { 0.375f, 0.62f }, { 0.41f, 0.565f }, { 0.60f, 0.555f }, { 0.335f, 0.315f }, { 0.33f, 0.27f } };
    const Points light = { { 0.045f, 0.10f }, { 0.055f, 0.38f }, { 0.085f, 0.42f }, { 0.07f, 0.70f }, { 0.15f, 0.55f }, { 0.13f, 0.34f } }, scratch = { { 0.17f, 0.25f }, { 0.29f, 0.45f }, { 0.265f, 0.47f }, { 0.40f, 0.86f }, { 0.25f, 0.50f }, { 0.27f, 0.45f } };
    rex::ui::MenuCursorStyle s; auto make = [&](rex::ui::MenuCursorColor top, rex::ui::MenuCursorColor low, float glow) { return std::vector<Layer>{ { blade, 0.03f, glow, 0.015f, 0.02f, { 0, 0, 0, 170 }, { 0, 0, 0, 170 } }, { blade, 0.036f, 0, 0, 0, top, low }, { blade, 0, 0, 0, 0, { 214, 206, 196, 255 }, { 96, 86, 78, 255 } }, { light, 0, 0, 0, 0, { 250, 246, 240, 255 }, { 176, 166, 156, 255 } }, { scratch, 0.004f, 0, 0, 0, { 120, 58, 30, 255 }, { 70, 34, 20, 255 } } }; };
    s.normal = make({ 176, 34, 22, 255 }, { 84, 14, 10, 255 }, 0.10f); s.pressed = make({ 255, 92, 48, 255 }, { 214, 40, 22, 255 }, 0.14f); return s;
}
}
#endif
