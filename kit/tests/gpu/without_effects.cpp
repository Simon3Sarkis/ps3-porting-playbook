// The test of rsx.cpp has no surfaces of its own, so the picture effects (post_game.cpp) stay out of it: every copy goes the ordinary way. They have their own tests: effects_a.py, effects_b.py
#include "post_game.h"
#include "moves.h"
namespace tmx::rt::gpu { bool post_copy(const Blit&) { return false; } void post_stop() {} void pictures_out() {} float post_view_width() { return 1280; } bool of_the_scene(const Bound&) { return false; } void fill_image(const Bound&, float&, float&) {} bool scene_two_samples; Image* scene_depth; float scene_view[8];      // surfaces.cpp has them otherwise
void vertex_place(const State&, VertexPlace&) {} void moves_seen_first(VertexPart*) {} void moves_forget() {} bool hdr_tracks(const Image*) { return false; } bool hdr_filter(const Bound&, VkImageView, Image*&, VkDescriptorImageInfo&) { return false; } void hdr_filtered(bool) {} }      // pictures_out: surfaces.cpp
