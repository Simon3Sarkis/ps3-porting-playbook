// The picture effects as compute shaders: what both halves share (gpu-effects-a: 14, 17, 24, 13, edges, the frame; gpu-effects-b: 22, 33, 32, 23, 11, 18, 35, 20, 34).
// Needs only a device, a command buffer and somebody who hands out upload memory, so it runs in the game and in a test program alike. passes.cpp (gpu-effects-a) implements the shared part.
//
// Rules
//  * One descriptor scheme for every shader (set 0, push descriptors), written once in passes.glsl:
//      0 .. 7   sampled pictures: combined samplers, clamp at the edge. DEPTH, NUMBERS and HALF_Z have a nearest sampler, all others a linear one; texelFetch works on all
//      8 .. 11  storage images (write the format in the shader: rgba16f, r32f, r16f, rgba8)
//      12       uniform buffer Block (passes_block.h): all numbers of this view
//      13       storage buffer SUMS: 128 whole numbers, sum of the log brightness * 2048 and number of pixels of 64 tiles (13 adds to them, the CPU reads); all views share them
//      push constants: 32 bytes, eight 32-bit words, free for each dispatch
//  * All own pictures are in VK_IMAGE_LAYOUT_GENERAL all the time. run() puts a memory barrier (compute write -> compute read and write) in front of every dispatch unless told not to.
//  * Light is decoded once, by light_and_smoke(): from there on linear RGBA16F in the game's units, light = rgb byte * M byte / 256 (0 .. 255). MOTION etc. are in pixels of 1280x704.
//  * Split screen: all passes run once for each view, one view after the other. The own pictures have the size of ONE view, so nothing can run over from one into the next: a pass sees its view as if it
//    were the whole picture. Only the pictures of the game (COLOUR .. SMOKE) hold all views: read them at there(p) and in_smoke(p), which never leave the view. place() puts the finished views together in WHOLE.
//  * Everything that has a size in pixels is given for 1280x704 and is multiplied by s where a shader reads pictures.
//  * One function per pass; it reads and writes the pictures named beside it and nothing else.
#pragma once
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <span>
#include <string>
#include <vector>
#include "vk.h"
namespace tmx::rt::gpu::post {
using u8 = uint8_t; using u16 = uint16_t; using u32 = uint32_t; using u64 = uint64_t; using s32 = int32_t;
#include "passes_block.h"

enum Pic : u32 {
    // the game's own, at the scene's size; handed in with Frame::in (any layout that can be sampled)
    COLOUR,     // ambient light, 8 bits, rgb and M in alpha   (AB0000 -> 40472A80)
    SUN,        // direct light, the same                      (1190000 -> 407E2A80)
    DEPTH,      // depth 0 .. 1, one float (24 bits of it count)      (1870000 -> 40B52A80)
    NUMBERS,    // the low byte of the depth word: object number * 2 (+ 1); usampler2D: the stencil of the same image
    SMOKE,      // smoke and fire, half size, RGBA16F, colour / 32    (1BE0000 -> 40026A80)
    // made here. size: full = w x h, half, or fixed (glow_size and halves of it)
    HALF_Z,     // R32F    half    b half_depth
    OCCLUSION,  // R16F    half    b occlusion (after its blur): 0 .. 2, 1 = neutral
    OCCLUSION2, // R16F    half    b, between
    VELOCITY,   // RGBA16F full    b velocity: x, y in 1280x704 pixels (the game's byte / 4), length (byte / 8), amount of distance blur 0 .. 1 (byte / 256)
    LIGHT,      // RGBA16F full    a light_and_smoke: the lit scene
    HAZE,       // RGBA16F full    a light_and_smoke: smoke and fire, colour * 32, alpha 0 .. 1
    SOFT,       // RGBA16F full    a distance_blur: LIGHT with far things unsharp
    MOVED,      // RGBA16F full    a motion_blur
    TONED,      // RGBA16F full    a tone: smoke over it, exposure, without its bright part
    BRIGHT,     // RGBA16F fixed   a tone: the bright part, what 11 starts from (407E2A80 .. there)
    GLOW0, GLOW1, GLOW2, GLOW3,     // RGBA16F fixed 1, 1/2, 1/4, 1/8    b glow, final sum in GLOW0
    GLOW_A0, GLOW_A1, GLOW_A2, GLOW_A3, LENS, LENS_A,   // RGBA16F, b, between (A: same size as the one with the number; LENS: 1/4)
    FINAL,      // RGBA8   full    b final_colours: display colours, alpha 0
    SMOOTH,     // RGBA8   full    a edges
    A0, A1, A2, A3, A4, A5,         // a, between (sizes and formats in passes.cpp)
    // only at the console's own size (one() in passes_a.cpp), where a light is always four bytes: they take the place of LIGHT .. TONED and A0 .. A2
    APART,      // R32F    half    HALF_Z taken apart into 4x4 small pictures
    FARTHEST,   // R32F    half    the farthest raw depth of 2x2 pixels
    LIGHT4,     // RGBA8UI full    LIGHT, then SOFT
    HAZE4,      // RG32UI  full    HAZE: the four bytes, alpha 0 .. 255
    WAY4,       // R32UI   full    VELOCITY's x, y (quarter pixels) and length (eighths), a byte each
    AMOUNT,     // R16F    full    VELOCITY's amount of distance blur
    FAR4,       // RGBA32F fixed 1 A2
    TONED4,     // RGBA8UI full    TONED
    ROWS4,      // R32UI   full    what post_edges_find says for the rows (A5: for the columns)
    MARKS4,     // R8UI    full    what post_one_marks has seen: the low byte of post_marks
    TILES4,     // R32UI   small   the longest way in every tile of 64x88 pixels, eighths
    UP_COLOUR, UP_DEPTH, UP_MOVES, UP_MASK, UP_SPEED,      // only with an upscaler, at the scene's size: what it is given (post_up_in.comp), and VELOCITY as it comes
    UP,         // RGBA16F full    the large picture that the upscaler makes. With one, HALF_Z .. OCCLUSION2, LIGHT and HAZE have the scene's size, all others the large one
    WHOLE,      // RGBA8   the whole picture, only there with more than one view    place: the finished views beside each other
    SHINE,      // RGBA16F full    with Options::light: the scene as light, BT.709, the display's code going on above 1 = white (hdr.h)
    SHINE2,     // RGBA16F full    between, and after the edges
    SHINE_ALL,  // RGBA16F         as WHOLE
    PICS
};
struct Image { VkImage image; VkImageView view; VkFormat format; u32 w, h; };
struct Upload { VkBuffer buffer; VkDeviceSize offset; u8* data; };   // written by the CPU, read by the chip until this picture's commands are done
struct Gear {                                                        // what the outside gives, once
    VkPhysicalDevice physical; VkDevice device; VkPipelineCache cache;
    Upload (*upload)(VkDeviceSize bytes, VkDeviceSize alignment);
    void (*say)(const char* text);                                   // the log
};
struct Options {                                                     // changes of the look; all as the console has it by default
    bool on = true, distance_blur = true, motion_blur = true, occlusion = true, glow = true, lens = true;
    u32 edges = 1;                                                   // 0 none, 1 the game's (MLAA), 2 our own
    u32 motion_samples = 0;                                          // each way; 0 = by the size
    float motion_strength = 1;
    bool clean_glow = false, smooth_curve = false;                    // b: options_b[0].x, .y
    float lens_focus = 0, lens_circle = 0, lens_most = 0, lens_of = 0, lens_look = 0;             // the photo mode (photo_hooks.h): with a circle above 0 post_photo_soft.comp makes the unsharpness instead of the game's way
    bool light = false;                                              // the last effect also makes SHINE, for HDR
    bool strict = false;                                             // for tests: also the slips of the SPU programs (black or nothing beside the picture, 24's slip to the left); options_a[0].x
};
struct Frame;
struct Up {                                                          // for a picture that an upscaler makes large. block: the numbers of the large picture; Frame::block is the scene's until the upscaler is through
    Block block; Upload uniform; float x, y, smoke = 1; bool (*work)(Frame&) = nullptr;      // x, y: how far the scene was shifted, in its pixels. smoke: how much of the smoke's density goes into the mask. work: records the upscaler, false: it could not
    bool done = false;
};
struct Frame {                                                       // one picture
    Up* up = nullptr;
    VkCommandBuffer cb; Block block; Options options; Upload uniform; u32 turn = 0;      // turn: set by the first view's begin(), for sums() and times()
    u32 view = 0, views = 1;                                         // begin(), the passes and end() once for each view in the same Frame, block filled anew each time
    struct In { VkImageView view; VkImageLayout layout; } in[SMOKE + 1];
};

// ---- the shared part (passes.cpp)
bool start(const Gear&); void stop();                                // pipelines are made when first used, or all by warm(). false: this chip cannot (said through Gear::say)
extern bool one_by_one;                                               // for tests, before resize(): at the console's size too the passes that are there for every size, one after the other
extern bool light_wanted;                                             // before resize(): SHINE and its like are there; the passes for every size are used then
bool one_size();                                                     // the pictures for the console's own size are there: all() takes the short way
bool resize(u32 w, u32 h, u32 lines = 704, u32 whole_w = 0, u32 whole_h = 0, u32 scene_w = 0, u32 scene_h = 0);   // the size of one view in host pixels and its lines on the console; whole: of all views together, 0: there is only one. Makes the pictures. scene_w, scene_h: of the scene, for an upscaler. false: no memory. Only when the chip does not use them any more
const Image& picture(Pic);                                           // an own one
struct Size { u32 w, h; }; Size size_of(Pic);
// How the game cuts its picture now, in the console's pixels: 1 view of 1280x704; 2 of 1024x352, one above the other; 4 of 640x352 (three players too: the fourth is black then). false: some other way, or no picture yet
struct Rect { u32 x, y, w, h; }; struct Cut { u32 views, w, h; Rect view[4]; }; bool read_cut(const u8* g, Cut&, const char** why);
Rect part_of(const Cut&, u32 view, u32 w, u32 h);                    // where a view lies in a picture of w x h that holds all of them. All have the same size; with an odd one they share the pixels in the middle
// Fills a Block from the game's memory; g + address = where the byte stands. w, h: of the picture with all views. false: a setting that nobody has seen (debug bytes): use the SPU programs. why: for the log
bool read_block(const u8* g, u32 w, u32 h, Block&, const char** why, u32 view = 0);
void begin(Frame&);                                                  // after block, options and in are filled: uploads the block, brings new pictures into their layout. At most kTurns pictures may be on their way
void end(Frame&);                                                    // behind the last pass: what was written may be read by anything that follows; with the last view the sums go to the CPU
const Image& light_picture();                                        // the scene as light, behind end() of the last view; image null: there is none
void place(Frame&, Pic shown);                                       // before end(): the finished view to its place in WHOLE
constexpr u32 kTurns = 4;
// One dispatch. `code`: a k_..._comp array of a header made by shaders/make.py. in: bindings 0.., out: bindings 8... w, h: how many invocations are wanted; the shader's group is 8x8. PICS in a list = leave this binding out
struct Push { u32 v[8] = {}; Push() = default; template <class... T> Push(T... t) { u32 i = 0; ((memcpy(&v[i++], &t, 4)), ...); static_assert(((sizeof(T) == 4) && ...) && sizeof...(T) <= 8); } };
void run(Frame&, std::span<const u32> code, std::initializer_list<Pic> in, std::initializer_list<Pic> out, u32 w, u32 h, const Push& push = {}, bool barrier = true, u32 group = 8, u32 deep = 1);      // group: when the shader's is another one; deep: groups one behind the other
void run(Frame&, std::span<const u32> code, std::initializer_list<Pic> in, std::initializer_list<Pic> out, const Push& push = {}, bool barrier = true);     // size of the first `out`
// The same with the list of runs at binding 13 in place of the sums (only with one_size()): kFill: as run(), the shader fills the list; kUse: one group for every 64 entries of it
enum ListUse { kFill, kUse }; void run_list(Frame&, std::span<const u32> code, std::initializer_list<Pic> in, std::initializer_list<Pic> out, ListUse, u32 group = 8);
void warm();                                                         // makes the pipelines of codes_a() and codes_b()
std::span<const std::span<const u32>> codes_a(), codes_b(), codes_one(), codes_look();
extern Pic light_shown;                                               // SHINE or SHINE2, whichever holds the finished light of this view; PICS: none was made
void stamp(Frame&, const char* name);                                // a time stamp when measuring is on: the time since the last one belongs to `name`
void measure(bool on); struct Time { std::string name; double ms; }; std::vector<Time> times(u32 turn);   // when that picture's commands are done; empty: not measured
bool sums(u32 turn, float to[64]);                                   // the mean log brightness of the 64 tiles in the game's order, when that picture's commands are done

// ---- gpu-effects-b (passes_b.cpp)
void half_depth(Frame&);        // 22: DEPTH -> HALF_Z
void occlusion(Frame&);         // 33, 32: HALF_Z -> OCCLUSION (through OCCLUSION2)
void velocity(Frame&);          // 23: DEPTH, NUMBERS -> VELOCITY
void glow(Frame&);              // 11, 18, 35, 20: BRIGHT -> GLOW0
void final_colours(Frame&);     // 34: TONED, GLOW0 -> FINAL
// parts of these for the short way of passes_a.cpp
void occlusion_blur(Frame&, u32 round); void glow_add(Frame&, Pic from, Pic to, bool barrier = true); void glow_lens(Frame&, Pic from, Pic to); Push final_numbers(const Frame&);
// The way back of the exposure: puts the 64 brightnesses of picture `turn` (its commands are done) where the game's code reads them, 00F5A640. false: there are none; then the game gets
// numbers that leave its exposure as it is (exposure: Block::tone.x), never zeros, which would make the picture white
bool brightness_to_game(u8* g, u32 turn, float exposure);
bool brightness_to_game(u8* g, u32 turn, const float* exposures, u32 views, bool use = true);     // one exposure for each view, their tiles follow each other. use: false: do not take what was measured (the views were others then)
// ---- gpu-effects-a (passes_a.cpp)
void light_and_smoke(Frame&);   // 14: COLOUR, SUN, DEPTH, OCCLUSION, SMOKE -> LIGHT, HAZE
void distance_blur(Frame&);     // 17: LIGHT, VELOCITY.w -> SOFT
void motion_blur(Frame&);       // 24: SOFT, VELOCITY -> MOVED
void tone(Frame&);              // 13: MOVED, HAZE -> TONED, BRIGHT, sums
void edges(Frame&);             // task 00: FINAL -> SMOOTH
Pic before_tone(const Frame&);  // what tone() starts from
bool looked(const Frame&);      // colours, a photo look or HDR are wanted: post_look.comp takes the place of the last effect
// ---- passes_up.cpp
extern bool still; bool enlarge(Frame&);           // LIGHT, HAZE, DEPTH, NUMBERS -> UP by the upscaler, and VELOCITY for the large picture; from there on Frame::block is Up::block. false: it could not
std::span<const std::span<const u32>> codes_up();
void photo_soft(Frame&);        // the photo mode: LIGHT -> SOFT, HAZE -> MOVED, by DEPTH and the lens in the options
Pic all(Frame&);                // everything in the game's order; returns the picture to show (FINAL or SMOOTH)
}
