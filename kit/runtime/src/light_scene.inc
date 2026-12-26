// Part of surfaces.cpp, for a game whose scene is a target of 1280x720 with two samples a pixel (scene_two_samples): light above white for HDR (hdr.h), and the player's colours (colour.h).
// Such a game draws its scene in 8 bits: what is brighter than white is cut off there, though its programs work it out. While HDR or a colour is wanted, the scene is drawn into a picture with floats that lies beside the game's own (`side`). The game's own gets
// the same with the light cut off before anybody looks at it, so everything the game does with it stays as it was. The two draws that take the light on are made a second time by rsx.cpp, from light to light, by the game's own programs:
//   1. two samples become one (side -> single), in the place where the finished picture is made      2. the glow, laid over it by blending (onto single, or onto `large` behind an upscaler)
// The first draw behind 1 is the glow or there is none (loading, some menus). Then come the signs, and before the first of them light_finish() ends it.
// Then light_look.frag puts in the player's colours; for HDR the result is the light picture of hdr_window.h, for SDR it goes into the game's picture. With neither wanted nothing of this happens.
static bool light_wanted() { return scene_two_samples && (hdr::active || colour::numbers().any || colour::black() != 0); }
static bool light_image(Surface& l, const Surface& like, u32 w, u32 h) {
    (Place&)l = like; l.scale = like.scale; l.form = like.form; l.aa_x = like.aa_x; l.aa_y = like.aa_y; if (l.image && l.width == w && l.height == h) return true; if (l.image) retire(l, l.kept); (Image&)l = {}; l.kept = {}; VkImageCreateInfo c{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO }; c.imageType = VK_IMAGE_TYPE_2D; c.format = VK_FORMAT_R16G16B16A16_SFLOAT; c.extent = { w, h, 1 }; c.mipLevels = c.arrayLayers = 1; c.samples = VK_SAMPLE_COUNT_1_BIT;
    c.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT; if (!make_image(l, l.kept, c)) { (Image&)l = {}; if (lit_scene.told++ < 3) log("graphics: no memory for the scene's light"); return false; } l.view = make_view(l, VK_IMAGE_ASPECT_COLOR_BIT, {}, VK_IMAGE_VIEW_TYPE_2D, l.format); return true;
}
static void light_drop() { lit_scene.of = lit_scene.from = lit_scene.now = nullptr; lit_scene.pending = lit_scene.done = false; for (Surface* l : { &lit_scene.side, &lit_scene.single, &lit_scene.large, &lit_scene.look }) { if (l->image) retire(*l, l->kept); (Image&)*l = {}; l->kept = {}; } }
static void light_stop() { light_drop(); for (VkPipeline& p : lit_scene.to) { if (p) vkDestroyPipeline(device.device, p, nullptr); p = VK_NULL_HANDLE; } if (lit_scene.layout) vkDestroyPipelineLayout(device.device, lit_scene.layout, nullptr); lit_scene.layout = VK_NULL_HANDLE; }
static void light_copy(Surface& a, Surface& b) { const Stretch e{ {}, { 1, 1 }, {}, { (float)a.width, (float)a.height }, { (float)a.width, (float)a.height } }; stretch(a, e, false, b, { {}, { b.width, b.height } }, false); }
static void light_flush() { if (!lit_scene.pending) return; lit_scene.pending = false; if (lit_scene.of) light_copy(lit_scene.side, *lit_scene.of); }      // the game's own picture gets what was drawn, without what is brighter than white
static bool light_begin(Surface& a, bool anew) {                       // the game draws its scene into a: true, and it goes into lit_scene.side
    if (lit_scene.of != &a) light_flush(); const bool again = lit_scene.of == &a && lit_scene.begun == frame && lit_scene.side.width == a.width && lit_scene.side.height == a.height; if (!light_image(lit_scene.side, a, a.width, a.height)) return false; lit_scene.side.bound = bind_count; lit_scene.of = &a; lit_scene.pending = true; if (again) return true; lit_scene.begun = frame; lit_scene.from = lit_scene.now = nullptr; lit_scene.done = false; if (!anew) light_copy(a, lit_scene.side); return true;
}
static void light_gone(const Surface* s) { if (lit_scene.of == s) { lit_scene.of = nullptr; lit_scene.pending = false; } if (lit_scene.from == s) lit_scene.from = nullptr; }
static void light_picture() {                                          // a picture is over
    light_flush(); lit_scene.from = lit_scene.now = nullptr; lit_scene.done = false; const bool on = light_wanted(); if (on != lit_scene.on) { lit_scene.on = on; now_stamp = 0; if (!on) light_drop(); else log("graphics: the scene keeps its light above white (%s)", hdr::active ? "HDR" : "colours"); }
}
bool light_is_side(const Image* i) { return i && i == &lit_scene.side; }    // rsx.cpp: what is drawn there must keep its alpha in range (shaders.cpp, into_light)
bool light_due(const Image* target) { return lit_scene.on && target && lit_scene.from == target && lit_scene.now && !lit_scene.done; }      // the finished scene lies in target, and its light has not been put in yet
bool light_glow(VkImageView looked_at) { for (Surface* x : surfaces) if (x != lit_scene.of && x != lit_scene.from) for (const Look& l : x->kept.looks) if (l.view == looked_at) return true; return false; }      // it looks at something that was drawn: no sign does that as the first
// After a draw into b that looked at the picture behind looked_at: has it taken the scene on? 1 or 2 (above), and the same draw is wanted into `target`, for 1 from `source` in place of what it looked at
int light_step(const Bound& b, VkImageView looked_at, Image*& target, VkDescriptorImageInfo& source) {
    // Switched on while the game shows a scene that it drew before (paused, loading): the light picture begins with what is there. What was brighter than white comes back with the next scene
    if (lit_scene.on && !lit_scene.of && b.width == 1280 && b.height == 720) for (Surface* x : surfaces) if (x->aa_x == 2 && !x->temporary && eight_bits(*x)) { bool looks = false; for (const Look& l : x->kept.looks) looks |= l.view == looked_at; if (looks) { if (light_begin(*x, false)) lit_scene.pending = false; break; } }
    if (!lit_scene.on || !lit_scene.of || lit_scene.done || !b.colour[0] || b.colour[1] || b.width != 1280 || b.height != 720 || light_is_side(b.colour[0])) return 0; Surface& d = *static_cast<Surface*>(b.colour[0]); if (light_due(&d)) { if (!light_glow(looked_at)) return 0; target = lit_scene.now; return 2; }
    if (lit_scene.from || &d == lit_scene.of || d.temporary || d.aa_x != 1) return 0; for (const Look& l : lit_scene.of->kept.looks) if (l.view == looked_at) { if (!light_image(lit_scene.single, d, d.width, d.height)) return 0; for_shaders(lit_scene.side); render_end(); source.imageView = look_at(lit_scene.side, lit_scene.side.kept, l.swizzle, VK_IMAGE_VIEW_TYPE_2D, lit_scene.side.format); source.imageLayout = lit_scene.side.layout; target = &lit_scene.single; lit_scene.from = &d; lit_scene.now = nullptr; return 1; } return 0;
}
struct LightLook { float look[2][4]; float white, black, above; u32 hdr; };
static void light_looked(Surface& to, bool hdr_) {                     // lit_scene.now with the player's colours into `to`
    if (!lit_scene.layout) lit_scene.layout = pipeline_layout(stretch_set, VK_SHADER_STAGE_FRAGMENT_BIT, sizeof(LightLook)); VkPipeline& l = lit_scene.to[hdr_]; if (!l) l = make_drawing(to.format, k_light_look_frag, sizeof k_light_look_frag, false, hdr_ ? 15 : 7, lit_scene.layout);
    const colour::Numbers n = colour::numbers(); LightLook p{}; memcpy(p.look, n.v, 32); p.white = colour::white_of(n); p.black = colour::black(); p.above = hdr::wish.look == hdr::FAITHFUL ? 0.6f : hdr::wish.look == hdr::STRONG ? 1.8f : 1; p.hdr = hdr_; for_shaders(*lit_scene.now); const VkDescriptorImageInfo i{ stretch_samplers[0], lit_scene.now->view, lit_scene.now->layout };
    draw_into(to, { {}, { to.width, to.height } }, false, l, &i, 1, lit_scene.layout); VkCommandBuffer c = cb(); vkCmdPushConstants(c, lit_scene.layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof p, &p); vkCmdDraw(c, 3, 1, 0, 0); vkCmdEndRendering(c);
}
void light_stepped(int step, const Bound&, bool made) {                // the second draw is made
    if (!made) { lit_scene.from = lit_scene.now = nullptr; if (lit_scene.told++ < 3) log("graphics: the scene's light could not be taken on (step %d)", step); return; } if (step == 1) lit_scene.now = &lit_scene.single; else light_finish();
}
void light_finish() {                                                  // nothing of the scene comes any more
    lit_scene.done = true; Surface& d = *lit_scene.from; static bool told; if (!std::exchange(told, true)) log("graphics: the first scene with its light, %ux%u", d.width, d.height);
    if (hdr::active) { if (!light_image(lit_scene.look, d, d.width, d.height)) return; light_looked(lit_scene.look, true); to_layout(lit_scene.look, VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_MEMORY_READ_BIT); render_end(); const u32 all[1][8] = { { 0, 0, d.width, d.height, 0, 0, d.width, d.height } }; hdr_scene_here({ &d, { {}, { d.width, d.height } }, 0, 0, 1280, 720 }, lit_scene.look.view, lit_scene.look.image, d.width, d.height, all, 1); }
    else light_looked(d, false);
    state_count++;
}
