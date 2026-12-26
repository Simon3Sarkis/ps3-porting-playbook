// What moves in the scene, for upscalers with a memory (upscale.h): they need to know for every pixel where it was in the last picture. The still world follows from the depth and the two cameras. The rest is found here: each draw that writes depth is
// noted with the constants its position depends on (vertex_place in shaders.cpp), and when the scene is over it is compared with the draws of the last picture. Those that moved are drawn once more (up_scene.inc).
#pragma once
#include "gpu.h"
#include <span>
#include <vector>
namespace tmx::rt::gpu {
struct VertexPlace { u64 fixed[8] = {}; bool indexed = false, known = false; };      // the constants that the position of a vertex program is made of: those with a fixed number, and whether there are some that it counts out (a skeleton, one matrix of many)
void vertex_place(const State&, VertexPlace&);                         // shaders.cpp
struct MoveMark { u32 camera = 8, world = 31, both = 32, lens = 12; };            // where a game keeps its matrix from the world to the screen (four constants); from which constant on the matrices of things lie; and where one lies that is already multiplied with the camera
extern MoveMark move_mark; extern bool moves_on;
struct VertexPart;
struct Again { VertexPart* vs; VkBuffer buffer, indices; u32 block, topology, cull, front, count, first; s32 base; u8 type; bool indexed, restart; };      // what it takes to draw it once more: `block`: where its VertexBlock lies in `buffer`
struct Moved { u32 again, slots, values, count; };                    // the draw; which constants (moves_slots) had which values (moves_values) in the last picture
void moves_constants(u32 from, u32 count);                            // these constants were just written
void moves_note(const State&, const VertexPlace&, u64 program, u32 attributes, bool indexed, std::span<const Primitive> parts, const Again&);      // for each draw of the scene that writes depth
struct MoveCamera { float now[4][4], was[4][4]; bool both; };         // both: this picture's and the last one's are known
const std::vector<Moved>& moves_found(MoveCamera&);                    // the scene is over: what moved in it. All that moves_found and the functions below give is good until moves_picture()
const Again& moves_again(u32); const u16* moves_slots(); const float (*moves_values())[4];
bool moves_inverse(const float (&)[4][4], double (&to)[4][4]); extern float moves_lens[4][4]; extern bool moves_seen;      // moves_lens: the matrix from the eye's space to the screen, if a program of this picture used one (constants 12 to 15): moves_seen
void moves_forget();                                                  // before the programs go (pipes_stop): a thread may still be making something of them, and what was made is given back. It was done after them, and a game that had upscaled fell over now and then while it was ending
void moves_seen_first(VertexPart*);                                     // this program draws something in the scene for the first time (up_scene.inc): what it takes to draw its movement is made beside the game
void moves_picture();                                                 // a picture is over
}
