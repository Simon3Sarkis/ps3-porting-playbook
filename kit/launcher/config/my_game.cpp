// My Game in the Configuration program (game.h)
#include "game.h"
#include "../src/pc_settings.h"
#include <windows.h>
namespace tmx::rt { void log(const char*, ...) {} }                   // what comes from the runtime writes into the game's log; here is none
namespace tmx::config {
static void rows(const std::filesystem::path&) {                       // rows that mean nothing without another one say so
    pc::grey("upscaling_quality", [] { return std::string(pc::value("upscaling") == "off" ? "Upscaling is off." : ""); }); pc::grey("dlss_preset", [] { return std::string(pc::value("upscaling") == "dlss" ? "" : "Only with DLSS."); });
}
const Game game = { "My Game", L"MyGame.PCPort.Configuration", rows };
}
