// The game's own look for the setup window (shared/ui/native_setup.h: Skin). A game's launcher/look/look.h may bring make_setup_look (TMX_LOOK_SETUP); without it the window looks like Windows.
#pragma once
#include "sources.h"
#include "../shared/ui/native_setup.h"
namespace tmx::ui {
// user: where the pictures out of the player's copy are kept (data/user), or empty; disc: the player's copy, a folder or an image, or empty. A moment (up to a second when they are read for the first time), any thread
void skin_from(const fs::path& home, const fs::path& user, const fs::path& disc);
std::shared_ptr<const rex::ui::setup::Skin> skin_now();                // null: there is none
}
