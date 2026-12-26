// What an upscaler gets of a picture and what is made of its result (upscale.h, passes.h: Up). Between the scene's light and its blurs, as all makers ask: before it occlusion, light and smoke at the scene's size, behind it blurs, exposure, glow and
// colours at the large one.
#include "passes.h"
#include "post_up_shaders.h"
#include <utility>
#pragma clang diagnostic ignored "-Wmissing-field-initializers"
namespace tmx::rt::gpu::post {
#define CODE(n) std::span<const u32>(k_post_##n##_comp)
std::span<const std::span<const u32>> codes_up() { static const std::span<const u32> all[] = { CODE(up_in), CODE(up_speed) }; return all; }
// Our pictures are always GENERAL; the makers want to read others. What a maker does in between is its own affair (NVIDIA's ends with a transfer, not with a shader), so the barriers are for every kind of work
static void hand_over(VkCommandBuffer cb, bool there) {
    VkImageMemoryBarrier2 b[5]; u32 n = 0; for (Pic p : { UP_COLOUR, UP_DEPTH, UP_MOVES, UP_MASK, UP }) { VkImageMemoryBarrier2& x = b[n++]; x = { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2 }; x.srcStageMask = there ? VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT : VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT; x.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT; x.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT; x.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
        const VkImageLayout ours = VK_IMAGE_LAYOUT_GENERAL, theirs = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL; x.oldLayout = p == UP || there ? ours : theirs; x.newLayout = p == UP || !there ? ours : theirs; x.srcQueueFamilyIndex = x.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED; x.image = picture(p).image; x.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 }; }
    VkDependencyInfo d{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO }; d.imageMemoryBarrierCount = n; d.pImageMemoryBarriers = b; vkCmdPipelineBarrier2(cb, &d);
}
bool still;                                                            // only for tests: a recorded picture is shown again and again, so nothing moves whatever its numbers say
bool enlarge(Frame& f) {
    Up& u = *f.up; const Push shake(u.x, u.y, u.smoke, still ? 1.0f : 0.0f); run(f, CODE(up_in), { LIGHT, HAZE, DEPTH, NUMBERS }, { UP_COLOUR, UP_DEPTH, UP_MOVES, UP_MASK }, shake); const Options& o = f.options; if (o.distance_blur || o.motion_blur) velocity(f); stamp(f, "for the upscaler");
    hand_over(f.cb, true); const bool ok = u.work && u.work(f); hand_over(f.cb, false); stamp(f, "upscaler");
    if (!ok) { const Image &a = picture(UP_COLOUR), &b = picture(UP); VkImageBlit c{}; c.srcSubresource = c.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }; c.srcOffsets[1] = { (s32)a.w, (s32)a.h, 1 }; c.dstOffsets[1] = { (s32)b.w, (s32)b.h, 1 };      // simply stretched, for this one picture
        VkMemoryBarrier2 m{ VK_STRUCTURE_TYPE_MEMORY_BARRIER_2 }; m.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT; m.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT; m.dstStageMask = VK_PIPELINE_STAGE_2_BLIT_BIT; m.dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT | VK_ACCESS_2_TRANSFER_WRITE_BIT; VkDependencyInfo d{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO }; d.memoryBarrierCount = 1; d.pMemoryBarriers = &m; vkCmdPipelineBarrier2(f.cb, &d);
        vkCmdBlitImage(f.cb, a.image, VK_IMAGE_LAYOUT_GENERAL, b.image, VK_IMAGE_LAYOUT_GENERAL, 1, &c, VK_FILTER_LINEAR); std::swap(m.srcStageMask, m.dstStageMask); m.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT; m.dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT; vkCmdPipelineBarrier2(f.cb, &d); }
    f.block = u.block; f.uniform = u.uniform; u.done = true; if (o.distance_blur || o.motion_blur) run(f, CODE(up_speed), { UP_SPEED, HAZE }, { VELOCITY }, shake); return true;
}
}
