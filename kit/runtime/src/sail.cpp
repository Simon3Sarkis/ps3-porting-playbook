// cellSail: the system's film player. A game gives it a file, a sound adapter and a graphics adapter; the player opens the file, decodes it ahead and says what happens through one callback; the game fetches sound and pictures.
// Written: AVI files with MPEG-4 part 2 pictures (DivX, Xvid) and MP3 sound, one sound track of several, both decoded by Windows' own decoders. The other containers (MP4, PAMF) stop the program with their name.
// One thread for each player carries out the game's orders one after the other and calls the game back, as the console does; between them it reads and decodes. The sound that the game fetches is the clock. Without a sound track (or if nobody fetches it) the time of day is.
// From memory and not checked against a console: the numbers of the commands in "command done", of the errors, the fields of the formats that no game has read yet, and which colour matrix a film without a note of its own gets (BT.709, as the standard says)
#include "rt.h"
#ifdef _WIN32
#include <initguid.h>
#include <mfapi.h>
#include <mferror.h>
#include <mftransform.h>
#include <wmcodecdsp.h>
#include <wrl/client.h>
#endif
#include <algorithm>
#include <cmath>
#include <condition_variable>
#include <deque>
#include <mutex>
#pragma comment(lib, "ole32.lib")

namespace tmx::rt {
#ifdef _WIN32
using Microsoft::WRL::ComPtr;
#endif
using std::string;
static const u64 SAIL_BAD = 0xFFFFFFFF80610701ull, SAIL_STATE = 0xFFFFFFFF80610702ull, SAIL_UNSUPPORTED = 0xFFFFFFFF80610703ull, SAIL_RANGE = 0xFFFFFFFF80610704ull, SAIL_EMPTY = 0xFFFFFFFF80610705ull, SAIL_CANCEL = 0xFFFFFFFF80610709ull, SAIL_MEMORY = 0xFFFFFFFF806107F0ull;
enum Major : u32 { CALL_DONE = 2, STATE_CHANGED = 3, PAUSE_CHANGED = 7 }; enum State : u32 { INITIALIZED = 0, CLOSED = 2, OPENED = 4, RUNNING = 6 }; enum Command : u32 { BOOT = 1, OPEN_STREAM = 2, CLOSE_STREAM = 3, START = 13, STOP = 14 };
enum : u32 { AVI = 2, SOUND_ES = 0, PICTURE_ES = 1, FS_READ_PARAMETER = 0x21, BLOCK = 256, RATE = 48000, PCM_FLOAT = 1, FCC_VIDS = 0x76696473, FCC_AUDS = 0x61756473 };

namespace sail {                                                      // the file and the two decoders: nothing of the console, so that a test can use them alone
struct Stream { u32 type, handler, scale, rate, length, tag; u32 channels, frequency; };      // type and handler: four letters
struct Avi { u32 bytes_a_second, flags, streams, suggested, width, height; u64 movie; std::vector<Stream> stream; };
static u32 le32(const u8* p) { u32 x; memcpy(&x, p, 4); return x; } static u16 le16(const u8* p) { u16 x; memcpy(&x, p, 2); return x; } static u32 letters(const u8* p) { return _byteswap_ulong(le32(p)); }
constexpr u32 four(const char (&s)[5]) { return (u32)(u8)s[0] << 24 | (u32)(u8)s[1] << 16 | (u32)(u8)s[2] << 8 | (u8)s[3]; }
// the first bytes of the file. movie: where the chunks with pictures and sound begin
bool read_header(const u8* d, u64 size, Avi& a) {
    a = {}; if (size < 12 || letters(d) != four("RIFF") || letters(d + 8) != four("AVI ")) return false; u64 at = 12;
    while (at + 12 <= size) {
        const u32 id = letters(d + at), n = le32(d + at + 4); if (id == four("LIST") && letters(d + at + 8) == four("movi")) { a.movie = at + 12; return !a.stream.empty(); }
        if (id == four("LIST") && (letters(d + at + 8) == four("hdrl") || letters(d + at + 8) == four("strl"))) { at += 12; continue; }      // go inside
        const u8* p = d + at + 8; if (at + 8 + n > size) return false;
        if (id == four("avih") && n >= 40) { a.bytes_a_second = le32(p + 4); a.flags = le32(p + 12); a.streams = le32(p + 24); a.suggested = le32(p + 28); a.width = le32(p + 32); a.height = le32(p + 36); }
        else if (id == four("strh") && n >= 36) a.stream.push_back({ letters(p), letters(p + 4), le32(p + 20), le32(p + 24), le32(p + 32), 0, 0, 0 });
        else if (id == four("strf") && !a.stream.empty()) { Stream& s = a.stream.back(); if (s.type == FCC_VIDS && n >= 20) s.tag = letters(p + 16); else if (s.type == FCC_AUDS && n >= 8) s.tag = le16(p), s.channels = le16(p + 2), s.frequency = le32(p + 4); }
        at += 8 + (u64)n + (n & 1);
    }
    return false;
}
// a chunk's name: "01wb" = sound of stream 1, "00dc" or "00db" = a picture of stream 0
bool chunk_of(u32 id, u32& stream, bool& sound) { const u32 a = id >> 24, b = id >> 16 & 255; if (a < '0' || a > '9' || b < '0' || b > '9') return false; stream = (a - '0') * 10 + b - '0'; const u32 k = id & 0xFFFF; sound = k == 0x7762; return sound || k == 0x6463 || k == 0x6462; }

#ifdef _WIN32
static struct { decltype(&MFStartup) startup; decltype(&MFCreateMediaType) media_type; decltype(&MFCreateSample) sample; decltype(&MFCreateMemoryBuffer) buffer; } mf;
static void must(HRESULT r, const char* what) { if (FAILED(r)) stop("the film decoder of Windows failed: %s (error %08lX)", what, r); }
static void load() {
    static std::once_flag once; std::call_once(once, [] {
        HMODULE x = LoadLibraryExW(L"mfplat.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32); auto get = [&](auto& f, const char* name) { f = x ? (std::remove_reference_t<decltype(f)>)(void*)GetProcAddress(x, name) : nullptr; return f != nullptr; };
        if (!get(mf.media_type, "MFCreateMediaType") || !get(mf.sample, "MFCreateSample") || !get(mf.buffer, "MFCreateMemoryBuffer") || !get(mf.startup, "MFStartup")) stop("Windows has no Media Foundation (mfplat.dll), which plays the films. On an N edition of Windows: install the Media Feature Pack");
        must(mf.startup(MF_VERSION, MFSTARTUP_LITE), "MFStartup"); });
}
struct Decoder {                                                      // what both decoders have in common: bytes in, bytes out
    ComPtr<IMFTransform> t; ComPtr<IMFSample> out; DWORD room = 0; bool own_samples = false;
    void open(REFCLSID id, const char* what) { load(); CoInitializeEx(nullptr, COINIT_MULTITHREADED); const HRESULT r = CoCreateInstance(id, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&t)); if (FAILED(r)) stop("Windows has no decoder for %s (error %08lX), which plays the films. On an N edition of Windows: install the Media Feature Pack", what, r); }
    void prepare() { MFT_OUTPUT_STREAM_INFO i{}; must(t->GetOutputStreamInfo(0, &i), "output size"); own_samples = i.dwFlags & MFT_OUTPUT_STREAM_PROVIDES_SAMPLES; room = std::max<DWORD>(i.cbSize, 1 << 16); if (own_samples) return; ComPtr<IMFMediaBuffer> b; must(mf.buffer(room, &b), "buffer"); out.Reset(); must(mf.sample(&out), "sample"); out->AddBuffer(b.Get()); }
    void begin() { prepare(); t->ProcessMessage(MFT_MESSAGE_NOTIFY_BEGIN_STREAMING, 0); t->ProcessMessage(MFT_MESSAGE_NOTIFY_START_OF_STREAM, 0); }
    void flush() { if (t) t->ProcessMessage(MFT_MESSAGE_COMMAND_FLUSH, 0); }
    template <class Got, class Changed> bool collect(Got got, Changed changed) {      // false: the stream is damaged
        for (;;) {
            if (!own_samples) { ComPtr<IMFMediaBuffer> b; out->GetBufferByIndex(0, &b); b->SetCurrentLength(0); } MFT_OUTPUT_DATA_BUFFER o{ 0, own_samples ? nullptr : out.Get(), 0, nullptr }; DWORD status = 0; const HRESULT r = t->ProcessOutput(0, 1, &o, &status); if (o.pEvents) o.pEvents->Release();
            if (r == MF_E_TRANSFORM_NEED_MORE_INPUT) return true; if (r == MF_E_TRANSFORM_STREAM_CHANGE) { changed(); prepare(); continue; } if (FAILED(r)) return false;
            ComPtr<IMFMediaBuffer> b; BYTE* d; DWORD n; LONGLONG time = -1; o.pSample->GetSampleTime(&time); if (SUCCEEDED(o.pSample->ConvertToContiguousBuffer(&b)) && SUCCEEDED(b->Lock(&d, nullptr, &n))) { if (n) got(d, n, time); b->Unlock(); } if (own_samples) o.pSample->Release();
        }
    }
    template <class Got, class Changed> bool feed(const u8* p, u32 n, LONGLONG time, Got got, Changed changed) {
        ComPtr<IMFMediaBuffer> b; must(mf.buffer(n, &b), "buffer"); BYTE* d; must(b->Lock(&d, nullptr, nullptr), "input"); memcpy(d, p, n); b->Unlock(); b->SetCurrentLength(n); ComPtr<IMFSample> s; must(mf.sample(&s), "sample"); s->AddBuffer(b.Get()); s->SetSampleTime(time); s->SetSampleDuration(1);
        HRESULT r = t->ProcessInput(0, s.Get(), 0); if (r == MF_E_NOTACCEPTING) { if (!collect(got, changed)) return false; r = t->ProcessInput(0, s.Get(), 0); } return SUCCEEDED(r) && collect(got, changed);
    }
};
struct Pictures : Decoder {                                           // -> R, G, B, A, one byte each (seen in a game: anything else has wrong colours)
    u32 width = 0, height = 0, stride = 0, rows = 0;
    void output() { for (DWORD i = 0;; i++) { ComPtr<IMFMediaType> o; must(t->GetOutputAvailableType(0, i, &o), "no NV12 output"); GUID g{}; o->GetGUID(MF_MT_SUBTYPE, &g); if (g != MFVideoFormat_NV12) continue; must(t->SetOutputType(0, o.Get(), 0), "output type"); UINT32 w = 0, h = 0, s = 0; MFGetAttributeSize(o.Get(), MF_MT_FRAME_SIZE, &w, &h); if (FAILED(o->GetUINT32(MF_MT_DEFAULT_STRIDE, &s))) s = w; stride = s; rows = h; return; } }
    void start(u32 w, u32 h, u32 tag) {
        width = w; height = h; open(__uuidof(CMpeg4sDecMFT), "MPEG-4 part 2"); GUID kind = MFVideoFormat_Base; kind.Data1 = _byteswap_ulong(tag); ComPtr<IMFMediaType> in; must(mf.media_type(&in), "media type"); in->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video); in->SetGUID(MF_MT_SUBTYPE, kind); MFSetAttributeSize(in.Get(), MF_MT_FRAME_SIZE, w, h); MFSetAttributeRatio(in.Get(), MF_MT_FRAME_RATE, 30, 1); in->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
        must(t->SetInputType(0, in.Get(), 0), "kind of the pictures"); output(); begin();
    }
    template <class Got> bool picture(const u8* p, u32 n, LONGLONG number, Got got) { return feed(p, n, number, [&](const u8* d, u32 size, LONGLONG time) { take(d, size, time, got); }, [&] { output(); }); }
    template <class Got> void end(Got got) { t->ProcessMessage(MFT_MESSAGE_NOTIFY_END_OF_STREAM, 0); t->ProcessMessage(MFT_MESSAGE_COMMAND_DRAIN, 0); collect([&](const u8* d, u32 size, LONGLONG time) { take(d, size, time, got); }, [&] { output(); }); }
    template <class Got> void take(const u8* d, u32 size, LONGLONG time, Got got) {
        if (size < stride * rows * 3 / 2) stop("the film decoder of Windows returned a picture that is too short (%u bytes for %ux%u)", size, stride, rows); std::vector<u8> x((size_t)width * height * 4); const u8* uv = d + (size_t)stride * rows;
        // BT.709, 16 to 235: in 1/64, exact enough for 8 bits
        for (u32 y = 0; y < height; y++) { const u8 *l = d + (size_t)y * stride, *q = uv + (size_t)(y / 2) * stride; u8* o = &x[(size_t)y * width * 4]; for (u32 i = 0; i < width; i++) { const int a = 9539 * (l[i] - 16) + 4096, u = q[i & ~1u] - 128, v = q[i | 1] - 128; o[i * 4] = (u8)std::clamp((a + 14686 * v) >> 13, 0, 255); o[i * 4 + 1] = (u8)std::clamp((a - 1747 * u - 4366 * v) >> 13, 0, 255); o[i * 4 + 2] = (u8)std::clamp((a + 17304 * u) >> 13, 0, 255); o[i * 4 + 3] = 255; } }
        got(std::move(x), time);
    }
};
using SoundDecoder = Decoder;
#else
#include "../linux/film_decoder.inl"
#endif
struct Sound : SoundDecoder {                                              // MP3 -> two channels, 48000 Hz, floating point
    std::vector<u8> bytes; u32 frequency = 0; std::vector<float> in; double place = 0; bool floating = false;      // in: decoded, at its own rate; place: where the next sample lies in it
    static u32 frame(const u8* p) {                                    // bytes of the MP3 frame that begins here, 0: none does
        if (p[0] != 0xFF || (p[1] & 0xE0) != 0xE0) return 0; const u32 version = p[1] >> 3 & 3, layer = p[1] >> 1 & 3, b = p[2] >> 4, f = p[2] >> 2 & 3; if (version == 1 || layer != 1 || !b || b == 15 || f == 3) return 0;
        static const u16 one[15] = { 0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320 }, two[15] = { 0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160 }; static const u32 hz[3] = { 44100, 48000, 32000 };
        return (version == 3 ? 144000 * one[b] / hz[f] : 72000 * two[b] / (hz[f] >> (version == 2 ? 1 : 2))) + (p[2] >> 1 & 1);
    }
    void start(u32 hz, u32 channels) {
#ifdef _WIN32
        frequency = hz; open(__uuidof(CMP3DecMediaObject), "MP3"); ComPtr<IMFMediaType> i, o; must(mf.media_type(&i), "media type"); i->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio); i->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_MP3); i->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, channels); i->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, hz); i->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 16000); i->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, 1);
        const u8 extra[12] = { 1, 0, 2, 0, 0, 0, 0, 0, 1, 0, 0, 0 }; i->SetBlob(MF_MT_USER_DATA, extra, 12); must(t->SetInputType(0, i.Get(), 0), "kind of the sound");
        for (DWORD k = 0;; k++) { must(t->GetOutputAvailableType(0, k, &o), "no output for the sound"); GUID g{}; o->GetGUID(MF_MT_SUBTYPE, &g); UINT32 bits = 0, n = 0; o->GetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, &bits); o->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS, &n); if (n == channels && ((floating = g == MFAudioFormat_Float) || (g == MFAudioFormat_PCM && bits == 16)) && SUCCEEDED(t->SetOutputType(0, o.Get(), 0))) break; }
        begin();
#else
        frequency = hz; floating = true; begin(hz, channels);
#endif
        mono = channels == 1; in.assign(2 * TAPS, 0); place = TAPS / 2 - 1;
    }
    bool mono = false; static constexpr u32 TAPS = 32;
    void add(const u8* p, u32 n, std::vector<float>& to) {             // a piece of the track; complete frames are decoded
        bytes.insert(bytes.end(), p, p + n); size_t at = 0;
        while (at + 4 <= bytes.size()) { const u32 k = frame(&bytes[at]); if (!k) { at++; continue; } if (at + k > bytes.size()) break; if (at + k + 4 <= bytes.size() && !frame(&bytes[at + k])) { at++; continue; } feed(&bytes[at], k, 0, [&](const u8* d, u32 size, LONGLONG) { take(d, size); }, [] {}); at += k; }
        bytes.erase(bytes.begin(), bytes.begin() + (long long)at); convert(to);
    }
    void take(const u8* d, u32 size) { const u32 each = floating ? 4 : 2, n = size / each; for (u32 i = 0; i < n; i++) { float x; if (floating) memcpy(&x, d + i * 4, 4); else x = (float)(s16)le16(d + i * 2) / 32768; in.push_back(x); if (mono) in.push_back(x); } }
    void convert(std::vector<float>& to) {                             // to 48000 Hz: a windowed sinc over 32 samples; the same rate goes through untouched
        const double step = (double)frequency / RATE; const s64 have = (s64)in.size() / 2; if (frequency == RATE) { to.insert(to.end(), in.begin() + 2 * (s64)place, in.end()); in.clear(); place = 0; return; }
        const double cut = std::min(1.0, 1 / step) * 0.95; for (; (s64)place + (s64)TAPS / 2 < have; place += step) { const s64 i = (s64)place; const double f = place - (double)i; double l = 0, r = 0, all = 0; for (int k = -(int)TAPS / 2 + 1; k <= (int)TAPS / 2; k++) { if (i + k < 0) continue; const double x = (k - f) * 3.14159265358979, w = 0.5 + 0.5 * std::cos(x / (TAPS / 2)), s = (x ? std::sin(x * cut) / x : cut) * w; l += in[(size_t)(i + k) * 2] * s; r += in[(size_t)(i + k) * 2 + 1] * s; all += s; } to.push_back((float)(l / all)); to.push_back((float)(r / all)); }
        const s64 gone = std::max<s64>((s64)place - TAPS, 0); in.erase(in.begin(), in.begin() + gone * 2); place -= (double)gone;
    }
};
}

// ---- the game's side
static u32 rd(u32 a) { return (u32)ld32(g + a); }
namespace {
struct Order { u32 command; u64 user; }; struct Shown { std::vector<u8> pixels; double when; u64 pts; };
struct Player {
    std::mutex lock; std::condition_variable news; u32 at = 0, allocate = 0, release = 0, allocator_arg = 0, handler = 0, handler_arg = 0, session = 0; State state = INITIALIZED; bool paused = false, repeat = false, leave = false, gone = false; std::deque<Order> orders; u32 sound = 0, graphics = 0, descriptor = 0, files[7]{}; bool own_files = false;
    // the film that runs. The clock is in seconds since its start and never goes back when it begins anew
    double heard = 0, since = 0; u64 since_at = 0, asked_at = 0; bool sound_there = false, all_read = false; std::deque<float> samples; std::deque<Shown> pictures; double last_due = 0;
    double even = 0, even_for = 0, frame = 0, lean = 0, taken = -1; u64 even_at = 0;                                  // the clock for the pictures, see even_clock
};
struct Descriptor { u32 player = 0, type = 0; string uri; sail::Avi avi; int sound = -1, picture = -1; bool open = false; };
struct Adapter { u32 make_up = 0, clean_up = 0, changed = 0, allocate = 0, release = 0, arg = 0; u8 wanted[32]{}; u32 player = 0; std::vector<u32> buffers; u32 next = 0, tag = 0, width = 0, height = 0; };
}
static std::mutex all; static std::map<u32, std::shared_ptr<Player>> players; static std::map<u32, std::shared_ptr<Descriptor>> descriptors; static std::map<u32, std::shared_ptr<Adapter>> adapters;
template <class T> static std::shared_ptr<T> find(std::map<u32, std::shared_ptr<T>>& list, u32 at) { std::lock_guard l(all); auto i = list.find(at); return i == list.end() ? nullptr : i->second; }
static u32 take(Ppu& c, Player& p, u32 size) { const u32 a = (u32)guest_call(c, p.allocate, { p.allocator_arg, 128, size }); return a; }
static void give(Ppu& c, Player& p, u32 at) { if (at) guest_call(c, p.release, { p.allocator_arg, 128, at }); }
static void say(Ppu& c, Player& p, u32 major, u32 minor, u64 a, u64 b) { guest_call(c, p.handler, { p.handler_arg, (u64)major << 32 | minor, a, b }); }
static void change(Ppu& c, Player& p, State s) { { std::lock_guard l(p.lock); if (p.state == s) return; p.state = s; } say(c, p, STATE_CHANGED, 0, s, 0); }

namespace {
struct FilmFile {                                                     // through the game's functions if it gave some, else the console's file system
    Ppu& c; Player& p; u32 fd = 0, buffer = 0, result = 0; FILE* host = nullptr; u64 at = 0; enum : u32 { SIZE = 0x40000 };
    FilmFile(Ppu& c_, Player& p_) : c(c_), p(p_) {} ~FilmFile() { close(); } FilmFile(const FilmFile&) = delete;
    bool open(const string& uri) {
        const string path = uri.starts_with("x-cell-fs://") ? uri.substr(12) : uri; buffer = take(c, p, SIZE + 0x500); if (!buffer) return false; result = buffer + SIZE;
        if (!p.own_files) { std::wstring w; return !host_path(path, false, w) && (host = _wfopen(w.c_str(), L"rb")); }
        snprintf((char*)g + result + 64, 0x400, "%s", path.c_str()); st32(g + result, ~0u); const u64 r = guest_call(c, p.files[0], { result + 64, 0, result, 0, 0 }); fd = rd(result); if (r) log("film: %s cannot be opened (error %08X)", path.c_str(), (u32)r); return !r;
    }
    void close() { if (host) fclose(host); else if (fd) guest_call(c, p.files[2], { fd }); host = nullptr; fd = 0; give(c, p, buffer); buffer = 0; }
    u32 read(void* to, u32 size) {
        u32 done = 0; while (done < size) { const u32 want = std::min<u32>(size - done, SIZE); u32 n; if (host) n = (u32)fread((u8*)to + done, 1, want, host); else { st64(g + result, 0); if (const u64 r = guest_call(c, p.files[4], { fd, buffer, want, result }); r) { log("film: reading failed (error %08X)", (u32)r); break; } n = (u32)ld64(g + result); memcpy((u8*)to + done, g + buffer, std::min(n, want)); } if (!n) break; done += n; } at += done; return done;
    }
    void seek(u64 to) { at = to; if (host) _fseeki64(host, (s64)to, SEEK_SET); else if (const u64 r = guest_call(c, p.files[5], { fd, to, 0, result }); r) log("film: seeking failed (error %08X)", (u32)r); }
};
}
static bool read_film(Ppu& c, Player& p, Descriptor& d) { FilmFile f(c, p); if (!f.open(d.uri)) return false; std::vector<u8> head(0x10000); const u32 n = f.read(head.data(), (u32)head.size()); if (!sail::read_header(head.data(), n, d.avi)) { log("film: %s is no AVI file that can be read", d.uri.c_str()); return false; } return true; }

static double clock_now(Player& p) {                                  // the lock is held
    const u64 now = micros(); if (p.state != RUNNING || p.paused) return p.heard; const bool by_sound = p.sound_there && (!p.all_read || !p.samples.empty()) && now - p.asked_at < 1000000;
    if (by_sound) { p.since = p.heard; p.since_at = now; return p.heard; } if (!p.since_at) p.since_at = now, p.since = p.heard; p.heard = std::max(p.heard, p.since + (double)(now - p.since_at) / 1e6); return p.heard;
}
// The sound goes on in steps, one for each piece that the game fetches. Pictures chosen by it stand now shorter, now longer. So they get a clock that runs with the time of day and is drawn towards the sound, slowly enough that nobody sees it. The lock is held
static double even_clock(Player& p) {
    const double heard = clock_now(p); const u64 now = micros(); if (p.state != RUNNING || p.paused) { p.even_at = 0; return heard; } const double gone = (double)(now - p.even_at) / 1e6; const bool fresh = !p.even_at || gone > 0.25; p.even_at = now;
    if (!fresh) p.even += gone, p.even_for += gone, p.frame += (gone - p.frame) * (p.frame ? 0.05 : 1); const double off = heard - p.even;
    if (fresh || std::abs(off) > 0.1) p.even = heard, p.even_for = 0, p.lean = 0, p.taken = -1; else p.even += off * std::min(gone / std::clamp(p.even_for, 0.5, 4.0), 1.0); return p.even + p.lean;
}
// A film of 30 pictures on a screen of 60 or 120: each stands a whole number of frames. When its time falls together with a frame, tiny differences decide, and it stands one frame too long, the next one too short, for seconds. So the clock leans away from there, by half a frame at most. The lock is held
static void even_taken(Player& p, double when, double now) {
    const double apart = when - p.taken, frames = p.frame > 0 ? apart / p.frame : 0, late = p.frame > 0 ? (now - when) / p.frame : 0; const bool next = p.taken >= 0 && apart > 0; p.taken = when; if (!next || frames < 0.9 || std::abs(frames - std::round(frames)) > 0.03) return;
    if (late < 0.2) p.lean += 0.3 * p.frame; else if (late > 0.8) p.lean -= 0.3 * p.frame; p.lean = std::clamp(p.lean, -0.5 * p.frame, 0.5 * p.frame);
}
namespace {
struct Film {                                                         // what the player's thread needs while a film is open
    FilmFile file; std::shared_ptr<Descriptor> d; sail::Pictures pictures; sail::Sound sound; std::deque<std::vector<u8>> waiting; std::vector<u8> chunk; double length = 0, offset = 0; u32 number = 0, shown = 0; bool ended = false; bool has_sound = false;
    Film(Ppu& c, Player& p, std::shared_ptr<Descriptor> x) : file(c, p), d(std::move(x)) {}
    const sail::Stream& video() { return d->avi.stream[(size_t)d->picture]; }
    bool begin() { const sail::Avi& a = d->avi; if (!file.open(d->uri)) return false; const sail::Stream& v = video(); pictures.start(a.width, a.height, v.tag ? v.tag : v.handler); if (has_sound = d->sound >= 0; has_sound) { const sail::Stream& s = a.stream[(size_t)d->sound]; if (s.tag != 0x55) stop("a film has sound of kind %X, which is not written yet (MP3 is 55)", s.tag); sound.start(s.frequency, s.channels); } length = (double)v.length * v.scale / v.rate; rewind(); return true; }
    void rewind() { file.seek(d->avi.movie); number = shown = 0; ended = false; waiting.clear(); }
    void add(Player& p, std::vector<u8>&& x, LONGLONG n) { const sail::Stream& v = video(); const double t = (double)n * v.scale / v.rate; shown = std::max(shown, (u32)n + 1); std::lock_guard l(p.lock); p.last_due = offset + (double)(n + 1) * v.scale / v.rate; p.pictures.push_back({ std::move(x), offset + t, (u64)(t * 90000) }); }
    bool step(Player& p) {                                             // one piece of work; false: there is enough ahead
        size_t ready; double ahead; { std::lock_guard l(p.lock); ready = p.pictures.size(); ahead = (double)p.samples.size() / 2 / RATE; }
        // A piece of 8 bytes says "no new picture" (DivX packs two into the piece before it). It has to reach the decoder too: without it, libavcodec fell into blocks and Windows' decoder gave both pictures the number of the first piece, so that one of the two was never seen
        if (ready < 6 && !waiting.empty()) { std::vector<u8> x = std::move(waiting.front()); waiting.pop_front(); if (!x.empty() && !pictures.picture(x.data(), (u32)x.size(), number, [&](std::vector<u8>&& y, LONGLONG n) { add(p, std::move(y), n); })) log("film: picture %u is damaged", number); number++; return true; }
        if (ended) { if (ready >= 6) return false; bool again; { std::lock_guard l(p.lock); again = p.repeat; if (!again && !p.all_read) { p.all_read = true; } else if (!again) return false; } pictures.end([&](std::vector<u8>&& y, LONGLONG n) { add(p, std::move(y), n); }); if (again) { offset += length; pictures.flush(); rewind(); return true; } return true; }
        if (!waiting.empty() && (!has_sound || ahead > 0.4)) return false;
        u8 h[12]; if (file.read(h, 8) != 8) { ended = true; return true; } u32 id = sail::letters(h), n = sail::le32(h + 4), stream; bool wave;
        if (id == sail::four("LIST") || id == sail::four("RIFF")) { file.read(h, 4); return true; }      // a film of more than a gigabyte, or made for fast reading, is several files behind each other: go inside, indices between them are left out
        if (!sail::chunk_of(id, stream, wave)) { file.seek(file.at + n + (n & 1)); return true; } const bool mine = (int)stream == (wave ? d->sound : d->picture); chunk.resize(n + (n & 1));
        if (!mine && n > 0x4000) { file.seek(file.at + chunk.size()); return true; } if (file.read(chunk.data(), (u32)chunk.size()) != chunk.size()) { ended = true; return true; } chunk.resize(n); if (!mine) return true;
        if (!wave) { waiting.push_back(std::move(chunk)); chunk = {}; return true; } std::vector<float> x; sound.add(chunk.data(), n, x); std::lock_guard l(p.lock); p.samples.insert(p.samples.end(), x.begin(), x.end()); return true;
    }
};
}
static void quiet(Player& p) { std::lock_guard l(p.lock); p.samples.clear(); p.pictures.clear(); p.heard = p.since = p.last_due = 0; p.since_at = 0; p.all_read = false; p.asked_at = 0; p.even_at = 0; }
static std::mutex now_lock; static std::string now_name; static u32 now_number, films_begun;      // the film that runs, for skipping it (skip.h) and whoever wants to know
u32 film_playing(std::string* name) { std::lock_guard l(now_lock); if (name) *name = now_name; return now_number; }
static void film_now(const Descriptor* d) { std::lock_guard l(now_lock); now_name = d ? d->uri : ""; now_number = d ? ++films_begun : 0; }
static void run_player(Thread& t, std::shared_ptr<Player> p) {
    Ppu& c = t.cpu; std::unique_ptr<Film> film;
    for (;;) {
        Order o{}; bool order = false, over = false, runs; { std::unique_lock l(p->lock); if (p->leave) break; if (!p->orders.empty()) { o = p->orders.front(); p->orders.pop_front(); order = true; } runs = p->state == RUNNING; if (runs && film && p->all_read && film->waiting.empty()) over = p->pictures.empty() && p->samples.empty() && clock_now(*p) >= p->last_due; }
        if (order) {
            u64 r = OK; switch (o.command) {
            case BOOT: change(c, *p, CLOSED); break;
            case OPEN_STREAM: { auto d = find(descriptors, p->descriptor); film.reset(); quiet(*p); if (!d) { r = SAIL_BAD; break; } if (d->avi.stream.empty() && !read_film(c, *p, *d)) { r = SAIL_UNSUPPORTED; break; } for (int i = 0; i < (int)d->avi.stream.size(); i++) { if (d->picture < 0 && d->avi.stream[(size_t)i].type == FCC_VIDS) d->picture = i; } if (d->picture < 0) { r = SAIL_UNSUPPORTED; break; }
                film = std::make_unique<Film>(c, *p, d); if (!film->begin()) { film.reset(); r = SAIL_UNSUPPORTED; break; } p->sound_there = film->has_sound; const sail::Avi& a = d->avi; log("film: %s, %ux%u, %.1f s, sound track %d of %u", d->uri.c_str(), a.width, a.height, film->length, d->sound, (u32)a.stream.size() - 1);
                if (auto k = find(adapters, p->graphics)) { if (k->width != a.width || k->height != a.height || k->buffers.empty()) { if (!k->allocate) stop("cellSail: a graphics adapter without memory of its own is not written yet"); st32(g + film->file.result, 0); const u32 size = a.width * a.height * 4; for (u32 i = 0; i < 16; i += 4) st32(g + film->file.result + i, 0);
                        const s32 n = (s32)guest_call(c, k->allocate, { k->arg, size, 4, film->file.result }); if (n < 1) { log("film: the game has no memory for pictures of %u bytes (%d)", size, n); film.reset(); r = SAIL_MEMORY; break; } std::lock_guard l(p->lock); k->buffers.clear(); for (s32 i = 0; i < std::min(n, 4); i++) k->buffers.push_back(rd(film->file.result + (u32)i * 4)); k->width = a.width; k->height = a.height; } }
                p->session++; for (int i = 0; i < 12 && film->step(*p); i++) {} change(c, *p, OPENED); break; }
            case CLOSE_STREAM: film_now(nullptr); film.reset(); quiet(*p); change(c, *p, CLOSED); break;
            case START: if (!film) { r = SAIL_STATE; break; } while (film->step(*p)) { std::lock_guard l(p->lock); if (p->pictures.size() >= 2) break; } film_now(film->d.get()); change(c, *p, RUNNING); break;
            case STOP: film_now(nullptr); if (film) { quiet(*p); film->pictures.flush(); film->sound.flush(); film->offset = 0; film->rewind(); } change(c, *p, film ? OPENED : CLOSED); break;
            }
            if (r) log("film: order %u failed (%08X)", o.command, (u32)r); say(c, *p, CALL_DONE, o.command, r, o.user); continue;
        }
        if (over) { log("film: the end"); film_now(nullptr); quiet(*p); film->offset = 0; film->pictures.flush(); film->sound.flush(); film->rewind(); change(c, *p, OPENED); continue; }
        if (runs && film && film->step(*p)) continue; std::unique_lock l(p->lock); if (p->orders.empty() && !p->leave) p->news.wait_for(l, std::chrono::milliseconds(runs ? 3 : 100));
    }
    film_now(nullptr); film.reset(); { std::lock_guard l(p->lock); p->gone = true; } p->news.notify_all();
}
static u64 order(u32 at, u32 command, u64 user) { auto p = find(players, at); if (!p) return SAIL_BAD; { std::lock_guard l(p->lock); p->orders.push_back({ command, user }); } p->news.notify_all(); return OK; }

// a result that comes later: { 2 words, done, result, a word of the user (64 bits) }
static std::mutex future_lock; static std::condition_variable future_set;
LIB(cellSailFutureInitialize) { if (!A(0)) return SAIL_BAD; memset(m + A(0), 0, 24); return OK; }
LIB(cellSailFutureFinalize) { return A(0) ? (u64)OK : SAIL_BAD; }
LIB(cellSailFutureReset) { if (!A(0)) return SAIL_BAD; std::lock_guard l(future_lock); st32(m + A(0) + 8, 0); return OK; }
LIB(cellSailFutureSet) { if (!A(0)) return SAIL_BAD; { std::lock_guard l(future_lock); st32(m + A(0) + 12, A(1)); st32(m + A(0) + 8, 1); } future_set.notify_all(); return OK; }
LIB(cellSailFutureGet) {  // (future, microseconds (0 = for ever), result*)
    if (!A(0)) return SAIL_BAD; std::unique_lock l(future_lock); Thread& t = self(c); t.doing = "a film's result"; auto done = [&] { return rd(A(0) + 8) != 0; }; bool ok = true; if (A64(1)) ok = future_set.wait_for(l, std::chrono::microseconds(A64(1)), done); else future_set.wait(l, done); t.doing = nullptr; if (!ok) return 0xFFFFFFFF8001000Bull; if (A(2)) st32(m + A(2), rd(A(0) + 12)); return OK;
}
LIB(cellSailFutureIsDone) { if (!A(0)) return SAIL_BAD; if (!rd(A(0) + 8)) return 0; if (A(1)) st32(m + A(1), rd(A(0) + 12)); return 1; }
LIB(cellSailMemAllocatorInitialize) { if (!A(0) || !A(1)) return SAIL_BAD; st32(m + A(0), A(1)); st32(m + A(0) + 4, A(2)); return OK; }      // (allocator*, { take(arg, boundary, size), give(arg, boundary, address) }*, arg)

LIB(cellSailPlayerInitialize2) {  // (player*, allocator*, handler(arg, event (64 bits), 64 bits, 64 bits), arg, attributes*, resources*)
    if (!A(0) || !A(1) || !A(2)) return SAIL_BAD; auto p = std::make_shared<Player>(); p->at = A(0); const u32 f = rd(A(1)); p->allocate = rd(f); p->release = rd(f + 4); p->allocator_arg = rd(A(1) + 4); p->handler = A(2); p->handler_arg = A(3); { std::lock_guard l(all); if (players.contains(A(0))) return SAIL_STATE; players[A(0)] = p; }
    Thread* t = thread_create("film", 0, 0, 500, 0x20000, false, [p](Thread& t) { run_player(t, p); }); if (!t) return SAIL_MEMORY; thread_start(t); return OK;
}
LIB(cellSailPlayerFinalize) {
    const u32 at = A(0); auto p = find(players, at); if (!p) return SAIL_BAD; { std::unique_lock l(p->lock); p->leave = true; p->news.notify_all(); Thread& t = self(c); t.doing = "the end of the film player"; p->news.wait(l, [&] { return p->gone; }); t.doing = nullptr; }
    for (u32 a : { p->graphics, p->sound }) if (auto k = find(adapters, a); k && k->release && !k->buffers.empty()) { const u32 list = take(c, *p, 32); for (u32 i = 0; i < k->buffers.size(); i++) st32(m + list + i * 4, k->buffers[i]); guest_call(c, k->release, { k->arg, k->buffers.size(), list }); give(c, *p, list); k->buffers.clear(); }
    std::lock_guard l(all); std::erase_if(descriptors, [&](auto& x) { return x.second->player == at; }); players.erase(at);      // not A(0): the game's functions that were called have used the register
    return OK;
}
LIB(cellSailPlayerSetParameter) {  // (player, which, 64 bits, 64 bits). 21: the game's own functions for files, { what they can, open, open a second time, close, state, read, seek, cancel }
    auto p = find(players, A(0)); if (!p) return SAIL_BAD; if (A(1) == FS_READ_PARAMETER) { for (u32 i = 0; i < 7; i++) p->files[i] = rd(A(2) + 4 + i * 4); p->own_files = true; } else log("film: parameter %X = %llX, %llX has no use here", A(1), A64(2), A64(3)); return OK;
}
LIB(cellSailPlayerSetSoundAdapter) { auto p = find(players, A(0)); if (!p || A(1)) return p ? (u64)OK : SAIL_BAD; p->sound = A(2); if (auto k = find(adapters, A(2))) k->player = A(0); return OK; }      // (player, number, adapter): only the first one plays
LIB(cellSailPlayerSetGraphicsAdapter) { auto p = find(players, A(0)); if (!p || A(1)) return p ? (u64)OK : SAIL_BAD; p->graphics = A(2); if (auto k = find(adapters, A(2))) k->player = A(0); return OK; }
LIB(cellSailPlayerBoot) { return order(A(0), BOOT, A64(1)); }
LIB(cellSailPlayerOpenStream) { return order(A(0), OPEN_STREAM, A64(1)); }
LIB(cellSailPlayerCloseStream) { return order(A(0), CLOSE_STREAM, A64(1)); }
LIB(cellSailPlayerStart) { return order(A(0), START, A64(2)); }         // (player, { kind of start, seek, ... }*, user): from the beginning, other starts were not seen
LIB(cellSailPlayerStop) { return order(A(0), STOP, A64(1)); }
LIB(cellSailPlayerSetPaused) { auto p = find(players, A(0)); if (!p) return SAIL_BAD; { std::lock_guard l(p->lock); clock_now(*p); if (p->paused == (A(1) != 0)) return OK; p->paused = A(1) != 0; p->since_at = 0; p->asked_at = micros(); } say(c, *p, PAUSE_CHANGED, 0, A(1) != 0, 0); return OK; }
LIB(cellSailPlayerIsPaused) { auto p = find(players, A(0)); return p && p->paused; }
LIB(cellSailPlayerSetRepeatMode) { auto p = find(players, A(0)); if (!p) return SAIL_BAD; std::lock_guard l(p->lock); p->repeat = A(1) != 0; return OK; }
LIB(cellSailPlayerCreateDescriptor) {  // (player, container (0 PAMF, 1 MP4, 2 AVI), info*, address of the file, descriptor**)
    auto p = find(players, A(0)); if (!p || !A(3) || !A(4)) return SAIL_BAD; if (A(1) != AVI) stop("cellSail: container %u of %s is not written yet", A(1), text(m, A(3))); auto d = std::make_shared<Descriptor>(); d->player = A(0); d->type = A(1); d->uri = text(m, A(3)); const u32 to = A(4), a = take(c, *p, 256); if (!a) return SAIL_MEMORY; std::lock_guard l(all); descriptors[a] = d; st32(m + to, a); return OK;
}
LIB(cellSailPlayerDestroyDescriptor) { auto p = find(players, A(0)); if (!p) return SAIL_BAD; const u32 a = A(1); { std::lock_guard l(all); if (!descriptors.erase(a)) return SAIL_BAD; } give(c, *p, a); return OK; }
LIB(cellSailPlayerAddDescriptor) { auto p = find(players, A(0)); if (!p || !find(descriptors, A(1))) return SAIL_BAD; p->descriptor = A(1); return OK; }
LIB(cellSailDescriptorSetAutoSelection) { return find(descriptors, A(0)) ? (u64)OK : SAIL_BAD; }
LIB(cellSailDescriptorOpen) { auto d = find(descriptors, A(0)); if (!d) return SAIL_BAD; auto p = find(players, d->player); if (!p) return SAIL_STATE; return (d->open = read_film(c, *p, *d)) ? (u64)OK : SAIL_UNSUPPORTED; }
LIB(cellSailDescriptorClose) { auto d = find(descriptors, A(0)); if (!d) return SAIL_BAD; d->open = false; return OK; }
LIB(cellSailDescriptorCreateDatabase) { const u32 who = A(0), room = A(1); auto d = find(descriptors, who); if (!d || !room || A(2) < 4) return SAIL_BAD; if (d->avi.stream.empty()) { auto p = find(players, d->player); if (!p || !read_film(c, *p, *d)) return SAIL_UNSUPPORTED; } st32(m + room, who); return OK; }      // (descriptor, room*, bytes, 0): what follows asks the room
LIB(cellSailDescriptorDestroyDatabase) { return find(descriptors, A(0)) ? (u64)OK : SAIL_BAD; }
LIB(cellSailDescriptorSetEs) {  // (descriptor, 0 sound or 1 pictures, number, to be used, stream*)
    auto d = find(descriptors, A(0)); if (!d) return SAIL_BAD; if (A(1) > PICTURE_ES) { log("film: a stream of kind %u is not played", A(1)); return OK; } int n = -1; if (A(4)) n = (int)rd(A(4) + 4); else { u32 k = A(2); for (size_t i = 0; i < d->avi.stream.size(); i++) if (d->avi.stream[i].type == (A(1) ? FCC_VIDS : FCC_AUDS) && !k--) { n = (int)i; break; } } if (n < 0 || n >= (int)d->avi.stream.size()) return SAIL_RANGE; (A(1) ? d->picture : d->sound) = (A(3) & 255) ? n : -1; return OK;
}
LIB(cellSailAviMovieGetMovieInfo) {  // (room, { bytes a second, flags, -, streams, suggested size, width, height, scale, rate, length, -, - }*)
    auto d = find(descriptors, rd(A(0))); if (!d) return SAIL_BAD; const sail::Avi& a = d->avi; const sail::Stream* v = &a.stream[0]; for (auto& s : a.stream) if (s.type == FCC_VIDS) { v = &s; break; } const u32 x[12] = { a.bytes_a_second, a.flags, 0, a.streams, a.suggested, a.width, a.height, v->scale, v->rate, v->length, 0, 0 }; for (u32 i = 0; i < 12; i++) st32(m + A(1) + i * 4, x[i]); return OK;
}
LIB(cellSailAviMovieGetStreamByIndex) { auto d = find(descriptors, rd(A(0))); if (!d || !A(2)) return SAIL_BAD; if (A(1) >= d->avi.stream.size()) return SAIL_RANGE; st32(m + A(2), rd(A(0))); st32(m + A(2) + 4, A(1)); return OK; }
LIB(cellSailAviStreamGetMediaType) { auto d = find(descriptors, rd(A(0))); const u32 n = rd(A(0) + 4); if (!d || n >= d->avi.stream.size()) return SAIL_BAD; st32(m + A(1), d->avi.stream[n].type); st32(m + A(1) + 4, d->avi.stream[n].handler); return OK; }

// ---- the adapters: { prepare, clean up, format changed(arg, format*, session) ... }*
static u64 new_adapter(u8* m, u32 at, u32 f, u32 arg, bool memory) { if (!at || !f) return SAIL_BAD; auto a = std::make_shared<Adapter>(); a->make_up = rd(f); a->clean_up = rd(f + 4); a->changed = rd(f + 8); if (memory) a->allocate = rd(f + 12), a->release = rd(f + 16); a->arg = arg; memset(m + at, 0, 64); std::lock_guard l(all); adapters[at] = a; return OK; }
static u64 end_adapter(u32 at) { std::lock_guard l(all); return adapters.erase(at) ? (u64)OK : SAIL_BAD; }
static u64 position(u8* m, u64 pts, u32 to) { if (!to || (s64)pts < 0) return SAIL_BAD; st64(m + to, pts / 90); return OK; }      // milliseconds
LIB(cellSailSoundAdapterInitialize) { return new_adapter(m, A(0), A(1), A(2), false); }
LIB(cellSailSoundAdapterFinalize) { return end_adapter(A(0)); }
LIB(cellSailSoundAdapterSetPreferredFormat) { auto a = find(adapters, A(0)); if (!a) return SAIL_BAD; memcpy(a->wanted, m + A(1), 24); if (const u32 hz = rd(A(1) + 4); hz != ~0u && hz != RATE) stop("cellSail: sound at %u Hz is not written yet", hz); return OK; }      // { coding, channels, samples (16 bits), rate, layout, -, - }
LIB(cellSailSoundAdapterGetFormat) { if (!find(adapters, A(0)) || !A(1)) return SAIL_BAD; memset(m + A(1), 0, 24); m[A(1)] = PCM_FLOAT; m[A(1) + 1] = 2; st16(m + A(1) + 2, BLOCK); st32(m + A(1) + 4, RATE); st32(m + A(1) + 8, 1); return OK; }
LIB(cellSailSoundAdapterGetFrame) {  // (adapter, how many samples, { samples*, session, tag, state, time (64 bits) }*) -> how many there are
    auto a = find(adapters, A(0)); if (!a || !A(2) || !A(1) || A(1) > 4096) return SAIL_BAD; auto p = find(players, a->player); if (!p) return SAIL_STATE; const u32 n = A(1);
    if (a->buffers.empty()) for (u32 i = 0; i < 4; i++) { const u32 b = library_memory.take(4096 * 8, 128); if (!b) return SAIL_MEMORY; a->buffers.push_back(b); } const u32 to = a->buffers[a->next % a->buffers.size()]; { std::lock_guard l(p->lock); p->asked_at = micros(); if (p->state != RUNNING || p->paused) return SAIL_EMPTY; if (p->samples.empty()) return SAIL_EMPTY;
        const double at = p->heard; const u32 have = (u32)std::min<size_t>(p->samples.size() / 2, n); if (have < n && !p->all_read) return SAIL_EMPTY; for (u32 i = 0; i < n * 2; i++) { float x = 0; if (i < have * 2) { x = p->samples.front(); p->samples.pop_front(); } stf(m + to + i * 4, x); } p->heard += (double)n / RATE; st64(m + A(2) + 16, (u64)std::llround(at * 90000)); st32(m + A(2) + 4, p->session); }
    a->next++; st32(m + A(2), to); st32(m + A(2) + 8, a->tag += n); st32(m + A(2) + 12, 0); p->news.notify_all(); return n;
}
LIB(cellSailSoundAdapterPtsToTimePosition) { return position(m, A64(1), A(2)); }
LIB(cellSailSoundAdapterUpdateAvSync) { return OK; }                    // (adapter, tag, when it was heard): the store of the sound output is a few blocks and always the same
LIB(cellSailGraphicsAdapterInitialize) { return new_adapter(m, A(0), A(1), A(2), true); }
LIB(cellSailGraphicsAdapterFinalize) { return end_adapter(A(0)); }
LIB(cellSailGraphicsAdapterSetPreferredFormat) { auto a = find(adapters, A(0)); if (!a) return SAIL_BAD; memcpy(a->wanted, m + A(1), 32); if (m[A(1)] != 1) stop("cellSail: pictures of coding %u are not written yet", m[A(1)]); return OK; }      // { coding, order of lines, bits a colour, rate, width, height (16 bits), bytes a line, alpha, matrix, aspect, range, -, -, - }
LIB(cellSailGraphicsAdapterGetFormat) { auto a = find(adapters, A(0)); if (!a || !A(1)) return SAIL_BAD; memcpy(m + A(1), a->wanted, 32); if (a->width) { st16(m + A(1) + 4, (u16)a->width); st16(m + A(1) + 6, (u16)a->height); st32(m + A(1) + 8, a->width * 4); } return OK; }
LIB(cellSailGraphicsAdapterGetFrame) {  // (adapter, { pixels*, session, tag, state, time (64 bits) }*): the newest picture whose time has come, each one once. -> like the one for sound not 0 but how much there is: a game takes a picture only if that is 256 or more. Which number the console gives is not known; here the lines
    auto a = find(adapters, A(0)); if (!a || !A(1)) return SAIL_BAD; auto p = find(players, a->player); if (!p) return SAIL_STATE; Shown x; u32 session; { std::lock_guard l(p->lock); if (p->state != RUNNING || a->buffers.empty()) return SAIL_EMPTY; const double now = even_clock(*p); session = p->session; while (!p->pictures.empty() && p->pictures.front().when <= now) { x = std::move(p->pictures.front()); p->pictures.pop_front(); } if (!x.pixels.empty()) even_taken(*p, x.when, now); } if (x.pixels.empty()) return SAIL_EMPTY; if (static const bool tell = getenv("TMX_FILM_TELL"); tell) log("film: gives %.4f s at %.4f s; frame %.3f ms, lean %.2f ms, clock %.2f ms before the sound", x.when, (double)micros() / 1e6, p->frame * 1000, p->lean * 1000, (p->even - p->heard) * 1000);
    if (!(a->tag % 250)) log("film: picture %u at %.1f s, sound heard for %.1f s", a->tag, (double)x.pts / 90000, p->heard); p->news.notify_all(); const u32 to = a->buffers[a->next++ % a->buffers.size()]; memcpy(m + to, x.pixels.data(), x.pixels.size()); st32(m + A(1), to); st32(m + A(1) + 4, session); st32(m + A(1) + 8, ++a->tag); st32(m + A(1) + 12, 0); st64(m + A(1) + 16, x.pts); return a->height;
}
LIB(cellSailGraphicsAdapterPtsToTimePosition) { return position(m, A64(1), A(2)); }
LIB(cellSailGraphicsAdapterUpdateAvSync) { return OK; }
}
