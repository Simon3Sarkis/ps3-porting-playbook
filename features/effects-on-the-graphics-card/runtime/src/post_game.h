// The picture effects of the game on the graphics card (post_game.cpp). What rsx.cpp and gcm.cpp call, and what surfaces.cpp gives for it.
#pragma once
#include "gpu.h"
#include <atomic>
#include <string>
namespace tmx::rt::gpu {
void post_start(u8* g); void post_stop();                             // after chip_start and before chip_stop; g: the game's address 0. Does nothing until [picture] effects = gpu (TMX_EFFECTS, or TMX_GPU_POST=1)
bool post_set(const std::string& name, const std::string& value);     // [picture] effects, edges, motion_blur, distance_blur, glow while the game runs, from any thread; false: not one of these or no such value
extern std::atomic<float> post_time;                                  // the time of a picture as a part of 1/30 s, at most 1 (rate.cpp)
bool post_copy(const Blit&);                                          // asked before every scaled copy. true: it is done
float post_view_width();                                               // one player's part of the scene, in the console's pixels
bool post_jobs_empty(); u32 post_pictures();                          // the SPU programs of the effects have nothing to do now; pictures made here so far
// surfaces.cpp: the image that holds this part of memory (bytes: of a pixel) and where in it. write: all of it is going to be written, image_filled must follow; else it is brought up to date. false: there is none
struct ImagePart { Image* image; VkRect2D part; u32 x0, y0, x1, y1; };
bool image_at(Space, u32 offset, u32 pitch, u32 width, u32 height, u32 bytes, bool depth, bool write, ImagePart& out); void image_filled(const ImagePart&);
// Behind the finished picture: signs are drawn on it from here on. light: the scene as light (hdr.h), w x h, layout GENERAL; parts: x0, y0, x1, y1 of it -> x, y, width, height of the place, only when it has another size
void hdr_scene_here(const ImagePart&, VkImageView light, VkImage light_image, u32 w, u32 h, const u32 (*parts)[8], u32 count);
struct Cover; bool hdr_window_picture(const Shown&, u32 width, u32 height, const Cover*, std::vector<u32>& out);
void enlarge(VkImageView, u32 width, u32 height, const u32 (&from)[4], Image& to, VkRect2D area);        // a finished picture that is smaller than its place; the layout is GENERAL
}
