// The movies' H.264 decoder on Linux, included by video.cpp
#include "av.inl"
namespace {
struct Coder {
    void *c = nullptr, *p = nullptr, *f = nullptr; s64 count = 0; std::map<s64, Unit> inside; u32 width = 0, height = 0;
    void open() { auto& a = av(); void* h264 = a.find(27); if (!h264) stop("libavcodec has no H.264 decoder, which plays the movies"); c = a.context(h264); a.option(c, "flags", "+low_delay", 0); a.option(c, "threads", "1", 0); p = a.packet(); f = a.frame(); if (!c || !p || !f || a.open(c, h264, nullptr) < 0) stop("the H.264 decoder of libavcodec does not start"); }
    ~Coder() { if (c) { av().free_context(&c); av().free_packet(&p); av().free_frame(&f); } }
    bool collect(std::vector<Picture>& to) {                          // false = the stream is damaged
        for (;;) {
            int r = av().receive(c, f); if (r == -11 || r == -541478725) return true; if (r < 0) return false; auto& x = *(AvFrame*)f; if (x.format != 0 && x.format != 12) stop("the movie decoder returned pictures in format %d", x.format);   // YUV 4:2:0, 12: with the full range
            auto u = inside.find(x.pts); if (u == inside.end()) stop("the movie decoder returned a picture with an unknown time"); if (width != (u32)x.width || height != (u32)x.height) log("movie: %d x %d", x.width, x.height); width = (u32)x.width; height = (u32)x.height;
            Picture o{ u->second, width, height, x.format == 12, {}, {} }; inside.erase(u); u32 half = (width + 1) / 2, rows = (height + 1) / 2; o.luma.resize((size_t)width * height); o.chroma.resize((size_t)half * 2 * rows);
            for (u32 y = 0; y < height; y++) memcpy(&o.luma[(size_t)y * width], x.data[0] + (ptrdiff_t)y * x.linesize[0], width); for (u32 y = 0; y < rows; y++) { u8* d = &o.chroma[(size_t)y * half * 2]; const u8 *a = x.data[1] + (ptrdiff_t)y * x.linesize[1], *b = x.data[2] + (ptrdiff_t)y * x.linesize[2]; for (u32 i = 0; i < half; i++) { d[i * 2] = a[i]; d[i * 2 + 1] = b[i]; } }
            to.push_back(std::move(o));
        }
    }
    bool feed(const std::vector<u8>& data, const Unit& unit, std::vector<Picture>& to) {
        if (av().room(p, (int)data.size()) < 0) stop("no memory for a movie"); auto& x = *(AvPacket*)p; memcpy(x.data, data.data(), data.size()); x.pts = x.dts = count; inside[count++] = unit; inside.erase(count - 100); int r; while ((r = av().send(c, p)) == -11) { size_t had = to.size(); if (!collect(to) || to.size() == had) { av().unref(p); return false; } } av().unref(p); return r >= 0 && collect(to);
    }
    void drain(std::vector<Picture>& to) { av().send(c, nullptr); collect(to); av().flush(c); inside.clear(); }
    void flush() { av().flush(c); inside.clear(); }
};
}
