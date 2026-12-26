// HDR: a picture whose lights are really brighter than white. Knows no game. How it works:
//  * The last effect writes the scene twice: as ever in 8 bits (what all others go on working with), and as light without an upper end ("the light picture": RGBA16F, BT.709, the display's code going on above 1 = white).
//  * Where the finished picture comes back to be drawn upon (signs), hdr::scene_here (hdr_window.h) keeps a copy of it and sets its alpha to 1. From there on every draw into it multiplies alpha by what it leaves
//    of the picture beneath (sign_key), so alpha says at the end how much of the scene is still to be seen, and picture - alpha * copy is what the signs have added. So both get their own brightness, and nothing has to be guessed.
//  * On the way to the window shaders/hdr_show.frag puts light picture, signs and what lies over the picture together, brings it into the range of the display and writes HDR10 or scRGB.
//  * A picture without a scene (films, menus without one) is shown at the brightness of the menus.
// A chain of pictures for the window with HDR is only made when the player wants it, Windows has HDR switched on for the display the window is on, and the card offers a format. Whatever is missing: the way for SDR, untouched.
#pragma once
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <mutex>
#include <string>
namespace tmx::rt::hdr {
struct Display { bool known = false, on = false, able = false; float peak = 0, full = 0, least = 0, sdr_white = 0; uint32_t number = 0; };      // of the display the window is on. known: Windows was asked. on: HDR is switched on for it; able: it could be (on is false). Nits; 0: not said. number: counts the answers that differed
#ifdef _WIN32
constexpr bool kAsks = true;                                          // there is somebody to ask (hdr.cpp)
#else
constexpr bool kAsks = false;
#endif
enum Look : uint32_t { FAITHFUL, MIDDLE, STRONG };
struct Wish {                                                         // of the player; any thread writes, the graphics thread reads
    std::atomic<bool> on{ false }; std::atomic<float> peak{ 0 }, scene{ 200 }, menus{ 200 }, black{ 0 }; std::atomic<uint32_t> look{ MIDDLE };      // peak 0: what the display says
};
inline Wish wish; inline std::atomic<bool> active{ false }, offered{ true };       // active: the window gets HDR now. offered: false: the card offers no HDR format although the display has it on
inline bool pretended() { static const bool p = [] { const char* e = std::getenv("TMX_HDR_PRETEND"); return e && *e == '1'; }(); return p; }      // tests: as if the display had HDR of 1000 nits. The window goes on getting SDR formats (its pictures look wrong), so that no driver switches a real display over
struct Seen { std::mutex lock; Display now; }; inline Seen seen; inline Display display() { std::lock_guard l(seen.lock); return seen.now; }
inline std::atomic<uint32_t> refused{ 0 }; inline bool refused_by(const Display& d) { return refused == d.number + 1; }      // the driver would not make the window's chain with HDR for the display with this number (+ 1): not tried again before something about the display is different
inline std::atomic<uint32_t> display_changes{ 0 };                    // grows with every other answer: the window's chain is made anew
inline float peak_first() { const Display d = display(); return d.peak >= 100 ? std::round(std::fmin(std::fmax(d.peak, 250.f), 4000.f) / 10) * 10 : 1000; }
inline float peak() { const float p = wish.peak; return p > 0 ? p : peak_first(); } inline float paper_white() { return wish.scene; }
struct Shine { float more, colour, from, fire; }; inline Shine shine_of(uint32_t look) { return look == FAITHFUL ? Shine{ -0.35f, 0, 0.25f, 0 } : look == STRONG ? Shine{ 1.6f, 0.75f, 0.25f, 2.2f } : Shine{ 0.5f, 0.35f, 0.25f, 1 }; }      // for shine() in colour.glsl: how much steeper the curve gets above white, how much of the colour that an SDR picture would cut off, from where on (parts of white), and how much brighter fire and explosions burn than the game paints them (0: as they are)
inline std::atomic<bool> bare{ false };                               // the scene alone, without signs and menus: while the calibration window is open the menu behind it must not cover the picture
inline std::atomic<int> pattern{ 0 }; inline std::atomic<bool (*)(int (&)[4])> pattern_at{ nullptr };      // what the calibration window wants to have painted in its field: 1 peak, 2 scene, 3 menus, 4 black. pattern_at: where, x0, y0, x1, y1 in pixels of the window; false: nowhere yet
inline bool set(const std::string& name, const std::string& v) {      // [picture] hdr, hdr_peak, hdr_scene, hdr_menus, hdr_black, hdr_look. false: not one of these or no such value
    auto number = [&](std::atomic<float>& to, float least, float most) { char* e = nullptr; const float x = std::strtof(v.c_str(), &e); if (e == v.c_str() || *e || !(x >= least && x <= most)) return false; to = x; return true; };
    if (name == "hdr") { if (v != "0" && v != "1") return false; wish.on = v == "1"; return true; } if (name == "hdr_peak") { if (v == "auto") { wish.peak = 0; return true; } return number(wish.peak, 250, 10000); }
    if (name == "hdr_scene") return number(wish.scene, 80, 500); if (name == "hdr_menus") return number(wish.menus, 80, 500); if (name == "hdr_black") return number(wish.black, 0, 1);
    if (name == "hdr_look") { if (v == "faithful") wish.look = FAITHFUL; else if (v == "middle") wish.look = MIDDLE; else if (v == "strong") wish.look = STRONG; else return false; return true; } return false;
}
inline void from_environment() { for (const char* n : { "hdr", "hdr_peak", "hdr_scene", "hdr_menus", "hdr_black", "hdr_look" }) { std::string v = "TMX_"; for (const char* c = n; *c; c++) v += *c >= 'a' && *c <= 'z' ? (char)(*c - 32) : *c; if (const char* e = std::getenv(v.c_str()); e && *e) set(n, e); } }      // what settings.cpp has read, before the window's first chain is made
// Which of the formats that the card offers for the window (Vulkan's numbers) is the one, -1: none, SDR. HDR10 first: half as many bytes as scRGB, and a window without exclusive full screen goes to the display without another turn.
// On Windows only when Windows has said that HDR is on: drivers offer the formats although it is switched off there, and some would switch the display over by themselves
struct Offer { int format, space; }; constexpr int kHdr10 = 1000104008, kScrgb = 1000104002;
inline int choose(const Offer* f, size_t n, const Display& d, bool wanted, bool asks = kAsks) { if (!wanted || (d.known ? !d.on : asks)) return -1; for (int space : { kHdr10, kScrgb }) for (size_t i = 0; i < n; i++) if (f[i].space == space && (space == kHdr10 ? f[i].format == 64 || f[i].format == 58 : f[i].format == 97)) return (int)i; return -1; }
// ---- hdr.cpp
void watch(void* (*window)());                                        // begins to ask Windows about the display the window is on, on a thread of its own, once a second and only while it matters. Never needed for SDR
std::string why_not();                                                // why the row HDR cannot be used now, one sentence in English; empty: it can
bool hdr_file(const char* path, const void* rgba16f, uint32_t w, uint32_t h, float paper_white, float peak);       // the light picture (rows without gaps) as a PNG of 16 bits with cICP: BT.2020, PQ
}
