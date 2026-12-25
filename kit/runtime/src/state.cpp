// The registers of the graphics chip and the program and constant memory behind them.
#include "gpu.h"
#include <algorithm>
#include <bit>
namespace tmx::rt::gpu {
static void current(u32* c, float x, float y, float z, float w) { c[0] = std::bit_cast<u32>(x); c[1] = std::bit_cast<u32>(y); c[2] = std::bit_cast<u32>(z); c[3] = std::bit_cast<u32>(w); }
void State::set(u32 method, u32 x) {
    method &= 0xFFFC; reg[method >> 2] = x;
    if (method >= 0xB80 && method < 0xC00) { u32& slot = reg[0x1E9C >> 2]; if (slot < kProgram) program[slot][method >> 2 & 3] = x; if ((method & 12) == 12) slot++; }     // the load position moves on after every instruction
    else if (method >= 0x1F00 && method < 0x1F80) constants[(reg[0x1EFC >> 2] + ((method - 0x1F00) >> 4)) & 511][method >> 2 & 3] = x;                         // the position stays
    // The value of an attribute that is switched off can be set in eight ways; the registers of the way with four floats (0x1C00) always hold the last one.
    else if ((method >= 0x1880 && method < 0x1A00) || (method >= 0x1500 && method < 0x1600) || (method >= 0xA80 && method < 0xB00) || (method >= 0x1E40 && method < 0x1E80)) {
        float f = std::bit_cast<float>(x), low = (float)(int16_t)x, high = (float)(int16_t)(x >> 16); auto to = [&](u32 k) { return &reg[(0x1C00 >> 2) + (k & 15) * 4]; }; u32 *c, half = method >> 2 & 1; const float one = 1; const u32 kOne = std::bit_cast<u32>(one);
        if (method < 0xB00) { c = to((method - 0xA80) >> 3) + half * 2; c[0] = std::bit_cast<u32>(std::max(low / 32767, -1.0f)); c[1] = std::bit_cast<u32>(std::max(high / 32767, -1.0f)); }   // 4 x 16 bit, -1..1
        else if (method < 0x1600) { if ((method & 12) != 12) { c = to((method - 0x1500) >> 4); c[method >> 2 & 3] = x; c[3] = kOne; } }                      // 3 floats
        else if (method < 0x1900) { c = to((method - 0x1880) >> 3); c[half] = x; c[2] = 0; c[3] = kOne; }                                                       // 2 floats
        else if (method < 0x1940) current(to((method - 0x1900) >> 2), low, high, 0, 1);                                                                         // 2 x 16 bit as they are
        else if (method < 0x1980) current(to((method - 0x1940) >> 2), (x & 0xFF) / 255.0f, (x >> 8 & 0xFF) / 255.0f, (x >> 16 & 0xFF) / 255.0f, (x >> 24) / 255.0f);   // 4 x 8 bit, 0..1
        else if (method < 0x1A00) { c = to((method - 0x1980) >> 3) + half * 2; c[0] = std::bit_cast<u32>(low); c[1] = std::bit_cast<u32>(high); }             // 4 x 16 bit as they are
        else current(to((method - 0x1E40) >> 2), f, 0, 0, 1);                                                                                                // 1 float
    }
}
}
