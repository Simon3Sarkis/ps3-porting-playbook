// What the renderer asks the photo mode (photo_card.cpp). While that is shut there is nobody to ask: one look at a pointer in each place, and every picture is as without it. The tests of the renderer need no other file of it.
#pragma once
#include "gpu.h"
#include <atomic>
namespace tmx::rt::photo {
using u32 = uint32_t;
struct Lens { bool own = false; float focus = 0, circle = 0, most = 0; bool sharp = false, plain = false, edges = true; float exposure = 0, of = 0, look = 0; };      // own: our own unsharpness: focus in the renderer's measure (1 / (depth * x + y)), circle and most in the console's pixels. sharp: none at all. plain: no motion blur. edges: false: they are not smoothed, the picture is put together from parts of a pixel. exposure: above 0: this one, not what the game has worked out. of, look: this is one of so many looks at the same point, for the unsharpness (post_photo_soft.comp); 0: there is only one
struct Hooks {                                                        // all on the graphics thread
    void (*flat)(const gpu::State&);                                   // the scene of this picture is complete: what is drawn over it from here on are signs and menus
    bool (*skips)(const gpu::State&, bool clears);                                 // this draw or clear is not wanted
    void (*flip)(const gpu::Shown&);                                  // before a picture is shown
    void (*scene)(gpu::Image& depth, const VkRect2D& part, u32 set);  // the scene of the next picture has been drawn; the renderer keeps it in set 0 or 1
    Lens (*lens)(u32 set, float to_z, float add_z, float far_, float exposure);       // for the picture that is made of this set. far_: how long 1 of the measure 1 / (depth * to_z + add_z) is
    void (*next)();                                                   // everything of that scene is kept: how the next one is shifted (upscale::shake)
    bool (*holds)();                                                  // the exposure must not move now
};
inline std::atomic<const Hooks*> hooks{ nullptr }; inline std::atomic<float> mips{ 0 };      // mips: how much finer the steps of the scene's textures have to be
constexpr u32 kFlat = 0x50484F54;                                     // in the queue, for method 0x100, which does nothing on the chip: here ends the scene
}
