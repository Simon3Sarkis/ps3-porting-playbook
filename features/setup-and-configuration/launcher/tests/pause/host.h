// What the checks of our other ports' pause menu (checks.cpp, scenes.*, taken over unchanged but for the list of styles) need, on this port's drawing.
#pragma once
#include <string>
#include <imgui.h>
#include <ui/overlay/pause_menu_draw.h>
#include <ui/overlay/pause_menu_state.h>
#include "src/raster.h"
class Host {
public:
    Host(); ~Host(); int Frame(rex::ui::pause_menu::State&, rex::ui::pause_menu::Painter&, int width, int height, double now, tmx::ui::Picture* onto = nullptr);      // the number of corners drawn
    tmx::ui::Drawer drawer; ImFont *normal = nullptr, *strong = nullptr;
};
int RunChecks(Host&);
