#pragma once
#include <string>
#include <windows.h>
namespace tmx::ui {
HCURSOR menu_cursor(float height, bool pressed);                      // the port's own pointer (overlay/cursor.h)
std::string resource(int id);                                         // a file inside the program (resources.h)
}
