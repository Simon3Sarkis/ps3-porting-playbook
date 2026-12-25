// One version of the effect passes behind a few functions, so that two versions lie in one program (side.cpp is compiled once for each, with another name for the namespace)
#pragma once
#include "vk.h"
#include <string>
#include <vector>
namespace fx {
struct Given { VkImageView view[5]; };                                 // COLOUR, SUN, DEPTH, NUMBERS, SMOKE, all in SHADER_READ_ONLY
struct Knobs { bool distance = true, motion = true, occlusion = true, glow = true, lens = true, strict = false; unsigned edges = 1; float speed = 1, reach = 0; };
struct Stamp { std::string name; double ms; };
struct Side {
    bool (*start)(VkPhysicalDevice, VkDevice); void (*stop)();
    bool (*size)(const unsigned char* g, unsigned w, unsigned h);      // false: said why
    void (*frame)(VkCommandBuffer, const unsigned char* g, const Given&, const Knobs&);        // records one picture
    std::vector<Stamp> (*times)();                                     // of the last recorded picture
    bool (*sums)(float*); VkImage (*shown)(unsigned& w, unsigned& h); VkImage (*unsmoothed)(unsigned& w, unsigned& h);
};
extern const Side before, after;
}
