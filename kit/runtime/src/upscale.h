// Upscaling by the makers' own programs: FSR 3 (built in), FSR 4, DLSS, XeSS (files that the player fetches). The 3D scene is drawn smaller and each time a little shifted; the upscaler makes the large picture out of it and of what
// it remembers of the pictures before. Who gives it what: passes_up.cpp; when: post_game.cpp. The signs are drawn on top later, at full size.
#pragma once
#include <atomic>
#include <cstdint>
#include <string>
#include <vector>
#include "vk.h"
namespace tmx::rt::gpu::upscale {
using u32 = uint32_t;
enum Maker : uint32_t { OFF, FSR3, FSR4, DLSS, XESS, MAKERS };
struct Step { const char *word, *name; double ratio; };                // for settings.ini; the maker's own name; how many times fewer pixels across and down, the maker's own number
int steps(Maker, const Step*& list);                                   // from the finest to the fastest
struct Model { const char *word, *name; uint32_t number; };           // the makers' own neural networks where one can choose (NVIDIA: "presets"): for settings.ini, the maker's name, the maker's number. The first is the maker's own choice
struct Truth { char model = 0; bool forced = false; }; Truth model_now();      // what the maker itself says: the letter of the preset that makes the picture, 0: not known; forced: NVIDIA's app or driver has set it, whatever we ask for
int models(Maker, const Model*& list);                                 // 0: this maker has no choice
struct Choice { Maker maker = OFF; uint32_t step = 0, model = 0; bool operator==(const Choice&) const = default; };
bool set(const std::string& name, const std::string& value);           // [picture] upscaling = off, fsr3, fsr4, dlss, xess and upscaling_quality = one of the words, dlss_preset = one of the models, from any thread. false: no such value
extern std::atomic<bool> effects;                                       // post_game.cpp: the graphics card makes the effects. Without that no upscaler gets anything to work on
void rest(bool);                                                       // the photo mode takes a picture: none until it is over, what was chosen stays chosen
Choice wanted(), now();                                                // what the player asked for, and what is used: another one when that one cannot be had here (why_not says why)
Maker running();                                                       // what really made the last picture: not what was chosen, when that cannot be used here
bool card_can(Maker);                                                  // is it a card for this maker, whatever else may be missing?
bool can(Maker); const char* why_not(Maker);                           // on this PC, now. why_not: a word for the menus (menu_texts.cpp), nullptr when it can: "absent" (not in this build), "offer" (AMD's own files do not offer FSR 4 for this card and driver), "refused" (the driver does not make a device with what it needs), "going" (its files are taken away at the next start), "linux" (its maker has it for Windows only), "card" (another card is needed), "files" (they are not there), "restart" (they came while the program ran), "driver", "broken", "effects" (the effects must run on the graphics card)
void render_size(Choice, uint32_t w, uint32_t h, uint32_t& rw, uint32_t& rh);      // for a picture of w x h, by the maker's own rule
double ratio_now();                                                    // surfaces.cpp: the scene is that much smaller. 0: no upscaler
double rounding_now();                                                 // what is added before the size is cut off to whole pixels
bool fits(Choice, uint32_t scene_w, uint32_t scene_h, uint32_t w, uint32_t h);      // is the scene of the size that this choice wants? Not yet for a moment after a change
float mip_bias(double ratio);                                          // for the textures of the scene
extern std::string home;                                               // the folder for the files that the player fetches; set before the card is started (TMX_UPSCALERS wins)
// ---- the graphics thread only
bool take_back(int result);                                            // the device could not be made with what before_device() added: true: once more, the makers who wished something are off now ("refused")
void before_device(VkInstance, VkPhysicalDevice, std::vector<const char*>& extensions, VkPhysicalDeviceFeatures2& chain);      // surfaces.cpp: what the makers want switched on
inline void (*before_idle)() = nullptr;                               // surfaces.cpp: before the card is waited for, no other thread may be inside a call on one of its queues (the one that shows kept pictures)
void devices(VkInstance, VkPhysicalDevice, VkDevice); void stop();     // after the device is there; before it goes
struct Shake { float x, y; };                                          // in pixels of the scene: how far the picture is shifted, right and down
void shake_next(bool on, uint32_t render_w, uint32_t out_w);           // for the scene that is drawn next. off: not shifted
extern Shake shake;
struct Picture { VkImage image; VkImageView view; VkFormat format; uint32_t w, h; };
struct Work {                                                          // one view of one picture. The inputs are in SHADER_READ_ONLY_OPTIMAL, `out` in GENERAL, and stay so
    VkCommandBuffer cb; Choice choice; uint32_t view; Picture colour, depth, moves, mask, out; Shake shake; float ms, near_, far_, angle, exposure; bool forget;      // choice: what was chosen when the picture began; the menus may change it in the middle, and then the next picture has to wait for the card first (run() in post_game.cpp: drop()). moves: pixels of the scene from here to where it was. ms: since the last picture. angle: of the view, up and down, radians. exposure: what the light is multiplied by later
};
bool work(const Work&);                                                // false: it could not; it is off from now on, and the log says why
void drop();                                                           // the sizes or the views have changed: the card is done with everything
}
