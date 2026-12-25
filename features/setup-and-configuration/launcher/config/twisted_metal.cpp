// Twisted Metal in the Configuration program (game.h). The game itself knows more about the graphics card (runtime/src/upscale_menu.cpp); what can only be known there is left to it, and the row says so.
#include "game.h"
#include "../src/pc_settings.h"
#include "../../runtime/src/sound_device.h"
#include "../../runtime/src/upscale_files.h"
#include <cstring>
#include <dxgi.h>
#include <windows.h>
namespace tmx::rt { void log(const char*, ...) {} }                   // sound_device.cpp and upscale_files.cpp write into the game's log; here is none
namespace tmx::config {
using std::string; namespace up = rt::gpu::upscale;
static bool has_card(UINT vendor) {                                   // is there a card of this maker at all?
    static const std::vector<UINT> v = [] { std::vector<UINT> v; IDXGIFactory1* f = nullptr; if (SUCCEEDED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), (void**)&f))) { IDXGIAdapter1* a = nullptr; for (UINT i = 0; f->EnumAdapters1(i, &a) == S_OK; i++) { DXGI_ADAPTER_DESC1 d; if (SUCCEEDED(a->GetDesc1(&d))) v.push_back(d.VendorId); a->Release(); } f->Release(); } return v; }(); for (UINT x : v) if (x == vendor) return true; return false;
}
static bool here(up::Maker m) {                                       // are its files there? By their sizes: the game looks at every byte before it uses them
    const up::Pack* p = up::pack(m); if (!p) return true; const std::wstring d = up::folder_of(*p); if (GetFileAttributesW((d + up::kGoing).c_str()) != INVALID_FILE_ATTRIBUTES) return false;
    for (auto& f : p->files) { WIN32_FILE_ATTRIBUTE_DATA a; if (!GetFileAttributesExW((d + std::wstring(f.name, f.name + strlen(f.name))).c_str(), GetFileExInfoStandard, &a) || ((uint64_t)a.nFileSizeHigh << 32 | a.nFileSizeLow) != f.bytes) return false; } return true;
}
static bool effects() { return pc::value("gpu_effects") == "gpu"; } static bool on() { return pc::value("upscaling") != "off" && effects(); }
static string closed(const string& maker) {                           // why it cannot be chosen, the words of the game's own menu
    if (maker == "off") return {}; if (!effects()) return "Needs \"Effects on the graphics card\"."; const up::Maker m = maker == "fsr4" ? up::FSR4 : maker == "dlss" ? up::DLSS : maker == "xess" ? up::XESS : up::FSR3;
    if (m == up::DLSS && !has_card(0x10DE)) return "Needs a GeForce RTX card."; if (m == up::FSR4 && !has_card(0x1002)) return "Needs a Radeon RX 6000 or newer."; return here(m) ? "" : "Not here yet. It is downloaded in the game: PC SETTINGS, GRAPHICS.";
}
static void rows(const std::filesystem::path& user) {
    const std::u8string home = (user / "upscalers").u8string(); up::home.assign(home.begin(), home.end());
    pc::dress("upscaling", [](pc::Row& r) { for (auto& c : r.choices) { c.unavailable = closed(c.value); if (c.unavailable.empty() && c.value != "off" && c.value != "fsr3") c.tip = "The game checks whether this card can run it. If not, FSR 3 runs instead."; } });
    pc::dress("upscaling_quality", [](pc::Row& r) {                   // two steps are Intel's alone; the others take "Quality" for them. The sizes stand in the game's menu
        if (pc::value("upscaling") == "xess") return; const auto word = [&](int i) { return i >= 0 && i < (int)r.choices.size() ? r.choices[(size_t)i].value : string("quality"); }; const string now = word(r.index), own = word(r.original); std::erase_if(r.choices, [&](auto& c) { return c.value.starts_with("ultra_quality") && c.value != now; });
        for (int i = 0; i < (int)r.choices.size(); i++) { if (r.choices[(size_t)i].value == now) r.index = i; if (r.choices[(size_t)i].value == own) r.original = i; } });
    pc::grey("upscaling_quality", [] { return on() ? string() : string("Only while \"Upscaling\" is on."); });
    pc::hide("dlss_preset", [] { return pc::value("upscaling") != "dlss"; }); pc::grey("dlss_preset", [] { return on() ? string() : string("Only while \"Upscaling\" is on."); });
    for (const char* k : { "supersampling", "antialiasing" }) pc::grey(k, [] { return on() ? string("Upscaling does this now.") : string(); });
    std::vector<pc::Choice> v; for (auto& d : rt::sound_devices()) v.push_back({ d.name, d.id, "Only this one. When it is not there, Windows' choice takes its place.", "" }); pc::set_choices("sound_device", 1, std::move(v), { "Not connected", "", "The chosen output is not there: Windows' choice plays until it is back.", "" });
}
const Game game = { "Twisted Metal", L"TwistedMetal.PCPort.Configuration", rows };
}
