// Puts a decrypted program or library into guest memory: its segments, and what the program header says about storage of threads and about the process.
#include "rt.h"
namespace tmx::rt { void load_program(const char* path, Layout* o) {
    std::vector<u8> d; FILE* f = fopen(path, "rb"); if (!f) stop("%s is missing", path); fseek(f, 0, SEEK_END); d.resize(ftell(f)); fseek(f, 0, SEEK_SET); if (fread(d.data(), 1, d.size(), f) != d.size()) stop("%s cannot be read", path); fclose(f);
    if (d.size() < 64 || memcmp(d.data(), "\x7F" "ELF", 4)) stop("%s is not a decrypted program", path);
    for (u32 i = 0; i < ld16(&d[56]); i++) {
        const u8* p = &d[ld64(&d[32]) + 56 * i]; u32 kind = (u32)ld32(p), va = (u32)ld64(p + 16), fs = (u32)ld64(p + 32), ms = (u32)ld64(p + 40);
        if (kind == 1 && ms) { if (!commit(va, ms)) stop("no memory for the program"); memcpy(g + va, &d[ld64(p + 8)], fs); } if (kind == 7 && o) { o->tls_image = va; o->tls_file = fs; o->tls_memory = ms; }
        // The parameters of the process: { size, mark, version, SDK version, ... }. The first games have the header but nothing behind it. Then there is no SDK version, and the answer to system call 25 is ~0: Sony's libsre looks
        // for exactly that number and takes such a program for one of its own system software's version (read in its code; that the console gives ~0 is concluded from that)
        if (kind == 0x60000001 && o) o->sdk = fs >= 16 ? (u32)ld32(g + va + 12) : ~0u;
    }
} }
