// The speed team's native version of program 24, equal to the SPU program bit for bit, as the judge of motion that no recording has. In a file of its own: it brings its own names along
#include "effects_picture.cpp"
namespace tmx { namespace rt { u8* g; } SpuNativeEntry::SpuNativeEntry(const char*, u64, SpuNative*) {} }
bool native_motion(unsigned char* m, unsigned from, unsigned to, unsigned speed) {                  // whole pictures of 1280x704x4 at these addresses of m, tile by tile like the game's 160 jobs
    using namespace tmx; auto put = [](u8* p, u32 x) { x = _byteswap_ulong(x); memcpy(p, &x, 4); }; bool ok = true;
    for (u32 y = 0; y < 8; y++) for (u32 x = 0; x < 20; x++) { u8 user[16], in[16] = {}; u32 at = y * 88 * 5120 + x * 256; put(user, from + at); put(user + 4, to + at); put(user + 8, speed + at); put(user + 12, (y == 0 ? 1 : 0) | (y == 7 ? 2 : 0) | (x == 0 ? 4 : 0) | (x == 19 ? 8 : 0)); put(in, 5120); put(in + 4, 16); put(in + 8, 88); in[13] = 1; ok &= blur_job(m, user, in); }
    return ok;
}
