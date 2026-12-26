// The page TROPHIES in PC SETTINGS: all trophies of the game, earned ones with their day, secret ones as secret. What it says and does; menu_book.cpp shows it like its own pages (struct More), and the picture of the chosen one lies beside it (player.cpp).
#pragma once
#include "menu_book.h"
namespace tmx::rt::menus {
void trophies_into(Outside& o);                                       // behind extras_into() and upscale_into()
}
#include <memory>
namespace tmx::rt { namespace trophies { struct Card; } namespace menus { std::shared_ptr<const trophies::Card> trophy_beside(double seconds); } }      // what lies beside the page now, null: nothing. seconds: seconds() of the runtime
