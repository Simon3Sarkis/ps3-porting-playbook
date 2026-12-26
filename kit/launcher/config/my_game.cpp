// My Game in the Configuration program (game.h)
#include "game.h"
#include "../src/pc_settings.h"
#include <windows.h>
namespace tmx::rt { void log(const char*, ...) {} }                   // what comes from the runtime writes into the game's log; here is none
namespace tmx::config {
static void rows(const std::filesystem::path&) { pc::grey("upscaling", [] { return std::string("Not in this test version. DLSS, FSR and XeSS come with the next one."); }); }
const Game game = { "My Game", L"MyGame.PCPort.Configuration", rows };
}
