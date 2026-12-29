// What the console is connected to: one 1280x720 screen at 59.94 Hz and stereo sound. The game draws in 720p; larger pictures are the renderer's business.
#include <algorithm>
#include "game.h"
#include "rt.h"
#include "sound.h"
namespace tmx::rt {
static const u64 VIDEO_BAD = 0xFFFFFFFF8002B225ull, VIDEO_NO_DEVICE = 0xFFFFFFFF8002B224ull;   // CELL_VIDEO_OUT_ERROR_UNSUPPORTED_DISPLAY_MODE, ..._DEVICE_NOT_FOUND
static void put_mode(u8* p, u8 id) { p[0] = id; p[1] = 1; p[2] = 0; p[3] = 2; p[4] = p[5] = 0; st16(p + 6, 1); }   // progressive, no conversion, 16:9, 59.94 Hz
static u8 used_format, used_aspect = 2; static u32 used_pitch = 1280 * 4;
LIB(cellVideoOutGetDeviceInfo) {
    if (A(0) > 1) return VIDEO_BAD; if (A(0) == 1 || A(1)) return VIDEO_NO_DEVICE; u8* p = m + A(2); memset(p, 0, 12 + 20 + 32 * 8 + 32); p[1] = 1; st16(p + 2, 1000); p[4] = 1; p[5] = 1; p[6] = 1;   // HDMI, RGB, one mode, ready
    const u16 colour[8] = { 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF }; for (int i = 0; i < 8; i++) st16(p + 12 + i * 2, colour[i]); st32(p + 28, 100); put_mode(p + 32, 2); return OK;
}
LIB(cellVideoOutGetState) { if (A(0) == 1) return VIDEO_NO_DEVICE; u8* p = m + A(2); memset(p, 0, 16); p[1] = 1; put_mode(p + 8, 2); return OK; }
LIB(cellVideoOutGetResolution) {
    static const u16 k[][3] = { { 1, 1920, 1080 }, { 2, 1280, 720 }, { 4, 720, 480 }, { 5, 720, 576 }, { 10, 1600, 1080 }, { 11, 1440, 1080 }, { 12, 1280, 1080 }, { 13, 960, 1080 } };
    for (auto& r : k) if (r[0] == A(0)) { st16(m + A(1), r[1]); st16(m + A(1) + 2, r[2]); return OK; } return VIDEO_BAD;
}
LIB(cellVideoOutGetResolutionAvailability) { return A(0) == 0 && A(1) == 2 && (A(2) == 0 || A(2) == 2); }
LIB(cellVideoOutConfigure) { u8* p = m + A(1); if (A(0)) return VIDEO_NO_DEVICE; if (p[0] != 2) return VIDEO_BAD; used_format = p[1]; used_aspect = p[2]; used_pitch = (u32)ld32(p + 12); log("video: mode %u, format %u, aspect %u, pitch %u", p[0], used_format, used_aspect, used_pitch); return OK; }
LIB(cellVideoOutGetScreenSize) { return VIDEO_BAD; }                  // the size in centimetres is only known for 3D television sets
// The sound outputs: one, the main one (0), with stereo sound that is not packed. { kind, number of modes, state, 1 byte, latency (16 bits), copying allowed, content id, modes of { coding, channels, rates, bits, layout (32 bits) } }; rates 4: 48 kHz. Laid out from memory
static void put_sound_mode(u8* p) { p[0] = 0; p[1] = 2; p[2] = 4; p[3] = 0; st32(p + 4, 1); }
LIB(cellAudioOutGetNumberOfDevice) { return A(0) == 0 ? 1 : 0; }
LIB(cellAudioOutGetDeviceInfo) { if (A(0) > 1) return 0xFFFFFFFF8002B242ull; if (A(0) == 1 || A(1)) return 0xFFFFFFFF8002B244ull; u8* p = m + A(2); memset(p, 0, 12 + 16 * 8); p[1] = 1; p[2] = 1; st16(p + 4, 1000); p[6] = 1; put_sound_mode(p + 12); return OK; }
LIB(cellAudioOutGetState) { if (A(0) > 1) return 0xFFFFFFFF8002B242ull; if (A(0) == 1 || A(1)) return 0xFFFFFFFF8002B244ull; u8* p = m + A(2); memset(p, 0, 16); put_sound_mode(p + 8); return OK; }      // { state 0 = on, coding, 6 bytes, mode }
LIB(cellAudioOutGetConfiguration) { if (A(0)) return 0xFFFFFFFF8002B244ull; u8* p = m + A(1); memset(p, 0, 16); p[0] = sound_out == 2 ? 2 : 8; return OK; }      // { channels, coding, 10 bytes, mix-down (32 bits) }
LIB(cellAudioOutGetSoundAvailability) { return A(0) == 0 && A(1) == 0 ? mixes_surround ? std::max(sound_channels(), rear_alone ? 6u : 2u) : 2 : 0; }  // linear PCM, two channels
// Two channels without mix-down: the console plays the first two and nothing else. The surround mixer that the games use for their films puts the whole stereo mix there and once more on 4 and 5, in one game 4.6 ms later: added up here, voices
// sounded as if spoken through a tube. A recording of a PS3 has no trace of that second one
LIB(cellAudioOutConfigure) { u8* p = m + A(1); sound_out = p[0] == 2 && !ld32(p + 4) ? 2 : SOUND_CHANNELS; log("sound: %u channels, encoder %u, mix-down %X", p[0], p[1], (u32)ld32(p + 4)); return OK; }
}
