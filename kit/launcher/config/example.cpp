// An example: what a game says to the Configuration program (game.h). A real game has its own config.rc and one file like this in GAME/launcher/config, with includes "config/game.h" and "pc_settings.h"; then these two are not used
#include "game.h"
#include "../src/pc_settings.h"
#include <dxgi1_6.h>
#include <windows.h>
namespace tmx::rt { void log(const char*, ...) {} }                   // what comes from the runtime writes into the game's log; here is none
namespace tmx::config {
static bool hdr_display() {                                            // has Windows HDR switched on for one of the displays?
    bool on = false; IDXGIFactory1* f = nullptr; if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), (void**)&f))) return false; IDXGIAdapter1* a = nullptr;
    for (UINT i = 0; f->EnumAdapters1(i, &a) == S_OK; i++) { IDXGIOutput* o = nullptr; for (UINT k = 0; a->EnumOutputs(k, &o) == S_OK; k++) { IDXGIOutput6* x = nullptr; DXGI_OUTPUT_DESC1 d{}; if (SUCCEEDED(o->QueryInterface(__uuidof(IDXGIOutput6), (void**)&x)) && SUCCEEDED(x->GetDesc1(&d))) on |= d.ColorSpace == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020; if (x) x->Release(); o->Release(); } a->Release(); } f->Release(); return on;
}
static void rows(const std::filesystem::path&) {                       // rows that mean nothing without another one say so
    pc::grey("upscaling_quality", [] { return std::string(pc::value("upscaling") == "off" ? "Upscaling is off." : ""); }); for (const char* k : { "hdr_peak", "hdr_scene", "hdr_menus", "hdr_black", "hdr_look" }) pc::grey(k, [] { return std::string(pc::value("hdr") == "0" ? "HDR is off." : ""); });
    static const bool display = hdr_display(); if (!display) pc::dress("hdr", [](pc::Row& r) { r.help = "Windows has HDR switched off for every display right now: Settings, System, Display, HDR. Until it is on there, the picture stays as it is."; });
    pc::grey("dlss_preset", [] { return std::string(pc::value("upscaling") == "dlss" ? "" : "Only with DLSS."); });
}
const Game game = { "Example", L"Example.PCPort.Configuration", rows };
}
