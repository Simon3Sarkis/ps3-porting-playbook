// What the console's shader programs compute, worked out on the CPU without the translator: the judge in shader_test.cpp. Slow and plain on purpose.
// A value is not one number but the range in which a correct translation may end: rounding of 32 bit steps, half precision kept or rounded, filter precision, and so on.
// Where the console's answer is not known (0/0, infinities, logarithm of negative numbers...) the range is everything, and `doubts` says why.
#pragma once
#include "gpu.h"
#include <cmath>
#include <functional>
namespace tmx::rt::gpu::reference {
struct Num {
    double lo = 0, hi = 0;
    bool known() const { return lo > -1e300 && hi < 1e300; } bool point() const { return lo == hi; } bool has(double x) const { return x >= lo && x <= hi; }
};
Num exact(double x);                                                  // NaN and infinities become `anything`
Num anything(); Num hull(Num a, Num b); Num around(double x, double error);
enum Doubt : u32 { DIVIDE_BY_0 = 1, ROOT_OF_NEGATIVE = 2, ROOT_OF_0 = 4, LOG_OF_0 = 8, TOO_LARGE = 16, HALF_TOO_LARGE = 32, NORMAL_OF_0 = 64, UNWRITTEN = 128, RAW_BITS = 256, FAR_CONSTANT = 512, BRANCH = 1024, NOT_IN_REFERENCE = 2048, LAST_DOUBT = 4096 };
std::string doubt_names(u32);

// ---- textures: the test gives a function that knows what lies in them. All four pixels of a quad at once ([pixel][component]), pixels in the order (0,0) (1,0) (0,1) (1,1)
struct Sample { u32 unit; enum Kind { PLAIN, BIAS, LEVEL, GRADIENT } kind; Num at[4][4]; Num level[4]; Num dx[4][4], dy[4][4]; };   // `at`: after the division of TXP, before texture_scale
using Lookup = std::function<void(const Sample&, Num (*out)[4])>;

// ---- vertex programs
struct Vertex { Num out[16][4]; u8 written[16]; u32 doubts, steps; bool lost; };   // lost: the way through the program depends on rounding, or it did not end
void fetch(const State&, u32 attribute, const u8* bytes, size_t size, const VertexBlock&, u32 vertex, Num out[4]);        // the value of an attribute for gl_VertexIndex = vertex
void run_vertex(const State&, const Num (*attributes)[4], Vertex& out, const Lookup* = nullptr);
u32 vertex_inputs(const State&);                                       // bit mask of attributes that the program reads (all instructions from the start to the end mark, also those behind branches)
std::string vertex_text(const u32 words[4]);                          // one instruction, readable

// ---- fragment programs
struct Quad {                                                         // inputs as the chip numbers them: 0 position, 1 2 colours, 3 fog, 4..13 texture coordinates, 14 facing
    Num input[16][4][4]; Num inverse_w[4];
};
struct Pixels { Num colour[kTargets][4][4]; u8 colour_written[kTargets]; Num depth[4], alpha[4]; bool depth_written; enum : u8 { NO, YES, MAYBE } killed[4]; bool lost[4]; u32 doubts, steps; bool overlap; };   // overlap: the result depends on H registers being halves of R registers
void run_fragment(const State&, const Quad&, const Lookup&, Pixels& out);
struct Text { u32 at, words[4]; bool constant; };                     // `at`: place in units of 16 bytes
std::vector<Text> fragment_words(const State&);                       // the current program (0x8E4), words put right
std::string fragment_text(const Text&, const float constant[4]);
u32 fragment_inputs(const State&);                                    // bit mask of inputs that are read
u32 fragment_units(const State&);                                     // bit mask of texture units that are read
}
