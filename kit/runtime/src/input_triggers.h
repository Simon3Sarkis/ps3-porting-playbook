// The triggers of a DualSense: what a player feels in them, and the bytes the controller wants for it. General: the game only says which feeling lies in L2 and R2 now (Host::triggers); strength, the player's own buttons, cable or radio
// and the motors are dealt with in input_devices.cpp. The form of the bytes is known from what many programs send; it is written here from that description: a kind, then ten places of the trigger's way as bits, then three bits of force for each place.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
namespace tmx::input {
struct Feel {
    enum Kind : uint8_t { LOOSE, PEDAL, SHOT, BUZZ } kind = LOOSE;    // nothing; pushes back, more the further it goes; a wall that gives way with a click; shakes as long as it is pulled past `from`
    uint8_t from = 0, to = 0, force = 0, rate = 0; bool counts = false;                    // from, to: places 0 to 9 (to: only SHOT, where the wall ends; from 2 to 7 there). force 1 to 8. rate: shakes a second (BUZZ)
    // counts: the trigger counts as pressed only where this is felt (behind the wall, or where the shaking begins), and as let go in front of it. Without it a slow pull fires first and clicks afterwards
    bool operator==(const Feel&) const = default;
};
struct Feels { Feel left, right, other[16]; };                        // for L2 and R2 of the console, whatever button of the player's controller does their job. other: for the other buttons (by Input), for a game that fires with R1: felt when the player has put that job on a trigger
constexpr int FEEL_BYTES = 11;
inline void feel_bytes(const Feel& f, int strength, uint8_t* out) {   // strength: 1 light, 2 medium, 3 strong; 0: nothing
    memset(out, 0, FEEL_BYTES); if (strength <= 0 || f.kind == Feel::LOOSE || !f.force) { out[0] = 0x05; return; }
    const int most = std::clamp((std::min<int>(f.force, 8) * std::min(strength + 1, 4) + 2) / 4, 1, 8), from = std::min<int>(f.from, 9);      // half, three quarters, all of it
    if (f.kind == Feel::SHOT) { const int a = std::clamp(from, 2, 7), b = std::clamp<int>(f.to, a + 1, 8), places = 1 << a | 1 << b; out[0] = 0x25; out[1] = (uint8_t)places; out[2] = (uint8_t)(places >> 8); out[3] = (uint8_t)(most - 1); return; }
    uint32_t places = 0, forces = 0; for (int i = from; i < 10; i++) { const int here = f.kind == Feel::BUZZ ? most : std::max(1, (most * (9 - from + i - from) + 9 - from) / std::max(1, 2 * (9 - from))); places |= 1u << i; forces |= (uint32_t)(here - 1) << 3 * i; }      // a pedal begins with half of its force
    out[0] = f.kind == Feel::BUZZ ? 0x26 : 0x21; out[1] = (uint8_t)places; out[2] = (uint8_t)(places >> 8); for (int i = 0; i < 4; i++) out[3 + i] = (uint8_t)(forces >> 8 * i); if (f.kind == Feel::BUZZ) out[9] = f.rate;
}
// One packet for the DualSense (47 bytes). It has places for the motors as well, and a packet that says nothing about them switches them off: so while they run it repeats what they do, in the way of the controller's firmware (from 2.24 on another one).
// That is what makes vibration and triggers work together. SDL's own packets for the motors say nothing about the triggers, and that leaves those as they are
constexpr int PACKET = 47;
inline void trigger_packet(const uint8_t* left, const uint8_t* right, uint16_t low, uint16_t high, uint16_t firmware, uint8_t* e) {
    memset(e, 0, PACKET); e[0] = 0x04 | 0x08; memcpy(e + 10, right, FEEL_BYTES); memcpy(e + 21, left, FEEL_BYTES); if (!low && !high) return;
    const int half = firmware < 0x0224; e[0] |= 0x02 | half; if (!half) e[38] = 0x04; e[2] = (uint8_t)(high >> 8 >> half); e[3] = (uint8_t)(low >> 8 >> half);
}
}
