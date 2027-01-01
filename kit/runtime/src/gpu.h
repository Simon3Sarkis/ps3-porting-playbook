// What the parts of the renderer share. The console's graphics chip (RSX) is described by its registers; every part reads the registers it needs.
//
//   gcm.cpp          the command queue, labels, flips; calls rsx.cpp
//   rsx.cpp          follows the commands: draws, clears, transfers, queries; pipelines; decides when the CPU side must see what the chip drew
//   state.cpp        State::set
//   vk.cpp, vk.h     Vulkan's functions
//   surfaces.cpp     the Vulkan device, the window, images: render targets by address, textures, copies between images and the console's memory, showing a screen
//   shaders.cpp      vertex and fragment programs to GLSL to SPIR-V, with a store on disk
//   decode.cpp       plain functions without Vulkan calls: textures, samplers, vertex and index data out of the console's memory
//
// Everything runs on the one thread that reads the queue ("graphics"), apart from the window's own thread and what shaders.cpp may do in the background.
// Numbers in registers and constants are in the host's byte order, memory is in the console's (big-endian).
#pragma once
#include <source_location>
#include <atomic>
#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <atomic>
#include <string>
#include <unordered_map>
#include <vector>
#include "vk.h"
#include "lost.h"

namespace tmx::rt::gpu {
using u8 = uint8_t; using u16 = uint16_t; using u32 = uint32_t; using u64 = unsigned long long; using s32 = int32_t;

// ---- the chip as the game sees it
enum Space : u32 { LOCAL = 0, MAIN = 1 };                             // graphics memory (249 MB) and mapped main memory (offsets up to 512 MB)
struct Memory {                                                       // the game's memory or a recorded frame's
    virtual ~Memory() = default;
    virtual u8* at(Space s, u32 offset, u32 size) = 0;                // null when some of it is not mapped, or not in one piece on the host (then use read)
    virtual bool read(Space s, u32 offset, void* to, u32 size) = 0;   // false: some of it is not mapped (those bytes become 0)
    virtual bool write(Space s, u32 offset, const void* from, u32 size) = 0;
    // Adds the 4 KB pages (offset >> 12, ascending) that anyone wrote since the last question about them, and forgets them. The range is widened to whole pages. false: this memory cannot tell
    virtual bool written(Space, u32 offset, u32 size, std::vector<u32>& pages) { (void)offset; (void)size; (void)pages; return false; }
    virtual bool written_runs(Space, u32 offset, u32 size, std::vector<std::pair<u32, u32>>& runs) { (void)offset; (void)size; (void)runs; return false; }      // the same as runs of pages (from, behind the last), and nothing is forgotten. false: ask `written`
};
constexpr u32 kProgram = 544;                                         // instructions that the chip keeps for vertex programs. One program has 512 at most, but a game may load several one behind the other
struct State {
    u32 reg[0x4000]; alignas(16) u32 program[kProgram][4]; alignas(16) u32 constants[512][4];   // registers by method >> 2; vertex program words as sent; vertex constants (bits of floats)
    Memory* memory; mutable const u32 (*other)[4] = nullptr;                      // other: the vertex program that counts instead of the one that was sent, it begins at its first place (rsx.cpp, GameFunctions::vertex_program)
    const u32* step(u32 at) const { return (other ? other : program)[at]; } u32 first_step() const { return other ? 0 : (*this)(0x1EA0) % kProgram; }
    u32 operator()(u32 method) const { return reg[method >> 2]; } float f(u32 method) const { float x; memcpy(&x, &reg[method >> 2], 4); return x; }
    void set(u32 method, u32 value);                                  // state.cpp: writes the register and what lies behind it (program and constant memory). Does not draw
};
constexpr u32 kTextures = 16, kVertexTextures = 4, kAttributes = 16, kTargets = 4;

// ---- shaders.cpp. One descriptor set (set 0; rsx.cpp keeps one for every group of textures), the same layout for every pipeline:
//   0        uniform buffer  VertexBlock    (dynamic offset)
//   1        uniform buffer  FragmentBlock  (dynamic offset)
//   2        storage buffer  the whole buffer in which the vertex attributes of this draw lie as raw bytes (console byte order), read by the vertex shader itself; pipelines have no vertex input
//   3..18    combined image samplers of the fragment program, units 0..15   (type by FragmentShader::kind)
//   19..22   combined image samplers of the vertex program, units 0..3
// Vulkan's clip space: y is turned with a negative viewport height by rsx.cpp, z runs 0..w. The vertex shader makes that out of what the program writes with the values in
// VertexBlock (the chip's clip space is -w..w in z; its viewport transform is a scale and an offset).
struct VertexBlock {                                                  // std140
    float constants[512][4];
    s32 attribute[kAttributes][4];                                    // { byte offset of element 0 in the storage buffer (may be negative, for a draw that starts later), stride, divider or modulo (register 0x1740's frequency, 0 = every vertex), type and size as in register 0x1740 (general shaders) }
    float current[kAttributes][4];                                    // the value of attributes that are switched off (registers 0x1C00.. and the other immediate forms, already as floats)
    float clip_scale[4], clip_offset[4];                              // position.xyz = position.xyz * clip_scale.xyz + position.w * clip_offset.xyz : from the chip's viewport to Vulkan's. decode with viewport() below
    s32 first_index, base_index; u32 frequency_modulo, outputs_on;        // gl_VertexIndex counts from 0; the element used is first_index + gl_VertexIndex for draws without indices. register 0x173C (base index) is already in the indices
    float point_size, unused2[3];
};
struct FragmentBlock {                                                // std140
    float constants[512][4];                                          // the constants embedded in the program text, in order of appearance (FragmentShader::constants)
    float texture_scale[kTextures][4];                                // xy: multiply coordinates by this (1/size for units with unnormalised coordinates, else 1); z: 1 = depth compare is done here, and for textures with depth the same as xy for the third coordinate; w: for general shaders: bit 0 gamma, bit 1 signed, from bit 2 the kind (2D, 1D, 3D, cube, 2D with comparison)
    float position_scale[4];                                          // gl_FragCoord.xy * xy + zw = the chip's window position (undoes the larger render resolution)
    float fog[4], fog_colour[4];                                      // { register 0x8CC (mode), 0x8D0, 0x8D4, 0 }
    float alpha_reference; u32 stipple, alpha_function, modes;           // the last two for general shaders: 0..7 (7 = no test); bit 0 = stored as sRGB, bit 1 = the target has no floats (what alpha is compared with), bits 4..13 = this texture coordinate has two parts (0xB40..)
};
struct TextureKind { VkImageViewType type; bool compare, is_signed, gamma; bool operator==(const TextureKind&) const = default; };   // what the shader must know at translation time about one unit
struct VertexShader { std::string glsl; u32 attributes, textures, outputs; };   // bit masks: attributes 0..15 read, texture units read, outputs written (register 0x1FF4's bits)
struct FragmentShader { std::string glsl; u32 textures, colours; bool writes_depth, discards; std::vector<u16> constants; u32 flat_units; u8 components[16]; };  // textures: units read; colours: targets written; constants: place of each embedded constant in the program text, in units of 16 bytes; components: which of the four numbers of a unit's texels are used (bits, 0 = not known)
struct Compiled { VkShaderModule module; u64 key; };
u64 vertex_key(const State&);                                         // equal keys = the same GLSL. Constants and addresses must not be part of it; attribute formats (0x1740 type and size), output mask (0x1FF4), program and start (0x1EA0), clip planes (0x1478) are
u64 fragment_key(const State&, std::span<const TextureKind, kTextures>);   // reads the program text from memory (0x8E4), leaves the embedded constants out; includes 0x1D60, 0x1FEC (results are stored as sRGB), alpha test function, 0xB40.. and whatever else changes the text
VertexShader translate_vertex(const State&);
FragmentShader translate_fragment(const State&, std::span<const TextureKind, kTextures>);
// General shaders: one for a program, whatever the vertex formats, the outputs that are on (0x1FF4), the targets, the alpha test, sRGB, two-part texture coordinates, gamma and signs of textures are.
// Those are values in the blocks (general_values), so these shaders can be made before anything is drawn. A little slower than the others, same results.
u32 curve_of(const State&); VertexShader general_vertex(const State&); FragmentShader general_fragment(const State&); bool general_fits(const FragmentShader& general, std::span<const TextureKind, kTextures>);   // false: a unit has a picture that the general shader does not expect there
void general_values(const State&, std::span<const TextureKind, kTextures>, VertexBlock&, FragmentBlock&);
// A number for the program itself: without registers and without the constants inside the text. Also what it reads: attributes and texture units; units and inputs
u64 vertex_code(const State&, u32& attributes, u32& units); u64 fragment_code(const State&, u32& units, u32& inputs);
struct Span { u32 from, to; }; void vertex_constants(const State&, std::vector<Span>& to);    // which of the 512 constants the current vertex program can read, in rising order; everything when it counts places out itself
void fragment_constants(const State&, const FragmentShader&, float (*to)[4]);        // copies the embedded constants of the current program text into FragmentBlock::constants
std::vector<u32> compile(const std::string& glsl, VkShaderStageFlagBits stage, std::string* error = nullptr);   // empty on an error. May be called from any thread
std::string shader_trouble();                                         // why no shader can be compiled on this PC; empty: all is well
void shader_store(const char* folder);                                // keeps compiled shaders there between runs; null: none
bool stored(const char* name, std::vector<u32>& words); bool store(const char* name, const std::vector<u32>& words);  // one more file in that folder, checked when it is read: the driver's pipelines. store: false when it could not be written (the old one stays)
bool store_has(const char* name);                                     // it is there and complete by its size; quicker than stored
bool store_works();                                                   // can files be written there? Also removes the halves of files that a killed program left

// ---- decode.cpp
struct Swizzle : VkComponentMapping { bool operator==(const Swizzle& o) const { return r == o.r && g == o.g && b == o.b && a == o.a; } };
struct TextureInfo {
    Space space; u32 offset, bytes;                                   // of all levels and faces together
    u32 width, height, depth, levels, faces, pitch; bool linear, cube, unnormalised; u32 chip_format;            // chip_format: 0x81.. without the linear and unnormalised bits
    VkFormat format; VkImageType type; VkImageViewType view; Swizzle swizzle; TextureKind kind;
    bool operator==(const TextureInfo&) const = default;
};
struct TextureLevel { u32 level, face, width, height, depth, row_bytes, rows; size_t at; };   // where it stands in the decoded data
bool texture_info(const State&, u32 unit, bool vertex, TextureInfo& out);                     // false: the unit is off
std::vector<u8> decode_texture(const State&, const TextureInfo&, std::vector<TextureLevel>& levels);              // tightly packed, host byte order, ready for vkCmdCopyBufferToImage (offsets multiples of 16)
inline std::atomic<int> finer_slopes{ 0 };                               // the player's texture filtering, 2 to 16, 0 = as the game asks: the 3D scene's own pictures with several levels take the higher of the two (finer_slope). Never what is drawn (shadows, reflections), effects of the picture, menus or signs
inline std::atomic<bool> cut_outs_fine{ false };                       // cut-outs of more than half (leaves, wire: cut_out) are looked up in the finest level of their picture at any distance. The smaller ones are averages, few of their pixels reach the threshold, and leaves get thin far away
inline bool cut_out(const State& s) {                                  // the draw leaves out every pixel whose alpha does not reach a threshold above one half. The threshold is kept as the target is: bytes, halves or floats
    const u32 how = s(0x308) & 7, a = s(0x30C), t = s(0x208) & 31; return s(0x304) && (how == 4 || how == 6) && (t == 11 ? (a & 0xFFFF) > 0x3800 && (a & 0xFFFF) <= 0x7C00 : t == 12 || t == 13 ? s.f(0x30C) > 0.5f : (a & 0xFF) > 127);
}
VkSamplerCreateInfo sampler_info(const State&, u32 unit, bool vertex, const TextureInfo&);                       // border colours: the nearest of Vulkan's fixed ones; pNext is no pointer here: the colour itself (A R G B), if it is another one, else null; from bit 32 on, which of the four have a sign
// The player's texture filtering, 2 to 16: only where the game looks softly and in several levels; not where it compares (shadow maps). The game's own stays where it is higher. A vertex program's textures are looked up hard, so they stay
VkSamplerCreateInfo finer_slope(VkSamplerCreateInfo, int n);
u64 content_hash(Memory&, Space, u32 offset, u32 bytes);              // fast (tens of GB/s where memory is in one piece): has a texture changed?
struct Primitive { u32 first, count; };                               // one pair of a draw command (0x1814: arrays, 0x1824: indices)
struct Geometry {                                                     // one draw between begin and end (0x1808), ready for the shader
    VkPrimitiveTopology topology; bool indexed;                       // quads, quad strips, polygons, loops and fans are turned into lists or strips by indices; restart indices are resolved or kept with `restart`
    bool restart; u32 count;                                          // vertices, or indices
    std::vector<u32> indices;                                         // relative to the lowest vertex
    s32 attribute[kAttributes][4]; float current[kAttributes][4]; s32 first_index;   // for VertexBlock
    size_t vertex_bytes;                                              // room that write_vertices needs
    struct Piece { Space space; u32 offset; size_t to; u32 bytes; u32 attributes = 0; u64 shelf = 0; }; std::vector<Piece> pieces;          // memory to copy as it is. attributes: which ones lie in it. shelf (shelf.h): it is on the card already, at this place
    struct Ready { u64 key[2]; u32 low, high, count; bool restart; u64 at; } got; bool (*find)(Ready&) = nullptr; bool keep = false, ready = false;      // indices from graphics memory can be on the card already: find says so. keep: `got` may be remembered with these indices; ready: `got` is all, `indices` stays empty
    bool narrow = false, as_shorts = false; std::vector<u16> shorts; u32 lowest;      // narrow: who asks can draw with the indices of 16 bits as they are. as_shorts: then `count` of them stand in `shorts` (more may follow), not relative: `lowest` is still to be taken away from each; `indices` stays empty
};
// `inline_data`: vertices sent through the queue itself (0x1818), `inline_indices`: 0x180C/0x1810... Interleaved attributes share one piece.
bool geometry(const State&, u32 chip_primitive, bool with_indices, std::span<const Primitive> parts, std::span<const u32> inline_data, std::span<const u32> inline_indices, Geometry& out);
void write_vertices(const State&, const Geometry&, std::span<const u32> inline_data, u8* to);
void viewport(const State&, u32 target_width, u32 target_height, VertexBlock& to);           // fills clip_scale and clip_offset

// ---- surfaces.cpp
struct Target { Space space; u32 offset, pitch, width, height, chip_format; bool depth, swizzled; u32 samples; bool operator==(const Target&) const = default; };   // chip_format: field of register 0x208
struct Image {                                                        // owned by surfaces.cpp
    VkImage image; VkImageView view; VkFormat format; VkImageAspectFlags aspects; u32 width, height; VkImageLayout layout; VkPipelineStageFlags2 stage; VkAccessFlags2 access;   // host size (scaled); the last use
};
struct Bound { Image* colour[kTargets]; Image* depth; u32 width, height; u32 colours; };      // the chip's size (not scaled); which colour targets are on
struct Room { VkBuffer buffer; VkDeviceSize offset; u8* data; };      // memory the CPU writes and the chip reads until the current commands are done
struct Settings { bool window = true, vsync = true, check = false; float scale = 1; u32 lines = 720; bool across = true; u32 window_width = 1280, window_height = 720; bool fullscreen = false; };   // check: Vulkan's validation layer. lines: height of the pictures for the console's 720, 0 = as in the window; scale: times that; across: a wide picture gets more pixels across
struct Device {
    VkInstance instance; VkPhysicalDevice physical; VkDevice device; VkQueue queue; u32 family; VkPhysicalDeviceProperties properties; Settings settings;
    VkDescriptorSetLayout layout; VkPipelineLayout pipeline_layout; VkPipelineCache cache;     // the layout described above
    bool libraries, dynamic_raster;                                   // the driver puts pipelines together from parts quickly; polygon mode and depth clamp can be set in the command buffer
};
extern Device device;
bool device_start(const Settings&);                                   // also opens the window (its own thread) unless settings.window is false. false: no usable Vulkan, already logged
extern std::atomic<u32> stop_steps;                                      // goes up while the shaders are given back at the end: whoever waits for that gives up only when nothing moves
void device_stop(bool for_good = false);                              // for_good: the program ends right after; on an Intel card the emptied device is then left to Windows (surfaces.cpp says why)
VkCommandBuffer commands();                                           // the buffer being recorded, outside vkCmdBeginRendering unless between render_begin and render_end
u64 submit();                                                         // sends what is recorded; returns its number on the timeline
void wait_done(u64 number); u64 last_done(); bool done_within(u64 number, u32 ms);      // done_within: from any thread
extern std::atomic<bool> card_lost; extern void (*answers_halt)();                                        // called before the end after a lost card
extern double show_moment; extern void (*hold_picture)(double moment); // for the next picture: the moment of the game that it shows (rate.h), 0: at once. hold_picture is asked by a thread of its own when the card has finished it, and comes back when it is time
extern bool show_even; extern void (*hold_even)(double tick, double most);      // the same with even_hold (rate.h): show_moment is a tick then
void pictures_out();                                                  // none is held back any more
bool is_done(u64 number);   // is_done: may say no a little too long (until the next submission)
Room room(VkDeviceSize bytes, VkDeviceSize alignment);                // never fails: submits and waits when full
VkDeviceSize room_size(const Room&, VkDeviceSize bytes);              // how much of its buffer shaders can reach, for a room of so many bytes
extern u64 handles_gone;                                              // counts views and buffers that were destroyed: a new one can have the same name
void to_layout(Image&, VkImageLayout, VkPipelineStageFlags2, VkAccessFlags2);   // records a barrier if one is needed
bool bind_targets(const State&, Bound& out);                          // finds or makes the images of the current surface registers; loads what the CPU wrote there before
extern std::atomic<u32> far_jump;                                    // shaders.cpp
void step_mark(const std::string& what); void steps_frame();          // TMX_STEP_TIMES
void render_begin(const Bound&); void render_end(std::source_location from = std::source_location::current()); extern char pass_why[96]; extern const u64* pass_counter;                   // dynamic rendering, load and store. Copies end it by themselves
bool bind_texture(const State&, u32 unit, bool vertex, const TextureInfo&, VkDescriptorImageInfo& out, u32 components = 15);          // a render target when one lies there (also as another format or a part of it), else uploads. Layout as in `out`. components: those the program uses; a copy of the depth is not made again for a new stencil that nobody looks at
void changed_by_cpu(Space, u32 offset, u32 bytes);                    // memory was written through the queue (inline transfers): images there are out of date
void drawn(const Bound&);                                             // after draws and clears: these images are newer than memory
void write_back(Space, u32 offset, u32 bytes);                        // the CPU is about to read this memory: copies newer images into it and waits. offset 0, bytes ~0 = everything
bool copy(Space from, u32 from_offset, u32 from_pitch, Space to, u32 to_offset, u32 to_pitch, u32 row_bytes, u32 rows);        // chip to chip, between images where possible. false: do it in memory
struct Blit { Space from_space, to_space; u32 from_offset, from_pitch, from_width, from_height, from_format, to_offset, to_pitch, to_format; float x, y, dx, dy; s32 clip_x, clip_y, clip_w, clip_h, out_x, out_y, out_w, out_h; bool smooth, swizzled; u32 to_width, to_height, operation; };
bool blit(const Blit&);                                               // the chip's scaled copy (0xC300.. and 0xC400..). false: do it in memory
struct Shown { Space space; u32 offset, pitch, width, height; };
void show(const Shown&);                                              // puts a screen into the window (or only finishes the frame without one); keeps the picture's shape
bool screenshot(const Shown&, const char* png);                       // what show would show, at the image's own size
extern u32 size_rests; void scene_over(bool by_card); bool hdr_tracks(const Image*); void hdr_gone(const Image*); bool hdr_filter(const Bound&, VkImageView looked_at, Image*& target, VkDescriptorImageInfo& light); void hdr_filtered(bool with_light);      // hdr_tracks: this is the picture that signs are drawn on now, and its alpha keeps how much of the scene is left (hdr.h)
 void picture_size(u32 lines, float scale);                            // Settings::lines and scale while the game runs, from any thread; seen a quarter of a second later. ~0, 0: as before
void picture_size_now(u32& lines, float& scale); void size_photo(u32& width, u32& height); bool screen_pixels(const Shown&, std::vector<u8>& blue_first, u32& width, u32& height); void image_pixels(VkImage, u32 width, u32 height, u32 bytes, std::vector<u8>&);      // the photo mode: what was asked for last; the size for "display" at 100 %; what show would show, in memory; a picture of the effects (its layout is GENERAL), so many bytes a pixel
u32 lines_of(const char* resolution);                                 // display, 2560x1440 ..
HWND window(); bool window_closed(); void window_away();      // window_away: nobody sees it any more, without a question; from any thread
void show_vsync(bool on);                                             // vertical sync from the next picture on, from any thread
void whole_part(u32 w, u32 h, u32& to_w, u32& to_h);                   // the size of a part of the console's picture where the signs are drawn
bool scene_light(VkImage&, u32& width, u32& height); void light_end(); extern bool light_target; bool light_is_side(const Image*); int light_step(const Bound&, VkImageView looked_at, Image*& target, VkDescriptorImageInfo& source); void light_stepped(int step, const Bound&, bool made); bool light_due(const Image* target); bool light_glow(VkImageView); void light_finish();      // light_scene.inc
extern bool tiles_in_main;                                             // the game says so: its SPUs or its main processor work on pictures that the chip has left in tiles in main memory, so they must lie there in the console's order (surfaces.cpp)
void main_tile(u32 number, u32 offset, u32 bytes, u32 pitch, u32 bank); u32 main_tile_place(u32 x, u32 y, u32 pitch, u32 bank);
extern bool shadows_leave_nothing;                                    // the game says so (surfaces.cpp)
extern u32 small_colours_stay;                                       // colours no wider than this (glow, blur) are not made larger than the console had them: surfaces.cpp
inline bool strips_are_lost = false;                                   // a game that draws its scene a little narrower than its pictures are, to hold its rate, and puts pictures of many shapes into the same memory: what is left of the old one in the strips beside the new one is not saved (surfaces.cpp, crumbs). Only who draws there gets the strips so; a copy or a texture brings the right bytes. Saves a wait for the card each time; the bytes in the strips are then not those of the console
extern bool scene_two_samples, scene_two_samples_ever; extern Image* scene_depth; extern float scene_view[8];      // a game whose scene is what goes into a target of 1280x720 with two samples a pixel says so; the depth picture of its scene, and the scale and offset of its viewport (VertexBlock) without the shift: rsx.cpp tells them (up_scene.inc)
// A game whose scene goes into a plain picture of 1280x720 and which can say when it is complete (chip_scene_finished, on the drawing thread): everything into such a picture before that is the scene. Signs come on top of it, at full size, in the same place of the memory.
// An upscaler makes the finished scene large and smooth there; false: none did, and the game's own smoothing is due. Whether a picture has a scene is taken from the one before it. Two players in one picture: no upscaler. The depth may be cleared in the middle of it
// scene_glow: its fire, sparks and lamps never get brighter than white in the game itself, so for HDR what is drawn by adding light gets a brighter middle, as much as the player wants (hdr_look). Said before main begins, like scene_two_samples_ever
// A game that keeps its whole scene in ONE place of graphics memory (8 bits, any number of lines, one or two samples), from the first draw to the last, and takes it to the screen of 1280x720 with one draw, through a table or not: it names the place (offset and pitch). While HDR or a colour is wanted
// the picture behind that place is made of floats, so what is brighter than white lives through light shafts, tints and glow; after the draw to the screen light_over.frag puts it back on top of what the game made of it (scene_over_white, light_scene.inc). Nothing else of the game sees a difference
extern u32 scene_place, scene_pitch; void pipes_in_floats(); bool scene_over_due(const Bound&); void scene_over_white(const Bound&);
extern bool scene_marked, scene_halves, scene_glow; bool scene_open(); bool scene_waits() /* this picture's scene is drawn at full size and is not complete yet */; bool scene_finished(Space, u32 offset, u32 pitch, u32 width, u32 height); void scene_depth_kept(Image&); bool chip_scene_finished(Space, u32 offset, u32 pitch, u32 width, u32 height);      // scene_halves: rsx.cpp saw a draw that takes only a part of the picture
bool of_the_scene(const Bound&);                                     // these targets are pictures of the 3D scene (an upscaler wants all of them shifted a little)
void fill_image(const Bound&, float& width, float& height);          // for them: the size of the image, whole pixels. 704 lines can be 938.67 of its 939, and an upscaler takes all of an image for the whole scene
void size_whole(u32& width, u32& height); void size_now(u32& width, u32& height, u32& percent);                 // the pictures of the game as they are drawn now, and how much of the internal resolution that is: less than asked for when the card cannot do it
// Another picture in the place of one of the game's textures: larger if you like, for signs that show the buttons of the player's controller. stand_in is asked on the graphics thread for a texture that was looked at anew; hash: of its content in the game's memory; blocks: its first level as the
// card gets it (of formats with blocks: those), only there when it was just read, else null. Null: the game's own. The answer has to live on; `number` changes with the pixels. Whoever has a new answer counts stand_in_news up. Null when no game wants it
struct StandIn { u32 width = 0, height = 0, number = 0; std::vector<u32> px; const StandIn* others[3] = {}; };      // others: for the second to fourth player of a split screen, as large as this one; null: the same for all      // red in the lowest byte, colours not multiplied by alpha
extern const StandIn* (*stand_in)(const TextureInfo&, u64 hash, const u8* blocks); extern std::atomic<u32> stand_in_news;
extern std::atomic<u32 (*)(const State&, const TextureInfo&)> stand_in_view;     // set while several players have a part of the screen each: whose this draw is, 0 to 3; asked for every texture that is bound, so it has to look at the texture first
extern void (*size_refused)(u32 asked, u32 got, u32 width, u32 height);       // told once for each wish that does not fit, in per cent, on the graphics thread
bool size_squeeze();                                                  // a picture of the present size got no memory: the next size is a smaller one. false: it is the smallest already
bool window_picture(const Shown&, u32 width, u32 height, const char* png);       // for tests: what a window of that size would show, without what lies over it
// More of surfaces.cpp:
bool bind_targets(const State&, Bound& out, u32 want, u32 anew = 0);                // want: bits 0..3 colour targets, 4 depth. Without a bit that target stays null and is not brought up to date. anew: these are cleared entirely right after, so what was in memory does not matter. The other form wants all
void drawn(const Bound&, u32 what, const s32* area = nullptr);                                   // the same bits: what can really have been written (depth writes off: without 16; 32: of the depth picture only the stencil). The other form means all. Saves copies when a picture is read while it is bound
void render_scale(const Bound&, float& x, float& y);                  // host pixels for one of the chip's pixels: Settings::scale, twice that in directions with more samples (anti-aliased targets are images of all samples)
void reads_done();                                                    // waits until the card has read what it reads out of the game's memory itself (direct.h): before a label tells the game that it may write there
void cpu_will_change(Space, u32 offset, u32 bytes);                   // before writing memory by hand (changed_by_cpu follows): what others wrote there before must not be taken for ours
bool shelf_wanted();                                                  // TMX_SHELF=1 (shelf.h)
void memory_doubt();                                                  // new commands came into sight: the game may have written their vertices since the last look. They are looked at again before the shelf (shelf.h) or the mirror (mirror.h) is used
void memory_may_have_changed();                                       // the CPU or an SPU had its turn (the chip waited for a label, 0x68): textures and images in main memory are compared with memory again. show does this too
u64 recording_number();                                               // the number that the commands now being recorded will have
u64 state_number();                                                   // changes when a new command buffer has begun or this part has drawn itself: everything bound or set in the command buffer is gone
extern void (*before_render_end)();                                   // called just before vkCmdEndRendering, also when a copy or a full ring ends it: to end a query. May be null
extern u32 validation_messages;                                       // counted while Settings::check is on
struct Statistics { u64 passes, barriers, submits, transfers, loads, loaded, stores, stored, forced_stores, block_copies, reshapes, begun_anew, images_again, uploads, uploaded, hashed, copies, blits, ring_waits, found_changed, asked, ask_ticks, pages_written, surfaces_made, chains, presents, waited, direct, shelved, shelves, imports_dropped, doubts, looks, resized, card_work, images, blocks, bytes; }; extern Statistics statistics;   // since the start; the last three: now

// ---- for effects of a game on the graphics card, and for a game that wants another shape of the picture
// surfaces.cpp: the image that holds this part of memory (bytes: of a pixel) and where in it. write: all of it is going to be written, image_filled must follow; else it is brought up to date. false: there is none
struct ImagePart { Image* image; VkRect2D part; u32 x0, y0, x1, y1; };
bool image_at(Space, u32 offset, u32 pitch, u32 width, u32 height, u32 bytes, bool depth, bool write, ImagePart& out); void image_filled(const ImagePart&);
bool smooth_edges(Space, u32 offset, u32 pitch, u32 width, u32 height, u32 least, u32 share, u32 kind = 0);      // edges_scene.inc: the edges of this picture of 32 bits, in place, as "edgepost-mlaa" on the SPUs does it. least: a step of a colour from which on it is an edge (of 256), share: or the brightest colour >> share; above 31: or so many 256ths of it. kind: which version of that program: 0 the fourth game's (a pixel alone takes an eighth), 1 the first and the fifth game's (it takes 55 of 256). false: not possible
bool blur_along(Space, u32 offset, u32 pitch, u32 width, u32 height, Space small_space, u32 small_offset, u32 small_pitch);      // the same picture in place, blurred along the directions in a picture of half its size (alpha: how much, red, green: the way, 127 is none), as some games let the SPUs do it
bool glow_over(Space, u32 offset, u32 pitch, u32 width, u32 height, Space small_space, u32 small_offset, u32 small_pitch);      // the same picture in place: the light in a picture of half its size, blurred widely and added one and a half times, as some games let the SPUs do it
bool glow_fails();                                                    // the card has no memory for it: glow_over says no and leaves the picture as it is, until the next start or a card made anew. Any thread may ask, best before the light is painted: then the game takes the way it had without us

// ---- rsx.cpp
struct Chip;                                                          // everything between the queue and Vulkan
void chip_start(State&, const Settings&);                             // at _cellGcmInitBody
void chip_method(State&, u32 method, u32 value);                      // every command; calls State::set and acts. Labels, reports and flips stay in gcm.cpp, which calls the next ones first
u32 chip_values(State&, u32 method, u32 step, const u8* words, u32 n);   // the same for the values behind one header (step 4 or 0, words as the console stores them), as far as they are only to be kept. Returns how many it took: chip_method has to do the next one
// The same for whole commands as they stand in the queue, header after header, at most `most`: returns the bytes of the commands that are done, headers: how many. It stops before a command that is more than values; done: so many values of that one are taken already
u32 chip_run(State&, const u8* commands, u32 bytes, u32 most, u32& headers, u32& done);
void chip_tell(u32 method);                                            // from now on method() in gcm.cpp hears this one too (the graphics thread)
void chip_waited(State&);                                             // the chip has waited for a label (0x68), and the wait is over: what the CPU or an SPU wrote meanwhile counts from here on
inline u32 progress_from = 0, progress_to = 0;                        // labels (places, 1D6C; from one up to before the other) that only say how far the chip has read the vertices which SPUs put into a ring: they are written at once, for the vertices are
                                                                      // copied when they are drawn. No picture is brought back and no question about visible dots is answered at them; every other label does both as before. A game sets them that knows its own (Edge writes one for each SPU)
inline u32 counting_label = 0;                                        // a label (its place, 1D6C) in which the game counts how far the chip is, before every draw. No picture is brought back to memory at it; the next other label or the end of the picture does that. Only for a game that has another label between the last draw into a picture
                                                                      // and the moment when a processor reads it: whoever waits for this count alone gets the old picture. 0: there is none
void chip_before_label(State&, bool counts = false);                  // the CPU or an SPU is about to be told that the chip is done: what it will read must be in memory
void chip_report(State&, u32 kind, u64& samples);                     // the value of a zpass report (0x1800); may wait
void chip_ask(u32 report, u32 where);                                // after 0x1800 (report: its value): the exact number is wanted at `where`
void chip_answers(State&, void (*tell)(u32 where, u64 samples));     // tells all that were asked for, in order, with one wait at most
bool chip_asked(u32 report); bool chip_owes_answers();      // chip_owes_answers: were questions asked that nobody has answered yet?                                         // that place has a question without an answer: answer it before 0x1800 goes there again
void chip_flip(State&, const Shown&);
void chip_stop();                                                     // before device_stop
}
