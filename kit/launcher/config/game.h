// What the Configuration program (config.cpp) has to be told about a game. The next game brings this, its icon and texts (config.rc), and its table of settings (src/options.cpp); everything else is the same for all of them.
#pragma once
#include <filesystem>
namespace tmx::config {
struct Game {
    const char* name;                                                 // "Twisted Metal": the window is called "Twisted Metal Configuration"
    const wchar_t* id;                                                // for Windows' taskbar
    void (*rows)(const std::filesystem::path& user);                  // once at the start: greys, lists and closed choices (pc_settings.h) that this program can find out by itself. user: the folder of settings.ini
};
extern const Game game;
}
