// The first page of the setup: one folder is chosen, and it shows what of the game is in it. The texts and the rules of it, without the window (shared/ui/native_setup.h draws) and without the installing (app.cpp).
#pragma once
#include "finder.h"
#include "../shared/ui/native_setup.h"
namespace tmx::ui {
namespace setup = rex::ui::setup;
constexpr bool kPlaysWithoutUpdate = false;                           // when the port can run version 1.00: true, and the page offers it where the update is missing (setup::DiscSlot::without). Until then nothing is said about it
setup::DiscCheck as_check(const Found&);
void fill_page(setup::Options&, const std::vector<fs::path>& beside);      // the three lines Game, Update and RPCS3, their checks, the search and the pictures. beside: where RPCS3 may lie, besides the usual places
std::string together(const Found& update, const Decrypted&);          // why these do not go together, though each is right by itself; empty = they do
bool fill_choices(setup::Choices&, const fs::path& folder, const std::vector<fs::path>& beside, std::string& said, std::vector<std::string>& why);      // the same search without a window, for --prepare --folder: fills what is still empty. why: for each of the three what is wrong, empty where something was found
}
