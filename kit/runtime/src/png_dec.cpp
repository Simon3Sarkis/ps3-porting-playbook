// cellPngDec: PNG pictures for the game, out of memory or out of a file. The decoding itself is png_read.cpp. The layouts and numbers are from memory; those of the source, of the wishes and of 80611208 were checked against a game that uses them.
#include "png_read.h"
#include "rt.h"
#include <map>
namespace tmx::rt {
constexpr u64 PNG_HEADER = 0xFFFFFFFF80611201ull, PNG_FORMAT = 0xFFFFFFFF80611202ull, PNG_ARGUMENT = 0xFFFFFFFF80611203ull, PNG_ORDER = 0xFFFFFFFF80611204ull, PNG_NO_FILE = 0xFFFFFFFF80611207ull; enum : u32 { RGB = 2, RGBA = 10, ARGB = 20 };
struct PngJob { u32 of = 0, width = 0, height = 0, kind = 0, bits = 0, interlace = 0; bool head = false, set = false; std::vector<u8> data; u32 upside_down = 0, colours = 0, fixed_alpha = 0, alpha = 0; };
static SRWLOCK png_lock = SRWLOCK_INIT; static std::map<u32, u32> decoders; static std::map<u32, PngJob> jobs; static u32 png_next = 0x1000;
struct PngHold { PngHold() { AcquireSRWLockExclusive(&png_lock); } ~PngHold() { ReleaseSRWLockExclusive(&png_lock); } };
static PngJob* job_of(u32 decoder, u32 job) { auto i = jobs.find(job); return i == jobs.end() || i->second.of != decoder ? nullptr : &i->second; }
static u64 decoder_new(u8* m, u32 to, u32 in, u32 out) { if (!to || !in || !out) return PNG_ARGUMENT; PngHold h; decoders[png_next += 16] = 0; st32(m + to, png_next); st32(m + out, 0x00420000); return OK; }
LIB(cellPngDecCreate) { return decoder_new(m, A(0), A(1), A(2)); }          // (decoder*, { threads and memory: not needed here }, { version }*)
LIB(cellPngDecExtCreate) { return decoder_new(m, A(0), A(1), A(2)); }       // the same with two more, for SPURS
LIB(cellPngDecDestroy) { PngHold h; if (!decoders.erase(A(0))) return PNG_ARGUMENT; const u32 d = A(0); std::erase_if(jobs, [d](auto& x) { return x.second.of == d; }); return OK; }
LIB(cellPngDecOpen) {  // (decoder, picture*, { 0 file, 1 memory; name*, offset, bytes; data*, bytes; SPU }, { memory taken }*)
    if (!A(1) || !A(2) || !A(3)) return PNG_ARGUMENT; const u8* s = m + A(2); PngJob j; j.of = A(0);
    if (ld32(s) == 1) { const u32 at = (u32)ld32(s + 20), n = (u32)ld32(s + 24); if (!at || !n) return PNG_ARGUMENT; j.data.assign(m + at, m + at + n); }
    else if (!ld32(s)) {
        if (!ld32(s + 4)) return PNG_ARGUMENT; std::wstring w; if (host_path(string_at((u32)ld32(s + 4)), false, w)) return PNG_NO_FILE; FILE* f = _wfopen(w.c_str(), L"rb"); if (!f) return PNG_NO_FILE;
        _fseeki64(f, 0, SEEK_END); const s64 all = _ftelli64(f), from = (s64)ld64(s + 8); u64 n = (u32)ld32(s + 16); if (from < 0 || from >= all) { fclose(f); return PNG_ARGUMENT; } if (!n || n > (u64)(all - from)) n = (u64)(all - from); if (n > 64u << 20) { fclose(f); return PNG_ARGUMENT; }
        j.data.resize(n); _fseeki64(f, from, SEEK_SET); const size_t got = fread(j.data.data(), 1, n, f); fclose(f); if (got != n) return PNG_NO_FILE; }
    else return PNG_ARGUMENT;
    PngHold h; if (!decoders.count(A(0))) return PNG_ARGUMENT; jobs[png_next += 16] = std::move(j); st32(m + A(1), png_next); st32(m + A(3), 0); return OK;
}
LIB(cellPngDecClose) { PngHold h; if (!job_of(A(0), A(1))) return PNG_ARGUMENT; jobs.erase(A(1)); return OK; }
LIB(cellPngDecReadHeader) {  // (decoder, picture, { width, height, parts, colours, bits, interlaced, which chunks }*)
    PngHold h; PngJob* j = job_of(A(0), A(1)); if (!j || !A(2)) return PNG_ARGUMENT; const std::vector<u8>& d = j->data; if (d.size() < 33 || memcmp(d.data(), "\x89PNG\r\n\x1A\n", 8) || memcmp(&d[12], "IHDR", 4)) return PNG_HEADER;
    j->width = (u32)ld32(&d[16]); j->height = (u32)ld32(&d[20]); j->bits = d[24]; j->kind = d[25]; j->interlace = d[28]; const u32 k = j->kind, parts = k == 6 ? 4 : k == 2 ? 3 : k == 4 ? 2 : k == 0 || k == 3 ? 1 : 0, colours = k == 6 ? RGBA : k == 2 ? RGB : k == 4 ? 9 : k == 3 ? 4 : 1; if (!parts || !j->width || !j->height) return PNG_HEADER;
    const u32 all[7] = { j->width, j->height, parts, colours, j->bits, j->interlace, 0 }; for (u32 i = 0; i < 7; i++) st32(m + A(2) + 4 * i, all[i]); j->head = true; return OK;
}
LIB(cellPngDecSetParameter) {  // (decoder, picture, { stop*, upside down, colours, bits, packed, alpha: 0 of the picture, 1 the next word; alpha }, { bytes a line (64 bits), width, height, parts, bits, upside down, colours, memory }*)
    PngHold h; PngJob* j = job_of(A(0), A(1)); if (!j || !A(2) || !A(3)) return PNG_ARGUMENT; if (!j->head) return PNG_ORDER; const u8* w = m + A(2); const u32 colours = (u32)ld32(w + 8), bits = (u32)ld32(w + 12);
    if ((colours != RGB && colours != RGBA && colours != ARGB) || bits != 8 || ld32(w + 4) > 1) stop("cellPngDecSetParameter: colours %u with %u bits, order %u are not written yet", colours, bits, (u32)ld32(w + 4)); const u32 parts = colours == RGB ? 3 : 4;
    j->upside_down = (u32)ld32(w + 4); j->colours = colours; j->fixed_alpha = (u32)ld32(w + 20); j->alpha = (u32)ld32(w + 24); j->set = true; u8* o = m + A(3); st64(o, (u64)j->width * parts); const u32 all[7] = { j->width, j->height, parts, 8, j->upside_down, colours, 0 }; for (u32 i = 0; i < 7; i++) st32(o + 8 + 4 * i, all[i]); return OK;
}
LIB(cellPngDecDecodeData) {  // (decoder, picture, to*, { bytes a line (64 bits) }, { chunks, texts, unknown chunks, 0 = whole }*)
    PngJob j; { PngHold h; PngJob* x = job_of(A(0), A(1)); if (!x || !A(2) || !A(3) || !A(4)) return PNG_ARGUMENT; if (!x->set) return PNG_ORDER; j = *x; } const u32 parts = j.colours == RGB ? 3 : 4; const u64 line = ld64(m + A(3)); if (line < (u64)j.width * parts || line > 1u << 20) return PNG_ARGUMENT;
    memset(m + A(4), 0, 16); Png p; if (!png_read(j.data.data(), j.data.size(), p)) { log("cellPngDecDecodeData: a picture of %ux%u, kind %u, %u bits%s cannot be read", j.width, j.height, j.kind, j.bits, j.interlace ? ", interlaced," : ""); return PNG_FORMAT; }
    for (u32 y = 0; y < p.height; y++) { u8* o = m + A(2) + line * (j.upside_down ? p.height - 1 - y : y); const u32* from = &p.px[(size_t)y * p.width]; for (u32 x = 0; x < p.width; x++, o += parts) { const u32 v = from[x], a = j.fixed_alpha ? j.alpha & 255 : v >> 24; if (j.colours == ARGB) st32(o, a << 24 | (v & 0xFFFFFF)); else { o[0] = (u8)(v >> 16); o[1] = (u8)(v >> 8); o[2] = (u8)v; if (parts == 4) o[3] = (u8)a; } } }
    return OK;
}
}
