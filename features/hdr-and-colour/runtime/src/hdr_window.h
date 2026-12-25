// The part of hdr.h that needs the images: only surfaces.cpp takes it in, behind draw_cover.
static VkDescriptorSetLayout hdr_set; static VkPipelineLayout hdr_layout; static std::unordered_map<u32, VkPipeline> hdr_pipelines; static VkPipeline hdr_alpha, hdr_large; static Image hdr_black{}; static Kept hdr_black_kept;
static struct { Surface* where = nullptr; Image before{}; Kept before_kept; Surface light[2]{}; u32 at = 0; Surface* from = nullptr; bool lit = false, shown = false; Surface* copy = nullptr; float start[2]{}, pace[2]{}; } hdr_scene;      // where: the surface that shows the scene now, null: none. copy: another one that the game has copied it to with the signs on it (hdr_copied). before: its colours where the scene lies, before the signs, else 0. light[at]: the light picture in the same places (lit: it is there). from: where the scene was before the game drew it anew through a filter of its own (hdr_filter), its light in light[at ^ 1]. shown: it was shown: the next picture needs a new scene
static bool hdr_image(Image& i, Kept& k, VkFormat f, u32 w, u32 h) {
    if (i.image && i.format == f && i.width == w && i.height == h) return true; if (i.image) retire(i, k); i = {}; k = {}; VkImageCreateInfo c{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO }; c.imageType = VK_IMAGE_TYPE_2D; c.format = f; c.extent = { w, h, 1 }; c.mipLevels = c.arrayLayers = 1; c.samples = VK_SAMPLE_COUNT_1_BIT; c.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    if (!make_image(i, k, c)) { i = {}; return false; } i.view = make_view(i, VK_IMAGE_ASPECT_COLOR_BIT, {}, VK_IMAGE_VIEW_TYPE_2D, i.format); return true;
}
static void hdr_drop(bool all) { hdr_scene.where = hdr_scene.copy = hdr_scene.from = nullptr; hdr_scene.lit = false; if (!all) return; if (hdr_scene.before.image) retire(hdr_scene.before, hdr_scene.before_kept); hdr_scene.before = {}; hdr_scene.before_kept = {}; for (Surface& l : hdr_scene.light) { if (l.image) retire(l, l.kept); l = {}; } }
static void hdr_stop(bool pipelines) {
    if (!pipelines) { hdr_drop(true); if (hdr_black.image) retire(hdr_black, hdr_black_kept); hdr_black = {}; hdr_black_kept = {}; return; }
    for (auto& [k, p] : hdr_pipelines) vkDestroyPipeline(device.device, p, nullptr); hdr_pipelines.clear(); for (VkPipeline* p : { &hdr_alpha, &hdr_large }) { if (*p) vkDestroyPipeline(device.device, *p, nullptr); *p = VK_NULL_HANDLE; } if (hdr_layout) vkDestroyPipelineLayout(device.device, hdr_layout, nullptr); if (hdr_set) vkDestroyDescriptorSetLayout(device.device, hdr_set, nullptr); hdr_layout = VK_NULL_HANDLE; hdr_set = VK_NULL_HANDLE;
}
static Surface* screen(const Shown& s, Rect& r);
static bool hdr_has(const Image* i) { return i && (hdr_scene.where == i || hdr_scene.copy == i); } bool hdr_tracks(const Image* i) { return !hdr_scene.shown && hdr_has(i); }      // once it was shown, the next picture may use the same place for something else
static Swizzle hdr_swizzle(const Image& i, Swizzle w) {                // the game looks at the picture: for it alpha is 0 there, as on the console
    if (hdr_scene.shown || !(hdr_has(&i) || hdr_scene.from == &i)) return w; const VkComponentSwizzle own[4] = { VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_G, VK_COMPONENT_SWIZZLE_B, VK_COMPONENT_SWIZZLE_A }; VkComponentSwizzle* c[4] = { &w.r, &w.g, &w.b, &w.a }; for (u32 k = 0; k < 4; k++) if (*c[k] == VK_COMPONENT_SWIZZLE_A || (*c[k] == VK_COMPONENT_SWIZZLE_IDENTITY && own[k] == VK_COMPONENT_SWIZZLE_A)) *c[k] = VK_COMPONENT_SWIZZLE_ZERO; return w;
}
void hdr_gone(const Image* i) { if (hdr_scene.where == i || hdr_scene.from == i) hdr_drop(false); if (hdr_scene.copy == i) hdr_scene.copy = nullptr; }
static void hdr_copied(Surface& a, Surface& b, const float (&start)[2], const float (&pace)[2]) {      // the game has brought the picture to another place, larger or smaller too: pixel of a = start + pixel of b * pace. Alpha went with it
    if (hdr_scene.where != &a || hdr_scene.shown || b.space != LOCAL || &a == &b || a.format != b.format) return; hdr_scene.copy = &b; for (u32 i = 0; i < 2; i++) { hdr_scene.start[i] = start[i]; hdr_scene.pace[i] = pace[i]; }
}
static void hdr_alpha_is(Surface& s, VkRect2D area, bool one) {        // alpha alone, colours stay
    if (!hdr_alpha) hdr_alpha = make_drawing(s.format, k_stretch_frag, sizeof k_stretch_frag, false, VK_COLOR_COMPONENT_A_BIT); for_shaders(hdr_scene.before); const VkComponentSwizzle x = VK_COMPONENT_SWIZZLE_IDENTITY; VkDescriptorImageInfo i{ stretch_samplers[0], look_at(hdr_scene.before, hdr_scene.before_kept, Swizzle{ { x, x, x, one ? VK_COMPONENT_SWIZZLE_ONE : VK_COMPONENT_SWIZZLE_ZERO } }, VK_IMAGE_VIEW_TYPE_2D, hdr_scene.before.format), hdr_scene.before.layout };
    draw_into(s, area, false, hdr_alpha, &i, 1); const float w = (float)s.width, h = (float)s.height; Stretch e{ {}, { 1, 1 }, {}, { w, h }, { w, h } }; VkCommandBuffer b = cb(); vkCmdPushConstants(b, stretch_layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof e, &e); vkCmdDraw(b, 3, 1, 0, 0); vkCmdEndRendering(b);
}
static void hdr_rest(const Surface* displayed) {                       // the picture is shown: where the game goes on drawing, alpha is what it was on the console, 0. The displayed one keeps it, it may be shown again
    for (Surface* s : { hdr_scene.where, hdr_scene.from }) if (s && s != displayed) hdr_alpha_is(*s, { {}, { s->width, s->height } }, false);
}
static void hdr_target(Image& i) { to_layout(i, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT); }
static void hdr_empty(Image& i) { hdr_target(i); render_end(); VkClearColorValue none{}; VkImageSubresourceRange a{ VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 }; vkCmdClearColorImage(cb(), i.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &none, 1, &a); hdr_target(i); }
static bool hdr_light(u32 k, const Surface& like) { Surface& l = hdr_scene.light[k]; (Place&)l = like; l.scale = like.scale; l.form = like.form; l.aa_x = like.aa_x; l.aa_y = like.aa_y; return hdr_image(l, l.kept, VK_FORMAT_R16G16B16A16_SFLOAT, like.width, like.height); }
void hdr_scene_here(const ImagePart& p, VkImageView light, VkImage light_image, u32 w, u32 h, const u32 (*parts)[8], u32 count) {
    if (!hdr::active) { hdr_drop(true); return; } Surface& s = *static_cast<Surface*>(p.image); const VkRect2D at = p.part; const bool more = hdr_scene.where == &s && !hdr_scene.shown && !hdr_scene.from && hdr_scene.lit == (light != VK_NULL_HANDLE);      // more: the second view of two
    if (!more) {
        hdr_drop(false); if (!hdr_image(hdr_scene.before, hdr_scene.before_kept, s.format, s.width, s.height)) return; hdr_empty(hdr_scene.before); if (light && hdr_light(0, s)) { hdr_scene.at = 0; hdr_scene.lit = true; if (at.extent.width != s.width || at.extent.height != s.height) hdr_empty(hdr_scene.light[0]); }
        if (at.extent.width != s.width || at.extent.height != s.height) hdr_alpha_is(s, { {}, { s.width, s.height } }, false);
    }
    auto copy_ = [&](VkImage from, VkImageLayout layout, s32 x, s32 y, Image& to) { hdr_target(to); render_end(); VkImageCopy c{}; c.srcSubresource = c.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }; c.srcOffset = { x, y, 0 }; c.dstOffset = { at.offset.x, at.offset.y, 0 }; c.extent = { at.extent.width, at.extent.height, 1 }; vkCmdCopyImage(cb(), from, layout, to.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c); };
    to_layout(s, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT); copy_(s.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, at.offset.x, at.offset.y, hdr_scene.before);
    if (hdr_scene.lit) for (u32 k = 0; k < count; k++) {
        const u32* a = parts[k]; if (a[2] - a[0] == a[6] && a[3] - a[1] == a[7]) { copy_(light_image, VK_IMAGE_LAYOUT_GENERAL, (s32)a[0], (s32)a[1], hdr_scene.light[0]); continue; }
        if (!hdr_large) hdr_large = make_drawing(VK_FORMAT_R16G16B16A16_SFLOAT, k_enlarge_frag_LIGHT, sizeof k_enlarge_frag_LIGHT); const s32 x[2] = { at.offset.x + (s32)a[4], at.offset.y + (s32)a[5] };
        Stretch e; for (u32 i = 0; i < 2; i++) { e.pace[i] = (float)(a[i + 2] - a[i]) / (float)a[i + 6]; e.start[i] = (float)a[i] - (float)x[i] * e.pace[i]; e.low[i] = (float)a[i]; e.high[i] = (float)a[i + 2]; } e.size[0] = (float)w; e.size[1] = (float)h;
        VkDescriptorImageInfo i{ stretch_samplers[1], light, VK_IMAGE_LAYOUT_GENERAL }; draw_into(hdr_scene.light[0], { { x[0], x[1] }, { a[6], a[7] } }, false, hdr_large, &i, 1); VkCommandBuffer b = cb(); vkCmdPushConstants(b, stretch_layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof e, &e); vkCmdDraw(b, 3, 1, 0, 0); vkCmdEndRendering(b);
    }
    hdr_alpha_is(s, at, true); hdr_scene.where = &s; hdr_scene.shown = false;      // all of the scene is to be seen
}
// The game may draw the finished picture once more through a filter of its own before the signs (Twisted Metal: a shaking, blurred view after a hit), from one place to another. rsx.cpp says after every draw what it has looked at. If that was the
// scene, the scene is where the draw went from now on, and rsx.cpp makes the same draw a second time, from `light` into `target`, so that the light goes through the same filter. false: it has not looked at the scene
bool hdr_filter(const Bound& b, VkImageView looked_at, Image*& target, VkDescriptorImageInfo& light) {
    if (!hdr_scene.where || hdr_scene.shown || !b.colour[0] || b.colour[1] || b.colour[2] || b.colour[3]) return false; Swizzle order{}; auto of = [&](Surface* s) { if (s && s != b.colour[0]) for (const Look& l : s->kept.looks) if (l.view == looked_at) { order = l.swizzle; return true; } return false; };
    Surface& d = *static_cast<Surface*>(b.colour[0]); const bool first = of(hdr_scene.where); if (!first && !(&d == hdr_scene.where && of(hdr_scene.from))) return false; if (first) { if (d.width != hdr_scene.where->width || d.height != hdr_scene.where->height || d.format != hdr_scene.where->format) return false; hdr_scene.from = hdr_scene.where; hdr_scene.where = &d; hdr_scene.copy = nullptr; }
    target = nullptr; if (!hdr_scene.lit) return true; if (first) { hdr_scene.at ^= 1; if (!hdr_light(hdr_scene.at, d)) { hdr_scene.lit = false; return true; } hdr_empty(hdr_scene.light[hdr_scene.at]); }
    Surface& l = hdr_scene.light[hdr_scene.at ^ 1]; for_shaders(l); render_end(); light.imageView = look_at(l, l.kept, order, VK_IMAGE_VIEW_TYPE_2D, l.format); light.imageLayout = l.layout; target = &hdr_scene.light[hdr_scene.at]; return true;
}
void hdr_filtered(bool with_light) {                                  // the draw is made, and its like for the light, if it could be
    Surface& s = *hdr_scene.where; hdr_scene.lit &= with_light; to_layout(s, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT); hdr_target(hdr_scene.before); render_end(); VkImageCopy c{}; c.srcSubresource = c.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }; c.extent = { s.width, s.height, 1 };
    vkCmdCopyImage(cb(), s.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, hdr_scene.before.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c); hdr_alpha_is(s, { {}, { s.width, s.height } }, true); state_count++;
}
struct HdrShow { float start[2], pace[2], low[2], high[2], part[2], part_size[2], step[2], none[2], nits[4], field[4], cover[2]; s32 kind, pattern; }; static_assert(sizeof(HdrShow) == 112);
static void hdr_show(Surface* s, const Rect& r, Image& to, const Cover* v, bool scrgb) {      // in place of draw_screen and draw_cover
    if (!hdr_set) { auto binding = [](u32 i) { return VkDescriptorSetLayoutBinding{ i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr }; }; hdr_set = set_layout({ binding(0), binding(1), binding(2), binding(3) }); hdr_layout = pipeline_layout(hdr_set, VK_SHADER_STAGE_FRAGMENT_BIT, sizeof(HdrShow)); }
    VkPipeline& l = hdr_pipelines[(u32)to.format]; if (!l) l = make_drawing(to.format, k_hdr_show_frag, sizeof k_hdr_show_frag, false, 15, hdr_layout); HdrShow p{}; p.low[0] = -1; Image& black = hdr_black; Kept& black_kept = hdr_black_kept; const bool fresh = !black.image; if (!hdr_image(black, black_kept, VK_FORMAT_B8G8R8A8_UNORM, 1, 1)) return;
    if (fresh) { to_layout(black, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT); render_end(); VkClearColorValue none{}; VkImageSubresourceRange a{ VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 }; vkCmdClearColorImage(cb(), black.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &none, 1, &a); } for_shaders(black);
    VkDescriptorImageInfo i[4]; for (auto& x : i) x = { stretch_samplers[1], look_at(black, black_kept, {}, VK_IMAGE_VIEW_TYPE_2D, black.format), black.layout };
    if (s) {
        const Stretch e = fit_screen(*s, r, to); memcpy(p.start, &e, 32); for_shaders(*s); i[0].imageView = look_at(*s, s->kept, {}, VK_IMAGE_VIEW_TYPE_2D, s->format); i[0].imageLayout = s->layout;
        if (hdr_has(s)) {
            p.step[0] = p.step[1] = 1; if (hdr_scene.copy == s) for (u32 n = 0; n < 2; n++) p.part[n] = hdr_scene.start[n], p.step[n] = hdr_scene.pace[n]; p.part_size[0] = (float)hdr_scene.before.width; p.part_size[1] = (float)hdr_scene.before.height; for_shaders(hdr_scene.before); i[1].imageView = look_at(hdr_scene.before, hdr_scene.before_kept, {}, VK_IMAGE_VIEW_TYPE_2D, hdr_scene.before.format); i[1].imageLayout = hdr_scene.before.layout;
            if (hdr_scene.lit) { Surface& l = hdr_scene.light[hdr_scene.at]; for_shaders(l); i[2].imageView = l.view; i[2].imageLayout = l.layout; p.kind |= 4; }
        }
    }
    if (v && fill_cover(*v)) { for_shaders(cover_image); i[3].imageView = look_at(cover_image, cover_kept, {}, VK_IMAGE_VIEW_TYPE_2D, cover_image.format); i[3].imageLayout = cover_image.layout; p.cover[0] = (float)v->x; p.cover[1] = (float)v->y; p.kind |= 2; } if (scrgb) p.kind |= 1; if (hdr::bare) p.kind |= 8;
    p.nits[0] = hdr::paper_white(); p.nits[1] = hdr::wish.menus; p.nits[2] = hdr::peak(); p.nits[3] = hdr::wish.black; if (const int k = hdr::pattern) { int q[4]; const auto at = hdr::pattern_at.load(); if (at && at(q)) { p.pattern = k; for (u32 n = 0; n < 4; n++) p.field[n] = (float)q[n]; } }
    draw_into(to, { {}, { to.width, to.height } }, true, l, i, 4, hdr_layout); VkCommandBuffer c = cb(); vkCmdPushConstants(c, hdr_layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof p, &p); vkCmdDraw(c, 3, 1, 0, 0); vkCmdEndRendering(c);
}
// The format of the window's pictures, when the player wants HDR and it is there. HDR10 first: half as many bytes as scRGB, and a window without exclusive full screen goes to the display without another turn
static u32 hdr_tried;                                                 // the number of the display that the chain is made for
static bool hdr_format(const std::vector<VkSurfaceFormatKHR>& f, VkSurfaceFormatKHR& best) {
    const hdr::Display d = hdr::display(); hdr_tried = d.number; hdr::active = false; if (hdr::refused_by(d)) return false; if (hdr::pretended()) return hdr::active = hdr::wish.on.load(); std::vector<hdr::Offer> o; for (auto& x : f) o.push_back({ x.format, x.colorSpace }); const int k = hdr::choose(o.data(), o.size(), d, hdr::wish.on);
    if (k >= 0) { best = f[(size_t)k]; hdr::active = hdr::offered = true; return true; } if (hdr::wish.on && d.known && d.on) hdr::offered = false; return false;
}
static u32 hdr_seen; static bool hdr_wished; static bool hdr_other() { const u32 n = hdr::display_changes; const bool w = hdr::wish.on, other = w != hdr_wished || (w && n != hdr_seen); hdr_wished = w; hdr_seen = n; return other; }       // the chain has to be made anew
static void hdr_refused(VkResult why) { hdr::refused = hdr_tried + 1; log("graphics: the driver refuses HDR for this display (%d): the picture stays SDR", (int)why); }       // until the display or what Windows says about it is another one
static float hdr_told[2], hdr_next[2]; static u64 hdr_moved;           // peak and scene: what the display was told, what it would be told now, since when (milliseconds)
static void hdr_tell(VkSwapchainKHR chain_) {                         // what the picture holds, for the display's own curve
    hdr_told[0] = hdr_next[0] = hdr::peak(); hdr_told[1] = hdr_next[1] = hdr::paper_white(); if (!vkSetHdrMetadataEXT || !hdr::active) return; VkHdrMetadataEXT m{ VK_STRUCTURE_TYPE_HDR_METADATA_EXT }; m.displayPrimaryRed = { 0.64f, 0.33f }; m.displayPrimaryGreen = { 0.30f, 0.60f }; m.displayPrimaryBlue = { 0.15f, 0.06f }; m.whitePoint = { 0.3127f, 0.3290f }; m.maxLuminance = m.maxContentLightLevel = hdr_told[0]; m.minLuminance = 0; m.maxFrameAverageLightLevel = hdr_told[1]; vkSetHdrMetadataEXT(device.device, 1, &chain_, &m);
}
static void hdr_tell_again(u64 now) {                                 // the player has set other numbers. Told when they have been at rest: some displays go dark for a moment at every message
    if (!hdr::active || !chain) return; const float p = hdr::peak(), s = hdr::paper_white(); if (p != hdr_next[0] || s != hdr_next[1]) { hdr_next[0] = p; hdr_next[1] = s; hdr_moved = now; return; }
    if ((p != hdr_told[0] || s != hdr_told[1]) && now - hdr_moved >= 400) { std::lock_guard l(queue_lock); hdr_tell(chain); }
}
// For tests, without a window: what would go to one of this size as HDR10, 10 bits each for red, green and blue from the lowest bit on. hdr::active has to be on
bool hdr_window_picture(const Shown& s, u32 width, u32 height, const Cover* v, std::vector<u32>& out) {
    Rect r; Surface* x = s.width ? screen(s, r) : nullptr; Image i{}; Kept k; VkImageCreateInfo c{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO }; c.imageType = VK_IMAGE_TYPE_2D; c.format = VK_FORMAT_A2B10G10R10_UNORM_PACK32; c.extent = { width, height, 1 }; c.mipLevels = c.arrayLayers = 1; c.samples = VK_SAMPLE_COUNT_1_BIT; c.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT; if (!make_image(i, k, c)) return false;
    i.view = make_view(i, VK_IMAGE_ASPECT_COLOR_BIT, {}, VK_IMAGE_VIEW_TYPE_2D, i.format); const u32 a = shown_w, b = shown_h; const float shape = window_shape; hdr_show(x, r, i, v, false); shown_w = a; shown_h = b; window_shape = shape; Buffer h = make_buffer((u64)width * height * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, kHost, VK_MEMORY_PROPERTY_HOST_CACHED_BIT);
    to_layout(i, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT); VkBufferImageCopy q{}; q.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }; q.imageExtent = { width, height, 1 }; render_end(); vkCmdCopyImageToBuffer(cb(), i.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, h.buffer, 1, &q); step(VK_PIPELINE_STAGE_2_HOST_BIT, VK_ACCESS_2_HOST_READ_BIT); wait_done(submit()); out.resize((size_t)width * height); memcpy(out.data(), h.data, out.size() * 4); retire(h); retire(i, k); return true;
}
static void hdr_shot(const Shown& s, u32 width, u32 height, const char* png) {      // beside a picture of the window for tests: PNG.hdr, what really goes to it, with everything that lies over the game: width, height, then the pixels as above
    Cover v; const bool has = window_hooks.cover && window_hooks.cover(width, height, v) && v.pixels && v.width && v.height; std::vector<u32> px; if (!hdr_window_picture(s, width, height, has ? &v : nullptr, px)) return; if (FILE* f = fopen((std::string(png) + ".hdr").c_str(), "wb")) { const u32 z[2] = { width, height }; fwrite(z, 4, 2, f); fwrite(px.data(), 4, px.size(), f); fclose(f); }
}
