// The decoders of cellSail's films on Linux, included by sail.cpp: pictures of MPEG-4 part 2 and sound of MP3, both by libavcodec
#include "av.inl"
struct Decoder {
    void *c = nullptr, *p = nullptr, *f = nullptr; ~Decoder() { if (c) { av().free_context(&c); av().free_packet(&p); av().free_frame(&f); } } Decoder() = default; Decoder(const Decoder&) = delete;
    void open(int id, const char* what) { auto& a = av(); void* d = a.find(id); if (!d) stop("libavcodec has no decoder for %s, which plays the films", what); c = a.context(d); p = a.packet(); f = a.frame(); if (c) a.option(c, "threads", "1", 0); if (!c || !p || !f || a.open(c, d, nullptr) < 0) stop("the decoder of libavcodec for %s does not start", what); }
    void flush() { if (c) av().flush(c); }
    template <class Got> bool collect(Got got) { for (;;) { const int r = av().receive(c, f); if (r == -11 || r == -541478725) return true; if (r < 0) return false; got(*(AvFrame*)f); } }      // false: the stream is damaged
    template <class Got> bool send(const u8* d, u32 n, s64 time, Got got) {
        if (av().room(p, (int)n) < 0) stop("no memory for a film"); auto& x = *(AvPacket*)p; memcpy(x.data, d, n); x.pts = x.dts = time; int r = av().send(c, p); if (r == -11) { if (!collect(got)) { av().unref(p); return false; } r = av().send(c, p); } av().unref(p); return r >= 0 && collect(got);
    }
};
struct Pictures : Decoder {                                           // -> R, G, B, A, one byte each
    u32 width = 0, height = 0; s64 last = -1;
    void start(u32 w, u32 h, u32) { width = w; height = h; open(12, "MPEG-4 part 2"); }
    template <class Got> bool picture(const u8* d, u32 n, LONGLONG number, Got got) { return send(d, n, number, [&](AvFrame& x) { take(x, got); }); }
    template <class Got> void end(Got got) { av().send(c, nullptr); collect([&](AvFrame& x) { take(x, got); }); av().flush(c); last = -1; }
    template <class Got> void take(AvFrame& x, Got got) {
        if ((x.format != 0 && x.format != 12) || (u32)x.width < width || (u32)x.height < height) stop("the film decoder returned a picture of %d x %d in format %d, expected %u x %u", x.width, x.height, x.format, width, height); std::vector<u8> to((size_t)width * height * 4);
        const s64 time = x.pts > last && x.pts < last + 1000 ? x.pts : last + 1; last = time;      // a film that packs two pictures into one piece gives some without a time of their own
        // BT.709, 16 to 235: the same calculation as with Windows' decoder
        for (u32 y = 0; y < height; y++) { const u8 *l = x.data[0] + (ptrdiff_t)y * x.linesize[0], *us = x.data[1] + (ptrdiff_t)(y / 2) * x.linesize[1], *vs = x.data[2] + (ptrdiff_t)(y / 2) * x.linesize[2]; u8* o = &to[(size_t)y * width * 4];
            for (u32 i = 0; i < width; i++) { const int a = 9539 * (l[i] - 16) + 4096, u = us[i / 2] - 128, v = vs[i / 2] - 128; o[i * 4] = (u8)std::clamp((a + 14686 * v) >> 13, 0, 255); o[i * 4 + 1] = (u8)std::clamp((a - 1747 * u - 4366 * v) >> 13, 0, 255); o[i * 4 + 2] = (u8)std::clamp((a + 17304 * u) >> 13, 0, 255); o[i * 4 + 3] = 255; } }
        got(std::move(to), (LONGLONG)time);
    }
};
struct SoundDecoder : Decoder {                                       // MP3 -> floating point, the channels one after the other
    u32 channels = 0; void begin(u32, u32 n) { channels = n; open(86017, "MP3"); }
    template <class Got, class Changed> bool feed(const u8* d, u32 n, LONGLONG time, Got got, Changed) {
        return send(d, n, time, [&](AvFrame& x) { std::vector<float> o((size_t)x.samples * channels); for (u32 k = 0; k < channels; k++) for (int i = 0; i < x.samples; i++) { float& to = o[(size_t)i * channels + k];
            switch (x.format) { case 8: to = ((const float*)x.data[k])[i]; break; case 6: to = (float)((const s16*)x.data[k])[i] / 32768; break; case 3: to = ((const float*)x.data[0])[(u32)i * channels + k]; break; case 1: to = (float)((const s16*)x.data[0])[(u32)i * channels + k] / 32768; break; default: stop("the film decoder returned sound in format %d", x.format); } }
            got((const u8*)o.data(), (u32)(o.size() * 4), time); });
    }
};
