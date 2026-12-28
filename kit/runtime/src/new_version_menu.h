// "Check for updates" in the game's PC settings, SYSTEM, and the small notice in the main menu (rule 3.12). What asks the page: new_version.h; what brings and installs: the setup, after the end of the game
#pragma once
#include "menu_book.h"
namespace tmx::rt::menus {
void updates_into(Outside& o);                                        // behind the other ..._into(): the line on SYSTEM and its page. Without a page in game.txt there is no such line
void updates_tick(bool main_menu);                                    // from the game's thread, in every picture of a menu; main_menu: the player is in the main menu, nothing is asked or shown elsewhere. Asks once after the start, while the row "notify_updates" is on, and says once for each version that there is a new one
}
