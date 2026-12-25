// PC SETTINGS and EXIT GAME in the game's own menus (OPTIONS, the main menu, the pause menu), drawn and moved by the game itself.
// menu_book: what the pages say and do; menu_movie: the new page in the game's Flash movie; here: how both get into the running game.
#pragma once
#include <string>
namespace tmx::rt::menus {
void start(bool window);                                              // main.cpp, after the program is loaded and the window's hooks are set, before the first thread runs. TMX_MENUS=0: the game's menus stay as they are
bool file(const std::string& guest, std::wstring& out);               // host_path: the changed movie instead of the one that would be read (after buttons_file)
}
