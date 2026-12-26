// What the Windows version has and the Steam Deck does not: upscalers. The rows stay in the menu, grey, with the reason
#include "../src/upscale_inner.h"
#include "../src/upscale_menu.h"
#include "../../launcher/src/pc_settings.h"
namespace tmx::rt::menus { void upscale_into(Outside&) { for (const char* k : { "upscaling", "upscaling_quality" }) pc::grey(k, [] { return std::string("Not on the Steam Deck."); }); } }
namespace tmx::rt::gpu::upscale { std::string home; }
