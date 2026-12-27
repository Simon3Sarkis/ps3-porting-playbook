// libvdec: H.264 for the movies, decoded by Windows' own decoder (Media Foundation), in software; MPEG-2 by mpeg2.cpp.
// Every decoder has one thread. It decodes and calls the game back: for each access unit AUDONE when its place in the queue is free again, then PICOUT for each picture that came
// out; at the end of a sequence the pictures still inside, then SEQDONE. The game fetches the picture inside PICOUT and may wait there for room, which holds the decoder back.
#include "mpeg2.h"
#include "rt.h"
#include <algorithm>
#ifdef _WIN32
#include <initguid.h>
#include <mfapi.h>
#include <mferror.h>
#include <mftransform.h>
#include <codecapi.h>
#include <wmcodecdsp.h>
#include <wrl/client.h>
#pragma comment(lib, "ole32.lib")
#endif

namespace tmx::rt {
#ifdef _WIN32
using Microsoft::WRL::ComPtr;
#endif
static const u64 VDEC_BAD = 0xFFFFFFFF80610101ull, VDEC_SEQUENCE = 0xFFFFFFFF80610102ull, VDEC_BUSY = 0xFFFFFFFF80610103ull, VDEC_EMPTY = 0xFFFFFFFF80610104ull, VDEC_DAMAGED = 0xFFFFFFFF80610105ull;
enum Message : u32 { AUDONE, PICOUT, SEQDONE }; enum : u32 { MPEG2 = 0, AVC = 1, QUEUE = 4, READY_PICTURES = 60, NEEDED_MEMORY = 0x10000, ITEM = 80, AVC_INFO = 0x130, MPEG2_INFO = 0x160 };   // QUEUE: access units in flight. The game's memory for the decoder is not used

namespace {                                                           // names of this file only
struct Unit { u32 at, size; u64 pts, dts, user; u8 type; bool idr; };  // what is known about an access unit; type: 0 = I, 1 = P, 2 = B
struct Picture { Unit unit; u32 width, height; bool full_range; std::vector<u8> luma, chroma; mpeg2::Info mpeg2{}; bool described = false; };   // chroma: U and V side by side, half size both ways
}

#ifdef _WIN32
// ---- Windows' decoder
static struct { decltype(&MFStartup) startup; decltype(&MFCreateMediaType) media_type; decltype(&MFCreateSample) sample; decltype(&MFCreateMemoryBuffer) buffer; } mf;
static void must(HRESULT r, const char* what) { if (FAILED(r)) stop("the movie decoder of Windows failed: %s (error %08lX)", what, r); }
static void load_media_foundation() {
    static SRWLOCK lock = SRWLOCK_INIT; AcquireSRWLockExclusive(&lock); if (!mf.startup) {
        HMODULE x = LoadLibraryExW(L"mfplat.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32); auto get = [&](auto& f, const char* name) { f = x ? (std::remove_reference_t<decltype(f)>)(void*)GetProcAddress(x, name) : nullptr; return f != nullptr; };
        if (!get(mf.media_type, "MFCreateMediaType") || !get(mf.sample, "MFCreateSample") || !get(mf.buffer, "MFCreateMemoryBuffer") || !get(mf.startup, "MFStartup")) stop("Windows has no Media Foundation (mfplat.dll), which plays the movies. On an N edition of Windows install the optional feature \"Media Feature Pack\"");
        must(mf.startup(MF_VERSION, MFSTARTUP_LITE), "MFStartup");
    } ReleaseSRWLockExclusive(&lock);
}
namespace {
struct Coder {
    ComPtr<IMFTransform> t; ComPtr<IMFSample> out; u32 width = 0, height = 0, stride = 0, rows = 0, left = 0, top = 0; bool full_range = false; s64 count = 0; std::map<s64, Unit> inside;   // the decoder carries a number as each picture's time
    void open() {
        load_media_foundation(); HRESULT r = CoCreateInstance(__uuidof(CMSH264DecoderMFT), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&t)); if (FAILED(r)) stop("Windows has no H.264 decoder (msmpeg2vdec.dll, error %08lX), which plays the movies. On an N edition of Windows install the optional feature \"Media Feature Pack\"", r);
        ComPtr<IMFAttributes> a; if (SUCCEEDED(t->GetAttributes(&a))) a->SetUINT32(CODECAPI_AVLowLatencyMode, TRUE);   // a picture comes out as soon as the stream allows it
        ComPtr<IMFMediaType> in; must(mf.media_type(&in), "media type"); in->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video); in->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_H264); must(t->SetInputType(0, in.Get(), 0), "input type"); set_output();
        t->ProcessMessage(MFT_MESSAGE_NOTIFY_BEGIN_STREAMING, 0); t->ProcessMessage(MFT_MESSAGE_NOTIFY_START_OF_STREAM, 0);
    }
    void set_output() {
        for (DWORD i = 0;; i++) {
            ComPtr<IMFMediaType> o; must(t->GetOutputAvailableType(0, i, &o), "no NV12 output"); GUID g{}; o->GetGUID(MF_MT_SUBTYPE, &g); if (g != MFVideoFormat_NV12) continue; must(t->SetOutputType(0, o.Get(), 0), "output type");
            UINT32 w = 0, h = 0, s = 0, range = 0; MFGetAttributeSize(o.Get(), MF_MT_FRAME_SIZE, &w, &h); if (FAILED(o->GetUINT32(MF_MT_DEFAULT_STRIDE, &s))) s = w; MFVideoArea v{}; bool part = SUCCEEDED(o->GetBlob(MF_MT_MINIMUM_DISPLAY_APERTURE, (UINT8*)&v, sizeof v, nullptr));
            stride = s; rows = h; width = part ? (u32)v.Area.cx : w; height = part ? (u32)v.Area.cy : h; left = part ? (u32)v.OffsetX.value & ~1u : 0; top = part ? (u32)v.OffsetY.value & ~1u : 0; full_range = SUCCEEDED(o->GetUINT32(MF_MT_VIDEO_NOMINAL_RANGE, &range)) && range == MFNominalRange_0_255; break;
        }
        MFT_OUTPUT_STREAM_INFO info{}; must(t->GetOutputStreamInfo(0, &info), "output size"); if (info.dwFlags & MFT_OUTPUT_STREAM_PROVIDES_SAMPLES) stop("the movie decoder of Windows brings its own buffers"); ComPtr<IMFMediaBuffer> b; must(mf.buffer(std::max<DWORD>(info.cbSize, stride * rows * 3 / 2), &b), "buffer"); out.Reset(); must(mf.sample(&out), "sample"); must(out->AddBuffer(b.Get()), "buffer");
    }
    bool collect(std::vector<Picture>& to) {                          // false = the stream is damaged
        for (;;) {
            ComPtr<IMFMediaBuffer> b; out->GetBufferByIndex(0, &b); b->SetCurrentLength(0); MFT_OUTPUT_DATA_BUFFER o{ 0, out.Get(), 0, nullptr }; DWORD status = 0; HRESULT r = t->ProcessOutput(0, 1, &o, &status); if (o.pEvents) o.pEvents->Release();
            if (r == MF_E_TRANSFORM_NEED_MORE_INPUT) return true; if (r == MF_E_TRANSFORM_STREAM_CHANGE) { set_output(); log("movie: %u x %u", width, height); continue; } if (FAILED(r)) return false;
            LONGLONG time = -1; out->GetSampleTime(&time); auto u = inside.find(time); if (u == inside.end()) stop("the movie decoder of Windows returned a picture with an unknown time"); Picture p{ u->second, width, height, full_range, {}, {} }; inside.erase(u);
            BYTE* d; DWORD n; must(b->Lock(&d, nullptr, &n), "picture"); if (n < stride * rows * 3 / 2) stop("the movie decoder of Windows returned a picture that is too short"); p.luma.resize((size_t)width * height); p.chroma.resize((size_t)((width + 1) / 2) * 2 * ((height + 1) / 2));
            for (u32 y = 0; y < height; y++) memcpy(&p.luma[(size_t)y * width], d + (size_t)(y + top) * stride + left, width); u32 half = (width + 1) / 2 * 2; for (u32 y = 0; y < (height + 1) / 2; y++) memcpy(&p.chroma[(size_t)y * half], d + (size_t)(rows + top / 2 + y) * stride + left, half);
            b->Unlock(); to.push_back(std::move(p));
        }
    }
    bool feed(const std::vector<u8>& data, const Unit& unit, std::vector<Picture>& to) {
        ComPtr<IMFMediaBuffer> b; must(mf.buffer((DWORD)data.size(), &b), "buffer"); BYTE* d; must(b->Lock(&d, nullptr, nullptr), "input"); memcpy(d, data.data(), data.size()); b->Unlock(); b->SetCurrentLength((DWORD)data.size()); ComPtr<IMFSample> s; must(mf.sample(&s), "sample"); s->AddBuffer(b.Get());
        s->SetSampleTime(count); s->SetSampleDuration(1); inside[count++] = unit; inside.erase(count - 100); HRESULT r; while ((r = t->ProcessInput(0, s.Get(), 0)) == MF_E_NOTACCEPTING) { size_t had = to.size(); if (!collect(to) || to.size() == had) return false; } return SUCCEEDED(r) && collect(to);
    }
    void drain(std::vector<Picture>& to) { t->ProcessMessage(MFT_MESSAGE_NOTIFY_END_OF_STREAM, 0); t->ProcessMessage(MFT_MESSAGE_COMMAND_DRAIN, 0); collect(to); inside.clear(); }
    void flush() { t->ProcessMessage(MFT_MESSAGE_COMMAND_FLUSH, 0); inside.clear(); t->ProcessMessage(MFT_MESSAGE_NOTIFY_START_OF_STREAM, 0); }
};
}
#else
#include "../linux/movie_decoder.inl"
#endif
namespace {
struct Mpeg2Coder {                                                    // the same for MPEG-2
    mpeg2::Decoder d; s64 count = 0; std::map<s64, Unit> inside; u32 width = 0, height = 0;
    void take(std::vector<std::shared_ptr<mpeg2::Frame>>& frames, std::vector<Picture>& to) {
        for (auto& f : frames) {
            auto u = inside.find(f->tag); if (u == inside.end() || f->info.width > f->stride[0] || f->info.height > f->lines[0]) continue; const u32 w = f->info.width, h = f->info.height, half = (w + 1) / 2, rows = (h + 1) / 2; Picture p{ u->second, w, h, false, {}, {}, f->info }; inside.erase(u); if (w != width || h != height) { width = w; height = h; log("movie: MPEG-2, %u x %u", w, h); }
            p.luma.resize((size_t)w * h); p.chroma.resize((size_t)half * 2 * rows); for (u32 y = 0; y < h; y++) memcpy(&p.luma[(size_t)y * w], &f->plane[0][(size_t)y * f->stride[0]], w);
            for (u32 y = 0; y < rows; y++) { u8* o = &p.chroma[(size_t)y * half * 2]; const u8 *a = &f->plane[1][(size_t)y * f->stride[1]], *b = &f->plane[2][(size_t)y * f->stride[2]]; for (u32 x = 0; x < half; x++) { o[x * 2] = a[x]; o[x * 2 + 1] = b[x]; } }
            to.push_back(std::move(p));
        } frames.clear();
    }
    bool feed(const std::vector<u8>& data, const Unit& unit, std::vector<Picture>& to) { std::vector<std::shared_ptr<mpeg2::Frame>> f; inside[count] = unit; inside.erase(count - 100); const bool ok = d.feed(data.data(), data.size(), count++, f); take(f, to); return ok; }
    void drain(std::vector<Picture>& to) { std::vector<std::shared_ptr<mpeg2::Frame>> f; d.drain(f); take(f, to); inside.clear(); }
    void flush() { d.reset(); inside.clear(); }
};
}
static void look_at_mpeg2(const std::vector<u8>& d, Unit& u) { for (size_t i = 0; i + 5 < d.size(); i++) if (!d[i] && !d[i + 1] && d[i + 2] == 1 && !d[i + 3]) { const u32 k = d[i + 5] >> 3 & 7; u.type = k ? (u8)(k - 1) : 0; u.idr = k == 1; return; } }
static void look_at(const std::vector<u8>& d, Unit& u) {              // kind of picture, from the first slice: a start code, the unit's type, then two exp-Golomb numbers
    for (size_t i = 0; i + 4 < d.size(); i++) if (!d[i] && !d[i + 1] && d[i + 2] == 1) {
        u32 kind = d[i + 3] & 31; if (kind != 1 && kind != 5) { i += 2; continue; } u.idr = kind == 5; size_t at = (i + 4) * 8; auto bit = [&] { size_t k = at++; return k / 8 < d.size() ? d[k / 8] >> (7 - k % 8) & 1u : 1u; };
        auto number = [&] { u32 zeros = 0, x = 1; while (!bit() && zeros < 31) zeros++; while (zeros--) x = x << 1 | bit(); return x - 1; }; number(); u32 slice = number() % 5; u.type = slice == 0 || slice == 3 ? 1 : slice == 1 ? 2 : 0; return;
    }
}

// ---- what the game sees
namespace {
struct Order { enum { UNIT, END, START } kind; u32 sequence; Unit unit; std::vector<u8> data; };
struct Decoder : Object {
    enum { DORMANT, READY, ENDING } state = DORMANT; Thread* worker = nullptr; u32 format = AVC, sequence = 0, waiting = 0, callback = 0, user = 0, item = 0, described = 0; bool closing = false, gone = false; std::deque<Order> orders; std::deque<Picture> pictures; CONDITION_VARIABLE news = CONDITION_VARIABLE_INIT;
    void sleep(const char* what) { Thread* t = current(); t->doing = what; t->on = id; SleepConditionVariableSRW(&news, &lock, INFINITE, 0); t->doing = nullptr; }
};
}
static Pool<Decoder, 0x56000000, 64> decoders;
static void work(Thread& t, Decoder* v) {
    const u32 id = v->id; CoInitializeEx(nullptr, COINIT_MULTITHREADED); {
        Coder avc; Mpeg2Coder mpeg2; const bool old = v->format == MPEG2; if (!old) avc.open(); u32 width = 0, height = 0; auto tell = [&](Message what, u64 result) { v->open(); bool on = !v->closing; v->close(); if (on) guest_call(t.cpu, v->callback, { id, what, result, v->user }); };
        for (;;) {
            v->open(); while (v->orders.empty() && !v->closing) v->sleep("movie data"); if (v->closing) { v->close(); break; } Order o = std::move(v->orders.front()); v->orders.pop_front(); bool stale = o.sequence != v->sequence; v->close(); std::vector<Picture> made;
            if (o.kind == Order::START) { if (old) mpeg2.flush(); else avc.flush(); width = height = 0; v->open(); v->pictures.clear(); v->close(); continue; }
            bool ok = true; if (o.kind == Order::END) { if (old) mpeg2.drain(made); else avc.drain(made); } else ok = stale || (old ? mpeg2.feed(o.data, o.unit, made) : avc.feed(o.data, o.unit, made));
            for (auto& p : made) { if (!width && p.width <= 1920 && p.height <= 1088) { width = p.width; height = p.height; } if (p.width != width || p.height != height) ok = false; } std::erase_if(made, [&](auto& p) { return p.width != width || p.height != height; });   // the game made its buffer for the first size. Also at the end of a sequence, where the MPEG-2 decoder gives out its last picture
            if (o.kind == Order::END) { if (!ok) log("movie: a picture of another size at the end is left out"); } else { if (!ok) log("movie: an access unit of %u bytes is damaged", o.unit.size); v->open(); v->waiting--; v->close(); tell(AUDONE, ok ? (u64)OK : VDEC_DAMAGED); }
            for (auto& p : made) { v->open(); while (v->pictures.size() >= READY_PICTURES && !v->closing && v->sequence == o.sequence) v->sleep("room for a picture"); bool wanted = !v->closing && v->sequence == o.sequence; if (wanted) v->pictures.push_back(std::move(p)); v->close(); if (wanted) tell(PICOUT, OK); }
            if (o.kind == Order::END) { v->open(); v->state = Decoder::DORMANT; v->close(); tell(SEQDONE, OK); }
        }
    }
    CoUninitialize(); v->open(); v->gone = true; WakeAllConditionVariable(&v->news); v->close();
}
static u64 order(Decoder* v, Order&& o) { o.sequence = v->sequence; v->orders.push_back(std::move(o)); WakeAllConditionVariable(&v->news); return OK; }   // lock held
static void known(u32 type) { if (type != AVC && type != MPEG2) stop("a movie in format %u (3 MPEG-4, 5 DivX): only H.264 and MPEG-2 are written", type); }

LIB(cellVdecQueryAttrEx) {  // ({ format, level, details }, { memory, queue, version, version })
    if (!A(0) || !A(1)) return VDEC_BAD; known((u32)ld32(m + A(0))); u32 a = A(1); memset(m + a, 0, 16); st32(m + a, NEEDED_MEMORY); m[a + 4] = QUEUE; return OK;
}
LIB(cellVdecOpenEx) {  // (format, { memory, size, priority, stack, SPU priority, SPUs, SPURS }, { function, user }, handle*)
    if (!A(0) || !A(1) || !A(2) || !A(3)) return VDEC_BAD; known((u32)ld32(m + A(0))); u32 r = A(1), f = (u32)ld32(m + A(2)); s32 priority = (s32)ld32(m + r + 8); if (!f || !ld32(m + r) || ld32(m + r + 4) < NEEDED_MEMORY || priority < 0 || priority > 3071 || ld32(m + r + 12) < 0x1000) return VDEC_BAD;
    Decoder* v = decoders.create(); if (!v) stop("more than 64 movie decoders at once"); v->format = (u32)ld32(m + A(0)); v->state = Decoder::DORMANT; v->sequence = v->waiting = 0; v->closing = v->gone = false; v->callback = f; v->user = (u32)ld32(m + A(2) + 4); if (!v->item) v->item = library_memory.take((ITEM + MPEG2_INFO) * READY_PICTURES, 16); st32(m + A(3), v->id);
    Thread* t = thread_create("movie decoder", 0, 0, priority, (u32)ld32(m + r + 12), false, [v](Thread& me) { work(me, v); }); if (!t || !v->item) stop("no memory for the movie decoder"); v->worker = t; log("movie decoder %X, %s, level %u", v->id, v->format == MPEG2 ? "MPEG-2" : "H.264", (u32)ld32(m + A(0) + 4)); v->close(); thread_start(t); return OK;
}
LIB(cellVdecQueryAttr) { return lib_cellVdecQueryAttrEx(c, m); }          // the older forms: { format, level } without details, { memory, size, priority, stack, SPU priority, SPUs } without SPURS
LIB(cellVdecOpen) { return lib_cellVdecOpenEx(c, m); }
LIB(cellVdecClose) {  // what is not decoded yet is dropped; the game is not called any more afterwards
    Decoder* v = decoders.find(A(0)); if (!v) return VDEC_BAD; if (v->closing) { v->close(); return VDEC_SEQUENCE; } if (&self(c) == v->worker) stop("cellVdecClose inside the decoder's own callback");
    v->closing = true; WakeAllConditionVariable(&v->news); while (!v->gone) v->sleep("the movie decoder's end"); v->orders.clear(); v->pictures.clear(); decoders.destroy(v); return OK;
}
LIB(cellVdecStartSeq) {  // also in the middle of a sequence, which starts over then: old units are only counted off, old pictures dropped
    Decoder* v = decoders.find(A(0)); if (!v) return VDEC_BAD; Held h(v); if (v->state == Decoder::ENDING) return VDEC_SEQUENCE; v->state = Decoder::READY; v->sequence++; return order(v, { Order::START, 0, {}, {} });
}
LIB(cellVdecEndSeq) { Decoder* v = decoders.find(A(0)); if (!v) return VDEC_BAD; Held h(v); if (v->state != Decoder::READY) return VDEC_SEQUENCE; v->state = Decoder::ENDING; return order(v, { Order::END, 0, {}, {} }); }
LIB(cellVdecDecodeAu) {  // (handle, mode, { address, size, PTS, DTS, user, - })
    Decoder* v = decoders.find(A(0)); if (!v) return VDEC_BAD; Held h(v); u32 i = A(2); if (!i || !ld32(m + i) || !ld32(m + i + 4) || A(1) > 2) return VDEC_BAD; if (v->state != Decoder::READY) return VDEC_SEQUENCE;
    if (A(1)) stop("cellVdecDecodeAu: skipping pictures (mode %u) is not written", A(1)); if (v->waiting >= QUEUE) return VDEC_BUSY; v->waiting++;
    Unit u{ (u32)ld32(m + i), (u32)ld32(m + i + 4), ld64(m + i + 8), ld64(m + i + 16), ld64(m + i + 24), 0, false }; std::vector<u8> d(m + u.at, m + u.at + u.size); (v->format == MPEG2 ? look_at_mpeg2 : look_at)(d, u); return order(v, { Order::UNIT, 0, u, std::move(d) });
}
LIB(cellVdecGetPicItem) {  // (handle, item**): the oldest picture not described yet. Each is described once, fetched or not: a game that clears up asks until there is none. A description stays as long as its picture can wait
    Decoder* v = decoders.find(A(0)); if (!v) return VDEC_BAD; Held h(v); if (!A(1)) return VDEC_BAD; auto next = std::find_if(v->pictures.begin(), v->pictures.end(), [](const Picture& x) { return !x.described; }); if (next == v->pictures.end()) return VDEC_EMPTY; next->described = true; const Picture& p = *next; const Unit& u = p.unit; u32 i = v->item + v->described++ % READY_PICTURES * (ITEM + MPEG2_INFO), a = i + ITEM; memset(m + i, 0, ITEM + MPEG2_INFO);
    st32(m + i, v->format); st32(m + i + 4, u.at); st32(m + i + 8, u.size); m[i + 12] = 1; st64(m + i + 16, u.pts); st64(m + i + 24, ~0ull); st64(m + i + 32, u.dts); st64(m + i + 40, ~0ull); st64(m + i + 48, u.user); st32(m + i + 72, a);   // one access unit per picture; no second time
    if (v->format == MPEG2) {
        const mpeg2::Info& q = p.mpeg2; st16(m + a, p.width); st16(m + a + 2, p.height); const u8 b[] = { q.aspect, q.rate, q.progressive_sequence, q.low_delay, q.video_format, q.colours, q.primaries, q.transfer, q.matrix }; memcpy(m + a + 4, b, sizeof b); st16(m + a + 14, q.time_reference);
        const bool pair = q.second_type != 0; m[a + 18] = q.type; m[a + 20] = q.structure; if (pair) { st16(m + a + 16, q.time_reference); m[a + 19] = q.second_type; st16(m + a + 36, q.second_vbv_delay); m[a + 21] = 3 - q.structure; } m[a + 22] = q.top_first; m[a + 23] = q.repeat_first; m[a + 24] = q.progressive;
        st32(m + a + 28, q.time_code); m[a + 32] = q.closed; m[a + 33] = q.broken; st16(m + a + 34, q.vbv_delay); st16(m + a + 38, p.width); st16(m + a + 40, p.height); st32(m + A(1), i); return OK;      // no centre offsets, no captions; which headers were there (at 68 and 72) is not told
    }
    st16(m + a, p.width); st16(m + a + 2, p.height); m[a + 4] = u.type; m[a + 6] = u.idr; st32(m + A(1), i); return OK;   // of the H.264 details only size and kind: the game reads none
}

// ---- pictures
template <int R, int G, int B, int X> static void to_colours(const Picture& p, u8* out, bool bt709, u8 alpha) {  // R, G, B, X: places of the bytes in a pixel
    const double kr = bt709 ? 0.2126 : 0.299, kb = bt709 ? 0.0722 : 0.114, kg = 1 - kr - kb, c = p.full_range ? 1 : 255.0 / 224; auto fixed = [](double x) { return (s32)(x * 65536 + 0.5); };
    const s32 yy = fixed(p.full_range ? 1 : 255.0 / 219), low = p.full_range ? 0 : 16, rv = fixed(2 * (1 - kr) * c), bu = fixed(2 * (1 - kb) * c), gu = fixed(2 * (1 - kb) * kb / kg * c), gv = fixed(2 * (1 - kr) * kr / kg * c); const u32 fill = (u32)alpha << X * 8; const u32 w = p.width; std::vector<s32> us(w + 1), vs(w + 1);
    for (u32 y = 0; y < p.height; y++) {
        const u8 *l = &p.luma[(size_t)y * w], *uv = &p.chroma[(size_t)(y / 2) * ((w + 1) / 2 * 2)]; s32 *u = us.data(), *v = vs.data(); u32* o = (u32*)out + (size_t)y * w; for (u32 x = 0; x < w; x += 2) { u[x] = u[x + 1] = uv[x] - 128; v[x] = v[x + 1] = uv[x + 1] - 128; }
        for (u32 x = 0; x < w; x++) { s32 q = (l[x] - low) * yy + 32768; auto clip = [](s32 k) { return (u32)std::clamp(k >> 16, 0, 255); }; o[x] = clip(q + rv * v[x]) << R * 8 | clip(q - gu * u[x] - gv * v[x]) << G * 8 | clip(q + bu * u[x]) << B * 8 | fill; }
    }
}
LIB(cellVdecGetPicture) {  // (handle, { format, matrix, alpha }, output): takes the oldest picture; without an output it is thrown away
    Decoder* v = decoders.find(A(0)); if (!v) return VDEC_BAD; u32 f = A(1), format = f ? (u32)ld32(m + f) : 0, matrix = f ? (u32)ld32(m + f + 4) : 0; if (!f || format > 3 || matrix > 1) { v->close(); return VDEC_BAD; } if (v->pictures.empty()) { v->close(); return VDEC_EMPTY; }
    Picture p = std::move(v->pictures.front()); v->pictures.pop_front(); WakeAllConditionVariable(&v->news); v->close(); if (!A(2)) return OK; u8* o = m + A(2); u32 w = p.width, h = p.height, half = (w + 1) / 2, rows = (h + 1) / 2;
    if (format == 0) to_colours<1, 2, 3, 0>(p, o, matrix, m[f + 8]); if (format == 1) to_colours<0, 1, 2, 3>(p, o, matrix, m[f + 8]);
    if (format == 2) for (u32 y = 0; y < h; y++) for (u32 x = 0; x < w; x++) { *o++ = p.chroma[(size_t)(y / 2) * half * 2 + x]; *o++ = p.luma[(size_t)y * w + x]; }   // U Y V Y
    if (format == 3) { memcpy(o, p.luma.data(), p.luma.size()); o += p.luma.size(); for (u32 k = 0; k < 2; k++) for (size_t i = 0; i < (size_t)half * rows; i++) *o++ = p.chroma[i * 2 + k]; }
    return OK;
}
}
