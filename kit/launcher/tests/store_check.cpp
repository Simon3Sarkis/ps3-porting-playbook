// store_check FOLDER: is every file of a shader store whole? Its own reading of what runtime/src/shaders.cpp writes (FileHead, check_words). Ends with the number of files that are not, 255 at most
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <vector>
#include <intrin.h>
using u32 = uint32_t; using u64 = uint64_t; namespace fs = std::filesystem;
static u64 mix(u64 x, u64 y) { u64 high, low = _umul128(x, y, &high); return low ^ high; }
static u64 left(u64 x, int n) { return x << n | x >> (64 - n); }
static u64 sum(const u32* w, size_t n) {
    u64 a = 3 ^ 0x9E3779B97F4A7C15; auto one = [&](u64 x) { a = mix(a ^ x, 0xE7037ED1A0B428DB) + 0x8EBC6AF09C88C6E3; }; size_t i = 0;
    for (; i + 4 <= n; i += 4) { u64 x, y; memcpy(&x, w + i, 8); memcpy(&y, w + i + 2, 8); a = mix(a ^ x ^ 0xA0761D6478BD642F, left(a, 29) ^ y ^ 0xE7037ED1A0B428DB) + 0x589965CC75374CC3; }
    for (; i < n; i++) one(w[i]); one(n); return mix(a, a ^ 0xD6E8FEB86659FD93);
}
int main(int n, char** v) {
    if (n != 2) return 255; int files = 0, bad = 0; std::error_code e;
    for (auto& f : fs::directory_iterator(v[1], e)) {
        std::ifstream i(f.path(), std::ios::binary); std::vector<char> b((std::istreambuf_iterator<char>(i)), {}); u32 h[10]{}; u64 want = 0; files++; if (b.size() >= 40) { memcpy(h, b.data(), 40); memcpy(&want, &h[6], 8); }
        const bool ok = h[0] == 0x56535854 && b.size() == 40 + (size_t)h[8] * 4 && sum((const u32*)(b.data() + 40), h[8]) == want; if (!ok) { bad++; printf("not whole: %s\n", f.path().filename().string().c_str()); }
    }
    printf("%d files, %d not whole\n", files, bad); return e || !files ? 255 : bad > 254 ? 254 : bad;
}
