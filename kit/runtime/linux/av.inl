// libavcodec (FFmpeg, LGPL), loaded at run time, for movie_decoder.inl and film_decoder.inl. Used are only its functions and the first fields of two of its structures, whose places have not changed since version 57
#include <dlfcn.h>
#include <unistd.h>
namespace {
struct AvPacket { void* buffer; s64 pts, dts; u8* data; int size; }; struct AvFrame { u8* data[8]; int linesize[8]; u8** extended; int width, height, samples, format; int more[4]; s64 pts; };   // pts lies at 136 with and without the field key_frame
static_assert(offsetof(AvPacket, data) == 24 && offsetof(AvFrame, width) == 104 && offsetof(AvFrame, format) == 116 && offsetof(AvFrame, pts) == 136);
struct Av { void *(*find)(int), *(*context)(void*), *(*packet)(), *(*frame)(); int (*open)(void*, void*, void**), (*room)(void*, int), (*send)(void*, void*), (*receive)(void*, void*), (*option)(void*, const char*, const char*, int); void (*flush)(void*), (*unref)(void*), (*free_context)(void**), (*free_packet)(void**), (*free_frame)(void**); unsigned (*version)(); };
const Av& av() {
    static const Av a = [] {
        Av x{}; std::string own = "."; char b[4096]; if (ssize_t n = readlink("/proc/self/exe", b, sizeof b); n > 0) { own.assign(b, (size_t)n); own.resize(own.rfind('/')); } void* m = nullptr;
        for (const char* v : { ".so.62", ".so.61", ".so.60", ".so.59", ".so.58", ".so" }) for (auto& d : { own + "/", std::string() }) if (!m) m = dlopen((d + "libavcodec" + v).c_str(), RTLD_NOW | RTLD_LOCAL);
        bool all = m != nullptr; auto get = [&](auto& f, const char* n) { f = m ? (std::remove_reference_t<decltype(f)>)dlsym(m, n) : nullptr; all &= f != nullptr; };
        get(x.find, "avcodec_find_decoder"); get(x.context, "avcodec_alloc_context3"); get(x.packet, "av_packet_alloc"); get(x.frame, "av_frame_alloc"); get(x.open, "avcodec_open2"); get(x.room, "av_new_packet"); get(x.send, "avcodec_send_packet"); get(x.receive, "avcodec_receive_frame"); get(x.option, "av_opt_set");
        get(x.flush, "avcodec_flush_buffers"); get(x.unref, "av_packet_unref"); get(x.free_context, "avcodec_free_context"); get(x.free_packet, "av_packet_free"); get(x.free_frame, "av_frame_free"); get(x.version, "avcodec_version"); if (!all) stop("libavcodec, which plays the movies, is missing%s%s", m ? " functions" : ": ", m ? "" : dlerror());
        unsigned v = x.version(); log("movie: libavcodec %u.%u.%u", v >> 16, v >> 8 & 255, v & 255); return x; }(); return a;
}
}
