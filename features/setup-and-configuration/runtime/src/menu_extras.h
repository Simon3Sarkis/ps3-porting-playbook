// Two pages behind SYSTEM: saved games from RPCS3, and "save a report". What they say and do; menu_book.cpp shows them like its own (struct More)
#pragma once
#include "menu_book.h"
#include <filesystem>
namespace tmx::rt::menus {
void extras_into(Outside& o, const std::filesystem::path& user, bool set_up);      // user: the folder user of the port. set_up: the setup has been here, so it is known where RPCS3 is
}
